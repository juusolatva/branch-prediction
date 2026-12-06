/* src/test7.c — Test 7 — Branch Throughput.
 * One part of branch_bench.c, which includes every src/ file in a fixed
 * order as a single translation unit; never compiled on its own. */

/* ═══════════════════════════════════════════════════════════════════════════
 *
 *  TEST 7 — Branch Throughput: generated sites of one kind  (opt-in)
 *
 *  N sites of one kind (jump, conditional taken, conditional not taken, or
 *  the nop fill control) at spacing S and placement P, in sequential
 *  order.  Pairs, the control first: jump → taken and fill → not-taken of
 *  one geometry.  No effective cost: no pair contrasts mispredictions.
 *
 * ═══════════════════════════════════════════════════════════════════════════ */

#define T7_TITLE "Test 7 — Branch Throughput"
#define T7_DESC  "N generated sites of one kind (jump, conditional taken, conditional not taken, nop fill) at spacing S and placement P; work is site executions."
#define T7_KINDS     4
#define T7_MAX_GEOMS 320
#define T7_MAX_ROWS  (T7_MAX_GEOMS * LAYOUT_MAX_REPLICAS)

static const char *const t7_kind_names[T7_KINDS] = { "jump", "taken", "not-taken", "fill" };

static const unsigned t7_n_quick[] = { 64 };
static const unsigned t7_n_std[]   = { 64, 1024 };
static const unsigned t7_n_res[]   = { 16, 64, 256, 1024, 4096 };
static const unsigned t7_s_quick[] = { 8, 64 };
static const unsigned t7_s_all[]   = { 8, 16, 32, 64 };
static const unsigned t7_p_quick[] = { 0 };
static const unsigned t7_p_std[]   = { 0, 28 };
static const unsigned t7_p_res[]   = { 0, 4, 28, 60 };

typedef struct {
    const unsigned *n;
    int             nn;
    const unsigned *s;
    int             ns;
    const unsigned *p;
    int             np;
    u64             budget;   /* site executions per call */
    int             replicas; /* mappings per geometry */
} T7Profile;

#define T7_LIST(a) a, T5_LEN(a)
static const T7Profile t7_profiles[] = {
    { T7_LIST(t7_n_quick), T7_LIST(t7_s_quick), T7_LIST(t7_p_quick), 1ULL << 18, 2 },
    { T7_LIST(t7_n_std),   T7_LIST(t7_s_all),   T7_LIST(t7_p_std),   1ULL << 24, 4 },
    { T7_LIST(t7_n_res),   T7_LIST(t7_s_all),   T7_LIST(t7_p_res),   1ULL << 24, 4 },
};

static int t7_count(const T7Profile *p)
{
    return p->nn * p->np * p->ns * T7_KINDS;
}

/* The profile's rows in grid order (N, then P, then S, then kind). */
static int t7_rows(const T7Profile *p, LayoutRow *rows)
{
    const int n = t7_count(p);
    for (int k = 0; k < n; k++) {
        const int c = (k / T7_KINDS) % p->ns;
        const int b = (k / (T7_KINDS * p->ns)) % p->np;
        const int a = k / (T7_KINDS * p->ns * p->np);
        LayoutRow *r = &rows[k];
        memset(r, 0, sizeof *r);
        r->spec.arch = T7_ARCH;
        r->spec.kind = k % T7_KINDS;
        r->spec.nodes = p->n[a];
        r->spec.spacing = p->s[c];
        r->spec.placement = p->p[b];
        r->traversals = p->budget / p->n[a];
        r->kind = t7_kind_names[k % T7_KINDS];
    }
    return n;
}

/* Test 7's pairs, control first: jump → taken, fill → not-taken of each
 * geometry's four rows; returns how many. */
static int t7_pairs(int n, int *pa, int *pb)
{
    int k = 0;
    for (int g = 0; g + T7_KINDS <= n; g += T7_KINDS) {
        pa[k] = g + LAYOUT_JUMP;
        pb[k++] = g + LAYOUT_TAKEN;
        pa[k] = g + LAYOUT_FILL;
        pb[k++] = g + LAYOUT_NOT_TAKEN;
    }
    return k;
}

/* Instructions of [at, at + len) that cross or end on a `line`-byte
 * boundary (ends = 1, the JCC-erratum condition) or strictly cross one. */
static int t7_crosses(size_t at, size_t len, size_t line, int ends)
{
    return at / line != (at + len - (ends ? 0 : 1)) / line;
}

static u64 t7_cross_sites(const LayoutRow *r, size_t line, int ends)
{
    const size_t len = layout_site_length(r->spec.arch, r->spec.kind);
    u64 n = 0;
    for (size_t i = 0; i < r->spec.nodes; i++)
        n += (u64)t7_crosses(r->info.nodes_offset + i * r->spec.spacing, len, line, ends);
    return n;
}

/* Generated branches outside the sites that cross or end on a 32-byte
 * boundary: guard and entry jumps, closure (x86: dec + je fuse, so their
 * span counts), back edge and return. */
static u64 t7_cross_other(const LayoutRow *r)
{
    const LayoutInfo *g = &r->info;
    size_t at[6];
    size_t len[6];
    if (r->spec.arch == LAYOUT_X86) {
        const size_t a[6] = { 6, 15, 22, g->tail + 3, g->tail + 12, g->exit };
        const size_t l[6] = { 9, 5, 5, 9, 5, 1 };
        memcpy(at, a, sizeof at);
        memcpy(len, l, sizeof len);
    } else {
        const size_t a[6] = { 12, 16, 20, g->tail + 8, g->tail + 12, g->exit };
        for (int i = 0; i < 6; i++) { at[i] = a[i]; len[i] = 4; }
    }
    u64 n = 0;
    for (int i = 0; i < 6; i++) n += (u64)t7_crosses(at[i], len[i], 32, 1);
    return n;
}

static void t7_params(const LayoutRow *r)
{
    const int v = r->variant;
    const LayoutSpec *s = &r->spec;
    log_param(v, "kind", (u64)s->kind);
    log_param(v, "N", s->nodes);
    log_param(v, "spacing", s->spacing);
    log_param(v, "placement", s->placement);
    log_param(v, "traversals", r->traversals);
    log_param(v, "replica", (u64)r->replica);
    log_param(v, "mapping_order", (u64)r->mapping_order);
    if (r->code) {
        const size_t len = layout_site_length(s->arch, s->kind);
        const int executes = s->kind == LAYOUT_NOT_TAKEN || s->kind == LAYOUT_FILL;
        log_param(v, "code_bytes", r->info.bytes);
        log_param(v, "site_bytes", len);
        log_param(v, "executed_padding", executes ? (u64)s->nodes * (s->spacing - len) : 0);
        log_param(v, "generated_branches", layout_branches(r));
        log_param(v, "cross32_sites", t7_cross_sites(r, 32, 1));
        log_param(v, "cross32_other", t7_cross_other(r));
        log_param(v, "cross64_sites", t7_cross_sites(r, 64, 0));
        log_param(v, "code_hash", fnv1a64(r->code, r->info.bytes));
        log_param(v, "entry", (u64)(uintptr_t)r->map.base);
    }
    log_param(v, "skipped", r->skip != LAYOUT_MEASURED);
    log_param(v, "reason", (u64)r->skip);
}

static char t7_labels[T7_MAX_ROWS][40];
static char t7_ratio_md[T7_MAX_GEOMS / 2][48];

static void run_test7(FILE *report)
{
    static const char *const notes[] = {
        "Construction: flags are set once per traversal, just before site 0 (test edx,edx; "
        "cmp xzr,xzr on AArch64); each traversal ends with a counter update and two closure "
        "branches. Taken kinds skip their padding, not-taken and fill execute it as nops; on "
        "x86 jump sites are 5 bytes, the others 6.",
        "Placement: generated code has no assembler padding; the export counts the site "
        "instructions that cross or end on 32-byte boundaries (the x86 JCC-erratum condition) "
        "or cross 64-byte lines.",
        "These rates describe this construction on this machine: few misses do not rule out "
        "fetch or target-delivery limits, sites per cycle is not a port count, and code bytes "
        "label bodies that may exceed an instruction or decoded-op cache.",
    };
    static const LayoutText text = {
        T7_TITLE, T7_DESC, "**Throughput by layout:**", "Kind", "site", "Sites",
        t7_labels, t7_ratio_md
    };
    seed_test(7);   /* no random input; kept for the convention */
    const T7Profile *p = &t7_profiles[profile];
    LayoutRow *geoms = calloc(T7_MAX_GEOMS, sizeof *geoms);
    LayoutRow *t = calloc(T7_MAX_ROWS, sizeof *t);
    int *pairs_of = calloc(2 * (T7_MAX_ROWS / 2 + T7_MAX_GEOMS / 2), sizeof *pairs_of);
    if (!geoms || !t || !pairs_of) { perror("calloc"); exit(1); }
    int *ga = pairs_of;
    int *gb = ga + T7_MAX_GEOMS / 2;
    int *pa = gb + T7_MAX_GEOMS / 2;
    int *pb = pa + T7_MAX_ROWS / 2;
    const int g = t7_rows(p, geoms);
    const int n = layout_replicate(geoms, g, p->replicas, t);
    const int pairs = layout_replica_pairs(ga, gb, t7_pairs(g, ga, gb), p->replicas, pa, pb);
    layout_prepare_all(t, n, p->replicas, pa, pb, pairs);
    int measured = 0;
    for (int i = 0; i < n; i++) measured += t[i].skip == LAYOUT_MEASURED;
    printf("TEST 7 — Branch Throughput  (%s profile: %d rows, %d layouts × %d replicas, %d measured, %"
           PRIu64 " site executions per row)\n", profile_names[profile], n, g, p->replicas, measured,
           p->budget);
    printf("  %s\n\n", T7_DESC);
    const LayoutTest lt = { t, n, p->replicas, pa, pb, pairs, t7_params, notes, T5_LEN(notes) };
    layout_run(report, &lt, &text);
    free(geoms);
    free(t);
    free(pairs_of);
}
