/* src/perf.c — Counters, the Result type, timing and the perf_event group.
 * One part of branch_bench.c, which includes every src/ file in a fixed
 * order as a single translation unit; never compiled on its own. */

/* ── Types ───────────────────────────────────────────────────────────────── */

/* Perf counters, one row each in opening order: X(slot, generic event, ARM raw
 * code, Markdown header, console label, console width).  The CTR_* enum and
 * counter_descs[] are both generated from this list, so a slot can't exist
 * without its descriptor.  ARM codes are speculative counts, so they include
 * wrong-path branches.  Not 0x21 for misses: that is BR_RETIRED, which counts
 * every retired branch. */
#define FOR_EACH_COUNTER(X) \
    X(BRANCHES, BRANCH_INSTRUCTIONS, 0x12, "Branches", "branches", 10) \
    X(MISSES,   BRANCH_MISSES,       0x10, "Misses",   "misses",    9) \
    X(CYCLES,   CPU_CYCLES,          0x11, "Cycles",   "cycles",   11)

#define CTR_ENUM(slot, ev, raw, md, label, width) CTR_##slot,
enum { FOR_EACH_COUNTER(CTR_ENUM) CTR_COUNT };

/* Why a trial's counts are, or are not, usable.  PERF_NONE is 0, so a
 * zero-initialized Result never claims valid counts. */
enum {
    PERF_NONE,            /* no counter open                          */
    PERF_OK,              /* counts read for the whole trial          */
    PERF_START_FAILED,    /* reset, baseline read or enable failed    */
    PERF_STOP_FAILED,     /* disable failed                           */
    PERF_READ_FAILED,     /* short read or wrong group size           */
    PERF_TIMES_INVALID,   /* scheduling times went backwards          */
    PERF_NOT_SCHEDULED    /* the group never ran during the trial     */
};

static const char *perf_status_name(int s)
{
    static const char *const names[] = {
        "none", "ok", "start_failed", "stop_failed", "read_failed",
        "times_invalid", "not_scheduled"
    };
    return s >= 0 && s <= PERF_NOT_SCHEDULED ? names[s] : "unknown";
}

typedef struct {
    double time_ms;
    double time_min_ms;    /* fastest/slowest trial; equal to time_ms */
    double time_max_ms;    /* when trials == 1                        */
    u64    counts[CTR_COUNT];     /* scaled estimate; 0 for any counter not read */
    u64    raw_counts[CTR_COUNT]; /* as read, before scaling for time-sharing   */
    u64    enabled_ns;     /* this trial's group scheduling times     */
    u64    running_ns;
    unsigned open_mask;    /* counters open for this trial (perf_open_mask) */
    unsigned raw_mask;     /* ... and those opened as ARM raw events   */
    int    perf_status;    /* PERF_*: whether counts[] can be used    */
    u64    result;         /* anti-dead-code-elimination sink         */
} Result;

/* Forces the optimizer to treat v as observed, so the computation that
 * produced it can't be proven dead and elided. Use whenever a test's
 * results aren't already consumed by something with observable side
 * effects (e.g. a printed sanity check).  A store to a volatile object
 * can't be elided, so writing v there is enough; it is never read back. */
static volatile u64 anti_dce_value;

static void anti_dce_sink(u64 v)
{
    anti_dce_value = v;
}

/* ─────────────────────────────────────────────────────────────────────────
 * Timing
 * ───────────────────────────────────────────────────────────────────────── */
static double now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1e3 + (double)ts.tv_nsec * 1e-6;
}

/* ─────────────────────────────────────────────────────────────────────────
 * Perf counters  (no-ops when unavailable)
 *
 * Call convention: perf_start() is called just *before* the now_ms() timer
 * starts, and perf_stop() just *after* it stops, so the ioctl/read syscalls
 * themselves are never counted in time_ms. This means the perf window is
 * very slightly wider than the timed window — counts[CTR_BRANCHES] and
 * counts[CTR_MISSES] can include a handful of instructions time_ms doesn't.
 * Negligible in magnitude (a few syscalls' worth out of millions of
 * branches), and intentional: the alternative is syscall overhead leaking
 * into time_ms.
 * ───────────────────────────────────────────────────────────────────────── */
typedef struct {
    uint64_t    generic;        /* PERF_TYPE_HARDWARE config, if HAVE_PERF */
    uint64_t    arm_raw;        /* ARM PMU raw event fallback code         */
    const char *md_header;      /* Markdown table column header            */
    const char *console_label;  /* Console label before the count          */
    int         console_width;  /* Field width for the console count       */
} CounterDesc;

/* Generic hardware event code; never opened without HAVE_PERF. */
#ifdef HAVE_PERF
#  define PERF_HW(ev) PERF_COUNT_HW_##ev
#else
#  define PERF_HW(ev) 0
#endif

/* Indexed by CTR_* (opening order). */
#define CTR_DESC(slot, ev, raw, md, label, width) \
    { PERF_HW(ev), raw, md, label, width },
static const CounterDesc counter_descs[CTR_COUNT] = { FOR_EACH_COUNTER(CTR_DESC) };

/* Fails to compile when array a doesn't have exactly n entries (C99 has no
 * _Static_assert). */
#define CHECK_LEN(name, a, n) \
    typedef char name[sizeof (a) / sizeof (a)[0] == (n) ? 1 : -1]

/* Column order in console and Markdown output (distinct from opening order).
 * Each CTR_* must appear exactly once; CHECK_LEN fails the build when the
 * entry count differs from CTR_COUNT. */
static const int counter_display_order[] = {
    CTR_CYCLES, CTR_BRANCHES, CTR_MISSES
};
CHECK_LEN(counter_display_order_len_check, counter_display_order, CTR_COUNT);

/* What population a counter counts.  A miss rate is only meaningful when
 * branches and misses count the same one. */
enum { SEM_UNKNOWN, SEM_RETIRED, SEM_SPECULATIVE, SEM_CYCLES };
enum { ARCH_X86, ARCH_ARM, ARCH_OTHER };

static const char *semantics_name(int sem)
{
    static const char *const names[] = { "unknown", "retired", "speculative", "cycles" };
    return names[sem];
}

static int host_arch(void)
{
#if defined(__x86_64__) || defined(__i386__)
    return ARCH_X86;
#elif defined(__aarch64__) || defined(__arm__)
    return ARCH_ARM;
#else
    return ARCH_OTHER;
#endif
}

/* x86: the generic branch and miss events are retired-branch events on
 * Intel and AMD.  ARM: Linux v6.12 drivers/perf/arm_pmuv3.c maps generic
 * branches to BR_RETIRED (0x21) or PC_WRITE_RETIRED (0x0C), both retired,
 * but generic misses to BR_MIS_PRED (0x10), which is speculative; the raw
 * fallbacks 0x12 and 0x10 are both speculative.  Other architectures are
 * unknown. */
static int counter_semantics(int ctr, int is_raw, int arch)
{
    if (ctr == CTR_CYCLES) return SEM_CYCLES;
    if (arch == ARCH_ARM)
        return is_raw || ctr == CTR_MISSES ? SEM_SPECULATIVE : SEM_RETIRED;
    if (arch == ARCH_X86 && !is_raw) return SEM_RETIRED;
    return SEM_UNKNOWN;
}

static int result_sem(const Result *r, int ctr)
{
    return counter_semantics(ctr, (int)((r->raw_mask >> ctr) & 1u), host_arch());
}

/* Bit c set when counter c opened only as its ARM raw event because the
 * generic one failed; stays 0 on other architectures and without HAVE_PERF. */
static unsigned perf_raw_mask = 0;

#ifdef HAVE_PERF
/* All counters are opened as one perf group so the kernel schedules them
 * together and they cover exactly the same window.  The first counter that
 * opens becomes the group leader; one that fails to open is left out.
 * perf_open_mask, not perf_fd[], says which counters are open, so the
 * zero-initialized state means "none open" before perf_init() runs. */
static int      perf_fd[CTR_COUNT];
static int      perf_slot[CTR_COUNT];   /* position in the group read buffer */
static unsigned perf_open_mask = 0;     /* bit c set once counter c opened   */
static int      perf_leader    = -1;
static int      perf_members   = 0;
static u64      perf_enabled_start;
static u64      perf_running_start;
static int      perf_started;

static int perf_has(int ctr) { return (perf_open_mask >> ctr) & 1u; }

static int perf_open(uint32_t type, uint64_t config, int group_fd)
{
    struct perf_event_attr pe;
    memset(&pe, 0, sizeof(pe));
    pe.type           = type;
    pe.size           = sizeof(pe);
    pe.config         = config;
    pe.disabled       = (group_fd == -1);   /* members follow the leader */
    pe.exclude_kernel = 1;
    pe.exclude_hv     = 1;
    pe.read_format    = PERF_FORMAT_GROUP |
                        PERF_FORMAT_TOTAL_TIME_ENABLED |
                        PERF_FORMAT_TOTAL_TIME_RUNNING;
    return (int)syscall(__NR_perf_event_open, &pe, 0, -1, group_fd, 0);
}

/* Adds one counter to the group: the generic hardware event first, then
 * on ARM the architectural PMU event code (ARMv7 and ARMv8 alike). */
static void perf_add(int ctr)
{
    const CounterDesc *d = &counter_descs[ctr];
    int fd = perf_open(PERF_TYPE_HARDWARE, d->generic, perf_leader);
    unsigned raw = 0;
#if defined(__aarch64__) || defined(__arm__)
    if (fd < 0) {
        fd = perf_open(PERF_TYPE_RAW, d->arm_raw, perf_leader);
        raw = 1;
    }
#endif
    if (fd < 0) return;
    if (perf_leader < 0) perf_leader = fd;
    perf_fd[ctr]    = fd;
    perf_slot[ctr]  = perf_members++;
    perf_open_mask |= 1u << ctr;
    perf_raw_mask  |= raw << ctr;
}

static void perf_init(void)
{
    for (int c = 0; c < CTR_COUNT; c++)
        perf_add(c);
}

static void perf_close(void)
{
    for (int c = 0; c < CTR_COUNT; c++)
        if (perf_has(c)) close(perf_fd[c]);
}

/* Scheduling times are cumulative: PERF_EVENT_IOC_RESET resets counts only. */
static int perf_read_group(u64 *buf)
{
    ssize_t want = (ssize_t)((3 + (size_t)perf_members) * sizeof(u64));
    return read(perf_leader, buf, (size_t)want) == want &&
           buf[0] == (u64)perf_members;
}

static void perf_start(void)
{
    perf_started = 0;
    if (perf_leader < 0) return;
    if (ioctl(perf_leader, PERF_EVENT_IOC_RESET, PERF_IOC_FLAG_GROUP) < 0)
        return;
    u64 buf[3 + CTR_COUNT];
    if (!perf_read_group(buf)) return;
    perf_enabled_start = buf[1];
    perf_running_start = buf[2];
    perf_started = ioctl(perf_leader, PERF_EVENT_IOC_ENABLE,
                         PERF_IOC_FLAG_GROUP) == 0;
}

/* This trial's scheduling deltas from a group read (nr, time_enabled,
 * time_running, then one value per member).  PERF_OK, or the PERF_* reason
 * why they make its counts unusable. */
static int perf_trial_times(const u64 *buf, u64 *enabled, u64 *running)
{
    if (buf[1] < perf_enabled_start || buf[2] < perf_running_start) return PERF_TIMES_INVALID;
    *enabled = buf[1] - perf_enabled_start;
    *running = buf[2] - perf_running_start;
    if (*running > *enabled) return PERF_TIMES_INVALID;
    return *running ? PERF_OK : PERF_NOT_SCHEDULED;
}

/* The factor from raw to estimated counts: above 1 when the counters were
 * time-shared during the trial, which is noted once per run. */
static double perf_scale(u64 enabled, u64 running)
{
    static int warned = 0;
    if (running >= enabled) return 1.0;
    if (!warned)
        fprintf(stderr, "Note: perf counters were shared with other users; "
                        "counts are scaled estimates.\n");
    warned = 1;
    return (double)enabled / (double)running;
}

/* Reads the stopped group and stores the trial's counts and scheduling
 * times in r; returns the trial's PERF_* status. */
static int perf_read_trial(Result *r)
{
    u64 buf[3 + CTR_COUNT];
    u64 enabled = 0;
    u64 running = 0;
    if (!perf_read_group(buf)) return PERF_READ_FAILED;
    const int status = perf_trial_times(buf, &enabled, &running);
    if (status != PERF_OK) return status;
    const double scale = perf_scale(enabled, running);
    for (int c = 0; c < CTR_COUNT; c++) {
        if (!perf_has(c)) continue;
        r->raw_counts[c] = buf[3 + perf_slot[c]];
        r->counts[c] = (u64)((double)r->raw_counts[c] * scale);
    }
    r->enabled_ns = enabled;
    r->running_ns = running;
    return PERF_OK;
}

/* Stores the trial's counts and sets r->perf_status to exactly one PERF_*
 * reason on every path. */
static void perf_stop(Result *r)
{
    r->perf_status = PERF_NONE;
    r->open_mask   = perf_open_mask;
    r->raw_mask    = perf_raw_mask;
    if (perf_leader < 0) return;
    const int stopped = ioctl(perf_leader, PERF_EVENT_IOC_DISABLE,
                              PERF_IOC_FLAG_GROUP) == 0;
    const int started = perf_started;
    perf_started = 0;
    if (!started)      r->perf_status = PERF_START_FAILED;
    else if (!stopped) r->perf_status = PERF_STOP_FAILED;
    else               r->perf_status = perf_read_trial(r);
}

static int perf_available(void)  { return perf_leader >= 0; }
static unsigned perf_mask(void)  { return perf_open_mask; }

#else
static void perf_init(void)       {}
static void perf_close(void)      {}
static void perf_start(void)      {}
static void perf_stop(Result *r)  { r->perf_status = PERF_NONE; r->raw_mask = perf_raw_mask; }
static int  perf_available(void)  { return 0; }
static unsigned perf_mask(void)   { return 0; }
#endif

/* Opening a counter doesn't guarantee that a particular trial could read it. */
static int result_has(const Result *r, int ctr)
{
    return r->perf_status == PERF_OK && ((r->open_mask >> ctr) & 1u);
}

/* Miss % only for a trial whose branch and miss counters count the same,
 * known population (e.g. not retired branches vs speculative misses). */
static int miss_rate_valid(const Result *r)
{
    if (!result_has(r, CTR_BRANCHES) || !result_has(r, CTR_MISSES)) return 0;
    if (!r->counts[CTR_BRANCHES]) return 0;
    const int sem = result_sem(r, CTR_BRANCHES);
    return sem != SEM_UNKNOWN && sem == result_sem(r, CTR_MISSES);
}

/* Sorts trials by time and returns the median one (the lower of the two
 * middle trials when n is even), so every field of the returned row comes
 * from the same real run.  Also records the fastest and slowest time. */
static Result median_trial(Result *t, int n)
{
    for (int i = 1; i < n; i++) {
        Result x = t[i];
        int j = i - 1;
        while (j >= 0 && t[j].time_ms > x.time_ms) {
            t[j + 1] = t[j];
            j--;
        }
        t[j + 1] = x;
    }
    Result m = t[(n - 1) / 2];
    m.time_min_ms = t[0].time_ms;
    m.time_max_ms = t[n - 1].time_ms;
    return m;
}

/* User-mode cycles and wall time summed over every measured trial (training
 * runs excluded).  Their ratio is an effective rate, not the core clock:
 * time spent in the kernel or preempted lowers it. */
static double clock_cycles_sum = 0;
static double clock_ms_sum     = 0;

static void account_clock(const Result *r)
{
    if (!result_has(r, CTR_CYCLES)) return;
    clock_cycles_sum += (double)r->counts[CTR_CYCLES];
    clock_ms_sum     += r->time_ms;
}

/* Effective user-cycle rate in GHz over all measured trials, or 0 if unknown. */
static double measured_ghz(void)
{
    return clock_ms_sum > 0 ? clock_cycles_sum / (clock_ms_sum * 1e6) : 0;
}
