/* src/registry.c — Test descriptors, trial-stream reservations and test selection.
 * One part of branch_bench.c, which includes every src/ file in a fixed
 * order as a single translation unit; never compiled on its own. */

/* Each test's identity in the export: test numbers are reused across
 * revisions (Test 6 was Correlation Distance up to revision 3), so the id
 * says which test a number means. */
typedef struct {
    const char *id;
    int         revision;
    const char *title;
} TestDesc;

static const TestDesc test_descs[] = {
    { "threshold-sum",        1, "Test 1 — Threshold Sum"         },
    { "bias-ordering",        1, "Test 2 — Bias and Ordering"     },
    { "indirect-dispatch",    1, "Test 3 — Indirect Dispatch"     },
    { "branch-vs-branchless", 1, "Test 4 — Branch vs. Branchless" },
    { "pattern-matrix",       1, "Test 5 — Pattern Learnability Matrix" },
    { "loop-exits",           1, "Test 6 — Loop Exits"            },
    { "branch-throughput",    2, "Test 7 — Branch Throughput"     },
    { "taken-working-set",    2, "Test 8 — Taken-Branch Working Set" },
};
CHECK_LEN(test_descs_len_check, test_descs, NUM_TESTS);

/* Measured variant streams of test n (a variant in two pairs counts
 * twice), for reserve_trials(). */
static int test_streams(int n)
{
    static const int streams[NUM_TESTS] = {
        2,                    /* Test 1: one pair */
        5 * 4 + 2,            /* Test 2: two pairs per bias, two constants */
        2 * T3_COUNTS,        /* Test 3: one pair per target count */
        6,                    /* Test 4: three pairs */
        0,                    /* Test 5: counted below, per profile */
        0,                    /* Test 6: counted below, per profile */
        0,                    /* Test 7: counted below, per profile */
        0,                    /* Test 8: counted below, per profile */
    };
    if (n == 5) {   /* every measured row is one stream (the pair's two included) */
        T5Row rows[T5_MAX_ROWS];
        const int k = t5_rows(&t5_profiles[profile], rows);
        return t5_number(rows, k);
    }
    if (n == 6) {
        T6Row rows[T6_MAX_ROWS];
        return t6_rows(rows);
    }
    if (n == 7)   /* every row (geometry × replica) is one pair member, one stream */
        return t7_count(&t7_profiles[profile]) * t7_profiles[profile].replicas;
    if (n == 8)
        return t8_count(&t8_profiles[profile]) * t8_profiles[profile].replicas;
    return streams[n - 1];
}

static int test_selected(int n)
{
    return ((tests_selected ? tests_selected : DEFAULT_TESTS) >> (n - 1)) & 1u;
}
