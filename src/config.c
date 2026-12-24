/* src/config.c — Platform detection, tuneable parameters, kernel backend, build provenance and run-time settings.
 * One part of branch_bench.c, which includes every src/ file in a fixed
 * order as a single translation unit; never compiled on its own. */

/* ── Executable generated layouts (Test 7): little-endian Linux ELF64 ──── */
#if defined(__linux__) && defined(__ELF__) && defined(__LP64__) && \
    __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__ && \
    (defined(__x86_64__) || defined(__aarch64__))
#  include <sys/mman.h>
#  define LAYOUT_EXEC 1
#else
#  define LAYOUT_EXEC 0
#endif
/* Generated code is not instrumented; MSan must be told its result is set. */
#if defined(__has_feature)
#  if __has_feature(memory_sanitizer)
#    include <sanitizer/msan_interface.h>
#    define LAYOUT_UNPOISON(p, n) __msan_unpoison((p), (n))
#  endif
#endif
#ifndef LAYOUT_UNPOISON
#  define LAYOUT_UNPOISON(p, n) ((void)0)
#endif

/* ── Linux perf_event support (optional) ────────────────────────────────── */
#ifdef __linux__
#  include <sys/syscall.h>
#  ifdef __NR_perf_event_open
#    include <linux/perf_event.h>
#    include <sys/ioctl.h>
#    define HAVE_PERF 1
#  endif
#endif

/* ── Tuneable parameters ─────────────────────────────────────────────────── */
#define DEFAULT_SIZE  (1u << 22)   /* 4 194 304 elements (tests 1/2/4) or calls (test 3) */
#define DEFAULT_REPS  64           /* passes (tests 1/2/4); tests 5–8 use profiles  */
#define THRESHOLD     128          /* byte comparison threshold               */
#define NUM_FUNCS     64           /* leaf targets, largest count (test 3)    */
#define T5_MAX_SITES 512            /* largest fixed pattern kernel */
#define T3_COUNTS     7            /* target counts 1, 2, 4, ... 64 (test 3)  */
#define NUM_TESTS     8
#define DEFAULT_TESTS 0xFu         /* tests run without -t: 1–4 (5–8 are opt-in) */
#define HARD_TESTS    0xFFu        /* tests run with --hard: all eight            */
#define MAX_TRIALS    99           /* upper limit for -n/--trials             */
#define MAX_SIZE      (1UL << 30)  /* upper limit for --size                  */
#define MAX_REPS      100000UL     /* upper limit for --reps                  */
#define MAX_CPU       1023         /* highest CPU number for --cpu            */
#define BENCH_REVISION 8           /* bumped whenever measurements change     */
#define DEFAULT_SEED  0xdeadbeefcafe1234ULL  /* --seed default */

/* Test 2: biases (each with its periodic word) and their common period */
#define T2_BIASES      5
#define T2_PERIOD      16

/* Test 5: de Bruijn control orders k (periods 2^k) */
#define DB_MIN_ORDER   5
#define DB_MAX_ORDER   11
#define DB_MAX_PERIOD  (1u << DB_MAX_ORDER)

/* ── Kernel backend ───────────────────────────────────────────────────────
 * The data-branch kernels (sum_threshold, count_decisions) are one asm
 * block each on x86-64 and AArch64, so no compiler can turn their branch
 * into a conditional move or duplicate it.  Elsewhere, or when built with
 * -DBRANCH_BENCH_C_KERNELS, they are plain C, whose branches depend on the
 * compiler (check them with .github/scripts/check_kernels.sh). */
#if defined(BRANCH_BENCH_C_KERNELS)
#  define KERNEL_ASM 0
#  define KERNEL_BACKEND "c"
#elif defined(__x86_64__)
#  define KERNEL_ASM 1
#  define KERNEL_BACKEND "asm-x86_64"
#elif defined(__aarch64__)
#  define KERNEL_ASM 1
#  define KERNEL_BACKEND "asm-aarch64"
#else
#  define KERNEL_ASM 0
#  define KERNEL_BACKEND "c"
#endif
/* How the asm data branches jump: they skip the update when the source
 * condition is false.  Unknown for C kernels. */
#if KERNEL_ASM
#  define ASM_TAKEN_WHEN "false"
#else
#  define ASM_TAKEN_WHEN NULL
#endif
#define BB_STR_(x) #x
#define BB_STR(x)  BB_STR_(x)

/* ── Build provenance (printed in the banner and report) ────────────────── */
/* Clang's __VERSION__ already names the compiler; GCC's is only the number. */
#if defined(__clang__)
#  define COMPILER_VERSION __VERSION__
#elif defined(__GNUC__)
#  define COMPILER_VERSION "GCC " __VERSION__
#else
#  define COMPILER_VERSION "unknown compiler"
#endif
/* run.sh passes its compiler flags and git commit; other builds leave them out. */
#ifndef BUILD_FLAGS
#  define BUILD_FLAGS ""
#endif
#ifndef BUILD_COMMIT
#  define BUILD_COMMIT ""
#endif

typedef uint64_t        u64;
typedef unsigned char   u8;

/* Run-time settings, changed only by command-line options. */
static size_t   size  = DEFAULT_SIZE;  /* --size: elements per array (tests 1/2/4),
                                          calls per trial (test 3) */
static unsigned reps  = DEFAULT_REPS;  /* --reps: passes over the array per trial
                                          (tests 1/2/4) */
static int      trials = 1;            /* -n/--trials: measured trials per stream, each
                                          after TRAIN_RUNS untimed runs */
static unsigned tests_selected = 0;    /* -t/--test bitmask (bit n-1 = test n);
                                          0 = DEFAULT_TESTS (1–4) */
static int      hard_selected = 0;     /* --hard: all tests, including 5–8 */
static u64      base_seed = DEFAULT_SEED;  /* --seed: every test's input derives from it */
static int      seed_given = 0;        /* --seed was on the command line */
static int      cpu_requested = -1;    /* --cpu: CPU to pin to, -1 = none */
static const char *report_path = NULL; /* -o/--output: Markdown report file */
static const char *json_path = NULL;   /* --json: JSON Lines export file */

/* --profile: which grids Tests 5–8 measure.  Tests 1–4 ignore it. */
typedef enum { PROFILE_QUICK, PROFILE_STANDARD, PROFILE_RESEARCH } Profile;
static const char *const profile_names[] = { "quick", "standard", "research" };
static Profile  profile = PROFILE_STANDARD;
