"""Trials, pair summaries rebuilt from them, pair inputs and Test 2's bias."""
import re

from .common import (COST_MIN_MISSES_PER_PAIR, COUNTERS, INPUT_TESTS, ORDER_MIN_ITEMS, T2_LABELS,
                     T2_ROWS, T2_WORDS, by_type, check, close, ok, test_variants, valid_counts)


def check_counter_keys(record, field, where):
    """The C code always writes every counter, null when it has no value, so
    a missing key would hide a value from the checks."""
    names = sorted(record[field])
    check(names == sorted(COUNTERS), f"{where}: {field} has counters {names}, want {sorted(COUNTERS)}")


def check_trial_counts(t, where):
    """A trial that read its counters: scaled counts follow its raw counts
    and scheduling times."""
    enabled, running = t["enabled_ns"], t["running_ns"]
    check(0 < running <= enabled, f"{where}: running {running} ns, enabled {enabled} ns")
    for name in COUNTERS:
        raw, scaled = t["raw_counts"][name], t["counts"][name]
        check((raw is None) == (scaled is None), f"{where}: {name} raw/scaled mismatch")
        if raw is None:
            continue
        want = raw if running == enabled else int(float(raw) * (enabled / running))
        check(abs(scaled - want) <= 1, f"{where}: {name} scaled {scaled}, raw {raw} gives {want}")


def has_no_counts(t):
    return (all(v is None for v in t["counts"].values()) and
            all(v is None for v in t["raw_counts"].values()))


def check_trials(records):
    """Valid trials: scaled counts follow raw counts and scheduling times;
    other trials have no counts at all."""
    n = 0
    results = {}
    for t in by_type(records, "trial"):
        where = f"trial seq {t['seq']}"
        for field in ("counts", "raw_counts"):
            check_counter_keys(t, field, where)
        key = (t["test"], t["variant"])
        result = int(t["result"])
        check(key not in results or results[key] == result,
              f"{where}: inconsistent result for variant {key}")
        results[key] = result
        if t["perf_status"] != "ok":
            check(has_no_counts(t), f"{where}: status {t['perf_status']} but has counts")
            continue
        check_trial_counts(t, where)
        n += 1
    ok(f"{n} counted trials consistent with their raw counts and scheduling times")


def matched_trials(pair, trials):
    """The pair's (a, b) trials with equal trial indices, from index 0 on."""
    mine = [t for t in trials if t["pair"] == pair["pair"]]
    a = {t["trial"]: t for t in mine if t["variant"] == pair["a"]}
    b = {t["trial"]: t for t in mine if t["variant"] == pair["b"]}
    k = 0
    while k in a and k in b:
        yield a[k], b[k]
        k += 1


def cost_status(delta, open_names, valid):
    """The effective cost's status and value, as pair_cost() decides it."""
    if not valid or not {"cycles", "misses"} <= open_names:
        return "unavailable", None
    if delta["misses"] < COST_MIN_MISSES_PER_PAIR * valid:
        return "inconclusive", None
    return "resolved", delta["cycles"] / delta["misses"]


def rebuild_pair(pair, trials):
    """Pair summary from its trials: matched by trial index within the pair."""
    pairs = valid = 0
    ms_a = ms_b = 0.0
    delta = {}
    open_names = None
    for ta, tb in matched_trials(pair, trials):
        pairs += 1
        ms_a += ta["time_ms"]
        ms_b += tb["time_ms"]
        ca, cb = valid_counts(ta), valid_counts(tb)
        if ca is None or cb is None:
            continue
        valid += 1
        names = set(ca) & set(cb)
        open_names = names if open_names is None else open_names & names
        for name in names:
            delta[name] = delta.get(name, 0.0) + (float(cb[name]) - float(ca[name]))
    open_names = open_names or set()
    delta = {name: (delta[name] if name in open_names else None)
             for name in COUNTERS}
    status, cost = cost_status(delta, open_names, valid)
    slowdown = ms_b / ms_a if ms_a else None
    return {"pairs": pairs, "valid": valid, "time_ms_a": ms_a, "time_ms_b": ms_b,
            "slowdown": slowdown, "delta": delta, "effective_cost": cost,
            "cost_status": status}


# Ratio labels by (test, a, b), as Tests 1 to 4 pass them to emit_pair_ratio(), and the pairs
# whose cost those tests print.
RATIO_LABELS = {(1, 0, 1): "Slowdown",
                (4, 0, 2): "Branch, shuffled vs sorted",
                (4, 0, 1): "Sorted, branchless vs branch",
                (4, 2, 3): "Shuffled, branchless vs branch"}
RATIO_LABELS.update({(2, 3 * k + order, 3 * k + 2): f"{bias} shuffled vs {name}"
                     for k, (bias, _) in enumerate(T2_WORDS)
                     for order, name in enumerate(("periodic", "clustered"))})
RATIO_LABELS.update({(3, 2 * k, 2 * k + 1): f"T={1 << k} shuffled vs cyclic" for k in range(7)})
COST_PAIRS = ((1, 0, 1), (2, 6, 8), (3, 12, 13), (4, 0, 2))


def layout_label(a, b):
    """Tests 7 and 8 name the geometry and both kinds, from row labels such
    as "N=  64 S= 8 P= 0 taken r1"."""
    words_a = re.sub("= +", "=", a["label"]).split()
    words_b = re.sub("= +", "=", b["label"]).split()
    return f"{' '.join(words_a[:3])}: {words_b[3]} vs {words_a[3]}"


def expected_lines(p, variants):
    """The ratio label a pair must have, and whether its test prints its
    effective cost when there is one.  The report check trusts both fields."""
    test, a, b = key = p["test"], p["a"], p["b"]
    if test == 5:
        return "Reference vs de Bruijn 32", True
    if test in (7, 8):
        return layout_label(variants[(test, a)], variants[(test, b)]), False
    return RATIO_LABELS.get(key), key in COST_PAIRS


def check_recorded_lines(p, status, variants, where):
    """An export must not hide a line that its report then lacks."""
    label, has_cost = expected_lines(p, variants)
    check(p["ratio_label"] == label, f"{where}: ratio label {p['ratio_label']!r}, want {label!r}")
    shown = has_cost and status != "unavailable"
    # "is", because 1 == True: the C code only writes true or false.
    check(p["cost_shown"] is shown, f"{where}: cost_shown {p['cost_shown']}, want {shown}")


def check_pairs(records):
    trials = by_type(records, "trial")
    variants = {(v["test"], v["variant"]): v for v in by_type(records, "variant")}
    pairs = by_type(records, "pair")
    for p in pairs:
        want = rebuild_pair(p, trials)
        where = f"pair {p['pair']} (test {p['test']})"
        check_counter_keys(p, "delta", where)
        for field in ("pairs", "valid", "cost_status"):
            check(p[field] == want[field], f"{where}: {field} {p[field]}, rebuilt {want[field]}")
        for field in ("time_ms_a", "time_ms_b", "slowdown", "effective_cost"):
            check(close(p[field], want[field]), f"{where}: {field} {p[field]}, rebuilt {want[field]}")
        for name, value in want["delta"].items():
            check(close(p["delta"][name], value),
                  f"{where}: delta {name} {p['delta'][name]}, rebuilt {value}")
        check_recorded_lines(p, want["cost_status"], variants, where)
    ok(f"{len(pairs)} pair records rebuilt from {len(trials)} trials")


def same_input_allowed(test, label, items):
    """Test 3's single-target sequence is all zeros, so shuffling it cannot
    change it; short inputs can be reordered into themselves."""
    return (test == 3 and label.startswith("T= 1 ")) or items < ORDER_MIN_ITEMS


def records_input(test, v):
    """Whether a row must have an input record: a measured row of a test
    that records inputs."""
    return test in INPUT_TESTS and not (v.get("params") or {}).get("skipped")


def check_inputs_recorded(variants):
    """Every measured row of a test that records inputs has one."""
    for (test, _), v in variants.items():
        if records_input(test, v):
            check(v["pass_items"] is not None and v["input_hash"] is not None,
                  f"Test {test} {v['label']!r}: no input record")


def check_pair_input(p, a, b):
    """Both sides of a pair do the same work on inputs of the same size and
    condition count; a kernel comparison sees one input, an order
    comparison two."""
    where = f"pair {p['pair']} (test {p['test']})"
    check(a["work"] == b["work"], f"{where}: work {a['work']} vs {b['work']}")
    for field in ("pass_items", "cond_true"):
        if a[field] is not None and b[field] is not None:
            check(a[field] == b[field], f"{where}: {field} {a[field]} vs {b[field]}")
    if a["input_hash"] is not None and b["input_hash"] is not None:
        check_input_hashes(p, a, b, where)


def check_input_hashes(p, a, b, where):
    """A kernel comparison sees one input, an order comparison two."""
    if a["kernel"] != b["kernel"]:
        check(a["input_hash"] == b["input_hash"],
              f"{where}: {a['kernel']} and {b['kernel']} see different inputs")
    elif not same_input_allowed(p["test"], a["label"], a["pass_items"]):
        check(a["input_hash"] != b["input_hash"],
              f"{where}: {a['label']!r} and {b['label']!r} have the same input")


def check_pair_inputs(records, variants):
    """Rows of the tests that record inputs have one, and every pair
    compares matching inputs (check_pair_input())."""
    check_inputs_recorded(variants)
    pairs = by_type(records, "pair")
    for p in pairs:
        check_pair_input(p, variants[(p["test"], p["a"])], variants[(p["test"], p["b"])])
    ok(f"{len(pairs)} pairs compare equal work and matching inputs")


def check_constant_row(v, value, where):
    """A constant control: no ones, or every item one."""
    want = 0 if value == "0" else v["pass_items"]
    check(v["cond_true"] == want, f"{where}: cond_true {v['cond_true']}, want {want}")


def check_bias_row(v, expected, per_bias):
    """One Test 2 row has its variant's fixed label and exactly that bias's
    ones per pass; records its count in per_bias."""
    where = f"Test 2 {v['label']!r}"
    check(v["cond_true"] is not None and v["pass_items"] is not None, f"{where}: no input record")
    words = v["label"].split()
    check(words == expected.split(), f"{where}: unexpected label, want {expected!r}")
    if words[0] == "Constant":
        check_constant_row(v, words[1], where)
        return
    num, den = (int(x) for x in words[0].split("/"))
    check(v["cond_true"] * den == v["pass_items"] * num,
          f"{where}: {v['cond_true']} of {v['pass_items']} is not {num}/{den}")
    per_bias.setdefault(words[0], set()).add(v["cond_true"])


def check_bias(variants):
    """Test 2: each row has its fixed label and exactly its bias's ones per
    pass, and one bias's three orders share one count."""
    rows = test_variants(variants, 2)
    if not rows:
        return
    check(len(rows) == T2_ROWS, f"Test 2: {len(rows)} rows, want {T2_ROWS}")
    check(set(rows) == set(range(T2_ROWS)), f"Test 2: variants {sorted(rows)}, want 0-{T2_ROWS - 1}")
    per_bias = {}
    for k, v in rows.items():
        check_bias_row(v, T2_LABELS[k], per_bias)
    for bias, counts in per_bias.items():
        check(len(counts) == 1, f"Test 2 bias {bias}: orders differ in ones per pass {sorted(counts)}")
    ok(f"Test 2: {len(rows)} rows have their exact bias")
