/* src/cli.c — Command-line options.
 * One part of branch_bench.c, which includes every src/ file in a fixed
 * order as a single translation unit; never compiled on its own. */

/* ─────────────────────────────────────────────────────────────────────────
 * Command line
 * ───────────────────────────────────────────────────────────────────────── */

/* The command line while its options are applied. */
typedef struct {
    int         argc;
    char      **argv;
    int         next;   /* index of the next unread argument */
    const char *name;   /* the option being applied, as written */
} CommandLine;

/* What applying an option returns: go on, or the exit code to stop with. */
enum { OPT_NEXT = -1, OPT_DONE = 0, OPT_INVALID = 1 };

/* What a number is called in error messages, and its valid range. */
typedef struct {
    const char   *what;
    unsigned long lo;
    unsigned long hi;
} NumberRange;

/* Returns the current option's value, or NULL (after printing an error) if
 * the command line ends first. */
static const char *option_value(CommandLine *cl, const char *what)
{
    if (cl->next >= cl->argc) {
        fprintf(stderr, "Missing %s after %s (try --help)\n", what, cl->name);
        return NULL;
    }
    return cl->argv[cl->next++];
}

/* What a size suffix multiplies by; 1 if c is not one. */
static unsigned long suffix_multiplier(char c)
{
    switch (c) {
    case 'K': case 'k': return 1UL << 10;
    case 'M': case 'm': return 1UL << 20;
    default:            return 1;
    }
}

/* Parses a whole number in the range with an optional K or M suffix
 * (×1024, ×1024²).  Prints an error and returns 0 if invalid. */
static int parse_count(const char *s, const NumberRange *range, unsigned long *out)
{
    const size_t digits = strspn(s, "0123456789");   /* strtoul would accept "-1" */
    const unsigned long v = digits ? strtoul(s, NULL, 10) : 0;
    const unsigned long mult = suffix_multiplier(s[digits]);
    const char *rest = s + digits + (mult > 1);
    const int well_formed = digits > 0 && *rest == '\0';
    const int in_range = v <= range->hi / mult && v * mult >= range->lo;
    if (!well_formed || !in_range) {
        fprintf(stderr, "Invalid %s: %s (must be %lu–%lu)\n", range->what, s, range->lo, range->hi);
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
    const int hex = strncmp(s, "0x", 2) == 0 || strncmp(s, "0X", 2) == 0;
    const char *digits = hex ? s + 2 : s;
    const size_t valid = strspn(digits, hex ? "0123456789abcdefABCDEF" : "0123456789");
    const int well_formed = valid > 0 && digits[valid] == '\0';
    errno = 0;
    const unsigned long long v = strtoull(digits, NULL, hex ? 16 : 10);
    if (!well_formed || errno == ERANGE) {
        fprintf(stderr, "Invalid seed: %s (must be 0–18446744073709551615, decimal or 0x hex)\n", s);
        return 0;
    }
    *out = (u64)v;
    return 1;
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
           prog, MAX_TRIALS, NUM_TESTS, DEFAULT_SIZE, MAX_SIZE, (unsigned)DEFAULT_REPS, MAX_REPS);
}

/* option_value() followed by parse_count(), for options taking a number. */
static int option_number(CommandLine *cl, const NumberRange *range, unsigned long *out)
{
    const char *val = option_value(cl, range->what);
    return val && parse_count(val, range, out);
}

/* ── One function per option ──────────────────────────────────────────────
 * Each reads its value, if it takes one, applies it and returns OPT_*. */
static int apply_help(CommandLine *cl)
{
    print_usage(cl->argv[0]);
    return OPT_DONE;
}

static int apply_output(CommandLine *cl)
{
    report_path = option_value(cl, "file name");
    return report_path ? OPT_NEXT : OPT_INVALID;
}

static int apply_trials(CommandLine *cl)
{
    static const NumberRange range = { "trial count", 1, MAX_TRIALS };
    unsigned long v = 0;
    if (!option_number(cl, &range, &v)) return OPT_INVALID;
    trials = (int)v;
    return OPT_NEXT;
}

static int apply_test(CommandLine *cl)
{
    static const NumberRange range = { "test number", 1, NUM_TESTS };
    unsigned long v = 0;
    if (!option_number(cl, &range, &v)) return OPT_INVALID;
    tests_selected |= 1u << (v - 1);
    return OPT_NEXT;
}

static int apply_hard(CommandLine *cl)
{
    (void)cl;
    tests_selected |= HARD_TESTS;
    hard_selected = 1;
    return OPT_NEXT;
}

static int apply_size(CommandLine *cl)
{
    static const NumberRange range = { "size", 1, MAX_SIZE };
    unsigned long v = 0;
    if (!option_number(cl, &range, &v)) return OPT_INVALID;
    size = (size_t)v;
    return OPT_NEXT;
}

static int apply_reps(CommandLine *cl)
{
    static const NumberRange range = { "repetition count", 1, MAX_REPS };
    unsigned long v = 0;
    if (!option_number(cl, &range, &v)) return OPT_INVALID;
    reps = (unsigned)v;
    return OPT_NEXT;
}

static int apply_json(CommandLine *cl)
{
    json_path = option_value(cl, "file name");
    return json_path ? OPT_NEXT : OPT_INVALID;
}

static int apply_cpu(CommandLine *cl)
{
    static const NumberRange range = { "CPU number", 0, MAX_CPU };
    unsigned long v = 0;
    if (!option_number(cl, &range, &v)) return OPT_INVALID;
    cpu_requested = (int)v;
    return OPT_NEXT;
}

static int apply_profile(CommandLine *cl)
{
    const char *val = option_value(cl, "profile");
    return val && parse_profile(val) ? OPT_NEXT : OPT_INVALID;
}

static int apply_seed(CommandLine *cl)
{
    const char *val = option_value(cl, "seed");
    if (!val || !parse_seed(val, &base_seed)) return OPT_INVALID;
    seed_given = 1;
    return OPT_NEXT;
}

typedef struct {
    const char *short_name;   /* or NULL */
    const char *long_name;
    int       (*apply)(CommandLine *);
} Option;

static const Option options[] = {
    { "-h", "--help",    apply_help    },
    { "-o", "--output",  apply_output  },
    { "-n", "--trials",  apply_trials  },
    { "-t", "--test",    apply_test    },
    { NULL, "--hard",    apply_hard    },
    { NULL, "--size",    apply_size    },
    { NULL, "--reps",    apply_reps    },
    { NULL, "--json",    apply_json    },
    { NULL, "--cpu",     apply_cpu     },
    { NULL, "--profile", apply_profile },
    { NULL, "--seed",    apply_seed    },
};

static int option_matches(const Option *o, const char *arg)
{
    return (o->short_name && strcmp(arg, o->short_name) == 0) || strcmp(arg, o->long_name) == 0;
}

/* Applies the next option on the command line; returns OPT_*. */
static int apply_option(CommandLine *cl)
{
    cl->name = cl->argv[cl->next++];
    for (size_t i = 0; i < sizeof options / sizeof options[0]; i++)
        if (option_matches(&options[i], cl->name)) return options[i].apply(cl);
    fprintf(stderr, "Unknown argument: %s (try --help)\n", cl->name);
    return OPT_INVALID;
}

/* Applies all command-line options.  Returns OPT_NEXT to go on and run, or
 * the exit code to stop with. */
static int parse_args(int argc, char **argv)
{
    CommandLine cl = { argc, argv, 1, NULL };
    int rc = OPT_NEXT;
    while (rc == OPT_NEXT && cl.next < argc) rc = apply_option(&cl);
    return rc;
}
