/* src/test6.c — Test 6 — Loop Exits (loop_exit kernels).
 * One part of branch_bench.c, which includes every src/ file in a fixed
 * order as a single translation unit; never compiled on its own. */

/* ═══════════════════════════════════════════════════════════════════════════
 *
 *  TEST 6 — Loop Exits: one counted loop over many trip counts  (opt-in)
 *
 *  loop_exit(c, loops) runs an inner loop of c iterations, loops times.
 *  The trip count is a run-time argument, so every count uses the same
 *  inner loop branch (taken c − 1 times, not taken once per loop) and the
 *  same body.  loop_exit_body2 is the same loop with a second body shape,
 *  a separately identified control.  Up to revision 3, Test 6 was
 *  Correlation Distance; those results keep that identity.
 *
 * ═══════════════════════════════════════════════════════════════════════════ */

#define T6_TITLE "Test 6 — Loop Exits"
#define T6_DESC  "One counted inner loop, same branch address for every trip count C; work is reported per completed loop and per inner iteration."
#define T6_MAX_ROWS 200
#define T6_CONSTRUCTION "Construction: one inner loop branch (dec/jnz; subs/b.ne on AArch64) " \
    "serves every count, taken C−1 times and not taken once per loop; misses per loop " \
    "include the outer loop branch and the call. Loop-count limits seen here describe " \
    "this kernel on this machine, not a predictor's capacity."

/* The whole body is one asm block, as in the data-branch kernels: the
 * exits for no loops or a zero count, the outer loop and the inner loop.
 * LOOP_EXIT_ASM(body) is that block with the inner loop's body; both
 * kernels share it so their loop control is the same instructions. */
#if KERNEL_ASM
#  if defined(__x86_64__)
#    define LOOP_EXIT_ASM(body)                                           \
    __asm__ __volatile__(                                                 \
        "test %[l], %[l]\n\t"                                             \
        "jz 4f\n\t"                                                       \
        "test %k[c], %k[c]\n\t"                                           \
        "jz 4f\n"                                                         \
        ".p2align 6\n"              /* outer loop on a 64-byte boundary */ \
        "1:\n\t"                                                          \
        "mov %k[c], %k[i]\n"                                              \
        "2:\n\t"                                                          \
        body                                                              \
        "dec %[i]\n\t"                                                    \
        "jnz 2b\n\t"                 /* <── THE inner loop branch */      \
        "dec %[l]\n\t"                                                    \
        "jnz 1b\n"                                                        \
        "4:"                                                              \
        : [acc] "+r"(acc), [i] "=&r"(i), [l] "+r"(loops)                  \
        : [c] "r"(c)                                                      \
        : "cc")
#    define LOOP_BODY1 "inc %[acc]\n\t"
#    define LOOP_BODY2 "add %[i], %[acc]\n\tinc %[acc]\n\t"
#  else
#    define LOOP_EXIT_ASM(body)                                           \
    __asm__ __volatile__(                                                 \
        "cbz %[l], 4f\n\t"                                                \
        "cbz %w[c], 4f\n"                                                 \
        ".p2align 6\n"              /* outer loop on a 64-byte boundary */ \
        "1:\n\t"                                                          \
        "mov %w[i], %w[c]\n"                                              \
        "2:\n\t"                                                          \
        body                                                              \
        "subs %[i], %[i], #1\n\t"                                         \
        "b.ne 2b\n\t"                /* <── THE inner loop branch */      \
        "subs %[l], %[l], #1\n\t"                                         \
        "b.ne 1b\n"                                                       \
        "4:"                                                              \
        : [acc] "+r"(acc), [i] "=&r"(i), [l] "+r"(loops)                  \
        : [c] "r"(c)                                                      \
        : "cc")
#    define LOOP_BODY1 "add %[acc], %[acc], #1\n\t"
#    define LOOP_BODY2 "add %[acc], %[acc], %[i]\n\tadd %[acc], %[acc], #1\n\t"
#  endif
#endif

__attribute__((noinline))
static u64 loop_exit(unsigned c, u64 loops)
{
    u64 acc = 0;
#if KERNEL_ASM
    u64 i;
    LOOP_EXIT_ASM(LOOP_BODY1);
#else
    if (c == 0) return 0;   /* else GCC keeps an empty outer loop for c = 0 */
    for (u64 l = 0; l < loops; l++)
        for (unsigned i = c; i != 0; i--) {
            acc++;
            __asm__ __volatile__("" : "+r"(acc));   /* no closed form */
        }
#endif
    return acc;
}

/* loop_exit with a second body: acc += i, then acc += 1. */
__attribute__((noinline))
static u64 loop_exit_body2(unsigned c, u64 loops)
{
    u64 acc = 0;
#if KERNEL_ASM
    u64 i;
    LOOP_EXIT_ASM(LOOP_BODY2);
#else
    if (c == 0) return 0;   /* else GCC keeps an empty outer loop for c = 0 */
    for (u64 l = 0; l < loops; l++)
        for (unsigned i = c; i != 0; i--) {
            acc += (u64)i + 1;
            __asm__ __volatile__("" : "+r"(acc));   /* no closed form */
        }
#endif
    return acc;
}

/* Trip counts per profile.  The standard list was frozen from the
 * i5-8350U and Raspberry Pi 4 pilots (README, Profile choices): dense
 * where either machine's misses per loop change; research adds every
 * count 1–160. */
static const unsigned t6_counts_quick[] = { 1, 2, 4, 16, 64, 256 };
static const unsigned t6_counts_standard[] = {
    1, 2, 3, 4, 8, 16, 32, 34, 35, 36, 40, 44, 48, 64, 74, 75, 92, 94, 96, 256,
};
static const unsigned t6_counts_research_tail[] = { 192, 256, 384, 512 };
#define T6_RESEARCH_DENSE 160

/* A profile's rows in measurement order: every count 1–dense, then each
 * list of counts, with body shape 1 or 2. */
typedef struct {
    const unsigned *counts;
    int             n;
    int             body;
} T6List;

typedef struct {
    unsigned dense;
    T6List   lists[2];
} T6Grid;

#define T6_LIST(a, body) { a, T5_LEN(a), body }
#define T6_NO_LIST       { NULL, 0, 1 }
static const T6Grid t6_grids[] = {
    { 0, { T6_LIST(t6_counts_quick, 1), T6_NO_LIST } },
    { 0, { T6_LIST(t6_counts_standard, 1), T6_NO_LIST } },
    { T6_RESEARCH_DENSE, { T6_LIST(t6_counts_research_tail, 1), T6_LIST(t6_counts_standard, 2) } },
};
CHECK_LEN(t6_grids_len_check, t6_grids, PROFILE_RESEARCH + 1);

/* One Test 6 row: trip count, body shape (1 or 2) and loops run. */
typedef struct {
    unsigned c;
    int      body;
    u64      loops;
} T6Row;

/* Inner iterations per row (loops = budget / C). */
static u64 t6_budget(void)
{
    return profile == PROFILE_QUICK ? 1ULL << 18 : 1ULL << 24;
}

static int t6_add(T6Row *rows, int n, unsigned c, int body)
{
    rows[n].c = c;
    rows[n].body = body;
    rows[n].loops = t6_budget() / c;
    return n + 1;
}

static int t6_add_list(T6Row *rows, int n, const T6List *list)
{
    for (int i = 0; i < list->n; i++) n = t6_add(rows, n, list->counts[i], list->body);
    return n;
}

/* The profile's rows in measurement order; returns how many. */
static int t6_rows(T6Row rows[T6_MAX_ROWS])
{
    const T6Grid *g = &t6_grids[profile];
    int n = 0;
    for (unsigned c = 1; c <= g->dense; c++) n = t6_add(rows, n, c, 1);
    n = t6_add_list(rows, n, &g->lists[0]);
    return t6_add_list(rows, n, &g->lists[1]);
}

/* What a row's kernel returns, computed without the kernel. */
static u64 t6_reference(const T6Row *t)
{
    const u64 c = t->c;
    return t->body == 1 ? t->loops * c : t->loops * (c * (c + 1) / 2 + c);
}

/* Measures one row and records its parameters. */
static void measure_loop(int v, const T6Row *t, ReportRow *row, Work *work)
{
    const unsigned c = t->c;
    const u64 loops = t->loops;
    log_param(v, "C", c);
    log_param(v, "loops", loops);
    log_param(v, "iters", (u64)c * loops);
    log_param(v, "body", (u64)t->body);
    work->count = loops;
    work->unit  = "loop";
    row->work = work;
    if (t->body == 1)
        MEASURE(row->r, v, loop_exit(c, loops));
    else
        MEASURE(row->r, v, loop_exit_body2(c, loops));
    check_results(v, "Test 6 loop", t6_reference(t));
}

/* A curve cell: a count per item with three decimals, or "–" without it. */
typedef struct {
    char text[32];
} CurveCell;

static CurveCell curve_cell(const Result *r, int ctr, u64 per)
{
    CurveCell c = { "–" };
    if (result_has(r, ctr) && per)
        snprintf(c.text, sizeof c.text, "%.3f", (double)r->counts[ctr] / (double)per);
    return c;
}

/* The loop-exit curve: per row, cycles per inner iteration and misses per
 * completed loop, then how the loop is built. */
static void emit_loop_curve(FILE *report, const ReportRow *rows, const T6Row *t, int n)
{
    printf("\n  Loop-exit curve:\n  %-14s %4s %12s %10s %12s %12s\n",
           "Variant", "C", "Iterations", "Loops", "Cycles/iter", "Misses/loop");
    if (report)
        fprintf(report, "**Loop-exit curve:**\n\n"
                        "| Variant | C | Iterations | Loops | Cycles/iter | Misses/loop |\n"
                        "|---|---:|---:|---:|---:|---:|\n");
    for (int i = 0; i < n; i++) {
        const u64 iters = (u64)t[i].c * t[i].loops;
        const CurveCell cyc = curve_cell(&rows[i].r, CTR_CYCLES, iters);
        const CurveCell mis = curve_cell(&rows[i].r, CTR_MISSES, t[i].loops);
        printf("  %-14s %4u %12" PRIu64 " %10" PRIu64 " %12s %12s\n",
               rows[i].label, t[i].c, iters, t[i].loops, cyc.text, mis.text);
        if (report) {
            fputs("| ", report);
            fputs_collapsed(report, rows[i].label);
            fprintf(report, " | %u | %" PRIu64 " | %" PRIu64 " | %s | %s |\n",
                    t[i].c, iters, t[i].loops, cyc.text, mis.text);
        }
    }
    printf("\n");
    if (report) fprintf(report, "\n");
    emit_note(report, T6_CONSTRUCTION);
}

/* Row labels; static because the variant table keeps pointers to them. */
static char t6_labels[T6_MAX_ROWS][24];

static void run_test6(FILE *report)
{
    seed_test(6);
    T6Row t[T6_MAX_ROWS];
    const int n = t6_rows(t);
    printf("TEST 6 — Loop Exits  (%s profile: %d rows, %" PRIu64 " inner iterations per row)\n",
           profile_names[profile], n, t6_budget());
    printf("  %s\n\n", T6_DESC);

    /* calloc: GCC 13 cannot see that the loop below sets every row. */
    ReportRow *rows = xcalloc((size_t)n, sizeof *rows);
    Work *works = xcalloc((size_t)n, sizeof *works);
    const Result none = {0};
    for (int i = 0; i < n; i++) {
        snprintf(t6_labels[i], sizeof t6_labels[i],
                 t[i].body == 1 ? "C=%4u" : "C=%4u body 2", t[i].c);
        rows[i].label = t6_labels[i];
        rows[i].r     = none;
        measure_loop(i, &t[i], &rows[i], &works[i]);
    }
    const RowTable table = { T6_TITLE, T6_DESC, rows, n, &works[0] };
    emit_rows(report, &table);
    emit_loop_curve(report, rows, t, n);
    free(rows);
    free(works);
    printf("\n");
}
