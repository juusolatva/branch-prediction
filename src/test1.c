/* src/test1.c — Test 1 — Threshold Sum (kernel sum_threshold).
 * One part of branch_bench.c, which includes every src/ file in a fixed
 * order as a single translation unit; never compiled on its own. */

/* ═══════════════════════════════════════════════════════════════════════════
 *
 *  TEST 1 — Threshold Sum: Sorted vs Shuffled Array
 *
 *  Accumulates all elements > THRESHOLD.  One random byte array is copied:
 *  one copy is sorted, the other shuffled, so both hold the same multiset
 *  (about 127/256 of the bytes are above the threshold; the run prints the
 *  actual count).
 *
 *  Sorted:   the condition (arr[i] > THRESHOLD) is false up to the
 *            crossover and true after it (the asm jump, which skips the
 *            add, is taken before it and not after), so the predictor is
 *            wrong only around the crossover.
 *
 *  Shuffled: each element's outcome is effectively random, so a predictor
 *            cannot learn it.
 *
 * ═══════════════════════════════════════════════════════════════════════════ */
/* Where KERNEL_ASM is set, the whole function body is one asm block: the
 * n == 0 / n_reps == 0 exits, the pass loop at 1: and the element loop at
 * 2: (a C guard would let Clang add setcc code around it).  The data
 * branch (jbe / b.ls) skips the add unless arr[i] > THRESHOLD.  The
 * element loop starts on a 64-byte boundary (.p2align 6, padding run once
 * per pass), so other code cannot move it; every asm kernel does the same
 * (check_kernels.sh). */
__attribute__((noinline))
static u64 sum_threshold(const u8 *arr, size_t n, unsigned n_reps)
{
    u64 acc = 0;
#if KERNEL_ASM
    const u8 *p;
    u64 v;
    unsigned r = n_reps;
#  if defined(__x86_64__)
    __asm__ __volatile__(
        "test %[n], %[n]\n\t"
        "jz 4f\n\t"
        "test %k[r], %k[r]\n\t"
        "jz 4f\n"
        "1:\n\t"
        "mov %[arr], %[p]\n"
        ".p2align 6\n"              /* inner loop on a 64-byte boundary */
        "2:\n\t"
        "movzbl (%[p]), %k[v]\n\t"
        "cmp $" BB_STR(THRESHOLD) ", %k[v]\n\t"
        "jbe 3f\n\t"                 /* <── THE branch; skips: ASM_TAKEN_WHEN */
        "add %[v], %[acc]\n"
        "3:\n\t"
        "inc %[p]\n\t"
        "cmp %[end], %[p]\n\t"
        "jne 2b\n\t"
        "dec %k[r]\n\t"
        "jnz 1b\n"
        "4:"
        : [acc] "+r"(acc), [p] "=&r"(p), [v] "=&r"(v), [r] "+r"(r)
        : [arr] "r"(arr), [end] "r"(arr + n), [n] "r"(n)
        : "cc", "memory");
#  else
    __asm__ __volatile__(
        "cbz %[n], 4f\n\t"
        "cbz %w[r], 4f\n"
        "1:\n\t"
        "mov %[p], %[arr]\n"
        ".p2align 6\n"              /* inner loop on a 64-byte boundary */
        "2:\n\t"
        "ldrb %w[v], [%[p]], #1\n\t"
        "cmp %w[v], #" BB_STR(THRESHOLD) "\n\t"
        "b.ls 3f\n\t"                /* <── THE branch being predicted */
        "add %[acc], %[acc], %[v]\n"
        "3:\n\t"
        "cmp %[p], %[end]\n\t"
        "b.ne 2b\n\t"
        "subs %w[r], %w[r], #1\n\t"
        "b.ne 1b\n"
        "4:"
        : [acc] "+r"(acc), [p] "=&r"(p), [v] "=&r"(v), [r] "+r"(r)
        : [arr] "r"(arr), [end] "r"(arr + n), [n] "r"(n)
        : "cc", "memory");
#  endif
#else
    for (unsigned rep = 0; rep < n_reps; rep++)
        for (size_t i = 0; i < n; i++)
            if (arr[i] > THRESHOLD)   /* <── THE branch being predicted */
                acc += arr[i];
#endif
    return acc;
}

static void run_test1(FILE *report)
{
    seed_test(1);
    /* Read once, so the allocation and every loop provably use the same length. */
    const size_t len = size;
    u8 *sorted   = malloc(len);
    u8 *shuffled = malloc(len);
    if (!sorted || !shuffled) { perror("malloc"); exit(1); }
    prepare_threshold(sorted, shuffled, len);
    u64 above = 0;
    const u64 want = threshold_reference(sorted, len, reps, &above);
    char note[96];
    threshold_note(note, sizeof note, above, len);

    printf("TEST 1 — Threshold Sum  (sorted vs shuffled array, %zu×%u reps)\n",
           len, reps);
    printf("  Counts/sums elements > %d.  Identical data, different order.\n", THRESHOLD);
    printf("  %s\n\n", note);

    log_input(0, sorted, len, 1, above);
    log_input(1, shuffled, len, 1, above);
    Result rs = {0};
    Result rr = {0};
    int pair;
    MEASURE_PAIR(rs, 0, sum_threshold(sorted, len, reps),
                 rr, 1, sum_threshold(shuffled, len, reps), pair);

    free(sorted); free(shuffled);
    check_results(0, "Test 1 sorted", want);
    check_results(1, "Test 1 shuffled", want);

    const Work work = { (u64)len * reps, "elem" };
    const ReportRow rows[] = {
        { "Sorted",   rs, NULL },
        { "Shuffled", rr, NULL },
    };
    emit_pair_summary(report, "Test 1 — Threshold Sum",
                      "Sorted vs shuffled copies of one random byte array, same branch kernel.",
                      rows, &work, pair);
    emit_threshold_note(report, note);
}
