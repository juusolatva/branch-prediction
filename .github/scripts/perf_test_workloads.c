/* perf_test.c's tests of Tests 5-8: kernels, inputs, grids and layouts.
 * Included by perf_test.c, whose helpers it uses; never compiled on its own. */

/* Both loop-exit kernels against their closed forms, including no loops,
 * a zero count and a single iteration. */
static void loop_inputs(void)
{
    static const unsigned c[] = { 0, 5, 1, 1, 160, 512 };
    static const u64 loops[] = { 5, 0, 1, 7, 3, 2 };
    for (int i = 0; i < 6; i++) {
        const u64 n = c[i];
        assert(loop_exit(c[i], loops[i]) == loops[i] * n);
        assert(loop_exit_body2(c[i], loops[i]) == loops[i] * (n * (n + 1) / 2 + n));
    }
    puts("ok   loop-exit kernels match their closed forms");
}

/* Each pattern kernel on blocks of N sites: no blocks, no passes, one
 * block and three blocks twice, against a direct count.  The byte after
 * the last block is 1 and must never be counted. */
#define PATTERN_CHECK(N)                                                    \
    do {                                                                    \
        static u8 d[3 * (N) + 1];                                           \
        u64 ones = 0;                                                       \
        for (size_t i = 0; i < 3 * (size_t)(N); i++) {                      \
            d[i] = (u8)((i * 7 + i / (N)) % 3 == 0);                        \
            ones += d[i];                                                   \
        }                                                                   \
        d[3 * (N)] = 1;                                                     \
        u64 first = 0;                                                      \
        for (size_t i = 0; i < (size_t)(N); i++) first += d[i];             \
        assert(pattern_sites_##N(d, 0, 5) == 0);                            \
        assert(pattern_sites_##N(d, 3, 0) == 0);                            \
        assert(pattern_sites_##N(d, 1, 1) == first);                        \
        assert(pattern_sites_##N(d, 3, 2) == 2 * ones);                     \
    } while (0)

static void pattern_kernels(void)
{
    PATTERN_CHECK(1);
#if KERNEL_ASM
    PATTERN_CHECK(4);
    PATTERN_CHECK(16);
    PATTERN_CHECK(64);
    PATTERN_CHECK(256);
    PATTERN_CHECK(512);
#endif
    assert(pattern_kernel_available(1));
    assert(pattern_kernel_available(512) == KERNEL_ASM);
    puts("ok   pattern kernels count every site of every block, nothing past the end");
}

/* Fills a Test 5 cell into fresh buffers and validates it. */
static int t5_check(const T5Cell *c, u8 **data, T5Stats *st)
{
    *data = malloc(c->blocks * c->n);
    u8 *streams = malloc((size_t)c->n * c->l);
    assert(*data && streams);
    t5_fill(c, *data, streams);
    free(streams);
    return t5_validate(c, *data, st);
}

static void t5_bad_blocks(void)
{
    const T5Cell c = { 4, 8, 12, T5_RANDOM_WORDS };   /* 12 blocks: not whole periods */
    u8 data[48], streams[32];
    t5_fill(&c, data, streams);
}

/* A hand-built cell whose sites have known ones and periods. */
static void t5_known_streams(void)
{
    T5Stats st;
    const T5Cell known = { 4, 8, 16, T5_RANDOM_WORDS };
    u8 data[64];
    for (unsigned b = 0; b < 16; b++) {
        data[b * 4] = 0;
        for (unsigned site = 1; site < 4; site++) data[b * 4 + site] = (u8)((b >> (site - 1)) & 1u);
    }
    assert(t5_validate(&known, data, &st));
    assert(st.site_ones[0] == 0);
    assert(st.site_period[0] == 1);
    for (unsigned site = 1; site < 4; site++) {
        assert(st.site_ones[site] == 4);
        assert(st.site_period[site] == 1u << site);
    }
}

/* Random words follow --seed, and a changed byte fails validation. */
static void t5_seeded_words(void)
{
    T5Stats st;
    u8 *data;
    const T5Cell words = { 4, 8, 256, T5_RANDOM_WORDS };
    assert(t5_check(&words, &data, &st) == 1);
    assert(st.ones == count_ones(data, 256 * 4));
    const u64 hash = fnv1a64(data, 256 * 4);
    data[17] ^= 1;                                   /* breaks site 1's period */
    assert(t5_validate(&words, data, &st) == 0);
    free(data);
    assert(t5_check(&words, &data, &st) == 1);
    assert(fnv1a64(data, 256 * 4) == hash);          /* same seed, same words */
    free(data);
    const u64 saved_seed = base_seed;
    base_seed ^= 0x5555;
    assert(t5_check(&words, &data, &st) == 1);
    assert(fnv1a64(data, 256 * 4) != hash);          /* another base seed, other words */
    free(data);
    base_seed = saved_seed;

    const T5Cell crowded = { 512, 8, 256, T5_RANDOM_WORDS };
    assert(t5_check(&crowded, &data, &st) == 1);
    assert(st.distinct <= 256);                      /* only 256 8-bit words exist */
    free(data);
}

/* The controls' exact ones per pass and shorter fundamental periods. */
static void t5_control_inputs(void)
{
    static const struct { T5Cell cell; u64 ones; unsigned short_period; } controls[] = {
        { { 1, 32, 2048, T5_DEBRUIJN }, 1024, 0 },
        { { 1, 65536, 65536, T5_BALANCED_REF }, 32768, 0 },
        { { 1, 2, 64, T5_CONSTANT0 }, 0, 1 },        /* all zeros: period 1 < 2 */
        { { 1, 2, 64, T5_ALTERNATING }, 32, 0 },
    };
    for (size_t i = 0; i < sizeof controls / sizeof controls[0]; i++) {
        T5Stats st;
        u8 *data;
        assert(t5_check(&controls[i].cell, &data, &st) == 1);
        assert(st.ones == controls[i].ones);
        assert(st.distinct == 1);
        assert(st.short_period == controls[i].short_period);
        free(data);
    }
}

/* Test 5's inputs: every site's stream is periodic and checked from the
 * data alone; controls have their exact counts; seeds decide the words. */
static void t5_inputs(void)
{
    t5_known_streams();
    t5_seeded_words();
    t5_control_inputs();
    const T5Cell empty = { 4, 8, 0, T5_RANDOM_WORDS };   /* no period to rebuild */
    u8 none[1] = {0};
    T5Stats st;
    assert(t5_validate(&empty, none, &st) == 0);
    assert(exit_status(t5_bad_blocks) == 1);
    puts("ok   Test 5 inputs: periodic sites, independent validator, controls, seeds");
}

/* Training runs exactly E periods per site: whole passes plus a prefix
 * (8 × 16 = 128 executions per site over 96 blocks: one pass and 32
 * blocks).  The exposure record counts training and the timed passes. */
static void t5_training(void)
{
    const unsigned n = KERNEL_ASM ? 4 : 1;   /* the C build has N = 1 only */
    static u8 ones[96 * 4];
    memset(ones, 1, sizeof ones);
    const T5Row r = { { n, 16, 96, T5_RANDOM_WORDS }, 8, 0, 3, T5_MEASURED, 0 };
    assert(t5_train(&r.cell, ones, 8) == 128 * n);
    assert(t5_train(&r.cell, ones, 6) == 96 * n);        /* exactly one pass */
    assert(t5_train(&r.cell, ones, 2) == 32 * n);        /* a prefix only */
    memset(t5_site_execs, 0, sizeof t5_site_execs);
    t5_prepare(&r, ones);
    assert(next_has_exposure && next_exposure == 128);
    assert(t5_site_execs[t5_kernel_index(n)] == 128 + 96 * 3);
    next_has_exposure = 0;
    memset(t5_site_execs, 0, sizeof t5_site_execs);
    puts("ok   Test 5 training runs exact periods and records exposure");
}

/* A profile's rows fit, have whole periods, and skip only the cells without
 * a kernel in this build. */
static void t5_profile_rows(const T5Profile *p)
{
    T5Row rows[T5_MAX_ROWS];
    const int n = t5_rows(p, rows);
    int available = 0;
    for (int i = 0; i < n; i++) {
        const T5Row *r = &rows[i];
        const int kernel = pattern_kernel_available(r->cell.n);
        assert(r->cell.blocks % r->cell.l == 0);
        assert(r->skip == (kernel ? T5_MEASURED : T5_SKIP_BACKEND));
        available += kernel;
    }
    assert(t5_number(rows, n) == available);
}

/* Cells without a kernel in this build, or over the budget, are skipped
 * with their reason; every profile's rows fit and are measured as one
 * stream each. */
static void t5_skips(void)
{
    const T5Profile *p = &t5_profiles[PROFILE_STANDARD];
    T5Row r = { { 4, 16, 96, T5_RANDOM_WORDS }, 64, 0, 0, T5_MEASURED, 0 };
    r.passes = t5_passes(&r.cell, p->min_execs);
    assert(t5_skip_reason(&r, p) == (KERNEL_ASM ? T5_MEASURED : T5_SKIP_BACKEND));
    r.cell.n = 1;
    r.exposure = 1u << 30;
    assert(t5_skip_reason(&r, p) == T5_SKIP_BUDGET);
    for (int prof = PROFILE_QUICK; prof <= PROFILE_RESEARCH; prof++) t5_profile_rows(&t5_profiles[prof]);
    puts("ok   Test 5 skips: backend and budget reasons, profile grids fit");
}

/* Every row's traversals give the profile's budget exactly. */
static void whole_budgets(const LayoutRow *t, int n, u64 budget)
{
    for (int i = 0; i < n; i++) assert(t[i].traversals * t[i].spec.nodes == budget);
}

/* Test 7: every profile's grid and replica count. */
static void t7_grids(void)
{
    static const int want[] = { 8, 64, 320 };
    static const int replicas[] = { 2, 4, 4 };
    LayoutRow *t = xcalloc(T7_MAX_GEOMS, sizeof *t);
    for (int prof = PROFILE_QUICK; prof <= PROFILE_RESEARCH; prof++) {
        const T7Profile *p = &t7_profiles[prof];
        assert(p->replicas == replicas[prof]);
        assert(t8_profiles[prof].replicas == replicas[prof]);
        assert(p->replicas <= LAYOUT_MAX_REPLICAS);
        assert(want[prof] <= T7_MAX_GEOMS);
        assert(t7_count(p) == want[prof]);
        assert(t7_rows(p, t) == want[prof]);
        whole_budgets(t, want[prof], p->budget);
        for (int i = 0; i < want[prof]; i++) assert(t[i].spec.kind == i % T7_KINDS);
    }
    free(t);
}

/* A row holding one layout and its geometry. */
static LayoutRow one_layout(LayoutSpec s)
{
    LayoutRow r;
    memset(&r, 0, sizeof r);
    r.spec = s;
    assert(layout_geometry(&r.spec, &r.info) == LAYOUT_OK);
    return r;
}

/* Test 7's boundary counts on layouts whose offsets follow by hand. */
static void t7_boundaries(void)
{
#if T7_ARCH == LAYOUT_X86
    /* Line offsets alternate 28 and 60: every site crosses 32, half cross 64. */
    LayoutRow r = one_layout((LayoutSpec){ LAYOUT_X86, LAYOUT_TAKEN, 64, 32, 28 });
    assert(t7_cross_sites(&r, 32, 1) == 64);
    assert(t7_cross_sites(&r, 64, 0) == 32);
    r = one_layout((LayoutSpec){ LAYOUT_X86, LAYOUT_TAKEN, 64, 64, 60 });
    assert(t7_cross_sites(&r, 64, 0) == 64);
    r = one_layout((LayoutSpec){ LAYOUT_X86, LAYOUT_JUMP, 64, 8, 0 });
    assert(t7_cross_sites(&r, 32, 1) == 0);
    assert(t7_cross_other(&r) == 0);
    /* 6-byte sites ending at offsets 32k, from site 3 on */
    r = one_layout((LayoutSpec){ LAYOUT_X86, LAYOUT_NOT_TAKEN, 64, 26, 0 });
    assert(t7_cross_sites(&r, 32, 1) > 0);
#endif
}

#if LAYOUT_EXEC
/* Quick Test 7's replicated rows and pairs: 8 geometries × 2 replicas. */
typedef struct {
    LayoutRow   t[16];
    int         n;
    int         replicas;
    int         a[8];
    int         b[8];
    LayoutPairs pairs;
} T7Fixture;

/* Prepares the fixture's rows with one failure injected after `succeed`
 * successful calls (kind 1: mmap, 2: mprotect). */
static void t7_prepare(T7Fixture *x, int kind, int succeed)
{
    const T7Profile *q = &t7_profiles[PROFILE_QUICK];
    LayoutRow geoms[8];
    int ga[4], gb[4];
    LayoutPairs geom_pairs = { ga, gb, 0 };
    const int g = t7_rows(q, geoms);
    assert(g == 8);
    memset(x, 0, sizeof *x);
    x->pairs = (LayoutPairs){ x->a, x->b, 0 };
    x->replicas = q->replicas;
    x->n = layout_replicate(geoms, g, q->replicas, x->t);
    assert(x->n == 16);
    t7_pairs(g, &geom_pairs);
    layout_replica_pairs(&geom_pairs, q->replicas, &x->pairs);
    assert(x->pairs.n == 8);
    layout_fail_kind = kind;
    layout_fail_after = succeed;
    layout_prepare_all(x->t, x->n, x->replicas, &x->pairs);
    layout_fail_kind = 0;
    layout_fail_after = -1;
}

static void expect_skips(const LayoutRow *t, const int *want, int n)
{
    for (int i = 0; i < n; i++) {
        assert(t[i].skip == want[i]);
        assert(!t[i].map.base == (want[i] != LAYOUT_MEASURED));
    }
}

/* Rows are row-major (geometry, replica), mappings replica-major; pair
 * k * R + r is geometry pair k (jump → taken, fill → not-taken) at r. */
static void t7_replica_rows(const T7Fixture *x)
{
    static const int want_a[4] = { 0, 1, 6, 7 };
    static const int want_b[4] = { 2, 3, 4, 5 };
    for (int i = 0; i < x->n; i++) {
        assert(x->t[i].replica == i % 2);
        assert(x->t[i].mapping_order == (i % 2) * 8 + i / 2);
    }
    assert(memcmp(x->a, want_a, sizeof want_a) == 0);
    assert(memcmp(x->b, want_b, sizeof want_b) == 0);
    /* One emitted copy per geometry, mapped at a distinct address per replica. */
    assert(x->t[1].code == x->t[0].code);
    assert(x->t[1].map.base != x->t[0].map.base);
}

/* Measured rows are numbered first, in row order; each one runs. */
static void t7_numbering(T7Fixture *x)
{
    assert(layout_number(x->t, x->n) == x->n - 2);
    assert(x->t[4].variant == x->n - 2);
    assert(x->t[6].variant == x->n - 1);
    assert(x->t[5].variant == 4);
    assert(x->t[7].variant == 5);
    for (int i = 0; i < x->n; i++)
        if (x->t[i].skip == LAYOUT_MEASURED) assert(layout_chain(&x->t[i].map, 3) == 3);
}
#endif

/* A replica's pair is skipped whole when one of its mappings fails. */
static void t7_mapping_failures(void)
{
#if LAYOUT_EXEC
    enum { OK = LAYOUT_MEASURED, MAP = LAYOUT_SKIP_MAP, PROT = LAYOUT_SKIP_PROTECT };
    /* Mapping 2 (not-taken, replica 0) fails. */
    static const int no_map[16] = { OK, OK, OK, OK, MAP, OK, MAP };
    /* Mapping 1 (taken, replica 0) cannot become executable. */
    static const int no_exec[16] = { PROT, OK, PROT };
    begin_test(7);
    T7Fixture x;
    t7_prepare(&x, 1, 2);
    expect_skips(x.t, no_map, x.n);
    t7_replica_rows(&x);
    t7_numbering(&x);
    layout_release(x.t, x.n);
    t7_prepare(&x, 2, 1);
    expect_skips(x.t, no_exec, x.n);
    layout_release(x.t, x.n);
    variant_count = 0;
#endif
}

static void t7_layouts(void)
{
    t7_grids();
    t7_boundaries();
    t7_mapping_failures();
    puts("ok   Test 7 grids, replicas, boundary counts and per-replica pair skips");
}

/* Test 8: every profile's grid. */
static void t8_grids(void)
{
    static const int want[] = { 12, 54, 96 };
    LayoutRow *t = xcalloc(T8_MAX_ROWS, sizeof *t);
    for (int prof = PROFILE_QUICK; prof <= PROFILE_RESEARCH; prof++) {
        const T7Profile *p = &t8_profiles[prof];
        assert(t8_count(p) == want[prof]);
        assert(t8_rows(p, t, 0) == want[prof]);
        whole_budgets(t, want[prof], p->budget);
        for (int i = 0; i < want[prof]; i++) {
            assert(t[i].spec.kind == LAYOUT_JUMP);
            assert(!t[i].order);
            assert(t[i].spec.nodes <= LAYOUT_MAX_NODES);
        }
    }
    free(t);
}

/* A route starts at site 0, visits every site once, is the same on every
 * call and follows --seed. */
static void t8_seeded_route(void)
{
    enum { NODES = 4096 };
    const u64 seed = base_seed;
    size_t *a = t8_route(NODES, 64);
    size_t *b = t8_route(NODES, 64);
    u8 *seen = xcalloc(NODES, 1);
    assert(a[0] == 0);
    assert(!memcmp(a, b, NODES * sizeof *a));
    size_t moved = 0;
    for (size_t i = 0; i < NODES; i++) {
        assert(a[i] < NODES);
        assert(!seen[a[i]]);
        seen[a[i]] = 1;
        moved += a[i] != i;
    }
    assert(moved > 4000);
    free(b);
    base_seed = seed + 1;
    b = t8_route(NODES, 64);
    assert(memcmp(a, b, NODES * sizeof *a) != 0);
    base_seed = seed;
    free(a);
    free(b);
    free(seen);
}

/* N = 4, S = 64: sites at 64, 128, 192, 256, closure at 320, all in the
 * first page.  Sequential: four 64-byte jumps.  Route 0, 3, 1, 2:
 * 192 + 128 + 64 bytes between sites, then 128 to the closure. */
static void t8_route_statistics(void)
{
    size_t order[] = { 0, 3, 1, 2 };
    LayoutRow r = one_layout((LayoutSpec){ T7_ARCH ? T7_ARCH : LAYOUT_X86, LAYOUT_JUMP, 4, 64, 0 });
    u64 distance;
    u64 pages;
    t8_route_stats(&r, &distance, &pages);
    assert(distance == 4 * 64);
    assert(pages == 0);
    r.order = order;
    t8_route_stats(&r, &distance, &pages);
    assert(distance == 3 * 64 + 2 * 64 + 64 + 2 * 64);
}

static void t8_layouts(void)
{
    t8_grids();
    t8_seeded_route();
    t8_route_statistics();
    puts("ok   Test 8 grids, seeded routes and route statistics");
}
