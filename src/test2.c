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

/* Builds bias b's three orders in bufs[] (periodic, clustered, shuffled),
 * checks that they hold its exact number of ones (and the periodic one its
 * word's period), and measures periodic and clustered each paired with
 * shuffled. */
static void measure_bias(int b, u8 *const bufs[3], size_t len,
                         ReportRow rows[T2_ROWS], int *pair_p, int *pair_c)
{
    u8 *periodic  = bufs[0];
    u8 *clustered = bufs[1];
    u8 *shuffled  = bufs[2];
    const char *word = t2_words[b];
    const size_t wl = strlen(word);
    if (!wl || T2_PERIOD % wl) {
        fprintf(stderr, "Internal error: Test 2 word %s does not divide %d\n", word, T2_PERIOD);
        exit(1);
    }
    size_t word_ones = 0;
    for (size_t i = 0; i < wl; i++) word_ones += word[i] == '1';
    const size_t want_ones = len / wl * word_ones;
    fill_periodic(periodic, len, word);
    fill_clustered(clustered, len, want_ones);
    memcpy(shuffled, periodic, len);
    rng_state = test_seed(2, (unsigned)b + 1, 0);
    shuffle_u8(shuffled, len);
    if (fundamental_period(periodic, len) != wl || count_ones(periodic, len) != want_ones ||
        count_ones(clustered, len) != want_ones || count_ones(shuffled, len) != want_ones) {
        fprintf(stderr, "Internal error: Test 2 input check failed for word %s\n", word);
        exit(1);
    }
    const int v = 3 * b;
    log_input(v, periodic, len, 1, want_ones);
    log_input(v + 1, clustered, len, 1, want_ones);
    log_input(v + 2, shuffled, len, 1, want_ones);
    MEASURE_PAIR(rows[v].r, v, count_decisions(periodic, len, reps),
                 rows[v + 2].r, v + 2, count_decisions(shuffled, len, reps), *pair_p);
    MEASURE_PAIR(rows[v + 1].r, v + 1, count_decisions(clustered, len, reps),
                 rows[v + 2].r, v + 2, count_decisions(shuffled, len, reps), *pair_c);
    const u64 want = (u64)want_ones * reps;
    for (int k = 0; k < 3; k++)
        check_results(v + k, rows[v + k].label, want);
}

/* A constant-0 or constant-1 control row, measured alone. */
static void measure_constant(u8 *buf, size_t len, int one, ReportRow rows[T2_ROWS])
{
    const int v = 3 * T2_BIASES + one;
    const u64 ones = one ? (u64)len : 0;
    memset(buf, one, len);
    log_input(v, buf, len, 1, ones);
    MEASURE(rows[v].r, v, count_decisions(buf, len, reps));
    check_results(v, rows[v].label, ones * reps);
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
    u8 *bufs[3] = { malloc(len), malloc(len), malloc(len) };
    if (!bufs[0] || !bufs[1] || !bufs[2]) { perror("malloc"); exit(1); }

    ReportRow rows[T2_ROWS];
    init_rows(rows, t2_labels, T2_ROWS);
    int pair_p[T2_BIASES];
    int pair_c[T2_BIASES];
    for (int b = 0; b < T2_BIASES; b++)
        measure_bias(b, bufs, len, rows, &pair_p[b], &pair_c[b]);
    measure_constant(bufs[0], len, 0, rows);
    measure_constant(bufs[0], len, 1, rows);
    for (int i = 0; i < 3; i++) free(bufs[i]);

    const Work work = { (u64)len * reps, "elem" };
    emit_rows(report, T2_TITLE, T2_DESC, rows, T2_ROWS, &work);
    printf("\n");
    for (int b = 0; b < T2_BIASES; b++) {
        emit_pair_ratio(report, t2_prefix_periodic[b], t2_ratio_periodic[b], pair_p[b], "");
        emit_pair_ratio(report, t2_prefix_clustered[b], t2_ratio_clustered[b], pair_c[b], "");
    }
    print_pair_cost(report, pair_p[2]);   /* 1/2: shuffled vs periodic */
    printf("\n");
}
