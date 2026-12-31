/* src/test5.c — Test 5 — Pattern Learnability Matrix: grids, training, measurement and matrices.
 * One part of branch_bench.c, which includes every src/ file in a fixed
 * order as a single translation unit; never compiled on its own. */

/* ── Test 5 grids ─────────────────────────────────────────────────────────
 * Per profile: groups of N × L cells sharing one block count (a multiple
 * of every L in the group, so each N has the same data footprint across
 * its periods), the training exposures, the minimum measured executions
 * and the point budget (training plus measured executions per trial).
 * The standard exposure was frozen from the i5-8350U and Raspberry Pi 4
 * pilots (README, Profile choices): some Pi cells still learn after 64. */
#define T5_TITLE "Test 5 — Pattern Learnability Matrix"
#define T5_DESC  "N static data branches per block, each reading its own repeating L-bit random word (block-major); constant, alternating, de Bruijn and balanced-reference controls at N = 1."
#define T5_MAX_ROWS            200
#define T5_MIN_MEASURE_PERIODS 64     /* complete periods per site, measured */
#define T5_CONTROL_BLOCKS      65536
#define T5_REF_LEN             65536

static const unsigned t5_n_small[] = { 1, 4, 16, 64 };
static const unsigned t5_n_large[] = { 256, 512 };
static const unsigned t5_n_one[]   = { 1 };
static const unsigned t5_l_quick_a[] = { 8, 32 };
static const unsigned t5_l_quick_b[] = { 16 };
static const unsigned t5_l_std_a[]   = { 8, 16, 32, 64, 128, 256 };
static const unsigned t5_l_std_b[]   = { 16, 32, 48 };
static const unsigned t5_l_res_a[]   = { 8, 12, 16, 24, 32, 48, 64, 96, 128, 192, 256 };
static const unsigned t5_l_res_long[] = { 512, 1024, 4096, 16384, 65536 };
static const unsigned t5_db_all[]   = { 32, 64, 128, 256, 512, 1024, 2048 };
static const unsigned t5_db_quick[] = { 32, 2048 };
static const unsigned t5_exp_quick[] = { 8 };
static const unsigned t5_exp_std[]   = { 512 };
static const unsigned t5_exp_res[]   = { 8, 64, 512 };

#define T5_LEN(a) ((int)(sizeof a / sizeof a[0]))

typedef struct {
    const unsigned *n;
    int             nn;
    const unsigned *l;
    int             nl;
    size_t          blocks;
} T5Group;

#define T5_GROUP(ns, ls, b) { ns, T5_LEN(ns), ls, T5_LEN(ls), b }
static const T5Group t5_groups_quick[] = {
    T5_GROUP(t5_n_small, t5_l_quick_a, 256), T5_GROUP(t5_n_large, t5_l_quick_b, 96),
};
static const T5Group t5_groups_std[] = {
    T5_GROUP(t5_n_small, t5_l_std_a, 256), T5_GROUP(t5_n_large, t5_l_std_b, 96),
};
static const T5Group t5_groups_res[] = {
    T5_GROUP(t5_n_small, t5_l_res_a, 768), T5_GROUP(t5_n_large, t5_l_std_b, 96),
    T5_GROUP(t5_n_one, t5_l_res_long, 65536),
};

typedef struct {
    const T5Group  *groups;
    int             ngroups;
    const unsigned *exposures;
    int             nexp;
    const unsigned *db;           /* de Bruijn control periods */
    int             ndb;
    u64             min_execs;    /* measured data-branch executions per row */
    u64             budget;       /* training + measured executions per trial */
} T5Profile;

static const T5Profile t5_profiles[] = {
    { t5_groups_quick, T5_LEN(t5_groups_quick), t5_exp_quick, T5_LEN(t5_exp_quick),
      t5_db_quick, T5_LEN(t5_db_quick), 1ULL << 16, 1ULL << 24 },
    { t5_groups_std, T5_LEN(t5_groups_std), t5_exp_std, T5_LEN(t5_exp_std),
      t5_db_all, T5_LEN(t5_db_all), 1ULL << 22, 1ULL << 27 },
    { t5_groups_res, T5_LEN(t5_groups_res), t5_exp_res, T5_LEN(t5_exp_res),
      t5_db_all, T5_LEN(t5_db_all), 1ULL << 22, 1ULL << 28 },
};
CHECK_LEN(t5_profiles_len_check, t5_profiles, PROFILE_RESEARCH + 1);

/* Why a cell was not measured (exported as the "reason" parameter). */
enum { T5_MEASURED = 0, T5_SKIP_BUDGET = 1, T5_SKIP_BACKEND = 2 };

/* One Test 5 row: its cell, training exposure (periods per site), group
 * (index into the profile's groups; ngroups for the controls), measured
 * passes, skip reason and variant id. */
typedef struct {
    T5Cell   cell;
    unsigned exposure;
    int      group;
    unsigned passes;
    int      skip;
    int      variant;
} T5Row;

/* Measured passes: at least T5_MIN_MEASURE_PERIODS complete periods per
 * site and min_execs data-branch executions. */
static unsigned t5_passes(const T5Cell *c, u64 min_execs)
{
    const u64 per_pass = (u64)c->n * c->blocks;
    const u64 by_periods = ((u64)T5_MIN_MEASURE_PERIODS * c->l + c->blocks - 1) / c->blocks;
    const u64 by_execs = (min_execs + per_pass - 1) / per_pass;
    return (unsigned)(by_periods > by_execs ? by_periods : by_execs);
}

/* T5_MEASURED, or why the row is skipped: no kernel for its N in this
 * build, or training plus measurement over the profile's point budget. */
static int t5_skip_reason(const T5Row *r, const T5Profile *p)
{
    const T5Cell *c = &r->cell;
    if (!pattern_kernel_available(c->n)) return T5_SKIP_BACKEND;
    const u64 per_site = (u64)r->exposure * c->l + (u64)c->blocks * r->passes;
    return (u64)c->n * per_site > p->budget ? T5_SKIP_BUDGET : T5_MEASURED;
}

/* A profile's rows as they are added, all at `exposure` and in `group`. */
typedef struct {
    const T5Profile *p;
    T5Row           *rows;
    int              n;
    unsigned         exposure;
    int              group;
} T5Grid;

static void t5_add(T5Grid *grid, T5Cell c)
{
    if (grid->n >= T5_MAX_ROWS) log_full("Test 5 row table");
    T5Row *r = &grid->rows[grid->n++];
    r->cell = c;
    r->exposure = grid->exposure;
    r->group = grid->group;
    r->passes = t5_passes(&c, grid->p->min_execs);
    r->skip = t5_skip_reason(r, grid->p);
    r->variant = -1;
}

/* Adds the N × L random-word cells of the grid's current group. */
static void t5_add_group(T5Grid *grid)
{
    const T5Group *gr = &grid->p->groups[grid->group];
    for (int i = 0; i < gr->nn; i++)
        for (int j = 0; j < gr->nl; j++)
            t5_add(grid, (T5Cell){ gr->n[i], gr->l[j], gr->blocks, T5_RANDOM_WORDS });
}

/* Adds the controls: constant-0, alternating, de Bruijn, and the balanced
 * reference last.  All get one pass count (the longest's), so the de
 * Bruijn 32 and reference pair, and any two controls, do equal work. */
static void t5_add_controls(T5Grid *grid)
{
    const T5Profile *p = grid->p;
    const int first = grid->n;
    t5_add(grid, (T5Cell){ 1, 2, T5_CONTROL_BLOCKS, T5_CONSTANT0 });
    t5_add(grid, (T5Cell){ 1, 2, T5_CONTROL_BLOCKS, T5_ALTERNATING });
    for (int i = 0; i < p->ndb; i++)
        t5_add(grid, (T5Cell){ 1, p->db[i], T5_CONTROL_BLOCKS, T5_DEBRUIJN });
    t5_add(grid, (T5Cell){ 1, T5_REF_LEN, T5_CONTROL_BLOCKS, T5_BALANCED_REF });
    unsigned passes = 0;
    for (int i = first; i < grid->n; i++)
        if (grid->rows[i].passes > passes) passes = grid->rows[i].passes;
    for (int i = first; i < grid->n; i++) {
        grid->rows[i].passes = passes;
        grid->rows[i].skip = t5_skip_reason(&grid->rows[i], p);
    }
}

/* The profile's rows: every group's N × L cells per exposure, then the
 * controls at the last exposure.  Returns how many. */
static int t5_rows(const T5Profile *p, T5Row rows[T5_MAX_ROWS])
{
    T5Grid grid = { p, rows, 0, 0, 0 };
    for (int e = 0; e < p->nexp; e++) {
        grid.exposure = p->exposures[e];
        for (grid.group = 0; grid.group < p->ngroups; grid.group++) t5_add_group(&grid);
    }
    grid.group = p->ngroups;
    t5_add_controls(&grid);
    return grid.n;
}

/* Per-site executions of each pattern kernel so far (training and timed),
 * for the exposure records; index by t5_kernel_index(). */
static u64 t5_site_execs[6];

static int t5_kernel_index(unsigned n)
{
    switch (n) {
    case 1:   return 0;
    case 4:   return 1;
    case 16:  return 2;
    case 64:  return 3;
    case 256: return 4;
    default:  return 5;
    }
}

/* Calls pattern_sites_N for N = n directly (no function pointers). */
#define T5_CALL(N) case N: return pattern_sites_##N(data, blocks, passes);
static u64 t5_run(unsigned n, const u8 *data, size_t blocks, unsigned passes)
{
    switch (n) {
    T5_CALL(1)
#if KERNEL_ASM
    T5_CALL(4) T5_CALL(16) T5_CALL(64) T5_CALL(256) T5_CALL(512)
#endif
    default:
        fprintf(stderr, "Internal error: no pattern kernel for N=%u\n", n);
        exit(1);
    }
}
#undef T5_CALL

/* Runs exactly `periods` periods of every site of a cell, untimed: whole
 * passes, then a prefix of whole periods.  Returns the kernels' results. */
static u64 t5_train(const T5Cell *c, const u8 *data, unsigned periods)
{
    const u64 total = (u64)periods * c->l;   /* executions per site */
    const u64 q = total / c->blocks;
    const size_t rest = (size_t)(total % c->blocks);   /* a multiple of l */
    u64 acc = 0;
    if (q) acc += t5_run(c->n, data, c->blocks, (unsigned)q);
    if (rest) acc += t5_run(c->n, data, rest, 1);
    return acc;
}

/* A row's untimed preparation: training, then the exposure record of the
 * trial that follows (per-site executions of this kernel before it). */
static void t5_prepare(const T5Row *r, const u8 *data)
{
    const T5Cell *c = &r->cell;
    u64 *execs = &t5_site_execs[t5_kernel_index(c->n)];
    anti_dce_sink(t5_train(c, data, r->exposure));
    *execs += (u64)r->exposure * c->l;
    next_exposure = *execs;
    next_has_exposure = 1;
    *execs += (u64)c->blocks * r->passes;
}

/* A row's cell input, checked; NULL (after an error) if the validator
 * rejects it.  Records the input and parameters of variant r->variant. */
static u8 *t5_input(const T5Row *r, T5Stats *st)
{
    const T5Cell *c = &r->cell;
    u8 *data = xmalloc(c->blocks * c->n);
    u8 *streams = xmalloc((size_t)c->n * c->l);
    t5_fill(c, data, streams);
    free(streams);
    if (!t5_validate(c, data, st)) {
        fprintf(stderr, "  ERROR: Test 5 input N=%u L=%u (%s) failed validation\n",
                c->n, c->l, t5_family_ids[c->family]);
        free(data);
        return NULL;
    }
    log_cond_input(r->variant, data, c->blocks * c->n, st->ones);
    VariantInfo *v = variant_entry(r->variant);
    v->n_sites = c->n;
    memcpy(v->site_ones, st->site_ones, c->n * sizeof v->site_ones[0]);
    memcpy(v->site_period, st->site_period, c->n * sizeof v->site_period[0]);
    return data;
}

/* The parameters every Test 5 variant records; measured rows add their
 * stream statistics. */
static void t5_params(const T5Row *r, const T5Stats *st)
{
    const T5Cell *c = &r->cell;
    const int v = r->variant;
    log_param(v, "N", c->n);
    log_param(v, "L", c->l);
    log_param(v, "blocks", c->blocks);
    log_param(v, "passes", r->passes);
    log_param(v, "exposure", r->exposure);
    log_param(v, "family", (u64)c->family);
    log_param(v, "group", (u64)r->group);
    log_param(v, "data_bytes", (u64)c->n * c->blocks);
    log_param(v, "skipped", r->skip != T5_MEASURED);
    log_param(v, "reason", (u64)r->skip);
    if (!st) return;
    log_param(v, "ones", st->ones);
    log_param(v, "distinct", st->distinct);
    log_param(v, "short_period", st->short_period);
}

/* The profile's rows with their report rows and Works, which are indexed
 * by variant id and exist for measured rows only. */
typedef struct {
    const T5Row *t;
    int          n;
    ReportRow   *rows;
    Work        *works;
} T5Table;

/* Sets a measured row's result, once every trial's result is checked. */
static void t5_finish_row(const T5Table *tb, const T5Row *r, const T5Stats *st)
{
    tb->rows[r->variant].r = representative(current_test, r->variant);
    check_results(r->variant, "Test 5 pattern", st->ones * r->passes);
}

/* Measures one row on its own; 0 if its input failed validation. */
#define T5_LONE(N)                                                          \
    case N:                                                                 \
        for (int k_ = 0; k_ < n_trials; k_++)                               \
            MEASURE_PREPARED(v, -1, k_, t5_prepare(r, data),                \
                             pattern_sites_##N(data, blocks, passes));      \
        break;

static int measure_t5_row(const T5Table *tb, const T5Row *r)
{
    T5Stats st;
    u8 *data = t5_input(r, &st);
    if (!data) return 0;
    t5_params(r, &st);
    const int v = r->variant;
    const size_t blocks = r->cell.blocks;
    const unsigned passes = r->passes;
    const int n_trials = trial_count();
    switch (r->cell.n) {
    T5_LONE(1)
#if KERNEL_ASM
    T5_LONE(4) T5_LONE(16) T5_LONE(64) T5_LONE(256) T5_LONE(512)
#endif
    default:
        break;
    }
    t5_finish_row(tb, r, &st);
    free(data);
    return 1;
}
#undef T5_LONE

/* Measures two N = 1 rows of equal work as one pair, AB/BA; 0 if an input
 * failed validation. */
static int measure_t5_pair(const T5Table *tb, const T5Row *ra, const T5Row *rb, int *pair)
{
    T5Stats sa;
    T5Stats sb;
    u8 *da = t5_input(ra, &sa);
    u8 *db = da ? t5_input(rb, &sb) : NULL;
    if (!da || !db) { free(da); return 0; }
    t5_params(ra, &sa);
    t5_params(rb, &sb);
    const size_t blocks = ra->cell.blocks;
    const unsigned passes = ra->passes;
    const int p = new_pair(ra->variant, rb->variant);
    for (int k = 0; k < trial_count(); k++) {
        if (pair_a_first(k)) {
            MEASURE_PREPARED(ra->variant, p, k, t5_prepare(ra, da), pattern_sites_1(da, blocks, passes));
            MEASURE_PREPARED(rb->variant, p, k, t5_prepare(rb, db), pattern_sites_1(db, blocks, passes));
        } else {
            MEASURE_PREPARED(rb->variant, p, k, t5_prepare(rb, db), pattern_sites_1(db, blocks, passes));
            MEASURE_PREPARED(ra->variant, p, k, t5_prepare(ra, da), pattern_sites_1(da, blocks, passes));
        }
    }
    t5_finish_row(tb, ra, &sa);
    t5_finish_row(tb, rb, &sb);
    *pair = p;
    free(da);
    free(db);
    return 1;
}

/* Row labels; static because the variant table keeps pointers to them. */
static char t5_labels[T5_MAX_ROWS][40];

static void t5_label(const T5Row *r, char *buf, size_t n)
{
    const T5Cell *c = &r->cell;
    switch (c->family) {
    case T5_RANDOM_WORDS:
        snprintf(buf, n, "N=%3u L=%5u E=%3u", c->n, c->l, r->exposure);
        break;
    case T5_DEBRUIJN:
        snprintf(buf, n, "Control de Bruijn %4u", c->l);
        break;
    case T5_BALANCED_REF:
        snprintf(buf, n, "Control reference %u", c->l);
        break;
    default:
        snprintf(buf, n, "Control %s", t5_family_ids[c->family]);
        break;
    }
}

/* Gives measured rows variant ids 0, 1, ... in row order and skipped rows
 * the ids after them; returns how many rows are measured. */
static int t5_number(T5Row *t, int n)
{
    int measured = 0;
    for (int i = 0; i < n; i++) measured += t[i].skip == T5_MEASURED;
    int next_measured = 0;
    int next_skipped = measured;
    for (int i = 0; i < n; i++)
        t[i].variant = t[i].skip == T5_MEASURED ? next_measured++ : next_skipped++;
    return measured;
}

/* The index in t[] of the row with variant id v (t5_number() gave every
 * row one, so a miss is an internal error). */
static int t5_by_variant(const T5Row *t, int n, int v)
{
    for (int i = 0; i < n; i++)
        if (t[i].variant == v) return i;
    fprintf(stderr, "Internal error: Test 5 has no row for variant %d\n", v);
    exit(1);
}

/* Labels every row and gives each measured one its report row and Work. */
static void t5_assign(const T5Table *tb)
{
    for (int i = 0; i < tb->n; i++) {
        const T5Row *r = &tb->t[i];
        t5_label(r, t5_labels[i], sizeof t5_labels[i]);
        if (r->skip != T5_MEASURED) continue;
        Work *w = &tb->works[r->variant];
        w->count = (u64)r->cell.n * r->cell.blocks * r->passes;
        w->unit = "branch";
        tb->rows[r->variant].label = t5_labels[i];
        tb->rows[r->variant].work = w;
    }
}

/* The measured row of a control family with period l, or NULL. */
static const T5Row *t5_control(const T5Table *tb, int family, unsigned l)
{
    for (int i = 0; i < tb->n; i++) {
        const T5Row *r = &tb->t[i];
        if (r->cell.family != family || r->cell.l != l) continue;
        if (r->skip == T5_MEASURED) return r;
    }
    return NULL;
}

/* Measures every unskipped row in order, the reference control as the pair
 * of de Bruijn 32.  Returns 0 if an input failed validation (nothing more
 * is measured). */
static int t5_measure_all(const T5Table *tb, int *pair)
{
    const T5Row *db32 = t5_control(tb, T5_DEBRUIJN, 32);
    const T5Row *ref = t5_control(tb, T5_BALANCED_REF, T5_REF_LEN);
    int ok = 1;
    for (int i = 0; i < tb->n && ok; i++) {
        const T5Row *r = &tb->t[i];
        if (r->skip != T5_MEASURED || r == ref) continue;
        ok = r == db32 && ref ? measure_t5_pair(tb, r, ref, pair) : measure_t5_row(tb, r);
    }
    return ok;
}

static void t5_skip_note(FILE *report, const char *note)
{
    printf("  → %s\n", note);
    if (report) fprintf(report, "_%s._\n\n", note);
}

/* Registers the skipped rows (after the measured ones) and says which:
 * a count of cells without their kernel in this build, and each cell over
 * the point budget. */
static void t5_emit_skipped(FILE *report, const T5Table *tb, int measured)
{
    static const Work none = { 0, "branch" };
    char list[512] = "";
    size_t used = 0;
    int backend = 0;
    for (int v = measured; v < tb->n; v++) {
        const int i = t5_by_variant(tb->t, tb->n, v);
        const T5Row *r = &tb->t[i];
        log_variant(v, t5_labels[i], &none);
        t5_params(r, NULL);
        if (r->skip == T5_SKIP_BACKEND) {
            backend++;
            continue;
        }
        char entry[64];
        snprintf(entry, sizeof entry, "N=%u L=%u E=%u", r->cell.n, r->cell.l, r->exposure);
        list_append(list, sizeof list, &used, entry);
    }
    char note[640];
    if (backend) {
        snprintf(note, sizeof note,
                 "Skipped: %d cells with N > 1 (they need the assembly kernels)", backend);
        t5_skip_note(report, note);
    }
    if (used) {
        snprintf(note, sizeof note, "Skipped (over the point budget): %s", list);
        t5_skip_note(report, note);
    }
}

/* One matrix: the measured rows, a group at one exposure and a counter. */
typedef struct {
    const T5Table *tb;
    const T5Group *gr;
    int            g;
    unsigned       e;
    int            ctr;
} T5Matrix;

/* The row of the matrix's group and exposure with N = nn and L = l, or
 * NULL. */
static const T5Row *t5_matrix_find(const T5Matrix *m, unsigned nn, unsigned l)
{
    for (int i = 0; i < m->tb->n; i++) {
        const T5Row *r = &m->tb->t[i];
        if (r->group != m->g || r->exposure != m->e) continue;
        if (r->cell.n == nn && r->cell.l == l) return r;
    }
    return NULL;
}

/* A matrix cell's text, and whether it holds a number. */
typedef struct {
    char text[32];
    int  number;
} T5CellText;

/* One matrix cell: misses (or cycles) per data-branch execution of the row
 * with N = nn and L = l, "skip" or "–". */
static T5CellText t5_cell(const T5Matrix *m, unsigned nn, unsigned l)
{
    T5CellText c = { "–", 0 };
    const T5Row *r = t5_matrix_find(m, nn, l);
    if (!r) return c;
    if (r->skip != T5_MEASURED) {
        snprintf(c.text, sizeof c.text, "skip");
        return c;
    }
    const ReportRow *row = &m->tb->rows[r->variant];
    if (!result_has(&row->r, m->ctr) || !row->work->count) return c;
    snprintf(c.text, sizeof c.text, m->ctr == CTR_MISSES ? "%.3f" : "%.2f",
             (double)row->r.counts[m->ctr] / (double)row->work->count);
    c.number = 1;
    return c;
}

/* 1 if any cell of the matrix has its counter. */
static int t5_matrix_any(const T5Matrix *m)
{
    int any = 0;
    for (int i = 0; i < m->gr->nn; i++)
        for (int j = 0; j < m->gr->nl; j++) any |= t5_cell(m, m->gr->n[i], m->gr->l[j]).number;
    return any;
}

static void t5_matrix_print(const T5Matrix *m, const char *what)
{
    const T5Group *gr = m->gr;
    printf("\n  %s per data branch (blocks %zu, E=%u):\n  %5s", what, gr->blocks, m->e, "N");
    for (int j = 0; j < gr->nl; j++) {
        char head[32];
        snprintf(head, sizeof head, "L=%u", gr->l[j]);
        printf(" %13s", head);
    }
    printf("\n");
    for (int i = 0; i < gr->nn; i++) {
        printf("  %5u", gr->n[i]);
        for (int j = 0; j < gr->nl; j++) printf(" %13s", t5_cell(m, gr->n[i], gr->l[j]).text);
        printf("\n");
    }
}

static void t5_matrix_write(FILE *report, const T5Matrix *m, const char *what)
{
    const T5Group *gr = m->gr;
    fprintf(report, "**%s per data branch (blocks %zu, E=%u):**\n\n| N |", what, gr->blocks, m->e);
    for (int j = 0; j < gr->nl; j++) fprintf(report, " L=%u |", gr->l[j]);
    fputs("\n|---:|", report);
    for (int j = 0; j < gr->nl; j++) fputs("---:|", report);
    fputc('\n', report);
    for (int i = 0; i < gr->nn; i++) {
        fprintf(report, "| %u |", gr->n[i]);
        for (int j = 0; j < gr->nl; j++)
            fprintf(report, " %s |", t5_cell(m, gr->n[i], gr->l[j]).text);
        fputc('\n', report);
    }
    fputc('\n', report);
}

/* One N × L table of a group at one exposure, if any cell has the counter. */
static void t5_matrix(FILE *report, const T5Matrix *m)
{
    const char *what = m->ctr == CTR_MISSES ? "Misses" : "Cycles";
    if (!t5_matrix_any(m)) return;
    t5_matrix_print(m, what);
    if (report) t5_matrix_write(report, m, what);
}

/* The training, footprint, contamination and interpretation notes. */
static void t5_notes(FILE *report, const T5Profile *p)
{
    char exp[64] = "";
    char groups[128] = "";
    size_t eu = 0;
    size_t gu = 0;
    for (int e = 0; e < p->nexp; e++) {
        char x[16];
        snprintf(x, sizeof x, "%u", p->exposures[e]);
        list_append(exp, sizeof exp, &eu, x);
    }
    for (int g = 0; g < p->ngroups; g++) {
        char x[32];
        snprintf(x, sizeof x, "N × %zu", p->groups[g].blocks);
        list_append(groups, sizeof groups, &gu, x);
    }
    char line[4][320];
    snprintf(line[0], sizeof line[0], "Training: %s complete periods per site before every "
             "trial; cumulative exposure per kernel is in the export (exposure_before).", exp);
    snprintf(line[1], sizeof line[1], "Footprint: %s data bytes per cell in each group (%u "
             "for the controls); cache residency is not measured.", groups,
             (unsigned)T5_CONTROL_BLOCKS);
    snprintf(line[2], sizeof line[2], "Misses include the block and pass loop branches "
             "(1 per N data branches, plus pass exits).");
    snprintf(line[3], sizeof line[3], "These rates describe this kernel's learnability on "
             "this machine; no knee here is a table capacity or history length.");
    for (int i = 0; i < 4; i++) emit_note(report, line[i]);
}

static void t5_summary(FILE *report, const T5Table *tb, const T5Profile *p, int pair)
{
    for (int e = 0; e < p->nexp; e++)
        for (int g = 0; g < p->ngroups; g++) {
            T5Matrix m = { tb, &p->groups[g], g, p->exposures[e], CTR_MISSES };
            t5_matrix(report, &m);
            m.ctr = CTR_CYCLES;
            t5_matrix(report, &m);
        }
    printf("\n");
    if (pair >= 0) {
        emit_pair_ratio(report, "  Reference vs de Bruijn 32: ", "Reference vs de Bruijn 32", pair);
        print_pair_cost(report, pair);
    }
    t5_notes(report, p);
}

/* Emits the measured rows, the skipped ones and the summaries. */
static void t5_emit(FILE *report, const T5Table *tb, int measured, int pair)
{
    const RowTable table = { T5_TITLE, T5_DESC, tb->rows, measured, tb->works };
    if (measured) emit_rows(report, &table);
    t5_emit_skipped(report, tb, measured);
    t5_summary(report, tb, &t5_profiles[profile], pair);
    printf("\n");
}

static void run_test5(FILE *report)
{
    seed_test(5);
    const T5Profile *p = &t5_profiles[profile];
    T5Row t[T5_MAX_ROWS];
    const int n = t5_rows(p, t);
    const int measured = t5_number(t, n);
    printf("TEST 5 — Pattern Learnability Matrix  (%s profile: %d rows, %d measured)\n",
           profile_names[profile], n, measured);
    printf("  %s\n\n", T5_DESC);
    const T5Table tb = { t, n, xcalloc((size_t)measured, sizeof *tb.rows),
                         xcalloc((size_t)measured, sizeof *tb.works) };
    int pair = -1;
    t5_assign(&tb);
    if (t5_measure_all(&tb, &pair)) t5_emit(report, &tb, measured, pair);
    else                            sanity_failed = 1;
    free(tb.rows);
    free(tb.works);
}
