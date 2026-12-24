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

/* Pairs a[k] → b[k] of geometries or rows, control or reference first. */
typedef struct {
    int *a;
    int *b;
    int  n;
} LayoutPairs;

/* Expands pairs of geometries into pairs of rows of one replica: pair
 * k * replicas + r is (a[k], r) → (b[k], r). */
static void layout_replica_pairs(const LayoutPairs *geoms, int replicas, LayoutPairs *rows)
{
    for (int k = 0; k < geoms->n; k++)
        for (int r = 0; r < replicas; r++) {
            rows->a[k * replicas + r] = geoms->a[k] * replicas + r;
            rows->b[k * replicas + r] = geoms->b[k] * replicas + r;
        }
    rows->n = geoms->n * replicas;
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
    r->code = xmalloc(r->info.bytes);
    return layout_emit(&r->spec, r->order, (LayoutBuffer){ r->code, r->info.bytes }, &r->info);
}

/* Emits the geometry of `replicas` consecutive rows once, into the first. */
static void layout_emit_geometry(LayoutRow *rows, int replicas)
{
    const LayoutRow *owner = &rows[0];
    const int skip = layout_skip_reason(owner, layout_emit_row(&rows[0]));
    for (int r = 0; r < replicas; r++) {
        rows[r].code = owner->code;
        rows[r].info = owner->info;
        rows[r].skip = skip;
    }
}

/* Maps a row's emitted layout, unless it is skipped already. */
static void layout_map_row(LayoutRow *r)
{
    if (r->skip != LAYOUT_MEASURED) return;
    r->skip = layout_skip_reason(r, layout_map(&r->spec, r->code, r->info.bytes, &r->map));
}

/* Both rows of a pair are measured or neither: one's skip reason becomes
 * the other's. */
static void layout_match_skips(LayoutRow *a, LayoutRow *b)
{
    if (a->skip == b->skip) return;
    const int reason = a->skip ? a->skip : b->skip;
    layout_unmap(&a->map);
    layout_unmap(&b->map);
    a->skip = reason;
    b->skip = reason;
}

/* Prepares every row of n (geometries × replicas, row-major): emits each
 * geometry once, then maps the rows replica-major, each mapping validated
 * and made executable on its own, and skips pairs whole. */
static void layout_prepare_all(LayoutRow *t, int n, int replicas, const LayoutPairs *pairs)
{
    for (int first = 0; first + replicas <= n; first += replicas)
        layout_emit_geometry(&t[first], replicas);
    for (int r = 0; r < replicas; r++)
        for (int i = r; i < n; i += replicas) layout_map_row(&t[i]);
    for (int k = 0; k < pairs->n; k++) layout_match_skips(&t[pairs->a[k]], &t[pairs->b[k]]);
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

static int layout_count_measured(const LayoutRow *t, int n)
{
    int measured = 0;
    for (int i = 0; i < n; i++) measured += t[i].skip == LAYOUT_MEASURED;
    return measured;
}

/* Measured rows get variant ids 0, 1, ... in row order (geometry, then
 * replica), skipped rows the ids after them; returns how many rows are
 * measured. */
static int layout_number(LayoutRow *t, int n)
{
    const int measured = layout_count_measured(t, n);
    int next_measured = 0;
    int next_skipped = measured;
    for (int i = 0; i < n; i++)
        t[i].variant = t[i].skip == LAYOUT_MEASURED ? next_measured++ : next_skipped++;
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

/* A prepared layout test: its rows (geometries × replicas, row-major), its
 * pairs (pair k * replicas + r is geometry pair k at replica r), how it
 * logs a row's parameters, its text and its notes. */
typedef struct {
    LayoutRow         *t;
    int                n;
    int                replicas;
    const LayoutPairs *pairs;
    void             (*params)(const LayoutRow *);
    const LayoutText  *text;
    const char *const *notes;
    int                n_notes;
} LayoutTest;

/* Gives each measured row its report row and Work (variants 0, 1, ... in
 * row order) and every row its label, the geometry's with " r<replica>". */
static void layout_assign(const LayoutTest *lt, ReportRow *rows, Work *works)
{
    int next = 0;
    for (int i = 0; i < lt->n; i++) {
        LayoutRow *r = &lt->t[i];
        char *label = lt->text->labels[i];
        char geometry[32];
        layout_label(geometry, sizeof geometry, r);
        snprintf(label, sizeof lt->text->labels[i], "%s r%d", geometry, r->replica);
        if (r->skip != LAYOUT_MEASURED) continue;
        r->row = &rows[next];
        r->work = &works[next];
        r->row->label = label;
        r->work->count = (u64)r->spec.nodes * r->traversals;
        r->work->unit = lt->text->unit;
        r->row->work = r->work;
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

/* A result's cycles, or 0 without a usable count. */
static u64 result_cycles(const Result *r)
{
    return result_has(r, CTR_CYCLES) ? r->counts[CTR_CYCLES] : 0;
}

/* The lowest and highest cycles of a row's trials; 0 when some trial lacks
 * cycles or there is none. */
static int layout_cycle_range(int variant, u64 *lo, u64 *hi)
{
    *lo = UINT64_MAX;
    *hi = 0;
    for (int i = 0; i < trial_log_len; i++) {
        const TrialRecord *t = &trial_log[i];
        if (t->test != current_test || t->variant != variant) continue;
        const u64 cycles = result_cycles(&t->r);
        if (cycles < *lo) *lo = cycles;
        if (cycles > *hi) *hi = cycles;
    }
    return *hi && *lo;
}

/* Whether the spread of one row's trials (max / min − 1 of their cycles)
 * is within REPLICA_RANGE_LIMIT; -1 when some trial lacks cycles. */
static int layout_trials_agree(int variant)
{
    u64 lo;
    u64 hi;
    if (!layout_cycle_range(variant, &lo, &hi)) return -1;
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

/* The replica-dependence flag of a geometry whose replicas spread by
 * `spread` (max / min). */
static const char *layout_replica_flag(const LayoutRow *rows, int replicas, double spread)
{
    if (trial_count() < 3) return "–";
    int all_agree = 1;
    for (int r = 0; r < replicas; r++) {
        if (rows[r].skip != LAYOUT_MEASURED) continue;
        const int agree = layout_trials_agree(rows[r].variant);
        if (agree < 0) return "–";
        all_agree &= agree;
    }
    return all_agree && spread > REPLICA_SPREAD_LIMIT ? "yes" : "no";
}

static ReplicaSummary layout_replica_summary(const LayoutRow *rows, int replicas)
{
    ReplicaSummary s = { 0, 0, 0, 0, 0, "–" };
    double v[LAYOUT_MAX_REPLICAS];
    for (int r = 0; r < replicas; r++) {
        const LayoutRow *x = &rows[r];
        if (x->skip != LAYOUT_MEASURED || !x->row) continue;
        s.measured++;
        const u64 cycles = result_cycles(&x->row->r);
        if (cycles) v[s.with_cycles++] = (double)cycles / (double)x->work->count;
    }
    if (!s.with_cycles) return s;
    s.median = median_of(v, s.with_cycles);
    s.min = v[0];
    s.max = v[s.with_cycles - 1];
    s.flag = layout_replica_flag(rows, replicas, s.max / s.min);
    return s;
}

/* A curve row's formatted numbers, each "–" without cycles. */
typedef struct {
    char median[32];
    char min[32];
    char max[32];
    char spread[32];
    char rate[32];   /* units per cycle at the median */
} LayoutCells;

static LayoutCells layout_curve_cells(const ReplicaSummary *s)
{
    LayoutCells c = { "–", "–", "–", "–", "–" };
    if (!s->with_cycles) return c;
    snprintf(c.median, sizeof c.median, "%.3f", s->median);
    snprintf(c.min, sizeof c.min, "%.3f", s->min);
    snprintf(c.max, sizeof c.max, "%.3f", s->max);
    snprintf(c.spread, sizeof c.spread, "%.2f", s->max / s->min);
    snprintf(c.rate, sizeof c.rate, "%.3f", 1.0 / s->median);
    return c;
}

static void layout_curve_header(FILE *report, const LayoutText *x)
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
}

/* The curve row of the geometry whose first replica is r. */
static void layout_curve_row(FILE *report, const LayoutRow *r, const ReplicaSummary *s)
{
    char label[32];
    layout_label(label, sizeof label, r);
    const LayoutCells c = layout_curve_cells(s);
    printf("  %-28s %-10s %5zu %3zu %3zu %10zu %3d %12s %9s %9s %7s %4s %12s\n", label, r->kind,
           r->spec.nodes, r->spec.spacing, r->spec.placement, r->info.bytes, s->measured,
           c.median, c.min, c.max, c.spread, s->flag, c.rate);
    if (!report) return;
    fputs("| ", report);
    fputs_collapsed(report, label);
    fprintf(report, " | %s | %zu | %zu | %zu | %zu | %d | %s | %s | %s | %s | %s | %s |\n",
            r->kind, r->spec.nodes, r->spec.spacing, r->spec.placement, r->info.bytes,
            s->measured, c.median, c.min, c.max, c.spread, s->flag, c.rate);
}

/* The curve table: one row per geometry with measured replicas, its
 * replica count and the median, min and max over replicas of cycles per
 * unit (each replica's median trial), their spread (max / min), the
 * replica-dependence flag, and units per cycle at the median. */
static void layout_curve(FILE *report, const LayoutTest *lt)
{
    layout_curve_header(report, lt->text);
    for (int g = 0; g + lt->replicas <= lt->n; g += lt->replicas) {
        const ReplicaSummary s = layout_replica_summary(&lt->t[g], lt->replicas);
        if (s.measured) layout_curve_row(report, &lt->t[g], &s);
    }
    if (report) fputc('\n', report);
}

static void layout_skip_note(FILE *report, int count, const char *why)
{
    if (!count) return;
    printf("  → Skipped: %d layouts (%s)\n", count, why);
    if (report) fprintf(report, "_Skipped: %d layouts (%s)._\n\n", count, why);
}

/* Registers the skipped rows (after the measured ones) and says why. */
static void layout_emit_skipped(FILE *report, const LayoutTest *lt)
{
    const Work none = { 0, lt->text->unit };
    int count[LAYOUT_SKIP_PROTECT + 1] = { 0 };
    for (int i = 0; i < lt->n; i++) {
        const LayoutRow *r = &lt->t[i];
        if (r->skip < LAYOUT_SKIP_BACKEND || r->skip > LAYOUT_SKIP_PROTECT) continue;
        log_variant(r->variant, lt->text->labels[i], &none);
        lt->params(r);
        count[r->skip]++;
    }
    layout_skip_note(report, count[LAYOUT_SKIP_BACKEND], "generated code cannot run on this system");
    layout_skip_note(report, count[LAYOUT_SKIP_MAP], "the executable mapping failed");
    layout_skip_note(report, count[LAYOUT_SKIP_PROTECT], "making the mapping executable failed");
}

/* Measures every pair: replica by replica, the geometry pairs in grid order
 * for even replicas and in reverse for odd ones, so every geometry averages
 * early and late positions.  pair_ids[k] is pair k's id, or -1 if skipped. */
static void layout_measure_all(const LayoutTest *lt, int *pair_ids)
{
    const LayoutPairs *p = lt->pairs;
    const int geom_pairs = p->n / lt->replicas;
    for (int j = 0; j < p->n; j++) {
        const int r = j / geom_pairs;
        const int step = j % geom_pairs;
        const int k = (r % 2 ? geom_pairs - 1 - step : step) * lt->replicas + r;
        const LayoutRow *a = &lt->t[p->a[k]];
        pair_ids[k] = a->skip == LAYOUT_MEASURED ? layout_measure_pair(a, &lt->t[p->b[k]]) : -1;
    }
}

/* One geometry pair's ratio line: the median over its measured replicas of
 * each replica pair's summed-time ratio, with their range.  Every replica
 * pair gets the line's label. */
static void layout_emit_ratio(FILE *report, const LayoutTest *lt, const int *pair_ids, int g)
{
    const int replicas = lt->replicas;
    char *label = lt->text->ratio_md[g];
    double v[LAYOUT_MAX_REPLICAS];
    int n = 0;
    for (int r = 0; r < replicas; r++) {
        const int id = pair_ids[g * replicas + r];
        if (id < 0) continue;
        const PairStats s = pair_stats(id);
        v[n++] = s.ms_b / s.ms_a;
        pair_info[id].ratio_label = label;
    }
    if (!n) return;
    const LayoutRow *a = &lt->t[lt->pairs->a[g * replicas]];
    const LayoutRow *b = &lt->t[lt->pairs->b[g * replicas]];
    snprintf(label, sizeof lt->text->ratio_md[g], "N=%zu S=%zu P=%zu: %s vs %s",
             a->spec.nodes, a->spec.spacing, a->spec.placement, b->kind, a->kind);
    const double med = median_of(v, n);
    char tail[64];
    if (n == 1) snprintf(tail, sizeof tail, " (1 replica)");
    else snprintf(tail, sizeof tail, " (median of %d replicas, %.2f–%.2f×)", n, v[0], v[n - 1]);
    printf("  %.47s: %.2f×%s\n", label, med, tail);
    if (report) fprintf(report, "**%s:** %.2f×%s\n\n", label, med, tail);
}

/* The measured rows' table, or just the test's heading without any. */
static void layout_emit_rows(FILE *report, const LayoutTest *lt, const RowTable *table)
{
    if (table->n) emit_rows(report, table);
    else if (report) fprintf(report, "### %s\n\n%s\n\n", table->title, table->desc);
    layout_emit_skipped(report, lt);
    printf("\n");
}

/* Runs a prepared layout test: measures every pair, logs parameters,
 * emits the rows, skips, ratio summaries ("N=… S=… P=…: b vs a"), curve
 * and notes, and releases the layouts. */
static void layout_run(FILE *report, const LayoutTest *lt)
{
    const int measured = layout_number(lt->t, lt->n);
    /* One entry per row (n >= measured), so the counter in layout_assign()
     * stays in range. */
    ReportRow *rows = xcalloc((size_t)lt->n, sizeof *rows);
    Work *works = xcalloc((size_t)lt->n, sizeof *works);
    int *pair_ids = xcalloc((size_t)lt->pairs->n, sizeof *pair_ids);
    layout_assign(lt, rows, works);
    /* Parameters and inputs (Test 8's bytes) are recorded at setup, from
     * the prepared layouts, before the first timed call. */
    for (int i = 0; i < lt->n; i++)
        if (lt->t[i].skip == LAYOUT_MEASURED) lt->params(&lt->t[i]);
    layout_measure_all(lt, pair_ids);
    const RowTable table = { lt->text->title, lt->text->desc, rows, measured, &works[0] };
    layout_emit_rows(report, lt, &table);
    for (int g = 0; g < lt->pairs->n / lt->replicas; g++) layout_emit_ratio(report, lt, pair_ids, g);
    if (measured) layout_curve(report, lt);
    for (int i = 0; i < lt->n_notes; i++) emit_note(report, lt->notes[i]);
    layout_release(lt->t, lt->n);
    free(rows);
    free(works);
    free(pair_ids);
    printf("\n");
}
