/* src/main.c — Banner, report header, output files, test selection and main().
 * One part of branch_bench.c, which includes every src/ file in a fixed
 * order as a single translation unit; never compiled on its own. */

/* Comma-separated list of the selected tests, e.g. "1, 3". */
static void selected_tests_list(char *buf, size_t bufsz)
{
    size_t len = 0;
    buf[0] = '\0';
    for (int n = 1; n <= NUM_TESTS; n++) {
        if (!test_selected(n) || len >= bufsz) continue;
        int written = snprintf(buf + len, bufsz - len, "%s%d", len ? ", " : "", n);
        if (written < 0) break;
        len += (size_t)written;
    }
}

/* Counters that opened as raw events, e.g. "branches (0x12), cycles (0x11)". */
static void raw_events_list(char *buf, size_t bufsz)
{
    size_t len = 0;
    buf[0] = '\0';
    for (int c = 0; c < CTR_COUNT; c++) {
        if (!((perf_raw_mask >> c) & 1u) || len >= bufsz) continue;
        int written = snprintf(buf + len, bufsz - len, "%s%s (0x%" PRIx64 ")",
                               len ? ", " : "", counter_descs[c].console_label,
                               counter_descs[c].arm_raw);
        if (written < 0) break;
        len += (size_t)written;
    }
}

static void print_banner(const char *tests_list)
{
    printf("══════════════════════════════════════════════════════════════\n");
    printf("  CPU Branch Prediction Benchmark\n");
    printf("  Array size:      %10zu elements\n", size);
    printf("  Repetitions:     %10u per trial\n", reps);
    printf("  Revision:        %10d\n", BENCH_REVISION);
    printf("  Profile:         %s\n", profile_names[profile]);
    if (seed_given)
        printf("  Seed:            %20" PRIu64 "\n", base_seed);
    if (trials > 1)
        printf("  Trials:          %10d per comparison or unpaired row (pooled median; AB/BA)\n"
               "  Training:        1 untimed run per trial; Test 5: exact complete-period exposure\n", trials);
    if (hard_selected)
        printf("  Tests:           %10s (all, with --hard)\n", tests_list);
    else if (tests_selected)
        printf("  Tests:           %10s (selected with -t)\n", tests_list);
    if (affinity_status == AFF_PINNED)
        printf("  CPU affinity:    pinned to CPU %d\n", cpu_requested);
    else if (affinity_status == AFF_FAILED)
        printf("  CPU affinity:    FAILED to pin to CPU %d (%s)\n", cpu_requested,
               affinity_error());
    else if (affinity_status == AFF_UNSUPPORTED)
        printf("  CPU affinity:    not supported on this system (CPU %d requested)\n",
               cpu_requested);
    printf("  Perf counters:   %s\n",
           perf_available() ? "AVAILABLE (hardware branch-miss counts shown)"
                            : "unavailable — showing wall-clock timing only");
    if (perf_raw_mask) {
        char raw[96];
        raw_events_list(raw, sizeof raw);
        printf("  Raw PMU events:  %s (generic events failed)\n", raw);
    }
    printf("  Compiler:        %s\n", COMPILER_VERSION);
    printf("  Kernels:         %s\n", KERNEL_ASM
           ? KERNEL_BACKEND " (the branch kernels of Tests 1, 2 and 4–6)"
           : "C only (branches depend on the compiler)");
    if (BUILD_FLAGS[0])
        printf("  Build flags:     %s\n", BUILD_FLAGS);
    if (BUILD_COMMIT[0])
        printf("  Commit:          %s\n", BUILD_COMMIT);
    printf("══════════════════════════════════════════════════════════════\n\n");
}

static void write_report_header(FILE *report, const char *tests_list)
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
    if (perf_raw_mask) {
        char raw[96];
        raw_events_list(raw, sizeof raw);
        fprintf(report, "_Raw ARM PMU events (generic events failed): %s_\n\n", raw);
    }
    if (BUILD_FLAGS[0])
        fprintf(report, "_Build flags: `%s`_\n\n", BUILD_FLAGS);
    if (BUILD_COMMIT[0])
        fprintf(report, "_Commit: `%s`_\n\n", BUILD_COMMIT);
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
    if (affinity_status == AFF_PINNED)
        fprintf(report, "_Pinned to CPU %d._\n\n", cpu_requested);
    else if (affinity_status == AFF_FAILED)
        fprintf(report, "_CPU affinity request for CPU %d failed: %s._\n\n",
                cpu_requested, affinity_error());
    else if (affinity_status == AFF_UNSUPPORTED)
        fprintf(report, "_CPU affinity not supported on this system (CPU %d requested)._\n\n",
                cpu_requested);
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

/* Opens (creating, owner-only when new) an output file without truncating
 * it: open() rather than fopen() (0666).  open_outputs() truncates once
 * both files are known to be usable and distinct.  NULL after printing why. */
static FILE *open_output(const char *path)
{
    int fd = open(path, O_WRONLY | O_CREAT, 0600);
    if (fd < 0) { perror(path); return NULL; }
    FILE *f = fdopen(fd, "w");
    if (!f) { perror("fdopen"); close(fd); }
    return f;
}

/* Empties a regular file (a device such as /dev/full is left as is, as
 * O_TRUNC would); 0 on success. */
static int truncate_output(FILE *f, const char *path)
{
    struct stat st;
    if (fstat(fileno(f), &st) == 0 && !S_ISREG(st.st_mode)) return 0;
    if (ftruncate(fileno(f), 0) == 0) return 0;
    perror(path);
    return 1;
}

/* Opens the -o report and the --json export (NULL where not requested).
 * Neither is truncated until both are open and known to be different
 * files, so a bad --json path or an alias never empties an existing
 * report.  0 on success; 1 with both closed after printing why. */
static int open_outputs(const char *out_path, FILE **report, FILE **json)
{
    *report = NULL;
    *json = NULL;
    if (out_path) {
        *report = open_output(out_path);
        if (!*report) return 1;
    }
    int failed = 0;
    if (json_path) {
        *json = open_output(json_path);
        failed = *json == NULL;
    }
    if (!failed && *report && *json && same_open_file(*report, *json) != 0) {
        fprintf(stderr, "Report and JSON export must be different files\n");
        failed = 1;
    }
    if (!failed && *report) failed = truncate_output(*report, out_path);
    if (!failed && *json) failed = truncate_output(*json, json_path);
    if (!failed) return 0;
    if (*report) fclose(*report);
    if (*json) fclose(*json);
    *report = NULL;
    *json = NULL;
    return 1;
}

/* Closes an output file; nonzero if any write failed.  A previous buffered
 * write may have failed even if close succeeds. */
static int close_output(FILE *f)
{
    int failed = ferror(f) != 0;
    if (fclose(f) != 0) failed = 1;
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
    if (test_selected(1)) { start_test(1); run_test1(report); }
    if (test_selected(2)) { start_test(2); run_test2(report); }
    if (test_selected(3)) { start_test(3); run_test3(report); }
    if (test_selected(4)) { start_test(4); run_test4(report); }
    if (test_selected(5)) { start_test(5); run_test5(report); }
    if (test_selected(6)) { start_test(6); run_test6(report); }
    if (test_selected(7)) { start_test(7); run_test7(report); }
    if (test_selected(8)) { start_test(8); run_test8(report); }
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

/* Closes the report, then writes and closes the export.  Nonzero if either
 * failed. */
static int finish_outputs(FILE *report, const char *out_path, FILE *json)
{
    int failed = 0;
    if (report) {
        if (close_output(report)) {
            fprintf(stderr, "Error writing report to %s\n", out_path);
            failed = 1;
        } else {
            printf("\nFormatted report written to %s\n", out_path);
        }
    }
    if (json) {
        write_export(json);
        if (close_output(json)) {
            fprintf(stderr, "Error writing JSON export to %s\n", json_path);
            failed = 1;
        } else {
            printf("JSON export written to %s\n", json_path);
        }
    }
    return failed;
}

int main(int argc, char **argv)
{
    const char *out_path = NULL;
    int rc = parse_args(argc, argv, &out_path);
    if (rc >= 0) return rc;

    FILE *report;
    FILE *json;
    if (open_outputs(out_path, &report, &json)) return 1;

    apply_affinity();
    perf_init();

    char tests_list[32];
    selected_tests_list(tests_list, sizeof(tests_list));
    print_banner(tests_list);
    if (report)
        write_report_header(report, tests_list);

    run_selected_tests(report);

    print_clock_summary(report);
    emit_sanity_note(report);

    printf("See README.md for how to interpret these results.\n");

    const int output_failed = finish_outputs(report, out_path, json);

    perf_close();

    return sanity_failed || output_failed ? 1 : 0;
}
