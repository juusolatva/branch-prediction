/* src/inputs.c — Array utilities, result checks and the threshold inputs of Tests 1 and 4.
 * One part of branch_bench.c, which includes every src/ file in a fixed
 * order as a single translation unit; never compiled on its own. */

/* ─────────────────────────────────────────────────────────────────────────
 * Array utilities
 * ───────────────────────────────────────────────────────────────────────── */
static int cmp_u8_asc(const void *a, const void *b)
{
    return (int)*(const u8*)a - (int)*(const u8*)b;
}

static void fill_random_bytes(u8 *arr, size_t n)
{
    for (size_t i = 0; i < n; i++)
        arr[i] = (u8)(rng64() & 0xff);
}

static void shuffle_u8(u8 *arr, size_t n)
{
    for (size_t i = n - 1; i > 0; --i) {
        size_t j = (size_t)rng_below((u64)i + 1);
        u8 tmp = arr[i]; arr[i] = arr[j]; arr[j] = tmp;
    }
}

/* Set when a row's result differs from its reference, or Test 5's patterns
 * fail their check; main() then exits 1. */
static int sanity_failed = 0;

/* Compares a measured kernel result with its independently computed
 * reference. */
static void check_result(const char *what, u64 got, u64 want)
{
    if (got == want) return;
    fprintf(stderr, "  ERROR: %s result %" PRIu64 ", reference %" PRIu64 "\n", what, got, want);
    sanity_failed = 1;
}

/* Check every logged observation, including nonmedian trials and every
 * comparison contributing to a pooled row.  This runs outside timing and
 * before the row or its pair summaries are published. */
static void check_results(int variant, const char *what, u64 want)
{
    for (int i = 0; i < trial_log_len; i++) {
        const TrialRecord *t = &trial_log[i];
        if (t->test == current_test && t->variant == variant)
            check_result(what, t->r.result, want);
    }
}

/* Tests 1 and 4: one random byte array, as a sorted and a shuffled copy, so
 * both orders hold the same multiset.  Uses the current rng_state, so each
 * test keeps its own seed. */
static void prepare_threshold(u8 *sorted, u8 *shuffled, size_t n)
{
    fill_random_bytes(sorted, n);
    memcpy(shuffled, sorted, n);
    qsort(sorted, n, 1, cmp_u8_asc);
    shuffle_u8(shuffled, n);
}

/* The threshold sum over n_reps passes, from a histogram rather than the
 * kernel's compare-per-element loop; *above gets the elements > THRESHOLD
 * per pass. */
static u64 threshold_reference(const u8 *arr, size_t n, unsigned n_reps, u64 *above)
{
    u64 count[256] = {0};
    for (size_t i = 0; i < n; i++) count[arr[i]]++;
    u64 sum = 0;
    *above = 0;
    for (unsigned v = THRESHOLD + 1; v < 256; v++) {
        sum += (u64)v * count[v];
        *above += count[v];
    }
    return sum * n_reps;
}

/* "Elements > 128: <above> of <n> per pass (<pct>%)" */
static void threshold_note(char *buf, size_t bufsz, u64 above, size_t n)
{
    snprintf(buf, bufsz, "Elements > %d: %" PRIu64 " of %zu per pass (%.1f%%)",
             THRESHOLD, above, n, 100.0 * (double)above / (double)n);
}

/* The report's copy of the note the console prints in the test heading. */
static void emit_threshold_note(FILE *report, const char *note)
{
    if (report) fprintf(report, "_%s._\n\n", note);
}
