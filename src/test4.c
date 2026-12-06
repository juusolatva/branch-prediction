/* src/test4.c — Test 4 — Branch vs. Branchless (sum_branchless).
 * One part of branch_bench.c, which includes every src/ file in a fixed
 * order as a single translation unit; never compiled on its own. */

/* ═══════════════════════════════════════════════════════════════════════════
 *
 *  TEST 4 — Branch vs Branchless Computation
 *
 *  Both kernels compute the same result: the sum of elements > THRESHOLD,
 *  on a sorted and a shuffled copy of one random byte array (as in Test 1,
 *  with Test 4's own seed).
 *
 *  Branch version:     sum_threshold(), Test 1's kernel: one conditional
 *                      jump per element.
 *
 *  Branchless version (arithmetic mask):
 *      mask = 0 - (u64)(arr[i] > T);   → 0 or 0xFFFF...FFFF
 *      acc += arr[i] & mask;
 *    No data-dependent jump; the compiler may use setcc or a conditional
 *    select for the comparison.
 *
 *  Three paired comparisons: the branch kernel on shuffled vs sorted (its
 *  effective cost per miss: same instructions, different predictability),
 *  and branchless vs branch for each order.  Branch and branchless run
 *  different instructions, so their time difference is not a pure
 *  misprediction penalty.
 *
 * ═══════════════════════════════════════════════════════════════════════════ */

/* Branchless version — arithmetic mask, no conditional jump possible.  A C
 * function, so the asm kernels' .p2align cannot reach its loop; aligning
 * the function fixes its line offset, and the loop's offset then depends
 * only on the compiler's code for this function. */
__attribute__((noinline, aligned(64)))
static u64 sum_branchless(const u8 *arr, size_t n, unsigned n_reps)
{
    u64 acc = 0;
    for (unsigned rep = 0; rep < n_reps; rep++)
        for (size_t i = 0; i < n; i++) {
            u64 mask = (u64)0 - (u64)(arr[i] > THRESHOLD);  /* 0 or ~0ULL */
            acc += arr[i] & mask;
        }
    return acc;
}

static void run_test4(FILE *report)
{
    seed_test(4);
    const size_t len = size;
    u8 *sorted   = malloc(len);
    u8 *shuffled = malloc(len);
    if (!sorted || !shuffled) { perror("malloc"); exit(1); }
    prepare_threshold(sorted, shuffled, len);
    u64 above = 0;
    const u64 want = threshold_reference(sorted, len, reps, &above);
    char note[96];
    threshold_note(note, sizeof note, above, len);

    printf("TEST 4 — Branch vs Branchless  (sorted and shuffled copies, %zu×%u reps)\n",
           len, reps);
    printf("  Branchless uses arithmetic mask: 0 - (u64)(v > T) to avoid jumps.\n");
    printf("  %s\n\n", note);

    const Result none = {0};
    ReportRow rows[] = {
        { "Sorted   + branch",     none, NULL },
        { "Sorted   + branchless", none, NULL },
        { "Shuffled + branch",     none, NULL },
        { "Shuffled + branchless", none, NULL },
    };
    for (int v = 0; v < 4; v++)
        log_input(v, v < 2 ? sorted : shuffled, len, 1, above);
    int pb;
    int ps;
    int pr;
    MEASURE_PAIR(rows[0].r, 0, sum_threshold(sorted, len, reps),
                 rows[2].r, 2, sum_threshold(shuffled, len, reps), pb);
    MEASURE_PAIR(rows[0].r, 0, sum_threshold(sorted, len, reps),
                 rows[1].r, 1, sum_branchless(sorted, len, reps), ps);
    MEASURE_PAIR(rows[2].r, 2, sum_threshold(shuffled, len, reps),
                 rows[3].r, 3, sum_branchless(shuffled, len, reps), pr);

    free(sorted); free(shuffled);
    /* Every row is checked against the reference, so no anti-DCE sink is
     * needed. */
    for (int v = 0; v < 4; v++)
        check_results(v, rows[v].label, want);

    const Work work = { (u64)len * reps, "elem" };
    emit_rows(report, "Test 4 — Branch vs Branchless",
              "Same sum via Test 1's branch kernel and an arithmetic mask, on sorted and "
              "shuffled copies of one byte array. A branchless vs branch ratio below 1 "
              "means branchless is faster.",
              rows, 4, &work);
    emit_pair_ratio(report, "\n  Branch, shuffled vs sorted:     ",
                    "Branch, shuffled vs sorted", pb, "");
    emit_pair_ratio(report, "  Sorted, branchless vs branch:   ",
                    "Sorted, branchless vs branch", ps, "");
    emit_pair_ratio(report, "  Shuffled, branchless vs branch: ",
                    "Shuffled, branchless vs branch", pr, "");
    print_pair_cost(report, pb);
    emit_threshold_note(report, note);
    printf("\n");
}
