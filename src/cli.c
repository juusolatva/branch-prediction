/* src/cli.c — Command-line options.
 * One part of branch_bench.c, which includes every src/ file in a fixed
 * order as a single translation unit; never compiled on its own. */

/* ─────────────────────────────────────────────────────────────────────────
 * main
 * ───────────────────────────────────────────────────────────────────────── */
static int is_opt(const char *arg, const char *short_name, const char *long_name)
{
    return (short_name && strcmp(arg, short_name) == 0) || strcmp(arg, long_name) == 0;
}

/* Returns the value following option `arg`, or NULL (after printing an
 * error) if the command line ends first. */
static const char *option_value(int argc, char **argv, int *i,
                                const char *arg, const char *what)
{
    if (*i >= argc) {
        fprintf(stderr, "Missing %s after %s (try --help)\n", what, arg);
        return NULL;
    }
    return argv[(*i)++];
}

/* Parses a whole number in [lo, hi] with an optional K or M suffix
 * (×1024, ×1024²).  Prints an error and returns 0 if invalid. */
static int parse_count(const char *s, const char *what,
                       unsigned long lo, unsigned long hi, unsigned long *out)
{
    const char *rest = s;               /* first character after the number */
    unsigned long v = 0;
    unsigned long mult = 1;
    const int has_digits = (*s >= '0' && *s <= '9');  /* strtoul would accept "-1" */
    if (has_digits) {
        char *end;
        v = strtoul(s, &end, 10);
        rest = end;
    }
    if (*rest == 'K' || *rest == 'k') {
        mult = 1UL << 10;
        rest++;
    } else if (*rest == 'M' || *rest == 'm') {
        mult = 1UL << 20;
        rest++;
    }
    if (!has_digits || *rest != '\0' || v > hi / mult || v * mult < lo) {
        fprintf(stderr, "Invalid %s: %s (must be %lu–%lu)\n", what, s, lo, hi);
        return 0;
    }
    *out = v * mult;
    return 1;
}

/* Parses a 64-bit seed: decimal, or hex after "0x".  A leading zero is
 * still decimal (strtoull's base 0 would read "010" as octal 8).  Prints an
 * error and returns 0 if invalid. */
static int parse_seed(const char *s, u64 *out)
{
    const int hex = s[0] == '0' && (s[1] == 'x' || s[1] == 'X');
    const char *digits = hex ? s + 2 : s;
    const char *allowed = hex ? "0123456789abcdefABCDEF" : "0123456789";
    const size_t len = strlen(digits);
    errno = 0;
    const unsigned long long v = strtoull(digits, NULL, hex ? 16 : 10);
    if (!len || strspn(digits, allowed) != len || errno == ERANGE) {
        fprintf(stderr, "Invalid seed: %s (must be 0–18446744073709551615, decimal or 0x hex)\n", s);
        return 0;
    }
    *out = (u64)v;
    return 1;
}

static void print_usage(const char *prog)
{
    printf("Usage: %s [options]\n"
           "  -o, --output <file>  write a formatted Markdown report there\n"
           "                       (in addition to the normal console output)\n"
           "  -n, --trials <N>     N trials per comparison or unpaired row (1–%d)\n"
           "                       pool rows across comparisons; show median (default: 1)\n"
           "                       train once before each trial; Test 5 instead trains\n"
           "                       exact complete-period exposure\n"
           "  -t, --test <N>       run only test N (1–%d); repeat to run several\n"
           "                       (default: tests 1–4; tests 5–8 run only when selected)\n"
           "      --hard           run all tests, including the hard tests 5–8\n"
           "      --size <N>       elements per array (tests 1/2/4) and calls per\n"
           "                       trial (test 3); K/M suffixes allowed\n"
           "                       (default: %u = 4M, max: %lu = 1024M); tests 5–8\n"
           "                       take their sizes from --profile\n"
           "      --reps <N>       passes over the array per trial, tests 1/2/4\n"
           "                       (default: %u, max: %lu)\n"
           "      --profile <P>    quick, standard or research: the grids of tests 5–8\n"
           "                       (default: standard)\n"
           "      --json <file>    write every trial and summary as JSON Lines (schema 2)\n"
           "      --cpu <N>        pin the benchmark to CPU N (0–1023) before measuring\n"
           "      --seed <N>       base seed for all test inputs (default: 16045690984503054900)\n"
           "  -h, --help           show this help\n",
           prog, MAX_TRIALS, NUM_TESTS, DEFAULT_SIZE, MAX_SIZE, DEFAULT_REPS, MAX_REPS);
}

/* option_value() followed by parse_count(), for options taking a number. */
static int option_number(int argc, char **argv, int *i, const char *what,
                         unsigned long lo, unsigned long hi, unsigned long *out)
{
    const char *val = option_value(argc, argv, i, argv[*i - 1], what);
    return val && parse_count(val, what, lo, hi, out);
}

static int apply_run_option(int argc, char **argv, int *i, const char *arg);

/* Applies the option at argv[*i], advancing *i past it and its value.
 * Returns -1 to go on, or the exit code to stop with (0 after --help,
 * 1 on an invalid option). */
static int apply_option(int argc, char **argv, int *i, const char **out_path)
{
    const char *arg = argv[(*i)++];
    unsigned long v;
    if (is_opt(arg, "-h", "--help")) {
        print_usage(argv[0]);
        return 0;
    }
    if (is_opt(arg, "-o", "--output")) {
        *out_path = option_value(argc, argv, i, arg, "file name");
        return *out_path ? -1 : 1;
    }
    if (is_opt(arg, "-n", "--trials")) {
        if (!option_number(argc, argv, i, "trial count", 1, MAX_TRIALS, &v)) return 1;
        trials = (int)v;
        return -1;
    }
    if (is_opt(arg, "-t", "--test")) {
        if (!option_number(argc, argv, i, "test number", 1, NUM_TESTS, &v)) return 1;
        tests_selected |= 1u << (v - 1);
        return -1;
    }
    if (is_opt(arg, NULL, "--hard")) {
        tests_selected |= HARD_TESTS;
        hard_selected = 1;
        return -1;
    }
    if (is_opt(arg, NULL, "--size")) {
        if (!option_number(argc, argv, i, "size", 1, MAX_SIZE, &v)) return 1;
        size = (size_t)v;
        return -1;
    }
    if (is_opt(arg, NULL, "--reps")) {
        if (!option_number(argc, argv, i, "repetition count", 1, MAX_REPS, &v)) return 1;
        reps = (unsigned)v;
        return -1;
    }
    return apply_run_option(argc, argv, i, arg);
}

/* Sets profile from its name; prints an error and returns 0 if unknown. */
static int parse_profile(const char *s)
{
    for (int p = 0; p < (int)(sizeof profile_names / sizeof profile_names[0]); p++) {
        if (strcmp(s, profile_names[p]) != 0) continue;
        profile = (Profile)p;
        return 1;
    }
    fprintf(stderr, "Invalid profile: %s (must be quick, standard or research)\n", s);
    return 0;
}

/* apply_option()'s options that set up the run around the tests: --json,
 * --cpu, --profile and --seed.  Same return convention. */
static int apply_run_option(int argc, char **argv, int *i, const char *arg)
{
    unsigned long v;
    if (is_opt(arg, NULL, "--json")) {
        json_path = option_value(argc, argv, i, arg, "file name");
        return json_path ? -1 : 1;
    }
    if (is_opt(arg, NULL, "--cpu")) {
        if (!option_number(argc, argv, i, "CPU number", 0, MAX_CPU, &v)) return 1;
        cpu_requested = (int)v;
        return -1;
    }
    if (is_opt(arg, NULL, "--profile")) {
        const char *val = option_value(argc, argv, i, arg, "profile");
        return val && parse_profile(val) ? -1 : 1;
    }
    if (is_opt(arg, NULL, "--seed")) {
        const char *val = option_value(argc, argv, i, arg, "seed");
        if (!val || !parse_seed(val, &base_seed)) return 1;
        seed_given = 1;
        return -1;
    }
    fprintf(stderr, "Unknown argument: %s (try --help)\n", arg);
    return 1;
}

/* Applies all command-line options.  Returns -1 to go on and run, or the
 * exit code to stop with. */
static int parse_args(int argc, char **argv, const char **out_path)
{
    int i = 1;
    while (i < argc) {
        int rc = apply_option(argc, argv, &i, out_path);
        if (rc >= 0) return rc;
    }
    return -1;
}
