/* src/measure.c — Measurement log: trials, variants, pairs, the MEASURE macros and pair statistics.
 * One part of branch_bench.c, which includes every src/ file in a fixed
 * order as a single translation unit; never compiled on its own. */

/* `trials` limited to 1..MAX_TRIALS, so MEASURE always has at least one
 * trial to report and never overruns its trial array. */
static int trial_count(void)
{
    if (trials < 1) return 1;
    if (trials > MAX_TRIALS) return MAX_TRIALS;
    return trials;
}

/* Work per trial: elements (Tests 1/2/4, all passes), indirect calls
 * (Test 3), data-branch executions (Test 5), completed loops (Test 6), or
 * generated site executions (Test 7). */
typedef struct {
    u64         count;
    const char *unit;      /* "elem", "call", "branch", "loop" or "site" */
} Work;

/* ─────────────────────────────────────────────────────────────────────────
 * Measurement log
 *
 * Every measured trial is kept, with its test, variant (the row index in
 * that test's rows[]), pair and run-wide order, so every reported summary
 * can be rebuilt from the trials.  The trial log grows only between tests
 * (reserve_trials()), so nothing is allocated while measuring.
 * ───────────────────────────────────────────────────────────────────────── */
#define TRAIN_RUNS        1         /* untimed runs before every measured trial */
#define COST_MIN_MISSES_PER_PAIR 1000.0

/* Which trial of which variant a measurement is. */
typedef struct {
    int variant;
    int pair;      /* -1 when unpaired */
    int trial;
} TrialId;

typedef struct {
    int         test;
    int         variant;   /* row index in the test's rows[] */
    int         pair;      /* pair_info[] index, or -1 when unpaired */
    int         seq;       /* run-wide measurement order */
    int         trial;     /* 0-based trial of this variant in this pair */
    const char *call;      /* the kernel call, as written */
    Result      r;
    int         has_exposure;
    u64         exposure_before;  /* Test 5: per-site executions of this kernel
                                     before the timed call (training included) */
} TrialRecord;

static TrialRecord *trial_log = NULL;
static int         trial_log_len = 0;
static int         trial_log_cap = 0;
/* Exposure for the next logged trial (Test 5), set by its preparation. */
static int         next_has_exposure = 0;
static u64         next_exposure = 0;

/* Two variants of one test measured in alternating order. */
typedef struct {
    int         test;
    int         a;
    int         b;
    const char *ratio_label;   /* Markdown label of its printed ratio, if any */
    int         cost_shown;    /* its effective-cost line (value or inconclusive) was printed */
} PairInfo;

static PairInfo *pair_info = NULL;
static int      pair_count = 0;
static int      pair_cap = 0;
static int      current_test = 0;

static void begin_test(int n)
{
    current_test = n;
}

static void log_full(const char *what)
{
    fprintf(stderr, "Internal error: %s full\n", what);
    exit(1);
}

/* The capacity that a full table of `cap` entries grows to. */
static size_t grown_cap(size_t cap, size_t first, const char *what)
{
    if (cap > INT_MAX / 4) log_full(what);
    return cap ? 2 * cap : first;
}

/* Makes room for `streams` more variant streams of trial_count() trials
 * each (a variant in two pairs is two streams).  Called between tests,
 * never while measuring. */
static void reserve_trials(int streams)
{
    const long long need = (long long)trial_log_len + (long long)streams * trial_count();
    if (need <= trial_log_cap) return;
    if (need > INT_MAX / 2) log_full("trial log");
    trial_log = xrealloc(trial_log, (size_t)need * sizeof *trial_log);
    trial_log_cap = (int)need;
}

static void log_trial(const TrialId *id, const char *call, const Result *r)
{
    if (trial_log_len >= trial_log_cap) log_full("trial log");
    TrialRecord *t = &trial_log[trial_log_len];
    memset(t, 0, sizeof *t);
    t->test    = current_test;
    t->variant = id->variant;
    t->pair    = id->pair;
    t->seq     = trial_log_len;
    t->trial   = id->trial;
    t->call    = call;
    t->r       = *r;
    t->has_exposure    = next_has_exposure;
    t->exposure_before = next_exposure;
    next_has_exposure = 0;
    trial_log_len++;
}

/* Registers a pair before its first trial; the table grows there, outside
 * any timed window. */
static int new_pair(int a, int b)
{
    if (pair_count == pair_cap) {
        pair_cap = (int)grown_cap((size_t)pair_cap, 256, "pair table");
        pair_info = xrealloc(pair_info, (size_t)pair_cap * sizeof *pair_info);
    }
    PairInfo *p = &pair_info[pair_count];
    p->test = current_test;
    p->a = a;
    p->b = b;
    p->ratio_label = NULL;
    p->cost_shown = 0;
    return pair_count++;
}

/* One pass over a variant's input. */
typedef struct {
    u64 pass_items;   /* items per pass (elements, blocks or calls) */
    int has_cond;
    u64 cond_true;    /* items per pass whose source condition holds */
    u64 hash;         /* fnv1a64() of the input buffer */
} InputInfo;

/* What each variant's rows describe, for the export: its label and work,
 * registered by emit_rows(), its input, registered by log_input() or
 * log_cond_input() at setup, and its test-specific parameters
 * (log_param()).  One entry per (test, variant); the table grows outside
 * measurements. */
#define MAX_PARAMS 20

typedef struct {
    int         test;
    int         variant;
    const char *label;       /* NULL until emit_rows() registers the row */
    Work        work;
    int         has_input;
    InputInfo   input;
    unsigned    n_sites;
    unsigned    site_ones[T5_MAX_SITES]; /* ones in the first L bits */
    unsigned    site_period[T5_MAX_SITES];
    int         n_params;
    const char *param_key[MAX_PARAMS];
    u64         param_val[MAX_PARAMS];
} VariantInfo;

static VariantInfo *variant_info = NULL;
static size_t      variant_count = 0;
static size_t      variant_cap = 0;

/* FNV-1a, 64-bit: identifies an input buffer in the export. */
static u64 fnv1a64(const u8 *p, size_t n)
{
    u64 h = 0xcbf29ce484222325ULL;
    for (size_t i = 0; i < n; i++) {
        h ^= p[i];
        h *= 0x100000001b3ULL;
    }
    return h;
}

/* The entry for (current_test, variant), or NULL before its first use. */
static VariantInfo *find_variant(int variant)
{
    for (size_t i = 0; i < variant_count; i++)
        if (variant_info[i].test == current_test && variant_info[i].variant == variant)
            return &variant_info[i];
    return NULL;
}

/* The entry for (current_test, variant), created zeroed on first use. */
static VariantInfo *variant_entry(int variant)
{
    VariantInfo *v = find_variant(variant);
    if (v) return v;
    if (variant_count == variant_cap) {
        variant_cap = grown_cap(variant_cap, 64, "variant table");
        variant_info = xrealloc(variant_info, variant_cap * sizeof *variant_info);
    }
    v = &variant_info[variant_count++];
    memset(v, 0, sizeof *v);
    v->test = current_test;
    v->variant = variant;
    return v;
}

static void log_variant(int variant, const char *label, const Work *w)
{
    VariantInfo *v = variant_entry(variant);
    if (v->label) {
        if (strcmp(v->label, label) || v->work.count != w->count) {
            fprintf(stderr, "Internal error: test %d variant %d registered as two rows\n",
                    current_test, variant);
            exit(1);
        }
        return;
    }
    v->label = label;
    v->work = *w;
}

static int same_input(const InputInfo *a, const InputInfo *b)
{
    return a->pass_items == b->pass_items && a->has_cond == b->has_cond &&
           a->cond_true == b->cond_true && a->hash == b->hash;
}

/* Stores a variant's input.  A variant measured in two pairs logs it once,
 * or twice with the same values. */
static void record_input(int variant, const InputInfo *in)
{
    VariantInfo *v = variant_entry(variant);
    const int conflict = v->has_input && !same_input(&v->input, in);
    if (conflict || in->cond_true > in->pass_items) {
        fprintf(stderr, "Internal error: test %d variant %d input logged twice or inconsistent\n",
                current_test, variant);
        exit(1);
    }
    v->has_input = 1;
    v->input = *in;
}

/* Records a variant's input before it is measured: pass_items items per
 * pass from buf. */
static void log_input(int variant, const u8 *buf, size_t pass_items)
{
    const InputInfo in = { pass_items, 0, 0, fnv1a64(buf, pass_items) };
    record_input(variant, &in);
}

/* log_input() for a kernel with a data branch: cond_true of the items meet
 * its source condition. */
static void log_cond_input(int variant, const u8 *buf, size_t pass_items, u64 cond_true)
{
    const InputInfo in = { pass_items, 1, cond_true, fnv1a64(buf, pass_items) };
    record_input(variant, &in);
}

/* Records one named parameter of a variant (exported in its "params"
 * object, in logging order).  The same key may be logged again only with
 * the same value. */
static void log_param(int variant, const char *key, u64 value)
{
    VariantInfo *v = variant_entry(variant);
    for (int i = 0; i < v->n_params; i++) {
        if (strcmp(v->param_key[i], key) != 0) continue;
        if (v->param_val[i] == value) return;
        fprintf(stderr, "Internal error: test %d variant %d parameter %s logged as "
                        "%" PRIu64 " and %" PRIu64 "\n", current_test, variant, key,
                v->param_val[i], value);
        exit(1);
    }
    if (v->n_params == MAX_PARAMS) log_full("parameter list");
    v->param_key[v->n_params] = key;
    v->param_val[v->n_params] = value;
    v->n_params++;
}

/* The reported row for a variant: its median trial by time over all its
 * logged trials (in any pair), with the fastest and slowest time. */
static Result representative(int test, int variant)
{
    Result t[2 * MAX_TRIALS];
    int n = 0;
    for (int i = 0; i < trial_log_len; i++) {
        if (trial_log[i].test != test || trial_log[i].variant != variant) continue;
        if (n == 2 * MAX_TRIALS) log_full("representative buffer");
        t[n++] = trial_log[i].r;
    }
    if (!n) {
        const Result none = {0};
        return none;
    }
    return median_trial(t, n);
}

/* Pairs run AB, BA, AB, ... so drift affects both variants alike. */
static int pair_a_first(int k)
{
    return (k & 1) == 0;
}

/* One measured trial: TRAIN_RUNS untimed calls, then one timed call, which
 * is logged.  Counters wrap the timer, never the other way round (see the
 * call convention above).  Macros rather than functions so the kernel is
 * still called directly, keeping its codegen unchanged. */
#define MEASURE_ONCE(res, call)             \
    do {                                    \
        perf_start();                       \
        double t0_ = now_ms();              \
        (res).result = (call);              \
        (res).time_ms = now_ms() - t0_;     \
        perf_stop(&(res));                  \
        account_clock(&(res));              \
    } while (0)

/* One logged trial after the untimed statement `prepare` (training). */
#define MEASURE_PREPARED(variant, pair, k, prepare, call)       \
    do {                                                        \
        Result t_;                                              \
        memset(&t_, 0, sizeof t_);                              \
        prepare;                                                \
        MEASURE_ONCE(t_, call);                                 \
        const TrialId id_ = { (variant), (pair), (k) };         \
        log_trial(&id_, #call, &t_);                            \
    } while (0)

#define MEASURE_TRAINED(variant, pair, k, call)                 \
    MEASURE_PREPARED(variant, pair, k,                          \
                     for (int r_ = 0; r_ < TRAIN_RUNS; r_++)    \
                         anti_dce_sink(call),                   \
                     call)

/* Measures `call` `trials` times and reports its median trial. */
#define MEASURE(res, variant, call)                             \
    do {                                                        \
        const int n_trials_ = trial_count();                    \
        for (int k_ = 0; k_ < n_trials_; k_++)                  \
            MEASURE_TRAINED((variant), -1, k_, call);           \
        (res) = representative(current_test, (variant));        \
    } while (0)

/* Measures two variants `trials` times each in AB/BA order as one pair,
 * reports each one's median trial (over every pair the variant is in) and
 * stores the pair id in pair_out. */
#define MEASURE_PAIR(ra, va, call_a, rb, vb, call_b, pair_out)  \
    do {                                                        \
        const int n_trials_ = trial_count();                    \
        const int p_ = new_pair((va), (vb));                    \
        for (int k_ = 0; k_ < n_trials_; k_++) {                \
            if (pair_a_first(k_)) {                             \
                MEASURE_TRAINED((va), p_, k_, call_a);          \
                MEASURE_TRAINED((vb), p_, k_, call_b);          \
            } else {                                            \
                MEASURE_TRAINED((vb), p_, k_, call_b);          \
                MEASURE_TRAINED((va), p_, k_, call_a);          \
            }                                                   \
        }                                                       \
        (ra) = representative(current_test, (va));              \
        (rb) = representative(current_test, (vb));              \
        (pair_out) = p_;                                        \
    } while (0)

/* Sums over one variant pair's trials, matched by trial index k.  Times
 * cover every trial pair; counter deltas (b − a, signed) cover only valid
 * trial pairs, where both trials read their counters, and only counters
 * open on both. */
typedef struct {
    int      pairs;
    int      valid;
    double   ms_a;
    double   ms_b;
    double   delta[CTR_COUNT];
    unsigned open_mask;
} PairStats;

static int trial_is(const TrialRecord *t, int pair, int variant, int k)
{
    return t->pair == pair && t->variant == variant && t->trial == k;
}

static const TrialRecord *find_trial(int pair, int variant, int k)
{
    for (int i = 0; i < trial_log_len; i++)
        if (trial_is(&trial_log[i], pair, variant, k)) return &trial_log[i];
    return NULL;
}

/* Adds one trial pair: its times, and its counter deltas if both trials
 * read their counters. */
static void add_trial_pair(PairStats *s, const Result *a, const Result *b)
{
    s->pairs++;
    s->ms_a += a->time_ms;
    s->ms_b += b->time_ms;
    if (a->perf_status != PERF_OK || b->perf_status != PERF_OK) return;
    s->valid++;
    s->open_mask &= a->open_mask & b->open_mask;
    for (int c = 0; c < CTR_COUNT; c++)
        s->delta[c] += (double)b->counts[c] - (double)a->counts[c];
}

static PairStats pair_stats(int pair)
{
    PairStats s;
    memset(&s, 0, sizeof s);
    s.open_mask = ~0u;
    const PairInfo *p = &pair_info[pair];
    for (int k = 0; ; k++) {
        const TrialRecord *a = find_trial(pair, p->a, k);
        const TrialRecord *b = find_trial(pair, p->b, k);
        if (!a || !b) break;
        add_trial_pair(&s, &a->r, &b->r);
    }
    if (!s.valid) s.open_mask = 0;
    return s;
}

/* Effective extra cycles per additional miss over a pair's valid trials:
 * Σ Δcycles ÷ Σ Δmisses, signed.  Returns 1 with *cost set, 0 when the miss
 * difference is too small to resolve, -1 when there is no valid trial pair
 * or cycles or misses were not open on both trials. */
static int pair_cost(const PairStats *s, double *cost)
{
    const unsigned need = (1u << CTR_CYCLES) | (1u << CTR_MISSES);
    if (!s->valid || (s->open_mask & need) != need) return -1;
    if (s->delta[CTR_MISSES] < COST_MIN_MISSES_PER_PAIR * (double)s->valid) return 0;
    *cost = s->delta[CTR_CYCLES] / s->delta[CTR_MISSES];
    return 1;
}
