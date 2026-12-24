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
static int is_model_line(const char *line)
{
    return strncmp(line, "model name", 10) == 0 || strncmp(line, "Model", 5) == 0 ||
           strncmp(line, "Hardware", 8) == 0;
}

/* If `line` is a /proc/cpuinfo CPU-model entry with a non-empty value, copy
 * the value (minus its trailing newline) into buf and return 1; otherwise
 * leave buf untouched and return 0.
 * x86: "model name\t: ..."   ARM: "Model\t: ..." (falls back to
 * "Hardware" on some older ARM kernels if "Model" is absent) */
static int cpuinfo_model_value(const char *line, char *buf, size_t bufsz)
{
    if (!is_model_line(line)) return 0;
    const char *colon = strchr(line, ':');
    if (!colon) return 0;
    const char *value = colon + 1 + strspn(colon + 1, " \t");
    const int len = (int)strcspn(value, "\r\n");
    if (!len) return 0;
    snprintf(buf, bufsz, "%.*s", len, value);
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

/* A test's result table: its heading and description (or NULL), its n rows,
 * and the Work of every row without one of its own. */
typedef struct {
    const char      *title;
    const char      *desc;
    const ReportRow *rows;
    int              n;
    const Work      *work;
} RowTable;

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

/* Percentage of a result's branches that missed (see miss_rate_valid()). */
static double miss_percent(const Result *r)
{
    return 100.0 * (double)r->counts[CTR_MISSES] / (double)r->counts[CTR_BRANCHES];
}

/* Column headers and alignments of a Markdown result table. */
static void report_table_header(FILE *f, const char *unit)
{
    fprintf(f, "| Variant | Time (ms) |");
    if (trials > 1) fprintf(f, " Range (ms) |");
    for (int k = 0; k < CTR_COUNT; k++)
        fprintf(f, " %s |", counter_descs[counter_display_order[k]].md_header);
    fprintf(f, " Miss %% | Misses/%s |\n", unit);
    fprintf(f, "|---|---:|");
    if (trials > 1) fprintf(f, "---:|");
    for (int k = 0; k < CTR_COUNT; k++)
        fprintf(f, "---:|");
    fprintf(f, "---:|---:|\n");
}

/* One count's cell, "–" when the trial did not read that counter. */
static void report_count(FILE *f, const Result *r, int ctr)
{
    if (result_has(r, ctr)) fprintf(f, " %" PRIu64 " |", r->counts[ctr]);
    else                    fprintf(f, " – |");
}

static void report_table_row(FILE *f, const ReportRow *row, const Work *w)
{
    const Result *r = &row->r;
    fprintf(f, "| ");
    fputs_collapsed(f, row->label);
    fprintf(f, " | %.1f |", r->time_ms);
    if (trials > 1)
        fprintf(f, " %.1f–%.1f |", r->time_min_ms, r->time_max_ms);
    for (int k = 0; k < CTR_COUNT; k++)
        report_count(f, r, counter_display_order[k]);
    if (miss_rate_valid(r)) fprintf(f, " %.1f%% |", miss_percent(r));
    else                    fprintf(f, " – |");
    if (result_has(r, CTR_MISSES)) fprintf(f, " %.3f |\n", misses_per_item(r, w));
    else                           fprintf(f, " – |\n");
}

/* Emits one Markdown table (variant × time/counters/miss rates) for a
 * test, given its already-computed Result rows. */
static void report_table(FILE *f, const RowTable *t)
{
    if (!f) return;
    fprintf(f, "### %s\n\n", t->title);
    if (t->desc) fprintf(f, "%s\n\n", t->desc);
    report_table_header(f, t->work->unit);
    for (int i = 0; i < t->n; i++)
        report_table_row(f, &t->rows[i], row_work(&t->rows[i], t->work));
    fprintf(f, "\n");
}

/* " (<miss rate>, <misses per item>)" after a console row's miss count. */
static void print_miss_rates(const Result *r, const Work *w)
{
    printf("  (");
    if (miss_rate_valid(r)) printf("%.1f%%, ", miss_percent(r));
    printf("%.3f/%s)", misses_per_item(r, w), w->unit);
}

/* Console counterpart of report_table_row(): one aligned result row. */
static void print_row(const char *label, const Result *r, const Work *w)
{
    printf("  %-38s  %7.1f ms", label, r->time_ms);
    if (trials > 1)
        printf(" (%7.1f–%7.1f)", r->time_min_ms, r->time_max_ms);
    for (int k = 0; k < CTR_COUNT; k++) {
        const int c = counter_display_order[k];
        if (!result_has(r, c)) continue;
        const CounterDesc *d = &counter_descs[c];
        printf("  %s %*" PRIu64, d->console_label, d->console_width, r->counts[c]);
        if (c == CTR_MISSES) print_miss_rates(r, w);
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
        char partial[48] = "";
        if (s.valid < s.pairs)
            snprintf(partial, sizeof partial, " (%d of %d pairs)", s.valid, s.pairs);
        snprintf(text, sizeof text, "%.1f cycles%s", cost, partial);
    }
    pair_info[pair].cost_shown = 1;
    printf("  → Effective extra cycles per additional miss: %s\n", text);
    if (report)
        fprintf(report, "**Effective extra cycles per additional miss:** %s\n\n", text);
}

/* Emits all console rows and the Markdown table for a test. */
static void emit_rows(FILE *report, const RowTable *t)
{
    for (int i = 0; i < t->n; i++) {
        const ReportRow *row = &t->rows[i];
        const Work *w = row_work(row, t->work);
        print_row(row->label, &row->r, w);
        log_variant(i, row->label, w);
    }
    report_table(report, t);
}

/* Emits a pair's time ratio, its summed b time over its summed a time, to
 * both console and the Markdown report. */
static void emit_pair_ratio(FILE *report, const char *console_prefix,
                            const char *md_label, int pair)
{
    const PairStats s = pair_stats(pair);
    const double ratio = s.ms_b / s.ms_a;
    pair_info[pair].ratio_label = md_label;
    printf("%s%.2f×\n", console_prefix, ratio);
    if (report) fprintf(report, "**%s:** %.2f×\n\n", md_label, ratio);
}

/* A one-line note under a test's results: "→ note" on the console, italic
 * in the report. */
static void emit_note(FILE *report, const char *note)
{
    printf("  → %s\n", note);
    if (report) fprintf(report, "_%s_\n\n", note);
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
static void emit_pair_summary(FILE *report, const RowTable *t, int pair)
{
    emit_rows(report, t);
    emit_pair_ratio(report, "  → Slowdown:  ", "Slowdown", pair);
    print_pair_cost(report, pair);
    printf("\n");
}
