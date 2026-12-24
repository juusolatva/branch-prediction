/* src/export.c — JSON Lines export (--json).
 * One part of branch_bench.c, which includes every src/ file in a fixed
 * order as a single translation unit; never compiled on its own. */

/* ─────────────────────────────────────────────────────────────────────────
 * JSON Lines export (--json), schema 2
 *
 * One object per line: a meta record, then the kernel, variant, trial and
 * pair records.  Written after all tests from the measurement log, so every
 * summary in it (and in the report) can be rebuilt from its trials;
 * .github/scripts/check_export.py does exactly that.  u64 values are bare
 * integers, doubles use %.17g, and anything absent is null.
 * ───────────────────────────────────────────────────────────────────────── */
#define JSON_SCHEMA 2

/* What each kernel's code is declared to contain.  check_kernels.sh
 * --counts measures the same fields from the binary; -1 is "not declared".
 * taken_when says when the data branch jumps relative to its source
 * condition ("false": it skips the update), as written in the asm; NULL
 * for C kernels (the compiler decides) and for kernels without a single
 * data branch.  No function pointers here: taking a
 * kernel's address can change how GCC compiles and places the kernels.
 * Entry addresses therefore come from the binary (check_kernels.sh), and
 * the export's "entry" is null. */
typedef struct {
    const char *id;
    int         revision;
    const char *backend;
    const char *unit;
    int         data_branches;
    int         indirect_calls;
    int         inner_loop_branches;
    const char *taken_when;
    const char *tests;
} KernelDesc;

#define KERNEL(fn, rev, backend) #fn, rev, backend
/* A kernel's revision by backend: the asm kernels' loops were aligned in
 * benchmark revision 7, which left their C fallbacks unchanged. */
#define ASM_REV(asm_rev, c_rev) (KERNEL_ASM ? (asm_rev) : (c_rev))
static const KernelDesc kernel_descs[] = {
    { KERNEL(sum_threshold, ASM_REV(3, 2), KERNEL_BACKEND), "elem",  1, 0, 2, ASM_TAKEN_WHEN, "1,4" },
    { KERNEL(sum_branchless, 2, "c"),             "elem",  0, 0, 1, NULL,           "4"   },
    { KERNEL(count_decisions, ASM_REV(3, 2), KERNEL_BACKEND), "elem",  1, 0, 2, ASM_TAKEN_WHEN, "2"   },
    { KERNEL(pattern_sites_1, ASM_REV(2, 1), KERNEL_BACKEND), "branch", 1, 0, 2, ASM_TAKEN_WHEN, "5"  },
#if KERNEL_ASM
    { KERNEL(pattern_sites_4, 2, KERNEL_BACKEND),   "branch", 4,   0, 5,   ASM_TAKEN_WHEN, "5" },
    { KERNEL(pattern_sites_16, 2, KERNEL_BACKEND),  "branch", 16,  0, 17,  ASM_TAKEN_WHEN, "5" },
    { KERNEL(pattern_sites_64, 2, KERNEL_BACKEND),  "branch", 64,  0, 65,  ASM_TAKEN_WHEN, "5" },
    { KERNEL(pattern_sites_256, 2, KERNEL_BACKEND), "branch", 256, 0, 257, ASM_TAKEN_WHEN, "5" },
    { KERNEL(pattern_sites_512, 2, KERNEL_BACKEND), "branch", 512, 0, 513, ASM_TAKEN_WHEN, "5" },
#endif
    { KERNEL(dispatch_indexed, 1, "c"),           "call",  0, 1, 2, NULL,           "3"   },
    { KERNEL(loop_exit, ASM_REV(2, 1), KERNEL_BACKEND), "iter",  0, 0, 1, NULL,           "6"   },
    { KERNEL(loop_exit_body2, ASM_REV(2, 1), KERNEL_BACKEND), "iter",  0, 0, 1, NULL,           "6"   },
    /* Calls generated code (Tests 7 and 8); its sites are checked by the emitter's
     * validator and check_layout.py, not by check_kernels.sh. */
    { KERNEL(layout_chain, 1, LAYOUT_BACKEND),    "site",  -1, -1, -1, NULL,        "7,8" },
};
#undef KERNEL
#undef ASM_REV

/* Writes s as a JSON string, escaping quotes, backslashes and control
 * bytes; other bytes (UTF-8) pass through. */
static void json_string(FILE *f, const char *s)
{
    fputc('"', f);
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        if (*p == '"' || *p == '\\') fprintf(f, "\\%c", *p);
        else if (*p == '\n') fputs("\\n", f);
        else if (*p == '\t') fputs("\\t", f);
        else if (*p < 0x20) fprintf(f, "\\u%04x", *p);
        else fputc(*p, f);
    }
    fputc('"', f);
}

static void json_string_or_null(FILE *f, const char *s)
{
    if (s && *s) json_string(f, s);
    else fputs("null", f);
}

/* The manifest wrapper supplies lowercase SHA-256 digests.  Reject other
 * environment values and serialize numeric hex digits rather than arbitrary
 * environment text. */
static void json_digest_env(FILE *f, const char *name)
{
    const char *s = getenv(name);
    const size_t len = s ? strlen(s) : 0;
    if (len != 64 || strspn(s, "0123456789abcdef") != len) {
        fputs("null", f);
        return;
    }
    fputc('"', f);
    for (unsigned i = 0; i < 64; i++) {
        const unsigned digit = (unsigned)(s[i] <= '9' ? s[i] - '0' : s[i] - 'a' + 10);
        fprintf(f, "%x", digit);
    }
    fputc('"', f);
}

/* A double, or null where JSON has no number (inf, nan) or none applies. */
static void json_double(FILE *f, int has, double v)
{
    if (has && isfinite(v)) fprintf(f, "%.17g", v);
    else fputs("null", f);
}

static void json_int(FILE *f, int has, long long v)
{
    if (has) fprintf(f, "%lld", v);
    else fputs("null", f);
}

/* 1 if two open files are the same file (equal paths, hard links, "a" vs
 * "./a"), 0 if not, -1 if either cannot be examined. */
static int same_open_file(FILE *a, FILE *b)
{
    struct stat sa;
    struct stat sb;
    if (fstat(fileno(a), &sa) != 0 || fstat(fileno(b), &sb) != 0) return -1;
    return sa.st_dev == sb.st_dev && sa.st_ino == sb.st_ino;
}

/* First line of a text file, without its newline; 0 if unreadable or empty. */
static int sysfs_line(const char *path, char *buf, size_t n)
{
    char line[256];
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    const int ok = fgets(line, sizeof line, f) != NULL;
    fclose(f);
    if (!ok) return 0;
    const int len = (int)strcspn(line, "\r\n");
    snprintf(buf, n, "%.*s", len, line);
    return len > 0;
}

#ifdef __linux__
/* The value of a /proc/cpuinfo line whose key is exactly `key`, else NULL. */
static const char *cpuinfo_line_value(const char *line, const char *key)
{
    const size_t klen = strlen(key);
    if (strncmp(line, key, klen) != 0) return NULL;
    const char *colon = line + klen + strspn(line + klen, " \t");
    if (*colon != ':') return NULL;
    return colon + 1 + strspn(colon + 1, " \t");
}
#endif

/* Value of the first /proc/cpuinfo line whose key is exactly `key` and
 * whose value is not empty; 0 without one. */
static int cpuinfo_value(const char *key, char *buf, size_t n)
{
    int found = 0;
#ifdef __linux__
    FILE *f = fopen("/proc/cpuinfo", "r");
    if (!f) return 0;
    char line[4096];   /* x86 flags lines pass 1 KB on recent CPUs */
    while (!found && fgets(line, sizeof line, f)) {
        const char *v = cpuinfo_line_value(line, key);
        const int len = v ? (int)strcspn(v, "\r\n") : 0;
        if (len) snprintf(buf, n, "%.*s", len, v);
        found = len > 0;
    }
    fclose(f);
#else
    (void)key; (void)buf; (void)n;
#endif
    return found;
}

/* 1 or 0 if /proc/cpuinfo's flags list has `flag`, -1 without a flags line.
 * ARM has no flags line, and its Features line never lists "hypervisor", so
 * reading Features there would turn "unknown" (-1, null in the export) into
 * a false "not virtualized". */
static int cpuinfo_has_flag(const char *flag)
{
    char flags[4096];
    if (!cpuinfo_value("flags", flags, sizeof flags)) return -1;
    const size_t len = strlen(flag);
    const char *p = flags + strspn(flags, " ");
    while (*p) {
        const size_t word = strcspn(p, " ");
        if (word == len && strncmp(p, flag, len) == 0) return 1;
        p += word;
        p += strspn(p, " ");
    }
    return 0;
}

static void write_counters_meta(FILE *f)
{
    fputs(",\"counters\":[", f);
    for (int c = 0; c < CTR_COUNT; c++) {
        const int open = (int)((perf_mask() >> c) & 1u);
        const int raw  = (int)((perf_raw_mask >> c) & 1u);
        const CounterDesc *d = &counter_descs[c];
        fprintf(f, "%s{\"name\":", c ? "," : "");
        json_string(f, d->console_label);
        const char *type = raw ? "raw" : "hardware";
        fprintf(f, ",\"open\":%s,\"type\":", open ? "true" : "false");
        json_string_or_null(f, open ? type : NULL);
        fputs(",\"config\":", f);
        json_int(f, open, (long long)(raw ? d->arm_raw : d->generic));
        fputs(",\"semantics\":", f);
        json_string_or_null(f, open ? semantics_name(counter_semantics(c, raw, host_arch())) : NULL);
        fputs(",\"exclude_kernel\":true,\"exclude_hv\":true}", f);
    }
    fputs("]", f);
}

static void write_test_seeds(FILE *f)
{
    const char *sep = "";
    fputs(",\"test_seeds\":{", f);
    for (int n = 1; n <= NUM_TESTS; n++) {
        if (!test_selected(n)) continue;
        fprintf(f, "%s\"%d\":%" PRIu64, sep, n, test_seed(n, 0, 0));
        sep = ",";
    }
    fputs("}", f);
}

static void write_test_list(FILE *f)
{
    const char *sep = "";
    fputs(",\"tests\":[", f);
    for (int n = 1; n <= NUM_TESTS; n++) {
        if (!test_selected(n)) continue;
        fprintf(f, "%s%d", sep, n);
        sep = ",";
    }
    fputs("]", f);
}

static void write_affinity_meta(FILE *f)
{
    static const char *const status[] = { "not_requested", "pinned", "failed", "unsupported" };
    fputs(",\"affinity\":{\"requested\":", f);
    json_int(f, cpu_requested >= 0, cpu_requested);
    fprintf(f, ",\"status\":\"%s\",\"error\":", status[affinity_status]);
    json_string_or_null(f, affinity_status == AFF_FAILED ? affinity_error() : NULL);
    fputs("}", f);
}

/* ,"key":"<first line of /sys/devices/system/cpu/cpu<cpu>/<leaf>>" or null. */
static void json_cpu_sysfs(FILE *f, const char *key, int cpu, const char *leaf)
{
    char path[128];
    char buf[256];
    snprintf(path, sizeof path, "/sys/devices/system/cpu/cpu%d/%s", cpu, leaf);
    fprintf(f, ",\"%s\":", key);
    json_string_or_null(f, sysfs_line(path, buf, sizeof buf) ? buf : NULL);
}

/* SMT siblings and governor of metadata_cpu (the pinned CPU, else CPU 0);
 * the hypervisor flag from /proc/cpuinfo's first flags line; max_ghz and
 * the effective rate are machine- and run-wide. */
static void write_system_meta(FILE *f)
{
    const int cpu = affinity_status == AFF_PINNED ? cpu_requested : 0;
    fprintf(f, ",\"metadata_cpu\":%d,\"hypervisor\":", cpu);
    const int hv = cpuinfo_has_flag("hypervisor");
    if (hv < 0) fputs("null", f);
    else fputs(hv ? "true" : "false", f);
    json_cpu_sysfs(f, "smt_siblings", cpu, "topology/thread_siblings_list");
    json_cpu_sysfs(f, "governor", cpu, "cpufreq/scaling_governor");
    const double max_ghz = cpu_max_ghz();
    const double eff_ghz = measured_ghz();
    fputs(",\"max_ghz\":", f);
    json_double(f, max_ghz > 0, max_ghz);
    fputs(",\"effective_user_cycle_ghz\":", f);
    json_double(f, eff_ghz > 0, eff_ghz);
}

static void write_meta(FILE *f)
{
    char cpu[192];
    char microcode[64];
    char kernel[160];
    struct utsname u;
    const int have_uname = uname(&u) == 0;
    get_cpu_model(cpu, sizeof cpu);
    if (have_uname) snprintf(kernel, sizeof kernel, "%s %s", u.sysname, u.release);
    fprintf(f, "{\"type\":\"meta\",\"schema\":%d,\"revision\":%d,\"cpu\":", JSON_SCHEMA, BENCH_REVISION);
    json_string(f, cpu);
    fputs(",\"microcode\":", f);
    json_string_or_null(f, cpuinfo_value("microcode", microcode, sizeof microcode) ? microcode : NULL);
    fputs(",\"arch\":", f);
    json_string_or_null(f, have_uname ? u.machine : NULL);
    fputs(",\"kernel\":", f);
    json_string_or_null(f, have_uname ? kernel : NULL);
    fputs(",\"compiler\":", f);
    json_string(f, COMPILER_VERSION);
    fputs(",\"kernel_backend\":", f);
    json_string(f, KERNEL_BACKEND);
    fprintf(f, ",\"results_ok\":%s", sanity_failed ? "false" : "true");
    fputs(",\"binary_sha256\":", f);
    json_digest_env(f, "BRANCH_BENCH_BINARY_SHA256");
    fputs(",\"code_manifest_sha256\":", f);
    json_digest_env(f, "BRANCH_BENCH_MANIFEST_SHA256");
    fputs(",\"build_flags\":", f);
    json_string_or_null(f, BUILD_FLAGS);
    fputs(",\"commit\":", f);
    json_string_or_null(f, BUILD_COMMIT);
    fprintf(f, ",\"alignment_policy\":\"%s\",\"seed\":%" PRIu64,
            strstr(BUILD_FLAGS, "mbranches-within-32B-boundaries") ? "jcc-32B" : "undeclared",
            base_seed);
    fputs(",\"site_stats_version\":1,\"prng\":\"xorshift64-13-7-17/splitmix64-v1\","
          "\"profile_revision\":4", f);
    fprintf(f, ",\"replica_spread_limit\":%.2f,\"replica_range_limit\":%.2f",
            REPLICA_SPREAD_LIMIT, REPLICA_RANGE_LIMIT);
    fprintf(f, ",\"t5_min_execs\":%" PRIu64 ",\"t5_point_budget\":%" PRIu64,
            t5_profiles[profile].min_execs, t5_profiles[profile].budget);
    write_test_seeds(f);
    write_test_list(f);
    fprintf(f, ",\"profile\":\"%s\"", profile_names[profile]);
    fprintf(f, ",\"size\":%zu,\"reps\":%u,\"trials\":%d,\"training_runs\":%d,"
               "\"schedule\":\"AB/BA\"", size, reps, trial_count(), TRAIN_RUNS);
    write_affinity_meta(f);
    write_system_meta(f);
    write_counters_meta(f);
    fputs("}\n", f);
}

static void write_kernels(FILE *f)
{
    for (size_t i = 0; i < sizeof kernel_descs / sizeof kernel_descs[0]; i++) {
        const KernelDesc *k = &kernel_descs[i];
        fputs("{\"type\":\"kernel\",\"id\":", f);
        json_string(f, k->id);
        fprintf(f, ",\"revision\":%d,\"backend\":", k->revision);
        json_string(f, k->backend);
        fputs(",\"entry\":null,\"unit\":", f);
        json_string(f, k->unit);
        fputs(",\"data_branches\":", f);
        json_int(f, k->data_branches >= 0, k->data_branches);
        fputs(",\"indirect_calls\":", f);
        json_int(f, k->indirect_calls >= 0, k->indirect_calls);
        fputs(",\"inner_loop_branches\":", f);
        json_int(f, k->inner_loop_branches >= 0, k->inner_loop_branches);
        fputs(",\"taken_when\":", f);
        json_string_or_null(f, k->taken_when);
        fputs(",\"tests\":", f);
        json_string(f, k->tests);
        fputs("}\n", f);
    }
}

/* Kernel name of a variant: its first trial's call text up to "(". */
static void variant_kernel(int test, int variant, char *buf, size_t n)
{
    buf[0] = '\0';
    for (int i = 0; i < trial_log_len; i++) {
        if (trial_log[i].test != test || trial_log[i].variant != variant) continue;
        snprintf(buf, n, "%.*s", (int)strcspn(trial_log[i].call, "("), trial_log[i].call);
        return;
    }
}

/* Copies s into out (at most cap - 1 bytes) with runs of spaces collapsed,
 * as fputs_collapsed() writes labels to the Markdown report. */
static void collapse_spaces(const char *s, char *out, size_t cap)
{
    size_t n = 0;
    const char *p = s;
    while (*p && n + 1 < cap) {
        if (!(p[0] == ' ' && p[1] == ' ')) out[n++] = *p;
        p++;
    }
    out[n] = '\0';
}

/* A variant's parameters as a JSON object, or null without any. */
static void write_params(FILE *f, const VariantInfo *v)
{
    if (!v->n_params) {
        fputs("null", f);
        return;
    }
    fputc('{', f);
    for (int i = 0; i < v->n_params; i++) {
        if (i) fputc(',', f);
        json_string(f, v->param_key[i]);
        fprintf(f, ":%" PRIu64, v->param_val[i]);
    }
    fputc('}', f);
}

/* Test 5's stream statistics in site order, or null without any. */
static void write_site_stats(FILE *f, const VariantInfo *v)
{
    if (!v->n_sites) {
        fputs("null", f);
        return;
    }
    fputc('[', f);
    for (unsigned site = 0; site < v->n_sites; site++)
        fprintf(f, "%s{\"ones\":%u,\"period\":%u}", site ? "," : "",
                v->site_ones[site], v->site_period[site]);
    fputc(']', f);
}

static void write_variant(FILE *f, const VariantInfo *v)
{
    if (!v->label) {   /* input logged, but no row was emitted */
        fprintf(stderr, "Internal error: test %d variant %d has an input but no row\n",
                v->test, v->variant);
        exit(1);
    }
    char label[128];
    char kernel[64];
    collapse_spaces(v->label, label, sizeof label);
    variant_kernel(v->test, v->variant, kernel, sizeof kernel);
    fprintf(f, "{\"type\":\"variant\",\"test\":%d,\"variant\":%d,\"label\":", v->test, v->variant);
    json_string(f, label);
    fputs(",\"kernel\":", f);
    json_string_or_null(f, kernel);
    fprintf(f, ",\"work\":%" PRIu64 ",\"unit\":", v->work.count);
    json_string(f, v->work.unit);
    fputs(",\"pass_items\":", f);
    json_int(f, v->has_input, (long long)v->input.pass_items);
    fputs(",\"cond_true\":", f);
    json_int(f, v->input.has_cond, (long long)v->input.cond_true);
    fputs(",\"input_hash\":", f);
    if (v->has_input) fprintf(f, "%" PRIu64, v->input.hash);
    else fputs("null", f);
    fputs(",\"params\":", f);
    write_params(f, v);
    fputs(",\"site_stats\":", f);
    write_site_stats(f, v);
    fputs("}\n", f);
}

static void write_variants(FILE *f)
{
    for (size_t i = 0; i < variant_count; i++) write_variant(f, &variant_info[i]);
}

/* {"branches":…,"misses":…,"cycles":…} from a trial's counts or raw counts. */
static void write_counts(FILE *f, const Result *r, const u64 *v)
{
    fputc('{', f);
    for (int c = 0; c < CTR_COUNT; c++) {
        fprintf(f, "%s\"%s\":", c ? "," : "", counter_descs[c].console_label);
        if (result_has(r, c)) fprintf(f, "%" PRIu64, v[c]);
        else fputs("null", f);
    }
    fputc('}', f);
}

static void write_trials(FILE *f)
{
    for (int i = 0; i < trial_log_len; i++) {
        const TrialRecord *t = &trial_log[i];
        fprintf(f, "{\"type\":\"trial\",\"test\":%d,\"variant\":%d,\"pair\":", t->test, t->variant);
        json_int(f, t->pair >= 0, t->pair);
        fprintf(f, ",\"seq\":%d,\"trial\":%d,\"train_runs\":", t->seq, t->trial);
        json_int(f, !t->has_exposure, TRAIN_RUNS);   /* Test 5 trains by exposure */
        fprintf(f, ",\"time_ms\":%.17g,"
                   "\"result\":%" PRIu64 ",\"perf_status\":\"%s\",\"enabled_ns\":%" PRIu64
                   ",\"running_ns\":%" PRIu64 ",\"counts\":",
                t->r.time_ms, t->r.result,
                perf_status_name(t->r.perf_status), t->r.enabled_ns, t->r.running_ns);
        write_counts(f, &t->r, t->r.counts);
        fputs(",\"raw_counts\":", f);
        write_counts(f, &t->r, t->r.raw_counts);
        fputs(",\"exposure_before\":", f);
        if (t->has_exposure) fprintf(f, "%" PRIu64, t->exposure_before);
        else fputs("null", f);
        fputs("}\n", f);
    }
}

static void write_pairs(FILE *f)
{
    static const char *const cost_status[] = { "unavailable", "inconclusive", "resolved" };
    for (int p = 0; p < pair_count; p++) {
        const PairInfo *pi = &pair_info[p];
        const PairStats s = pair_stats(p);
        double cost = 0;
        const int status = pair_cost(&s, &cost);
        fprintf(f, "{\"type\":\"pair\",\"test\":%d,\"pair\":%d,\"a\":%d,\"b\":%d,"
                   "\"pairs\":%d,\"valid\":%d,\"time_ms_a\":%.17g,\"time_ms_b\":%.17g,"
                   "\"slowdown\":", pi->test, p, pi->a, pi->b, s.pairs, s.valid, s.ms_a, s.ms_b);
        json_double(f, 1, s.ms_b / s.ms_a);
        fputs(",\"delta\":{", f);
        for (int c = 0; c < CTR_COUNT; c++) {
            fprintf(f, "%s\"%s\":", c ? "," : "", counter_descs[c].console_label);
            json_double(f, (int)((s.open_mask >> c) & 1u), s.delta[c]);
        }
        fputs("},\"effective_cost\":", f);
        json_double(f, status > 0, cost);
        fprintf(f, ",\"cost_status\":\"%s\",\"ratio_label\":", cost_status[status + 1]);
        json_string_or_null(f, pi->ratio_label);
        fprintf(f, ",\"cost_shown\":%s}\n", pi->cost_shown ? "true" : "false");
    }
}

/* One record per selected test: its number, id, revision and title. */
static void write_tests(FILE *f)
{
    for (int n = 1; n <= NUM_TESTS; n++) {
        if (!test_selected(n)) continue;
        const TestDesc *d = &test_descs[n - 1];
        fprintf(f, "{\"type\":\"test\",\"test\":%d,\"id\":", n);
        json_string(f, d->id);
        fprintf(f, ",\"revision\":%d,\"title\":", d->revision);
        json_string(f, d->title);
        fputs("}\n", f);
    }
}

static void write_export(FILE *f)
{
    write_meta(f);
    write_tests(f);
    write_kernels(f);
    write_variants(f);
    write_trials(f);
    write_pairs(f);
}
