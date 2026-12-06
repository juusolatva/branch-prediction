/* src/layout_rows.c — Layout tests (Tests 7 and 8): replicated rows, measurement, curves and ratios.
 * One part of branch_bench.c, which includes every src/ file in a fixed
 * order as a single translation unit; never compiled on its own. */

/* ═══════════════════════════════════════════════════════════════════════════
 *
 *  Layout tests (Tests 7 and 8): rows of generated layouts
 *
 *  Each geometry is one generated layout of N sites of one kind at spacing
 *  S and placement P, in sequential or permuted order, traversed T =
 *  budget / N times per call.  It is emitted and validated once and mapped
 *  R times (the profile's replicas): each row is one (geometry, replica),
 *  with identical bytes at its own address.  Every mapping is made before
 *  the first measurement, replica-major (every geometry's replica 0, then
 *  every replica 1, ...).  Rows are measured in pairs of one replica, and
 *  a mapping failure skips that replica's pair.
 *
 * ═══════════════════════════════════════════════════════════════════════════ */

enum { LAYOUT_MEASURED = 0, LAYOUT_SKIP_BACKEND = 1, LAYOUT_SKIP_MAP = 2, LAYOUT_SKIP_PROTECT = 3 };

/* A geometry is flagged replica-dependent when its replicas' cycles per
 * unit spread more than this (max / min) ... */
#define REPLICA_SPREAD_LIMIT 1.25
/* ... while every replica's trials agree within this fraction (max / min
 * − 1); the thresholds of the 2026-11-05 evidence analysis. */
#define REPLICA_RANGE_LIMIT  0.10
#define LAYOUT_MAX_REPLICAS  4

/* The emitter's architecture, and the backend layout_chain declares:
 * "none" when this build cannot execute generated code (every row skips). */
#if defined(__x86_64__)
#  define T7_ARCH LAYOUT_X86
#elif defined(__aarch64__)
#  define T7_ARCH LAYOUT_ARM
#else
#  define T7_ARCH 0           /* no emitter for this architecture */
#endif
#if LAYOUT_EXEC && defined(__x86_64__)
#  define LAYOUT_BACKEND "generated-x86_64"
#elif LAYOUT_EXEC && defined(__aarch64__)
#  define LAYOUT_BACKEND "generated-aarch64"
#else
#  define LAYOUT_BACKEND "none"
#endif

/* One row of a layout test: one replica of a geometry.  Its layout and
 * route, its emitted bytes (shared by the geometry's replicas and owned by
 * replica 0, like the route), its own mapping, and the variant id
 * layout_number() gives it. */
typedef struct {
    LayoutSpec    spec;
    u64           traversals;
    size_t       *order;   /* the route, or NULL for sequential order */
    const char   *kind;    /* the row's kind or order, for the curve */
    int           replica;
    int           mapping_order;  /* position in the mapping sequence */
    int           skip;
    int           variant;
    LayoutInfo    info;
    u8           *code;
    LayoutMapping map;
    ReportRow    *row;     /* its report row, for measured rows */
    Work         *work;
} LayoutRow;

/* A layout test's text: its labels, the pairs' ratio labels, and its
 * curve (heading, kind column, work unit).  The label arrays are static in
 * each test because the variant and pair tables keep pointers to them. */
typedef struct {
    const char *title;
    const char *desc;
    const char *curve;       /* Markdown heading of the curve table */
    const char *kind_column; /* "Kind" or "Order" */
    const char *unit;        /* "site" or "jump" */
    const char *unit_title;  /* "Sites" or "Jumps" */
    char      (*labels)[40];
    char      (*ratio_md)[48];
} LayoutText;

/* Copies each of n geometries into `replicas` consecutive rows (row-major:
 * geometry, then replica); returns the number of rows. */
static int layout_replicate(const LayoutRow *geoms, int n, int replicas, LayoutRow *rows)
{
    if (replicas < 1 || replicas > LAYOUT_MAX_REPLICAS) {
        fprintf(stderr, "Internal error: %d layout replicas (1-%d)\n", replicas, LAYOUT_MAX_REPLICAS);
        exit(1);
    }
    for (int g = 0; g < n; g++)
        for (int r = 0; r < replicas; r++) {
            rows[g * replicas + r] = geoms[g];
            rows[g * replicas + r].replica = r;
            rows[g * replicas + r].mapping_order = r * n + g;
        }
    return n * replicas;
}

/* Expands pairs of geometries (ga[k] → gb[k]) into pairs of rows of one
 * replica: pair k * replicas + r is (ga[k], r) → (gb[k], r). */
static int layout_replica_pairs(const int *ga, const int *gb, int pairs, int replicas,
                                int *pa, int *pb)
{
    for (int k = 0; k < pairs; k++)
        for (int r = 0; r < replicas; r++) {
            pa[k * replicas + r] = ga[k] * replicas + r;
            pb[k * replicas + r] = gb[k] * replicas + r;
        }
    return pairs * replicas;
}

/* A row's skip state after emitting or mapping it; any other failure is
 * an internal error, because every grid layout is valid. */
static int layout_skip_reason(const LayoutRow *r, LayoutStatus status)
{
    switch (status) {
    case LAYOUT_OK:             return LAYOUT_MEASURED;
    case LAYOUT_UNSUPPORTED:    return LAYOUT_SKIP_BACKEND;
    case LAYOUT_MAP_FAILED:     return LAYOUT_SKIP_MAP;
    case LAYOUT_PROTECT_FAILED: return LAYOUT_SKIP_PROTECT;
    default:
        fprintf(stderr, "Internal error: layout N=%zu S=%zu P=%zu %s: %s\n",
                r->spec.nodes, r->spec.spacing, r->spec.placement, r->kind,
                layout_status(status));
        exit(1);
    }
}

/* Emits and validates a geometry's code into its replica-0 row, in its
 * route's order or sequentially. */
static LayoutStatus layout_emit_row(LayoutRow *r)
{
    if (!r->spec.arch) return LAYOUT_UNSUPPORTED;
    LayoutStatus status = layout_geometry(&r->spec, &r->info);
    if (status != LAYOUT_OK) return status;
    r->code = malloc(r->info.bytes);
    if (!r->code) { perror("malloc"); exit(1); }
    return layout_emit(&r->spec, r->order, r->code, r->info.bytes, &r->info);
}

/* Prepares every row of n (geometries × replicas, row-major): emits each
 * geometry once, then maps the rows replica-major, each mapping validated
 * and made executable on its own.  Both rows of each pair (pa[k], pb[k])
 * are measured or neither. */
static void layout_prepare_all(LayoutRow *t, int n, int replicas,
                               const int *pa, const int *pb, int pairs)
{
    const int geoms = n / replicas;
    for (int g = 0; g < geoms; g++) {
        LayoutRow *owner = &t[g * replicas];
        const int skip = layout_skip_reason(owner, layout_emit_row(owner));
        for (int r = 0; r < replicas; r++) {
            LayoutRow *x = &t[g * replicas + r];
            x->code = owner->code;
            x->info = owner->info;
            x->skip = skip;
        }
    }
    for (int r = 0; r < replicas; r++)
        for (int g = 0; g < geoms; g++) {
            LayoutRow *x = &t[g * replicas + r];
            if (x->skip != LAYOUT_MEASURED) continue;
            x->skip = layout_skip_reason(x, layout_map(&x->spec, x->code, x->info.bytes, &x->map));
        }
    for (int k = 0; k < pairs; k++) {
        LayoutRow *a = &t[pa[k]];
        LayoutRow *b = &t[pb[k]];
        if (a->skip == b->skip) continue;
        const int reason = a->skip ? a->skip : b->skip;
        layout_unmap(&a->map);
        layout_unmap(&b->map);
        a->skip = reason;
        b->skip = reason;
    }
}

static void layout_release(LayoutRow *t, int n)
{
    for (int i = 0; i < n; i++) {
        layout_unmap(&t[i].map);
        if (t[i].replica == 0) {   /* the owner of the shared bytes and route */
            free(t[i].code);
            free(t[i].order);
        }
        t[i].code = NULL;
        t[i].order = NULL;
    }
}

/* Measured rows get variant ids 0, 1, ... in row order (geometry, then
 * replica), skipped rows the ids after them; returns how many rows are
 * measured. */
static int layout_number(LayoutRow *t, int n)
{
    int next = 0;
    for (int i = 0; i < n; i++)
        if (t[i].skip == LAYOUT_MEASURED) t[i].variant = next++;
    const int measured = next;
    for (int i = 0; i < n; i++)
        if (t[i].skip != LAYOUT_MEASURED) t[i].variant = next++;
    return measured;
}

/* Generated branches per call, from the verified construction. */
static u64 layout_branches(const LayoutRow *r)
{
    u64 tested = 0;
    u64 branches = 0;
    if (layout_work(&r->spec, r->traversals, &tested, &branches) != LAYOUT_OK) {
        fprintf(stderr, "Internal error: layout work overflows\n");
        exit(1);
    }
    return branches;
}

#if defined(__clang__)
/* Clang's -fsanitize=function reads a signature before indirect callees,
 * which generated code does not have. */
#  define LAYOUT_NO_FUNCTION_SANITIZER __attribute__((no_sanitize("function")))
#else
#  define LAYOUT_NO_FUNCTION_SANITIZER
#endif

/* Calls a mapped layout.  The only indirect call into generated code; its
 * call and return are outside the layout's branch totals. */
__attribute__((noinline)) LAYOUT_NO_FUNCTION_SANITIZER
static u64 layout_chain(const LayoutMapping *m, u64 traversals)
{
    u64 r = m->call(traversals);
    LAYOUT_UNPOISON(&r, sizeof r);   /* written by uninstrumented code */
    return r;
}

/* A geometry's label, "N=… S=… P=… kind" (the curve's Variant column). */
static void layout_label(char *buf, size_t n, const LayoutRow *r)
{
    snprintf(buf, n, "N=%4zu S=%2zu P=%2zu %s", r->spec.nodes, r->spec.spacing,
             r->spec.placement, r->kind);
}

/* Gives each measured row its report row and Work (variants 0, 1, ... in
 * row order) and every row its label, the geometry's with " r<replica>". */
static void layout_assign(LayoutRow *t, int n, const LayoutText *x, ReportRow *rows, Work *works)
{
    int next = 0;
    for (int i = 0; i < n; i++) {
        char geometry[32];
        layout_label(geometry, sizeof geometry, &t[i]);
        snprintf(x->labels[i], sizeof x->labels[i], "%s r%d", geometry, t[i].replica);
        if (t[i].skip != LAYOUT_MEASURED) continue;
        t[i].row = &rows[next];
        t[i].work = &works[next];
        t[i].row->label = x->labels[i];
        t[i].work->count = (u64)t[i].spec.nodes * t[i].traversals;
        t[i].work->unit = x->unit;
        t[i].row->work = t[i].work;
        next++;
    }
}

/* Measures the pair a → b (control or reference first). */
static int layout_measure_pair(const LayoutRow *a, const LayoutRow *b)
{
    int pair = -1;
    MEASURE_PAIR(a->row->r, a->variant, layout_chain(&a->map, a->traversals),
                 b->row->r, b->variant, layout_chain(&b->map, b->traversals), pair);
    check_results(a->variant, "layout traversal count", a->traversals);
    check_results(b->variant, "layout traversal count", b->traversals);
    return pair;
}

/* The median of n values (the mean of the middle two for even n); sorts
 * them. */
static double median_of(double *v, int n)
{
    for (int i = 1; i < n; i++)
        for (int j = i; j > 0 && v[j - 1] > v[j]; j--) {
            const double tmp = v[j];
            v[j] = v[j - 1];
            v[j - 1] = tmp;
        }
    return n % 2 ? v[n / 2] : (v[n / 2 - 1] + v[n / 2]) / 2;
}

/* Whether every trial of one row read its cycles, and if so whether their
 * spread (max / min − 1) is within REPLICA_RANGE_LIMIT; -1 when some trial
 * lacks cycles. */
static int layout_trials_agree(int variant)
{
    u64 lo = UINT64_MAX;
    u64 hi = 0;
    for (int i = 0; i < trial_log_len; i++) {
        const TrialRecord *t = &trial_log[i];
        if (t->test != current_test || t->variant != variant) continue;
        if (!result_has(&t->r, CTR_CYCLES) || !t->r.counts[CTR_CYCLES]) return -1;
        if (t->r.counts[CTR_CYCLES] < lo) lo = t->r.counts[CTR_CYCLES];
        if (t->r.counts[CTR_CYCLES] > hi) hi = t->r.counts[CTR_CYCLES];
    }
    if (!hi) return -1;
    return (double)hi / (double)lo - 1.0 <= REPLICA_RANGE_LIMIT;
}

/* One geometry's replica summary: its measured replicas, the median, min
 * and max of their median trials' cycles per unit (over the replicas whose
 * median trial read cycles), and the replica-dependence flag ("yes", "no",
 * or "–" below three trials or without every trial's cycles). */
typedef struct {
    int    measured;
    int    with_cycles;
    double median;
    double min;
    double max;
    const char *flag;
} ReplicaSummary;

static ReplicaSummary layout_replica_summary(const LayoutRow *rows, int replicas)
{
    ReplicaSummary s = { 0, 0, 0, 0, 0, "–" };
    double v[LAYOUT_MAX_REPLICAS];
    /* 1: every replica's trials agree; 0: some replica's do not; -1: no
     * flag (fewer than three trials, or a trial without cycles). */
    int state = trial_count() >= 3 ? 1 : -1;
    for (int r = 0; r < replicas; r++) {
        const LayoutRow *x = &rows[r];
        if (x->skip != LAYOUT_MEASURED || !x->row) continue;
        s.measured++;
        const Result *res = &x->row->r;
        if (result_has(res, CTR_CYCLES) && res->counts[CTR_CYCLES])
            v[s.with_cycles++] = (double)res->counts[CTR_CYCLES] / (double)x->work->count;
        if (state < 0) continue;
        const int agree = layout_trials_agree(x->variant);
        if (agree < 0) state = -1;
        else if (!agree) state = 0;
    }
    if (!s.with_cycles) return s;
    s.median = median_of(v, s.with_cycles);
    s.min = v[0];
    s.max = v[s.with_cycles - 1];
    if (state >= 0) s.flag = state == 1 && s.max / s.min > REPLICA_SPREAD_LIMIT ? "yes" : "no";
    return s;
}

/* The curve table: one row per geometry with measured replicas, its
 * replica count and the median, min and max over replicas of cycles per
 * unit (each replica's median trial), their spread (max / min), the
 * replica-dependence flag, and units per cycle at the median. */
static void layout_curve(FILE *report, const LayoutRow *t, int n, int replicas,
                         const LayoutText *x)
{
    char per[32];
    char rate[32];
    snprintf(per, sizeof per, "Cycles/%s", x->unit);
    snprintf(rate, sizeof rate, "%s/cycle", x->unit_title);
    printf("\n  %.*s:\n  %-28s %-10s %5s %3s %3s %10s %3s %12s %9s %9s %7s %4s %12s\n",
           (int)strlen(x->curve) - 5, x->curve + 2, "Variant", x->kind_column, "N", "S", "P",
           "Code bytes", "R", per, "Min", "Max", "Spread", "Dep.", rate);
    if (report)
        fprintf(report, "%s\n\n| Variant | %s | N | S | P | Code bytes | Replicas | %s | Min | Max "
                        "| Spread | Replica-dependent | %s |\n"
                        "|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|---:|\n",
                x->curve, x->kind_column, per, rate);
    for (int g = 0; g + replicas <= n; g += replicas) {
        const LayoutRow *r = &t[g];
        const ReplicaSummary s = layout_replica_summary(r, replicas);
        if (!s.measured) continue;
        char label[32];
        char med[32];
        char lo[32];
        char hi[32];
        char spread[32];
        char units[32];
        layout_label(label, sizeof label, r);
        if (s.with_cycles) {
            snprintf(med, sizeof med, "%.3f", s.median);
            snprintf(lo, sizeof lo, "%.3f", s.min);
            snprintf(hi, sizeof hi, "%.3f", s.max);
            snprintf(spread, sizeof spread, "%.2f", s.max / s.min);
            snprintf(units, sizeof units, "%.3f", 1.0 / s.median);
        } else {
            snprintf(med, sizeof med, "–");
            snprintf(lo, sizeof lo, "–");
            snprintf(hi, sizeof hi, "–");
            snprintf(spread, sizeof spread, "–");
            snprintf(units, sizeof units, "–");
        }
        printf("  %-28s %-10s %5zu %3zu %3zu %10zu %3d %12s %9s %9s %7s %4s %12s\n", label, r->kind,
               r->spec.nodes, r->spec.spacing, r->spec.placement, r->info.bytes, s.measured,
               med, lo, hi, spread, s.flag, units);
        if (report) {
            fputs("| ", report);
            fputs_collapsed(report, label);
            fprintf(report, " | %s | %zu | %zu | %zu | %zu | %d | %s | %s | %s | %s | %s | %s |\n",
                    r->kind, r->spec.nodes, r->spec.spacing, r->spec.placement, r->info.bytes,
                    s.measured, med, lo, hi, spread, s.flag, units);
        }
    }
    if (report) fputc('\n', report);
}

static void layout_notes(FILE *report, const char *const *notes, int n)
{
    for (int i = 0; i < n; i++) {
        printf("  → %s\n", notes[i]);
        if (report) fprintf(report, "_%s_\n\n", notes[i]);
    }
}

/* Registers the skipped rows (after the measured ones) and says why. */
static void layout_emit_skipped(FILE *report, const LayoutRow *t, int n, const LayoutText *x,
                                void (*params)(const LayoutRow *))
{
    static const char *const why[] = {
        "", "generated code cannot run on this system",
        "the executable mapping failed", "making the mapping executable failed"
    };
    const Work none = { 0, x->unit };
    int count[4] = { 0, 0, 0, 0 };
    for (int i = 0; i < n; i++) {
        const int skip = t[i].skip;
        if (skip < LAYOUT_SKIP_BACKEND || skip > LAYOUT_SKIP_PROTECT) continue;
        log_variant(t[i].variant, x->labels[i], &none);
        params(&t[i]);
        count[skip]++;
    }
    for (int k = 1; k < 4; k++) {
        if (!count[k]) continue;
        printf("  → Skipped: %d layouts (%s)\n", count[k], why[k]);
        if (report) fprintf(report, "_Skipped: %d layouts (%s)._\n\n", count[k], why[k]);
    }
}

/* A prepared layout test: its rows (geometries × replicas, row-major), its
 * pairs (pa[k] → pb[k]; pair k * replicas + r is geometry pair k at
 * replica r), how it logs a row's parameters, and its notes. */
typedef struct {
    LayoutRow         *t;
    int                n;
    int                replicas;
    const int         *pa;
    const int         *pb;
    int                pairs;
    void             (*params)(const LayoutRow *);
    const char *const *notes;
    int                n_notes;
} LayoutTest;

/* Measures every pair: replica by replica, the geometry pairs in grid order
 * for even replicas and in reverse for odd ones, so every geometry averages
 * early and late positions.  pair_ids[k] is pair k's id, or -1 if skipped. */
static void layout_measure_all(const LayoutTest *lt, int *pair_ids)
{
    const int replicas = lt->replicas;
    const int geom_pairs = lt->pairs / replicas;
    for (int k = 0; k < lt->pairs; k++) pair_ids[k] = -1;
    for (int r = 0; r < replicas; r++)
        for (int j = 0; j < geom_pairs; j++) {
            const int g = r % 2 ? geom_pairs - 1 - j : j;
            const int k = g * replicas + r;
            if (lt->t[lt->pa[k]].skip == LAYOUT_MEASURED)
                pair_ids[k] = layout_measure_pair(&lt->t[lt->pa[k]], &lt->t[lt->pb[k]]);
        }
}

/* One geometry pair's ratio line: the median over its measured replicas of
 * each replica pair's summed-time ratio, with their range.  Every replica
 * pair gets the line's label. */
static void layout_emit_ratio(FILE *report, const LayoutTest *lt, const LayoutText *x,
                              const int *pair_ids, int g)
{
    const int replicas = lt->replicas;
    double v[LAYOUT_MAX_REPLICAS];
    int n = 0;
    for (int r = 0; r < replicas; r++) {
        const int id = pair_ids[g * replicas + r];
        if (id < 0) continue;
        const PairStats s = pair_stats(id);
        v[n++] = s.ms_b / s.ms_a;
        pair_info[id].ratio_label = x->ratio_md[g];
    }
    if (!n) return;
    const LayoutRow *a = &lt->t[lt->pa[g * replicas]];
    const LayoutRow *b = &lt->t[lt->pb[g * replicas]];
    snprintf(x->ratio_md[g], sizeof x->ratio_md[g], "N=%zu S=%zu P=%zu: %s vs %s",
             a->spec.nodes, a->spec.spacing, a->spec.placement, b->kind, a->kind);
    const double med = median_of(v, n);
    char tail[64];
    if (n == 1) snprintf(tail, sizeof tail, " (1 replica)");
    else snprintf(tail, sizeof tail, " (median of %d replicas, %.2f–%.2f×)", n, v[0], v[n - 1]);
    printf("  %.47s: %.2f×%s\n", x->ratio_md[g], med, tail);
    if (report) fprintf(report, "**%s:** %.2f×%s\n\n", x->ratio_md[g], med, tail);
}

/* Runs a prepared layout test: measures every pair, logs parameters,
 * emits the rows, skips, ratio summaries ("N=… S=… P=…: b vs a"), curve
 * and notes, and releases the layouts. */
static void layout_run(FILE *report, const LayoutTest *lt, const LayoutText *x)
{
    LayoutRow *t = lt->t;
    const int n = lt->n;
    const int pairs = lt->pairs;
    void (*params)(const LayoutRow *) = lt->params;
    const int measured = layout_number(t, n);
    /* One entry per row (n >= measured), so the counter in layout_assign()
     * stays in range; a grid has at least one row. */
    const size_t slots = n > 0 ? (size_t)n : 1;
    ReportRow *rows = calloc(slots, sizeof *rows);
    Work *works = calloc(slots, sizeof *works);
    int *pair_ids = calloc(pairs > 0 ? (size_t)pairs : 1, sizeof *pair_ids);
    if (!rows || !works || !pair_ids) { perror("calloc"); exit(1); }
    layout_assign(t, n, x, rows, works);
    /* Parameters and inputs (Test 8's bytes) are recorded at setup, from
     * the prepared layouts, before the first timed call. */
    for (int i = 0; i < n; i++)
        if (t[i].skip == LAYOUT_MEASURED) params(&t[i]);
    layout_measure_all(lt, pair_ids);
    if (measured) emit_rows(report, x->title, x->desc, rows, measured, &works[0]);
    else if (report) fprintf(report, "### %s\n\n%s\n\n", x->title, x->desc);
    layout_emit_skipped(report, t, n, x, params);
    printf("\n");
    for (int g = 0; g < pairs / lt->replicas; g++) layout_emit_ratio(report, lt, x, pair_ids, g);
    if (measured) layout_curve(report, t, n, lt->replicas, x);
    layout_notes(report, lt->notes, lt->n_notes);
    layout_release(t, n);
    free(rows);
    free(works);
    free(pair_ids);
    printf("\n");
}
