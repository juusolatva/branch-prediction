/* src/rng.c — xorshift64 PRNG and per-test seeds.
 * One part of branch_bench.c, which includes every src/ file in a fixed
 * order as a single translation unit; never compiled on its own. */

/* ─────────────────────────────────────────────────────────────────────────
 * Fast RNG — xorshift64, avoids stdlib rand() overhead and bias
 * ───────────────────────────────────────────────────────────────────────── */
static u64 rng_state = 0xdeadbeefcafe1234ULL;

static inline u64 rng64(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 7;
    rng_state ^= rng_state << 17;
    return rng_state;
}

/* Uniform in [0, bound) for bound >= 1: rejects the low values that would
 * make some remainders more likely than others. */
static u64 rng_below(u64 bound)
{
    const u64 reject = (0 - bound) % bound;
    u64 r;
    do r = rng64(); while (r < reject);
    return r % bound;
}

/* The splitmix64 finalizer: a fixed, well-mixed bijection on 64 bits. */
static u64 splitmix64(u64 x)
{
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}

/* Seed for one input stream of one test, derived only from --seed, the test
 * number, a configuration number and a stream index, so selecting or
 * reordering tests never changes another test's input.  Never 0, where
 * xorshift64 would stick. */
static u64 test_seed(int test, unsigned config, unsigned index)
{
    u64 s = splitmix64(base_seed ^ splitmix64((u64)test));
    s = splitmix64(s ^ config);
    s = splitmix64(s ^ index);
    return s ? s : DEFAULT_SEED;
}

/* Restarts the generator for test n's setup. */
static void seed_test(int test)
{
    rng_state = test_seed(test, 0, 0);
}
