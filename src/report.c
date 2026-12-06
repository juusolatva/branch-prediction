/* src/report.c — CPU model and affinity, console rows and Markdown report tables.
 * One part of branch_bench.c, which includes every src/ file in a fixed
 * order as a single translation unit; never compiled on its own. */

/* ─────────────────────────────────────────────────────────────────────────
 * Formatted report output (-o/--output)
 *
 * The console output above is meant to be read as it scrolls by. This
 * writes the same numbers to a Markdown file as proper tables, so results
 * can be dropped straight into RESULTS.md instead of pasted as a raw
 * terminal transcript.
 * ───────────────────────────────────────────────────────────────────────── */
#ifdef __linux__
/* If `line` is a /proc/cpuinfo CPU-model entry with a non-empty value, copy
 * the value (minus its trailing newline) into buf and return 1; otherwise
 * leave buf untouched and return 0.
 * x86: "model name\t: ..."   ARM: "Model\t: ..." (falls back to
 * "Hardware" on some older ARM kernels if "Model" is absent) */
static int cpuinfo_model_value(const char *line, char *buf, size_t bufsz)
{
    if (strncmp(line, "model name", 10) != 0 &&
        strncmp(line, "Model", 5) != 0 &&
        strncmp(line, "Hardware", 8) != 0)
        return 0;
    const char *value = strchr(line, ':');
    if (!value) return 0;
    value++;
    while (*value == ' ' || *value == '\t') value++;
    size_t len = strlen(value);
    while (len && (value[len-1] == '\n' || value[len-1] == '\r'))
        len--;
    if (!len) return 0;
    snprintf(buf, bufsz, "%.*s", (int)len, value);
    return 1;
}
#endif

static void get_cpu_model(char *buf, size_t bufsz)
{
    snprintf(buf, bufsz, "Unknown CPU");
#ifdef __linux__
    FILE *f = fopen("/proc/cpuinfo", "r");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        if (!cpuinfo_model_value(line, buf, bufsz)) continue;
        if (strncmp(line, "model name", 10) == 0)
            break;  /* prefer x86 "model name" over any later match */
    }
    fclose(f);
#endif
}

/* Highest maximum clock of any CPU in GHz, from cpufreq sysfs (turbo/boost
 * included), or 0 if unknown (e.g. WSL2 and many VMs).  The highest rather
 * than cpu0's, since on hybrid CPUs cpu0 may be a slower core. */
static double cpu_max_ghz(void)
{
    long khz_max = 0;
#ifdef __linux__
    long ncpu = sysconf(_SC_NPROCESSORS_CONF);
    for (long c = 0; c < ncpu; c++) {
        char path[96];
        snprintf(path, sizeof(path),
                 "/sys/devices/system/cpu/cpu%ld/cpufreq/cpuinfo_max_freq", c);
        FILE *f = fopen(path, "r");
        if (!f) continue;
        long khz = 0;
        if (fscanf(f, "%ld", &khz) == 1 && khz > khz_max)
            khz_max = khz;
        fclose(f);
    }
#endif
    return (double)khz_max / 1e6;
}

/* CPU affinity (--cpu).  Set once, before the counters open, so they and
 * every measurement run on the requested CPU.  A failure is recorded and
 * reported, never hidden: the run goes on unpinned. */
enum { AFF_NOT_REQUESTED, AFF_PINNED, AFF_FAILED, AFF_UNSUPPORTED };
static int affinity_status = AFF_NOT_REQUESTED;
static int affinity_errno  = 0;

static const char *affinity_error(void)
{
    return strerror(affinity_errno);
}

#if defined(__linux__) && defined(__NR_sched_setaffinity) && defined(__NR_sched_getaffinity)
/* Pins to cpu_requested through the raw syscalls (glibc's wrappers need
 * _GNU_SOURCE) and reads the mask back: exactly that CPU must be set. */
static void pin_to_cpu(void)
{
    unsigned long want[(MAX_CPU + 1) / (8 * sizeof(unsigned long))];
    unsigned long got[sizeof want / sizeof want[0]];
    const size_t bits = 8 * sizeof want[0];
    const size_t cpu = (size_t)cpu_requested;
    memset(want, 0, sizeof want);
    memset(got, 0, sizeof got);
    want[cpu / bits] = 1UL << (cpu % bits);
    affinity_status = AFF_FAILED;
    if (syscall(__NR_sched_setaffinity, 0, sizeof want, want) != 0 ||
        syscall(__NR_sched_getaffinity, 0, sizeof got, got) < 0) {
        affinity_errno = errno;
        return;
    }
    if (memcmp(want, got, sizeof want) != 0) {
        affinity_errno = EINVAL;
        return;
    }
    affinity_status = AFF_PINNED;
}
#else
static void pin_to_cpu(void)
{
    affinity_status = AFF_UNSUPPORTED;
}
#endif

static void apply_affinity(void)
{
    if (cpu_requested < 0) return;
    pin_to_cpu();
    if (affinity_status == AFF_FAILED)
        fprintf(stderr, "Warning: could not pin to CPU %d (%s); running unpinned.\n",
                cpu_requested, affinity_error());
}

/* Report heading: the CPU model, with any "@ <base clock>" it carries
 * replaced by the maximum clock when that is known. */
static void cpu_heading(char *buf, size_t bufsz)
{
    get_cpu_model(buf, bufsz);
    double ghz = cpu_max_ghz();
    if (ghz <= 0) return;
    char *at = strstr(buf, " @ ");
    if (at) *at = '\0';
    size_t len = strlen(buf);
    snprintf(buf + len, bufsz - len, " @ %.2f GHz", ghz);
}

typedef struct {
    const char *label;
    Result      r;
    const Work *work;      /* this row's work, or NULL for the test's Work */
} ReportRow;

/* The Work that applies to one row: its own, else the test's. */
static const Work *row_work(const ReportRow *row, const Work *w)
{
    return row->work ? row->work : w;
}

static double misses_per_item(const Result *r, const Work *w)
{
    return w->count ? (double)r->counts[CTR_MISSES] / (double)w->count : 0;
}

/* Writes `s` to `f` with runs of two or more spaces collapsed to one space,
 * so console padding inside a row label does not appear in Markdown tables. */
static void fputs_collapsed(FILE *f, const char *s)
{
    for (; *s; s++) {
        if (s[0] == ' ' && s[1] == ' ') continue;
        fputc(*s, f);
    }
}

/* Emits one Markdown table (variant × time/counters/miss rates) for a
 * test, given its already-computed Result rows. */
static void report_table(FILE *f, const char *title, const char *desc,
                         const ReportRow *rows, int n, const Work *w)
{
    if (!f) return;
    fprintf(f, "### %s\n\n", title);
    if (desc) fprintf(f, "%s\n\n", desc);
    fprintf(f, "| Variant | Time (ms) |");
    if (trials > 1) fprintf(f, " Range (ms) |");
    for (int k = 0; k < CTR_COUNT; k++)
        fprintf(f, " %s |", counter_descs[counter_display_order[k]].md_header);
    fprintf(f, " Miss %% | Misses/%s |\n", w->unit);
    fprintf(f, "|---|---:|");
    if (trials > 1) fprintf(f, "---:|");
    for (int k = 0; k < CTR_COUNT; k++)
        fprintf(f, "---:|");
    fprintf(f, "---:|---:|\n");
    for (int i = 0; i < n; i++) {
        const Result *r = &rows[i].r;
        const u64 branches = r->counts[CTR_BRANCHES];
        const u64 misses   = r->counts[CTR_MISSES];
        fprintf(f, "| ");
        fputs_collapsed(f, rows[i].label);
        fprintf(f, " | %.1f |", r->time_ms);
        if (trials > 1)
            fprintf(f, " %.1f–%.1f |", r->time_min_ms, r->time_max_ms);
        for (int k = 0; k < CTR_COUNT; k++) {
            int c = counter_display_order[k];
            if (result_has(r, c))
                fprintf(f, " %" PRIu64 " |", r->counts[c]);
            else
                fprintf(f, " – |");
        }
        if (miss_rate_valid(r))
            fprintf(f, " %.1f%% |", 100.0 * (double)misses / (double)branches);
        else
            fprintf(f, " – |");
        if (result_has(r, CTR_MISSES))
            fprintf(f, " %.3f |\n", misses_per_item(r, row_work(&rows[i], w)));
        else
            fprintf(f, " – |\n");
    }
    fprintf(f, "\n");
}

/* Console counterpart of report_table(): one aligned result row. */
static void print_row(const char *label, const Result *r, const Work *w)
{
    const u64 branches = r->counts[CTR_BRANCHES];
    const u64 misses   = r->counts[CTR_MISSES];
    printf("  %-38s  %7.1f ms", label, r->time_ms);
    if (trials > 1)
        printf(" (%7.1f–%7.1f)", r->time_min_ms, r->time_max_ms);
    for (int k = 0; k < CTR_COUNT; k++) {
        int c = counter_display_order[k];
        if (!result_has(r, c)) continue;
        const CounterDesc *d = &counter_descs[c];
        printf("  %s %*" PRIu64, d->console_label, d->console_width, r->counts[c]);
        if (c == CTR_MISSES) {
            printf("  (");
            if (miss_rate_valid(r))
                printf("%.1f%%, ", 100.0 * (double)misses / (double)branches);
            printf("%.3f/%s)", misses_per_item(r, w), w->unit);
        }
    }
    if (perf_available() && r->perf_status != PERF_OK)
        printf("  (hardware counts unavailable)");
    printf("\n");
}

/* Prints a pair's effective extra cycles per additional miss, or the raw
 * differences when they are too small to resolve; nothing without cycle
 * and miss counts. */
static void print_pair_cost(FILE *report, int pair)
{
    const PairStats s = pair_stats(pair);
    double cost = 0;
    const int status = pair_cost(&s, &cost);
    if (status < 0) return;
    char text[160];
    if (status == 0) {
        snprintf(text, sizeof text,
                 "inconclusive (Δcycles %+.0f, Δmisses %+.0f over %d valid pair(s))",
                 s.delta[CTR_CYCLES], s.delta[CTR_MISSES], s.valid);
    } else {
        int n = snprintf(text, sizeof text, "%.1f cycles", cost);
        if (s.valid < s.pairs && n > 0 && (size_t)n < sizeof text)
            snprintf(text + n, sizeof text - (size_t)n, " (%d of %d pairs)", s.valid, s.pairs);
    }
    pair_info[pair].cost_shown = 1;
    printf("  → Effective extra cycles per additional miss: %s\n", text);
    if (report)
        fprintf(report, "**Effective extra cycles per additional miss:** %s\n\n", text);
}

/* Emits all console rows and the Markdown table for a test. */
static void emit_rows(FILE *report, const char *title, const char *desc,
                      const ReportRow *rows, int n, const Work *w)
{
    for (int i = 0; i < n; i++) {
        print_row(rows[i].label, &rows[i].r, row_work(&rows[i], w));
        log_variant(i, rows[i].label, row_work(&rows[i], w));
    }
    report_table(report, title, desc, rows, n, w);
}

/* Emits a ratio summary line to both console and the Markdown report. */
static void emit_ratio(FILE *report, const char *console_prefix,
                       const char *md_label, double num_ms, double denom_ms,
                       const char *suffix)
{
    double ratio = num_ms / denom_ms;
    printf("%s%.2f×%s\n", console_prefix, ratio, suffix);
    if (report)
        fprintf(report, "**%s:** %.2f×%s\n\n", md_label, ratio, suffix);
}

/* emit_ratio() for a pair: its summed b time over its summed a time. */
static void emit_pair_ratio(FILE *report, const char *console_prefix,
                            const char *md_label, int pair, const char *suffix)
{
    const PairStats s = pair_stats(pair);
    pair_info[pair].ratio_label = md_label;
    emit_ratio(report, console_prefix, md_label, s.ms_b, s.ms_a, suffix);
}

/* For a test that cannot run at this --size/--reps: says why, on the
 * console and in the report, in place of its results. */
static void emit_skip(FILE *report, const char *title, const char *reason)
{
    printf("  Skipped: %s\n\n", reason);
    if (report) fprintf(report, "### %s\n\n_Skipped: %s_\n\n", title, reason);
}

/* Appends ", item" (or the first item) to the list in buf.  Once an item is
 * truncated, *len reaches bufsz and later items are dropped, so the size
 * passed to snprintf never wraps around. */
static void list_append(char *buf, size_t bufsz, size_t *len, const char *item)
{
    if (*len >= bufsz) return;
    int written = snprintf(buf + *len, bufsz - *len, "%s%s", *len ? ", " : "", item);
    if (written < 0) return;
    *len += (size_t)written;
}

/* Standard 2-row emission (predictable vs unpredictable): console rows,
 * Markdown table, slowdown ratio, and effective cost per additional miss. */
static void emit_pair_summary(FILE *report, const char *title, const char *desc,
                              const ReportRow rows[2], const Work *w, int pair)
{
    emit_rows(report, title, desc, rows, 2, w);
    emit_pair_ratio(report, "  → Slowdown:  ", "Slowdown", pair, "");
    print_pair_cost(report, pair);
    printf("\n");
}
