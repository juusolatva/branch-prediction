"""Constants, failures, record access and helpers shared by every check."""
import json
import math

COST_MIN_MISSES_PER_PAIR = 1000.0
COUNTERS = ("branches", "misses", "cycles")    # counter_descs[] in C
# Test 2's rows by variant number, as t2_labels[] in C (spacing collapsed):
# three orders of each bias, then the constant controls.
T2_WORDS = (("1/16", "1000000000000000"), ("1/4", "1000"), ("1/2", "10"),
            ("3/4", "1110"), ("15/16", "1111111111111110"))
T2_LABELS = tuple(f"{bias} {order}" for bias, word in T2_WORDS
                  for order in (f"periodic {word}", "clustered", "shuffled")
                  ) + ("Constant 0", "Constant 1")
T2_ROWS = len(T2_LABELS)
INPUT_TESTS = (1, 2, 3, 4, 5, 8)   # tests whose measured rows record their input
T5_MIN_MEASURE_PERIODS = 64
T5_FAMILIES = ("random-words", "constant-0", "alternating", "de-bruijn", "balanced-ref")
# Below this many items per pass, two orders of one multiset can coincide
# (one element; a 1/16 bias over 16 elements), so they may hash alike.
ORDER_MIN_ITEMS = 1024
PROFILES = ("quick", "standard", "research")
TEST_IDS = {1: "threshold-sum", 2: "bias-ordering", 3: "indirect-dispatch",
            4: "branch-vs-branchless", 5: "pattern-matrix", 6: "loop-exits",
            7: "branch-throughput", 8: "taken-working-set"}
REVISIONS = (4, 5, 6, 7, 8)
FIRST_REVISION = {7: 5, 8: 6}   # tests added after revision 4
T7_KINDS = ("jump", "taken", "not-taken", "fill")
T7_PAIRS = ((0, 1), (3, 2))    # (control, tested) kinds of one geometry
T7_CURVE = "**Throughput by layout:**"
T8_ORDERS = ("sequential", "permuted")
T8_CURVE = "**Working-set curve:**"
LOOP_CURVE = "**Loop-exit curve:**"
REPLICATED = 8                  # first revision with layout replicas
REPLICAS = {"quick": 2, "standard": 4, "research": 4}
REPLICA_SPREAD_LIMIT = 1.25     # REPLICA_SPREAD_LIMIT / REPLICA_RANGE_LIMIT in C
REPLICA_RANGE_LIMIT = 0.10
COST_LABEL = "**Effective extra cycles per additional miss:**"
MASK64 = (1 << 64) - 1


class Failure(Exception):
    pass


def ok(msg):
    print("ok   " + msg)


def check(cond, msg):
    if not cond:
        raise Failure(msg)


def close(a, b):
    if a is None or b is None:
        return a is None and b is None
    return math.isclose(a, b, rel_tol=1e-12, abs_tol=1e-12)


def load(path):
    records = []
    with open(path, encoding="utf-8") as f:
        for n, line in enumerate(f, 1):
            try:
                records.append(json.loads(line))
            except json.JSONDecodeError as e:
                raise Failure(f"{path}:{n}: not JSON ({e})")
    check(records, f"{path}: empty export")
    return records


def by_type(records, kind):
    return [r for r in records if r.get("type") == kind]


def unique_records(records, kind, key):
    result = {}
    for r in by_type(records, kind):
        identity = key(r)
        check(identity not in result, f"duplicate {kind} identity {identity}")
        result[identity] = r
    return result


def test_variants(variants, test):
    """{variant number: record} of one test."""
    return {k: v for (t, k), v in variants.items() if t == test}


def variant_trials(trials, test, variant):
    return [t for t in trials if t["test"] == test and t["variant"] == variant]


def test_results(records, test):
    """{variant: set of trial results} of one test."""
    results = {}
    for t in by_type(records, "trial"):
        if t["test"] == test:
            results.setdefault(t["variant"], set()).add(t["result"])
    return results


def valid_counts(trial):
    """Counter values of a trial that read its counters, else None."""
    if trial["perf_status"] != "ok":
        return None
    return {k: v for k, v in trial["counts"].items() if v is not None}


def trial_cycles(trial):
    return (valid_counts(trial) or {}).get("cycles")


def representative(trials):
    """Lower-middle trial by time, as median_trial() picks it (stable sort)."""
    ordered = sorted(trials, key=lambda t: t["time_ms"])
    return ordered[(len(ordered) - 1) // 2], ordered[0], ordered[-1]


def median(values):
    """Median as median_of() in C: the mean of the middle two for even n."""
    v = sorted(values)
    n = len(v)
    return v[n // 2] if n % 2 else (v[n // 2 - 1] + v[n // 2]) / 2


def fnv1a64(data):
    h = 0xCBF29CE484222325
    for byte in data:
        h = ((h ^ byte) * 0x100000001B3) & MASK64
    return h


def splitmix64(x):
    x = (x + 0x9e3779b97f4a7c15) & MASK64
    x = ((x ^ (x >> 30)) * 0xbf58476d1ce4e5b9) & MASK64
    x = ((x ^ (x >> 27)) * 0x94d049bb133111eb) & MASK64
    return x ^ (x >> 31)


def stream_rng(seed, config, site, test=5):
    """xorshift64 from test_seed(test, config, site), as in branch_bench.c."""
    state = splitmix64(splitmix64(splitmix64(seed ^ splitmix64(test)) ^ config) ^ site)
    state = state or 0xdeadbeefcafe1234
    while True:
        state ^= (state << 13) & MASK64
        state ^= state >> 7
        state ^= (state << 17) & MASK64
        yield state


def rng_below(rng, bound):
    """A draw below `bound` without modulo bias, as rng_below() in C."""
    reject = ((1 << 64) - bound) % bound
    draw = next(rng)
    while draw < reject:
        draw = next(rng)
    return draw % bound
