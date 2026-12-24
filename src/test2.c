/* src/test2.c — Test 2 — Bias and Ordering: rows, inputs and measurement.
 * One part of branch_bench.c, which includes every src/ file in a fixed
 * order as a single translation unit; never compiled on its own. */

#define T2_TITLE "Test 2 — Bias and Ordering"
#define T2_DESC  "Same number of ones per bias in periodic, clustered and shuffled order, plus constant controls; one branch site."
#define T2_ROWS  (3 * T2_BIASES + 2)

/* Each bias's periodic word; every length divides T2_PERIOD. */
static const char *const t2_words[] = {
    "1000000000000000", "1000", "10", "1110", "1111111111111110",
};
CHECK_LEN(t2_words_len_check, t2_words, T2_BIASES);

/* Row labels: bias b's periodic, clustered and shuffled rows are 3b, 3b+1
 * and 3b+2, then the two controls.  A bias row's first word is its bias
 * (check_export.py reads it). */
static const char *const t2_labels[] = {
    "1/16  periodic 1000000000000000", "1/16  clustered", "1/16  shuffled",
    "1/4   periodic 1000",             "1/4   clustered", "1/4   shuffled",
    "1/2   periodic 10",               "1/2   clustered", "1/2   shuffled",
    "3/4   periodic 1110",             "3/4   clustered", "3/4   shuffled",
    "15/16 periodic 1111111111111110", "15/16 clustered", "15/16 shuffled",
    "Constant 0", "Constant 1",
};
CHECK_LEN(t2_labels_len_check, t2_labels, T2_ROWS);

static const char *const t2_ratio_periodic[] = {
    "1/16 shuffled vs periodic", "1/4 shuffled vs periodic", "1/2 shuffled vs periodic",
    "3/4 shuffled vs periodic", "15/16 shuffled vs periodic",
};
static const char *const t2_ratio_clustered[] = {
    "1/16 shuffled vs clustered", "1/4 shuffled vs clustered", "1/2 shuffled vs clustered",
    "3/4 shuffled vs clustered", "15/16 shuffled vs clustered",
};
static const char *const t2_prefix_periodic[] = {
    "  → 1/16  shuffled vs periodic:  ", "  → 1/4   shuffled vs periodic:  ",
    "  → 1/2   shuffled vs periodic:  ", "  → 3/4   shuffled vs periodic:  ",
    "  → 15/16 shuffled vs periodic:  ",
};
static const char *const t2_prefix_clustered[] = {
    "  → 1/16  shuffled vs clustered: ", "  → 1/4   shuffled vs clustered: ",
    "  → 1/2   shuffled vs clustered: ", "  → 3/4   shuffled vs clustered: ",
    "  → 15/16 shuffled vs clustered: ",
};
CHECK_LEN(t2_ratio_periodic_len_check, t2_ratio_periodic, T2_BIASES);
CHECK_LEN(t2_ratio_clustered_len_check, t2_ratio_clustered, T2_BIASES);
CHECK_LEN(t2_prefix_periodic_len_check, t2_prefix_periodic, T2_BIASES);
CHECK_LEN(t2_prefix_clustered_len_check, t2_prefix_clustered, T2_BIASES);

/* Rows with their labels, no result yet and the test's Work. */
static void init_rows(ReportRow *rows, const char *const *labels, int n)
{
    const Result none = {0};
    for (int i = 0; i < n; i++) {
        rows[i].label = labels[i];
        rows[i].r     = none;
        rows[i].work  = NULL;
    }
}

static void fill_periodic(u8 *buf, size_t n, const char *word)
{
    const size_t wl = strlen(word);
    for (size_t i = 0; i < n; i++)
        buf[i] = word[i % wl] == '1';
}

/* `ones` ones, then zeros. */
static void fill_clustered(u8 *buf, size_t n, size_t ones)
{
    memset(buf, 1, ones);
    memset(buf + ones, 0, n - ones);
}

static size_t count_ones(const u8 *buf, size_t n)
{
    size_t ones = 0;
    for (size_t i = 0; i < n; i++) ones += buf[i] != 0;
    return ones;
}

/* The smallest p (≤ T2_PERIOD, dividing n) with buf[i] == buf[i % p]
 * everywhere, else n. */
static size_t fundamental_period(const u8 *buf, size_t n)
{
    for (size_t p = 1; p <= T2_PERIOD && p < n; p++) {
        if (n % p) continue;
        size_t i = p;
        while (i < n && buf[i] == buf[i % p]) i++;
        if (i == n) return p;
    }
    return n;
}

static int test2_size_ok(size_t len)
{
    return len >= T2_PERIOD && len % T2_PERIOD == 0;
}

/* Test 2's buffers of len elements (periodic, clustered, shuffled), rows,
 * and each bias's pairs (periodic and clustered, each with shuffled). */
typedef struct {
    u8       *bufs[3];
    size_t    len;
    ReportRow rows[T2_ROWS];
    int       pair_p[T2_BIASES];
    int       pair_c[T2_BIASES];
} T2Run;

/* Length of bias b's periodic word, which must divide T2_PERIOD. */
static size_t word_length(int b)
{
    const size_t wl = strlen(t2_words[b]);
    if (!wl || T2_PERIOD % wl) {
        fprintf(stderr, "Internal error: Test 2 word %s does not divide %d\n",
                t2_words[b], T2_PERIOD);
        exit(1);
    }
    return wl;
}

/* 1 if all three orders hold want_ones ones and the periodic one has
 * period wl. */
static int bias_inputs_ok(const T2Run *t, size_t wl, size_t want_ones)
{
    for (int k = 0; k < 3; k++)
        if (count_ones(t->bufs[k], t->len) != want_ones) return 0;
    return fundamental_period(t->bufs[0], t->len) == wl;
}

/* Builds bias b's three orders, checks that they hold its exact number of
 * ones (and the periodic one its word's period) and records them; returns
 * the number of ones. */
static size_t prepare_bias(int b, const T2Run *t)
{
    const char *word = t2_words[b];
    const size_t wl = word_length(b);
    size_t word_ones = 0;
    for (size_t i = 0; i < wl; i++) word_ones += word[i] == '1';
    const size_t want_ones = t->len / wl * word_ones;
    fill_periodic(t->bufs[0], t->len, word);
    fill_clustered(t->bufs[1], t->len, want_ones);
    memcpy(t->bufs[2], t->bufs[0], t->len);
    rng_state = test_seed(2, (unsigned)b + 1, 0);
    shuffle_u8(t->bufs[2], t->len);
    if (!bias_inputs_ok(t, wl, want_ones)) {
        fprintf(stderr, "Internal error: Test 2 input check failed for word %s\n", word);
        exit(1);
    }
    for (int k = 0; k < 3; k++)
        log_cond_input(3 * b + k, t->bufs[k], t->len, want_ones);
    return want_ones;
}

/* Prepares bias b's three orders and measures periodic and clustered each
 * paired with shuffled. */
static void measure_bias(int b, T2Run *t)
{
    const u64 want = (u64)prepare_bias(b, t) * reps;
    const u8 *periodic  = t->bufs[0];
    const u8 *clustered = t->bufs[1];
    const u8 *shuffled  = t->bufs[2];
    const size_t len = t->len;
    const int v = 3 * b;
    ReportRow *rows = &t->rows[v];
    MEASURE_PAIR(rows[0].r, v, count_decisions(periodic, len, reps),
                 rows[2].r, v + 2, count_decisions(shuffled, len, reps), t->pair_p[b]);
    MEASURE_PAIR(rows[1].r, v + 1, count_decisions(clustered, len, reps),
                 rows[2].r, v + 2, count_decisions(shuffled, len, reps), t->pair_c[b]);
    for (int k = 0; k < 3; k++)
        check_results(v + k, rows[k].label, want);
}

/* A constant-0 or constant-1 control row, measured alone. */
static void measure_constant(int one, T2Run *t)
{
    const int v = 3 * T2_BIASES + one;
    const size_t len = t->len;
    const u64 ones = one ? (u64)len : 0;
    u8 *buf = t->bufs[0];
    memset(buf, one, len);
    log_cond_input(v, buf, len, ones);
    MEASURE(t->rows[v].r, v, count_decisions(buf, len, reps));
    check_results(v, t->rows[v].label, ones * reps);
}

static void run_test2(FILE *report)
{
    seed_test(2);
    const size_t len = size;
    printf("TEST 2 — Bias and Ordering  (%d biases × periodic/clustered/shuffled, %zu×%u reps)\n",
           T2_BIASES, len, reps);
    printf("  %s\n\n", T2_DESC);
    if (!test2_size_ok(len)) {
        emit_skip(report, T2_TITLE,
                  "Test 2 needs --size to be a multiple of 16 (whole periods of every bias pattern).");
        return;
    }
    T2Run t;
    t.len = len;
    for (int i = 0; i < 3; i++) t.bufs[i] = xmalloc(len);
    init_rows(t.rows, t2_labels, T2_ROWS);
    for (int b = 0; b < T2_BIASES; b++) measure_bias(b, &t);
    measure_constant(0, &t);
    measure_constant(1, &t);
    for (int i = 0; i < 3; i++) free(t.bufs[i]);

    const Work work = { (u64)len * reps, "elem" };
    const RowTable table = { T2_TITLE, T2_DESC, t.rows, T2_ROWS, &work };
    emit_rows(report, &table);
    printf("\n");
    for (int b = 0; b < T2_BIASES; b++) {
        emit_pair_ratio(report, t2_prefix_periodic[b], t2_ratio_periodic[b], t.pair_p[b]);
        emit_pair_ratio(report, t2_prefix_clustered[b], t2_ratio_clustered[b], t.pair_c[b]);
    }
    print_pair_cost(report, t.pair_p[2]);   /* 1/2: shuffled vs periodic */
    printf("\n");
}
