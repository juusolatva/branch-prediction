/* src/main.c — Banner, report header, output files, test selection and main().
 * One part of branch_bench.c, which includes every src/ file in a fixed
 * order as a single translation unit; never compiled on its own. */

/* Comma-separated list of the selected tests, e.g. "1, 3". */
static void selected_tests_list(char *buf, size_t bufsz)
{
    size_t len = 0;
    buf[0] = '\0';
    for (int n = 1; n <= NUM_TESTS; n++) {
        char item[16];
        if (!test_selected(n)) continue;
        snprintf(item, sizeof item, "%d", n);
        list_append(buf, bufsz, &len, item);
    }
}

/* Counters that opened as raw events, e.g. "branches (0x12), cycles (0x11)". */
static void raw_events_list(char *buf, size_t bufsz)
{
    size_t len = 0;
    buf[0] = '\0';
    for (int c = 0; c < CTR_COUNT; c++) {
        char item[48];
        if (!((perf_raw_mask >> c) & 1u)) continue;
        snprintf(item, sizeof item, "%s (0x%" PRIx64 ")", counter_descs[c].console_label,
                 counter_descs[c].arm_raw);
        list_append(buf, bufsz, &len, item);
    }
}

/* ── Console banner ─────────────────────────────────────────────────────── */

/* The lines that appear only when their option was given. */
static void print_run_options(const char *tests_list)
{
    if (seed_given)
        printf("  Seed:            %20" PRIu64 "\n", base_seed);
    if (trials > 1)
        printf("  Trials:          %10d per comparison or unpaired row (pooled median; AB/BA)\n"
               "  Training:        1 untimed run per trial; Test 5: exact complete-period exposure\n", trials);
    if (hard_selected)
        printf("  Tests:           %10s (all, with --hard)\n", tests_list);
    else if (tests_selected)
        printf("  Tests:           %10s (selected with -t)\n", tests_list);
}

static void print_affinity(void)
{
    switch (affinity_status) {
    case AFF_PINNED:
        printf("  CPU affinity:    pinned to CPU %d\n", cpu_requested);
        break;
    case AFF_FAILED:
        printf("  CPU affinity:    FAILED to pin to CPU %d (%s)\n", cpu_requested,
               affinity_error());
        break;
    case AFF_UNSUPPORTED:
        printf("  CPU affinity:    not supported on this system (CPU %d requested)\n",
               cpu_requested);
        break;
    default:
        break;
    }
}

static void print_counters(void)
{
    printf("  Perf counters:   %s\n",
           perf_available() ? "AVAILABLE (hardware branch-miss counts shown)"
                            : "unavailable — showing wall-clock timing only");
    if (!perf_raw_mask) return;
    char raw[96];
    raw_events_list(raw, sizeof raw);
    printf("  Raw PMU events:  %s (generic events failed)\n", raw);
}

static void print_build(void)
{
    printf("  Compiler:        %s\n", COMPILER_VERSION);
    printf("  Kernels:         %s\n", KERNEL_ASM
           ? KERNEL_BACKEND " (the branch kernels of Tests 1, 2 and 4–6)"
           : "C only (branches depend on the compiler)");
    if (BUILD_FLAGS[0])
        printf("  Build flags:     %s\n", BUILD_FLAGS);
    if (BUILD_COMMIT[0])
        printf("  Commit:          %s\n", BUILD_COMMIT);
}

static void print_banner(const char *tests_list)
{
    printf("══════════════════════════════════════════════════════════════\n");
    printf("  CPU Branch Prediction Benchmark\n");
    printf("  Array size:      %10zu elements\n", size);
    printf("  Repetitions:     %10u per trial\n", reps);
    printf("  Revision:        %10d\n", BENCH_REVISION);
    printf("  Profile:         %s\n", profile_names[profile]);
    print_run_options(tests_list);
    print_affinity();
    print_counters();
    print_build();
    printf("══════════════════════════════════════════════════════════════\n\n");
}

/* ── Report header: the banner's counterpart in the Markdown report ─────── */

static void report_heading(FILE *report)
{
    char cpu[192];
    cpu_heading(cpu, sizeof(cpu));
    time_t now = time(NULL);
    struct tm tm_now;
    char date[32] = "unknown date";
    if (localtime_r(&now, &tm_now))
        strftime(date, sizeof(date), "%Y-%m-%d", &tm_now);
    fprintf(report, "## %s\n\n", cpu);
    fprintf(report, "_%s_\n\n", date);
}

static void report_setup(FILE *report)
{
    fprintf(report, "_Benchmark revision %d._\n\n", BENCH_REVISION);
    fprintf(report, "_Profile: %s._\n\n", profile_names[profile]);
    fprintf(report, "%s\n\n", KERNEL_ASM
            ? "_Kernels: " KERNEL_BACKEND " for the branch kernels of Tests 1, 2 and 4–6; "
              "the other kernels are C._"
            : "_Kernels: C only; their branches depend on the compiler (check with "
              "check_kernels.sh)._");
    if (seed_given)
        fprintf(report, "_Seed: %" PRIu64 "._\n\n", base_seed);
    fprintf(report, "| Array size | Repetitions | Perf counters | Compiler |\n");
    fprintf(report, "|---:|---:|---|---|\n");
    fprintf(report, "| %zu elements | %u/trial | %s | %s |\n\n",
            size, reps,
            perf_available() ? "available (hardware counts)" : "unavailable (wall-clock only)",
            COMPILER_VERSION);
}

static void report_build(FILE *report)
{
    if (perf_raw_mask) {
        char raw[96];
        raw_events_list(raw, sizeof raw);
        fprintf(report, "_Raw ARM PMU events (generic events failed): %s_\n\n", raw);
    }
    if (BUILD_FLAGS[0])
        fprintf(report, "_Build flags: `%s`_\n\n", BUILD_FLAGS);
    if (BUILD_COMMIT[0])
        fprintf(report, "_Commit: `%s`_\n\n", BUILD_COMMIT);
}

static void report_protocol(FILE *report, const char *tests_list)
{
    if (trials > 1)
        fprintf(report, "_Median over %d trials per comparison or unpaired row; "
                        "rows in two comparisons pool both sets of trials (Test 2 shuffled "
                        "and Test 4 branch rows). Each trial follows one untimed training "
                        "run (Test 5: exact complete-period exposure); paired variants "
                        "alternate AB/BA. Range is the fastest–slowest trial._\n\n", trials);
    if (hard_selected)
        fprintf(report, "_All tests were run (--hard), including the hard tests 5–8._\n\n");
    else if (tests_selected)
        fprintf(report, "_Only test(s) %s were run._\n\n", tests_list);
}

static void report_affinity(FILE *report)
{
    switch (affinity_status) {
    case AFF_PINNED:
        fprintf(report, "_Pinned to CPU %d._\n\n", cpu_requested);
        break;
    case AFF_FAILED:
        fprintf(report, "_CPU affinity request for CPU %d failed: %s._\n\n",
                cpu_requested, affinity_error());
        break;
    case AFF_UNSUPPORTED:
        fprintf(report, "_CPU affinity not supported on this system (CPU %d requested)._\n\n",
                cpu_requested);
        break;
    default:
        break;
    }
}

static void write_report_header(FILE *report, const char *tests_list)
{
    report_heading(report);
    report_setup(report);
    report_build(report);
    report_protocol(report, tests_list);
    report_affinity(report);
}

/* User-mode cycles over wall time across all measured trials, when the
 * cycle counter worked.  Kernel time and preemption lower it, so it is an
 * effective rate, not the core's instantaneous clock. */
static void print_clock_summary(FILE *report)
{
    double avg_ghz = measured_ghz();
    double max_ghz = cpu_max_ghz();
    if (avg_ghz <= 0) return;
    printf("Effective user-cycle rate during measurements: %.2f GHz", avg_ghz);
    if (max_ghz > 0) printf(" (max %.2f GHz)", max_ghz);
    printf("\n\n");
    if (report)
        fprintf(report, "**Effective user-cycle rate during measurements:** %.2f GHz\n\n", avg_ghz);
}

/* An output file: its path (NULL when not requested) and stream. */
typedef struct {
    const char *path;
    FILE       *f;
} Output;

/* Opens (creating, owner-only when new) a requested output file without
 * truncating it: open() rather than fopen() (0666).  open_outputs()
 * truncates once both files are known to be usable and distinct.  Nonzero
 * after printing why it failed. */
static int open_output(Output *o)
{
    if (!o->path) return 0;
    const int fd = open(o->path, O_WRONLY | O_CREAT, 0600);
    if (fd < 0) { perror(o->path); return 1; }
    o->f = fdopen(fd, "w");
    if (o->f) return 0;
    perror("fdopen");
    close(fd);
    return 1;
}

/* Empties an open regular file (a device such as /dev/full is left as is,
 * as O_TRUNC would); 0 on success. */
static int truncate_output(const Output *o)
{
    struct stat st;
    if (!o->f) return 0;
    if (fstat(fileno(o->f), &st) == 0 && !S_ISREG(st.st_mode)) return 0;
    if (ftruncate(fileno(o->f), 0) == 0) return 0;
    perror(o->path);
    return 1;
}

/* Nonzero (after saying so) unless the outputs are known to be different
 * files. */
static int outputs_alias(const Output *report, const Output *json)
{
    if (!report->f || !json->f) return 0;
    if (same_open_file(report->f, json->f) == 0) return 0;
    fprintf(stderr, "Report and JSON export must be different files\n");
    return 1;
}

/* Opens both outputs, then truncates them.  Neither is truncated until both
 * are open and known to be different files, so a bad --json path or an
 * alias never empties an existing report. */
static int prepare_outputs(Output *report, Output *json)
{
    if (open_output(report) || open_output(json)) return 1;
    if (outputs_alias(report, json)) return 1;
    return truncate_output(report) || truncate_output(json);
}

/* prepare_outputs() for the -o report and the --json export.  0 on success;
 * 1 with both closed after printing why. */
static int open_outputs(Output *report, Output *json)
{
    if (!prepare_outputs(report, json)) return 0;
    if (report->f) fclose(report->f);
    if (json->f) fclose(json->f);
    report->f = NULL;
    json->f = NULL;
    return 1;
}

/* Closes an output file; nonzero, after saying so, if any write failed.  A
 * previous buffered write may have failed even if close succeeds. */
static int close_output(const Output *o, const char *what)
{
    int failed = ferror(o->f) != 0;
    if (fclose(o->f) != 0) failed = 1;
    if (failed) fprintf(stderr, "Error writing %s to %s\n", what, o->path);
    return failed;
}

/* begin_test() plus room in the trial log for the test's trials. */
static void start_test(int n)
{
    begin_test(n);
    reserve_trials(test_streams(n));
}

static void run_selected_tests(FILE *report)
{
/* Direct calls, so how the tests are compiled does not depend on a table. */
#define RUN_IF_SELECTED(n) \
    if (test_selected(n)) { start_test(n); run_test##n(report); }
    RUN_IF_SELECTED(1)
    RUN_IF_SELECTED(2)
    RUN_IF_SELECTED(3)
    RUN_IF_SELECTED(4)
    RUN_IF_SELECTED(5)
    RUN_IF_SELECTED(6)
    RUN_IF_SELECTED(7)
    RUN_IF_SELECTED(8)
#undef RUN_IF_SELECTED
}

/* After a result mismatch (sanity_failed), says so where the numbers are
 * read, not only on stderr, so the report is not mistaken for a valid one. */
static void emit_sanity_note(FILE *report)
{
    if (!sanity_failed) return;
    static const char msg[] =
        "ERROR: a kernel result differed from its reference (see stderr); "
        "do not use these results.";
    printf("\n  %s\n\n", msg);
    if (report) fprintf(report, "**%s**\n\n", msg);
}

/* Closes the report, if any; nonzero if writing it failed. */
static int finish_report(const Output *report)
{
    if (!report->f) return 0;
    if (close_output(report, "report")) return 1;
    printf("\nFormatted report written to %s\n", report->path);
    return 0;
}

/* Writes and closes the export, if any; nonzero if that failed. */
static int finish_export(const Output *json)
{
    if (!json->f) return 0;
    write_export(json->f);
    if (close_output(json, "JSON export")) return 1;
    printf("JSON export written to %s\n", json->path);
    return 0;
}

int main(int argc, char **argv)
{
    const int rc = parse_args(argc, argv);
    if (rc != OPT_NEXT) return rc;

    Output report = { report_path, NULL };
    Output json = { json_path, NULL };
    if (open_outputs(&report, &json)) return 1;

    apply_affinity();
    perf_init();

    char tests_list[32];
    selected_tests_list(tests_list, sizeof(tests_list));
    print_banner(tests_list);
    if (report.f)
        write_report_header(report.f, tests_list);

    run_selected_tests(report.f);

    print_clock_summary(report.f);
    emit_sanity_note(report.f);

    printf("See README.md for how to interpret these results.\n");

    const int report_failed = finish_report(&report);
    const int export_failed = finish_export(&json);

    perf_close();

    return sanity_failed || report_failed || export_failed ? 1 : 0;
}
