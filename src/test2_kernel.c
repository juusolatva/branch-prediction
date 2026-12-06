/* src/test2_kernel.c — Test 2 — Bias and Ordering: its kernel, count_decisions.
 * One part of branch_bench.c, which includes every src/ file in a fixed
 * order as a single translation unit; never compiled on its own. */

/* ═══════════════════════════════════════════════════════════════════════════
 *
 *  TEST 2 — Bias and Ordering: periodic vs clustered vs shuffled
 *
 *  Counts the ones in a 0/1 array.  For each bias (1/16, 1/4, 1/2, 3/4,
 *  15/16 ones) the three arrays hold exactly the same number of ones, in
 *  three orders:
 *
 *  Periodic:   a short word repeated (e.g. 1000 for 1/4).
 *  Clustered:  all the ones first, then all the zeros.
 *  Shuffled:   the periodic array, randomly permuted.
 *
 *  Constant-0 and constant-1 arrays are controls.  Every row runs the same
 *  branch site, so within a bias only the order differs.  The results show
 *  how this kernel's branch responds to bias and order; they say nothing
 *  general about a predictor's type.
 *
 * ═══════════════════════════════════════════════════════════════════════════ */

/* Same loop frame as sum_threshold; the data branch (je / cbz) skips the
 * increment when decisions[i] is 0. */
__attribute__((noinline))
static u64 count_decisions(const u8 *decisions, size_t n, unsigned n_reps)
{
    u64 acc = 0;
#if KERNEL_ASM
    const u8 *p;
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
        "cmpb $0, (%[p])\n\t"
        "je 3f\n\t"                  /* branch outcome determined by table */
        "inc %[acc]\n"
        "3:\n\t"
        "inc %[p]\n\t"
        "cmp %[end], %[p]\n\t"
        "jne 2b\n\t"
        "dec %k[r]\n\t"
        "jnz 1b\n"
        "4:"
        : [acc] "+r"(acc), [p] "=&r"(p), [r] "+r"(r)
        : [arr] "r"(decisions), [end] "r"(decisions + n), [n] "r"(n)
        : "cc", "memory");
#  else
    u64 v;
    __asm__ __volatile__(
        "cbz %[n], 4f\n\t"
        "cbz %w[r], 4f\n"
        "1:\n\t"
        "mov %[p], %[arr]\n"
        ".p2align 6\n"              /* inner loop on a 64-byte boundary */
        "2:\n\t"
        "ldrb %w[v], [%[p]], #1\n\t"
        "cbz %w[v], 3f\n\t"          /* branch outcome determined by table */
        "add %[acc], %[acc], #1\n"
        "3:\n\t"
        "cmp %[p], %[end]\n\t"
        "b.ne 2b\n\t"
        "subs %w[r], %w[r], #1\n\t"
        "b.ne 1b\n"
        "4:"
        : [acc] "+r"(acc), [p] "=&r"(p), [v] "=&r"(v), [r] "+r"(r)
        : [arr] "r"(decisions), [end] "r"(decisions + n), [n] "r"(n)
        : "cc", "memory");
#  endif
#else
    for (unsigned rep = 0; rep < n_reps; rep++)
        for (size_t i = 0; i < n; i++)
            if (decisions[i])   /* branch outcome determined by table */
                acc++;
#endif
    return acc;
}
