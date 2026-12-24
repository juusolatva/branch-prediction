/*
 * fake_perf.c — LD_PRELOAD shim that fakes perf counters and cpufreq sysfs
 *
 * CI runners are VMs without a hardware PMU or cpufreq, so the code paths
 * that use them never run there.  This shim lets the coverage build reach
 * them anyway:
 *
 *  - perf_event_open(2) through syscall() returns a /dev/null fd instead of
 *    a real counter, for the generic events named in FAKE_PERF_EVENTS
 *    (comma-separated: branches, misses, cycles; default all three).  Other
 *    events fail with ENOENT.
 *  - ioctl() on the group leader enables, disables and resets the group, and
 *    read() returns counts derived from the time the group was enabled:
 *    1 branch and 3 cycles per ns, 1 miss per 20 ns.  The first three reads
 *    exercise the error paths: a group that never ran, counters that were
 *    time-shared, and a short read.
 *  - fopen() of /proc/cpuinfo, of cpufreq's cpuinfo_max_freq and
 *    scaling_governor, and of topology's thread_siblings_list returns
 *    fixed contents.
 *
 * Counts are for coverage only and mean nothing.  Not for measurements.
 *
 * Build: gcc -shared -fPIC -o fake_perf.so fake_perf.c -ldl
 *        (not -pedantic: casting dlsym()'s result to a function pointer is
 *        what POSIX requires but ISO C forbids)
 * Use:   LD_PRELOAD=$PWD/fake_perf.so ./branch_bench_cov ...
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <linux/perf_event.h>

#define MAX_FAKE 8

static int      n_fake = 0;
static int      leader = -1;
static uint64_t config_of[MAX_FAKE];
static uint64_t elapsed_ns = 0;     /* time enabled since the last reset */
static uint64_t total_enabled_ns = 0;
static uint64_t total_running_ns = 0;
static uint64_t trial_running_ns = 0;
static uint64_t enabled_at = 0;     /* 0 while disabled */
static int      reads = 0;
static int      sample_pending = 0;

static uint64_t mono_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000u + (uint64_t)ts.tv_nsec;
}

typedef struct {
    uint64_t    config;
    const char *name;
    uint64_t    mul;
    uint64_t    div;
} FakeEvent;

static const FakeEvent fake_events[] = {
    { PERF_COUNT_HW_BRANCH_INSTRUCTIONS, "branches", 1,  1 },
    { PERF_COUNT_HW_BRANCH_MISSES,       "misses",   1, 20 },
    { PERF_COUNT_HW_CPU_CYCLES,          "cycles",   3,  1 },
};

#define NUM_FAKE_EVENTS ((int)(sizeof fake_events / sizeof fake_events[0]))

static const FakeEvent *find_event(uint64_t config)
{
    for (int i = 0; i < NUM_FAKE_EVENTS; i++)
        if (fake_events[i].config == config)
            return &fake_events[i];
    return NULL;
}

/* 1 if the word of `len` characters at p is a whole item of the
 * comma-separated list. */
static int whole_item(const char *list, const char *p, size_t len)
{
    const int starts = p == list || p[-1] == ',';
    const int ends = p[len] == ',' || p[len] == '\0';
    return starts && ends;
}

static int event_allowed(uint64_t config)
{
    const FakeEvent *ev = find_event(config);
    if (!ev) return 0;
    const char *list = getenv("FAKE_PERF_EVENTS");
    if (!list) return 1;
    size_t len = strlen(ev->name);
    for (const char *p = list; (p = strstr(p, ev->name)) != NULL; p += len)
        if (whole_item(list, p, len)) return 1;
    return 0;
}

/* 1 if the event exists here and joins the one group there is. */
static int can_open(const struct perf_event_attr *attr, int group_fd)
{
    if (attr->type != PERF_TYPE_HARDWARE) return 0;
    if (n_fake == MAX_FAKE || group_fd != leader) return 0;
    return event_allowed(attr->config);
}

static long fake_perf_event_open(const struct perf_event_attr *attr, int group_fd)
{
    if (!can_open(attr, group_fd)) {
        errno = ENOENT;
        return -1;
    }
    int fd = open("/dev/null", O_RDONLY | O_CLOEXEC);
    if (fd < 0) return -1;
    if (leader < 0) leader = fd;
    config_of[n_fake] = attr->config;
    n_fake++;
    return fd;
}

/*
 * Read exactly the arguments, with the types, that branch_bench.c passes for
 * the syscalls it makes: perf_event_open(&pe, 0, -1, group_fd, 0) (a
 * struct perf_event_attr * and four ints) and sched_{set,get}affinity(0,
 * sizeof mask, mask) (an int, a size_t and an unsigned long *).  Reading more
 * arguments than the caller passed, or with another type (an int as a long,
 * or a pointer as a differently qualified or void pointer), is undefined
 * behaviour.  Update these cases when branch_bench.c's calls change.
 * Forwarded arguments are widened to long, the register-sized words glibc's
 * syscall() reads.
 */
long syscall(long number, ...)
{
    static long (*real)(long, ...);
    if (!real) real = (long (*)(long, ...))dlsym(RTLD_NEXT, "syscall");

    va_list ap;
    long ret;
    va_start(ap, number);
    if (number == __NR_perf_event_open) {
        const struct perf_event_attr *attr = va_arg(ap, struct perf_event_attr *);
        (void)va_arg(ap, int);              /* pid */
        (void)va_arg(ap, int);              /* cpu */
        int group_fd = va_arg(ap, int);
        (void)va_arg(ap, int);              /* flags */
        ret = fake_perf_event_open(attr, group_fd);
    } else if (number == __NR_sched_setaffinity || number == __NR_sched_getaffinity) {
        int pid = va_arg(ap, int);
        size_t len = va_arg(ap, size_t);
        unsigned long *mask = va_arg(ap, unsigned long *);
        ret = real(number, (long)pid, (long)len, (long)(uintptr_t)mask);
    } else {
        /* Other programs under LD_PRELOAD (the smoke test's shell and
         * python3) may call syscall() with any number.  A generic forwarder
         * cannot know their argument count, so it reads six words, as
         * glibc's own syscall() does in assembly; branch_bench never gets
         * here. */
        long a[6];
        for (int i = 0; i < 6; i++) a[i] = va_arg(ap, long);
        ret = real(number, a[0], a[1], a[2], a[3], a[4], a[5]);
    }
    va_end(ap);
    return ret;
}

static void group_reset(void)
{
    elapsed_ns = 0;
    trial_running_ns = 0;
    if (enabled_at) enabled_at = mono_ns();
}

static void group_enable(void)
{
    if (!enabled_at) enabled_at = mono_ns();
}

/* Ends a trial: the first never ran, the second ran half the time. */
static void group_disable(void)
{
    if (!enabled_at) return;
    elapsed_ns += mono_ns() - enabled_at;
    enabled_at = 0;
    reads++;
    trial_running_ns = elapsed_ns;
    if (reads == 1) trial_running_ns = 0;
    if (reads == 2) trial_running_ns = elapsed_ns / 2;
    total_enabled_ns += elapsed_ns;
    total_running_ns += trial_running_ns;
    sample_pending = 1;
}

static int is_group(int fd)
{
    return fd >= 0 && fd == leader;
}

static int group_ioctl(unsigned long request)
{
    if (request == PERF_EVENT_IOC_RESET) group_reset();
    else if (request == PERF_EVENT_IOC_ENABLE) group_enable();
    else if (request == PERF_EVENT_IOC_DISABLE) group_disable();
    return 0;
}

int ioctl(int fd, unsigned long request, ...)
{
    va_list ap;
    va_start(ap, request);
    void *arg = va_arg(ap, void *);
    va_end(ap);
    if (is_group(fd)) return group_ioctl(request);

    static int (*real)(int, unsigned long, ...);
    if (!real) real = (int (*)(int, unsigned long, ...))dlsym(RTLD_NEXT, "ioctl");
    return real(fd, request, arg);
}

/* nr, time_enabled, time_running, then one value per member; the third
 * trial's read is one value short. */
static ssize_t group_read(void *buf, size_t count)
{
    uint64_t v[3 + MAX_FAKE];
    size_t want = (size_t)(3 + n_fake) * sizeof(uint64_t);
    v[0] = (uint64_t)n_fake;
    v[1] = total_enabled_ns;
    v[2] = total_running_ns;
    for (int i = 0; i < n_fake; i++) {
        const FakeEvent *ev = find_event(config_of[i]);
        v[3 + i] = ev ? (trial_running_ns * ev->mul) / ev->div : 0;
    }
    if (sample_pending && reads == 3) want -= sizeof(uint64_t);
    sample_pending = 0;
    if (want > count) want = count;
    memcpy(buf, v, want);
    return (ssize_t)want;
}

ssize_t read(int fd, void *buf, size_t count)
{
    if (is_group(fd)) return group_read(buf, count);

    static ssize_t (*real)(int, void *, size_t);
    if (!real) real = (ssize_t (*)(int, void *, size_t))dlsym(RTLD_NEXT, "read");
    return real(fd, buf, count);
}

/* An empty Model line (skipped), then Hardware and model name entries; the
 * " @ " base clock must be replaced by the cpufreq maximum.  The quotes in
 * the model name must be escaped in the JSON export; microcode and the
 * hypervisor flag are recorded there too. */
static char cpuinfo[] =
    "processor\t: 0\n"
    "Model\t\t: \n"
    "Hardware\t: Fake SoC\n"
    "model name\t: Fake \"Quoted\" CPU 1234 @ 2.40GHz\n"
    "microcode\t: 0xf4\n"
    "flags\t\t: fpu hypervisor\n"
    "Model\t\t: Not used after model name\n";

/* Per-CPU maximum clock in kHz: a lower value, a higher one, an unparsable
 * one, then lower ones again. */
static char khz_low[]  = "2400000\n";
static char khz_high[] = "3600000\n";
static char khz_bad[]  = "n/a\n";
static char governor[] = "performance\n";
static char siblings[] = "0,4\n";

/* The fake contents of a CPU's sysfs file, or NULL. */
static char *cpu_file(long cpu, const char *name)
{
    if (strcmp(name, "cpufreq/scaling_governor") == 0) return governor;
    if (strcmp(name, "topology/thread_siblings_list") == 0) return siblings;
    if (strcmp(name, "cpufreq/cpuinfo_max_freq") != 0) return NULL;
    if (cpu == 1) return khz_high;
    return cpu == 2 ? khz_bad : khz_low;
}

static char *fake_file(const char *path)
{
    long cpu;
    char name[48];
    if (strcmp(path, "/proc/cpuinfo") == 0) return cpuinfo;
    if (sscanf(path, "/sys/devices/system/cpu/cpu%ld/%47s", &cpu, name) != 2) return NULL;
    return cpu_file(cpu, name);
}

FILE *fopen(const char *path, const char *mode)
{
    char *contents = fake_file(path);
    if (contents) return fmemopen(contents, strlen(contents), "r");

    static FILE *(*real)(const char *, const char *);
    if (!real) real = (FILE *(*)(const char *, const char *))dlsym(RTLD_NEXT, "fopen");
    return real(path, mode);
}
