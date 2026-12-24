/* src/test5_input.c — Test 5 — Pattern Learnability Matrix: streams, controls and input validation.
 * One part of branch_bench.c, which includes every src/ file in a fixed
 * order as a single translation unit; never compiled on its own. */

/* ═══════════════════════════════════════════════════════════════════════════
 *
 *  TEST 5 — Pattern Learnability Matrix (opt-in)
 *
 *  Fixed pattern_sites_N kernels execute N static data branches per block,
 *  each on its own L-bit stream. Profiles control footprints, complete-period
 *  training exposure and measured work. Random-word cells form the matrix;
 *  constant, alternating, de Bruijn and balanced-random streams are controls.
 *  Results describe these kernels, not predictor capacity or history length.
 *
 * ═══════════════════════════════════════════════════════════════════════════ */


/* Marks word w in a bitset; returns 1 if it was not marked before. */
static int mark_new(u8 *set, unsigned w)
{
    const u8 bit = (u8)(1u << (w & 7));
    if (set[w >> 3] & bit) return 0;
    set[w >> 3] |= bit;
    return 1;
}

/* Writes the first 2^k bits of the prefer-one de Bruijn sequence of order k
 * (Martin, 1934): k zeros, then each next bit 1 if that makes a k-bit word
 * not seen yet, else 0.  Run on, it would emit k - 1 more (wrap-around)
 * bits; the first 2^k are a cyclic de Bruijn sequence.  Returns 0 for an
 * unsupported k, or if neither bit gives a new word. */
static int debruijn_prefer_one(unsigned k, u8 out[DB_MAX_PERIOD])
{
    if (k < DB_MIN_ORDER || k > DB_MAX_ORDER) return 0;
    const unsigned period = 1u << k;
    const unsigned mask = period - 1;
    u8 seen[DB_MAX_PERIOD / 8] = {0};
    unsigned state = 0;
    for (unsigned i = 0; i < k; i++) out[i] = 0;
    mark_new(seen, 0);
    for (unsigned i = k; i < period; i++) {
        const unsigned one = ((state << 1) | 1u) & mask;
        if (mark_new(seen, one))            state = one;
        else if (mark_new(seen, one & ~1u)) state = one & ~1u;
        else return 0;
        out[i] = (u8)(state & 1u);
    }
    return 1;
}

/* 1 if p[0..2^k-1] (bytes 0/1) is a cyclic de Bruijn sequence of order k:
 * every k-bit word appears exactly once as a cyclic window, and half the
 * bits are ones.  k must be in DB_MIN_ORDER..DB_MAX_ORDER. */
static int debruijn_valid(const u8 *p, unsigned k)
{
    const unsigned period = 1u << k;
    const unsigned mask = period - 1;
    u8 seen[DB_MAX_PERIOD / 8] = {0};
    unsigned state = 0;
    unsigned ones = 0;
    for (unsigned i = 0; i + 1 < k; i++) state = (state << 1) | p[i];
    for (unsigned i = 0; i < period; i++) {
        state = ((state << 1) | p[(i + k - 1) & mask]) & mask;
        ones += p[i];
        if (!mark_new(seen, state)) return 0;
    }
    return ones == period / 2;
}

/* Test 5 matrix inputs.  A cell is N sites, each repeating its own L-bit
 * stream, tiled over `blocks` blocks (block-major: data[b * N + s] is
 * stream s at b mod L).  The main family is one independent random word
 * per site; constant-0, alternating, de Bruijn and a balanced random
 * reference are controls.  Nothing is rejected or redrawn: duplicates and
 * shorter fundamental periods are counted and exported instead. */
enum { T5_RANDOM_WORDS, T5_CONSTANT0, T5_ALTERNATING, T5_DEBRUIJN, T5_BALANCED_REF };
static const char *const t5_family_ids[] = {
    "random-words", "constant-0", "alternating", "de-bruijn", "balanced-ref",
};
#define T5_REF_CONFIG 0x7fffffffu   /* test_seed() config of the balanced reference */

typedef struct {
    unsigned n;        /* static sites per block */
    unsigned l;        /* stream length (period) */
    size_t   blocks;   /* blocks per pass, a multiple of l */
    int      family;
} T5Cell;

typedef struct {
    u64      ones;           /* ones per pass, all sites */
    unsigned distinct;       /* distinct streams among the n sites */
    unsigned short_period;   /* sites whose fundamental period is below l */
    unsigned checked;        /* sites that passed validation */
    unsigned site_ones[T5_MAX_SITES];
    unsigned site_period[T5_MAX_SITES];
} T5Stats;

static unsigned log2_exact(unsigned v)
{
    unsigned k = 0;
    while ((1u << k) < v) k++;
    return k;
}

/* Site s's random word: l bits from test_seed(5, (n << 20) | l, s), 64 per
 * draw, so other sites, cells and tests keep their own streams. */
static void t5_random_word(const T5Cell *c, unsigned s, u8 *out)
{
    const u64 saved = rng_state;
    rng_state = test_seed(5, (c->n << 20) | c->l, s);
    u64 w = 0;
    for (unsigned j = 0; j < c->l; j++) {
        if (j % 64 == 0) w = rng64();
        out[j] = (u8)((w >> (63 - j % 64)) & 1u);
    }
    rng_state = saved;
}

/* Site s of the balanced reference: exactly l / 2 ones, shuffled. */
static void t5_balanced(const T5Cell *c, unsigned s, u8 *out)
{
    const u64 saved = rng_state;
    rng_state = test_seed(5, T5_REF_CONFIG, s);
    for (unsigned j = 0; j < c->l; j++) out[j] = (u8)(j < c->l / 2);
    shuffle_u8(out, c->l);
    rng_state = saved;
}

/* 0, 1, 0, 1, ... */
static void t5_alternate(const T5Cell *c, u8 *out)
{
    for (unsigned j = 0; j < c->l; j++) out[j] = (u8)(j & 1u);
}

/* Site s's stream: one period of the cell's family.  An unsupported de
 * Bruijn period gives zeros, which t5_validate() rejects. */
static void t5_stream(const T5Cell *c, unsigned s, u8 *out)
{
    memset(out, 0, c->l);
    switch (c->family) {
    case T5_RANDOM_WORDS: t5_random_word(c, s, out); break;
    case T5_BALANCED_REF: t5_balanced(c, s, out); break;
    case T5_DEBRUIJN:
        if (!debruijn_prefer_one(log2_exact(c->l), out)) memset(out, 0, c->l);
        break;
    case T5_ALTERNATING: t5_alternate(c, out); break;
    default: break;   /* constant 0 */
    }
}

/* Repeats every site's stream over the cell's blocks, block-major. */
static void t5_tile(const T5Cell *c, const u8 *streams, u8 *data)
{
    for (size_t b = 0; b < c->blocks; b++)
        for (unsigned s = 0; s < c->n; s++)
            data[b * c->n + s] = streams[(size_t)s * c->l + b % c->l];
}

/* Writes each site's stream into streams[s * l ...] and tiles them into
 * data (blocks * n bytes).  blocks must be a multiple of l. */
static void t5_fill(const T5Cell *c, u8 *data, u8 *streams)
{
    if (c->l == 0 || c->blocks % c->l != 0) {
        fprintf(stderr, "Internal error: Test 5 cell N=%u L=%u has %zu blocks, not whole periods\n",
                c->n, c->l, c->blocks);
        exit(1);
    }
    for (unsigned s = 0; s < c->n; s++) t5_stream(c, s, streams + (size_t)s * c->l);
    t5_tile(c, streams, data);
}

static int t5_debruijn_ok(const u8 *st, unsigned l)
{
    const unsigned k = log2_exact(l);
    if (k < DB_MIN_ORDER || k > DB_MAX_ORDER) return 0;
    return (1u << k) == l && debruijn_valid(st, k);
}

static int t5_alternating_ok(const u8 *st, unsigned l)
{
    for (unsigned j = 0; j < l; j++)
        if (st[j] != (u8)(j & 1u)) return 0;
    return 1;
}

/* 1 if stream st (l bytes) is what its family promises. */
static int t5_family_ok(const T5Cell *c, const u8 *st)
{
    switch (c->family) {
    case T5_DEBRUIJN:     return t5_debruijn_ok(st, c->l);
    case T5_BALANCED_REF: return count_ones(st, c->l) == c->l / 2;
    case T5_CONSTANT0:    return count_ones(st, c->l) == 0;
    case T5_ALTERNATING:  return t5_alternating_ok(st, c->l);
    default:              return 1;
    }
}

/* Copies site s's first period out of data into stream and checks that
 * every byte is 0 or 1 and that the site repeats with period l over all
 * blocks; 0 on a mismatch. */
static int t5_site_stream(const T5Cell *c, const u8 *data, unsigned s, u8 *stream)
{
    const unsigned n = c->n;
    const unsigned l = c->l;
    if (l == 0) return 0;   /* t5_validate() checks too; the analyzer needs it here */
    for (size_t b = 0; b < c->blocks; b++) {
        const u8 v = data[b * n + s];
        if (b < l) stream[b] = v;
        if (v > 1 || v != data[(b % l) * n + s]) return 0;
    }
    return 1;
}

/* 1 if stream s (of l bytes) equals an earlier stream in streams. */
static int t5_seen_before(const u8 *streams, unsigned s, unsigned l)
{
    for (unsigned t = 0; t < s; t++)
        if (memcmp(streams + (size_t)s * l, streams + (size_t)t * l, l) == 0) return 1;
    return 0;
}

/* 1 if the cell has 1..T5_MAX_SITES sites and at least one whole period. */
static int t5_shape_ok(const T5Cell *c)
{
    if (c->n == 0 || c->n > T5_MAX_SITES) return 0;
    if (c->l == 0 || c->blocks < c->l) return 0;
    return c->blocks % c->l == 0;
}

/* Rebuilds the next site's stream into its place in streams, checks it,
 * and adds it to the statistics; 0 on a mismatch. */
static int t5_check_site(const T5Cell *c, const u8 *data, u8 *streams, T5Stats *st)
{
    const unsigned l = c->l;
    const unsigned s = st->checked;
    u8 *stream = streams + (size_t)s * l;
    if (l == 0) return 0;   /* t5_shape_ok() checks too; the analyzer needs it here */
    if (!t5_site_stream(c, data, s, stream) || !t5_family_ok(c, stream)) return 0;
    st->site_ones[s] = (unsigned)count_ones(stream, l);
    st->site_period[s] = (unsigned)fundamental_period(stream, l);
    st->ones += (u64)st->site_ones[s] * (c->blocks / l);
    st->short_period += st->site_period[s] < l;
    st->distinct += !t5_seen_before(streams, s, l);
    st->checked++;
    return 1;
}

/* Rebuilds every site's stream from data alone (the first l blocks), checks
 * that each byte is 0 or 1, that each site repeats with period l over all
 * blocks and that each stream fits its family, and counts the statistics.
 * Returns 0 on any mismatch. */
static int t5_validate(const T5Cell *c, const u8 *data, T5Stats *st)
{
    memset(st, 0, sizeof *st);
    if (!t5_shape_ok(c)) return 0;
    u8 *streams = xcalloc((size_t)c->n * c->l, 1);
    int ok = 1;
    while (ok && st->checked < c->n) ok = t5_check_site(c, data, streams, st);
    free(streams);
    return ok;
}
