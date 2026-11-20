#!/usr/bin/env python3
"""Checks a branch_bench --json export (schema 2) against its own trials.

Rebuilds every pair summary from the trial records, independently of the
C code, and compares it with the pair records, and checks each trial's
scaled counts against its raw counts and scheduling times.  With --report,
also checks that the Markdown report shows the same medians, ranges,
counter columns, Miss %, misses per item, ratios, effective-cost lines
(resolved and inconclusive), Tests 1 and 4's condition-count line and
Test 5's matrices, Test 6's loop-exit curve and the curve tables of Tests
7 and 8.
Every selected test must have a test record with its id, every Test 6 row
its loop parameters and every Test 5 row its cell parameters, one
footprint per N in a group, and exposure records that match a replay of
its training.  Every Test 7 and 8 layout is emitted again here,
independently of the C emitter (Test 8's routes rebuilt from the seed),
and must match its recorded hash or input, size, boundary counts or route
statistics, and branch totals.  Revision 4 exports (Tests 1-6), revision 5
exports (also Test 7), revision 6 exports (also Test 8), revision 7
exports (fixed kernel loop alignment, same records) and revision 8 exports
(Tests 7-8 replicated: every layout mapped R times, one row per geometry
and replica) are accepted.  For revision 8 it also checks that a
geometry's replicas share their bytes and page offsets at distinct
addresses, that mappings were made replica-major and pairs measured
replica by replica in alternating direction, and the ratio lines and
curve tables' replica summaries (median, range, spread and the
replica-dependence flag from the meta thresholds).

Input records: every measured row of Tests 1-5 and 8 must have one.  Both rows of
a pair must have equal work and, where recorded, equal item and
condition-true counts; a pair that compares two kernels must see the same
input hash, and a pair that compares two orders of one kernel different
ones (except Test 3's single-target pair and inputs below 1024 items).  Test 2 must have all 17 rows
with their exact bias.  These counts are what the C code recorded, so they
catch a broken export or wiring, not a wrong buffer; the C code checks the
buffers themselves.  The run must not have flagged a result mismatch
(meta results_ok).

Every check must have something to compare: an empty export or report
fails.  Standard library only.  The schema, revision and the constants
below must change together with branch_bench.c (JSON_SCHEMA,
BENCH_REVISION, COST_MIN_MISSES_PER_PAIR, T2_ROWS).

Usage: check_export.py EXPORT [--report REPORT.md] [--kernel-counts FILE]
                       [--code-manifest MANIFEST --binary BINARY]
                       [--same-results OTHER --test N]
                       [--different-results OTHER --test N]

Prints "ok   <check>" lines and exits 0, or "FAIL <reason>" and exits 1.
"""
import argparse
import json
import math
import sys

COST_MIN_MISSES_PER_PAIR = 1000.0
T2_ROWS = 17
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
REPLICATED = 8                  # first revision with layout replicas
REPLICAS = {"quick": 2, "standard": 4, "research": 4}
REPLICA_SPREAD_LIMIT = 1.25     # REPLICA_SPREAD_LIMIT / REPLICA_RANGE_LIMIT in C
REPLICA_RANGE_LIMIT = 0.10
COST_LABEL = "**Effective extra cycles per additional miss:**"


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


def expected_t5(profile, backend=None):
    """Revision 4 grids, independently enumerated from the release contract."""
    small, large = (1, 4, 16, 64), (256, 512)
    groups = {
        "quick": ((small, (8, 32), 256), (large, (16,), 96)),
        "standard": ((small, (8, 16, 32, 64, 128, 256), 256), (large, (16, 32, 48), 96)),
        "research": ((small, (8, 12, 16, 24, 32, 48, 64, 96, 128, 192, 256), 768),
                     (large, (16, 32, 48), 96), ((1,), (512, 1024, 4096, 16384, 65536), 65536)),
    }[profile]
    exposures = {"quick": (8,), "standard": (512,), "research": (8, 64, 512)}[profile]
    rows = [(n, l, blocks, e, 0, g) for e in exposures
            for g, (ns, ls, blocks) in enumerate(groups) for n in ns for l in ls]
    db = (32, 2048) if profile == "quick" else (32, 64, 128, 256, 512, 1024, 2048)
    rows += [(1, l, 65536, exposures[-1], family, len(groups))
             for family, l in [(1, 2), (2, 2)] + [(3, l) for l in db] + [(4, 65536)]]
    if backend == 'c':
        rows = [r for r in rows if r[0] == 1] + [r for r in rows if r[0] > 1]
    return rows


def expected_t6(profile):
    standard = (1, 2, 3, 4, 8, 16, 32, 34, 35, 36, 40, 44, 48, 64, 74, 75, 92, 94, 96, 256)
    counts = {"quick": (1, 2, 4, 16, 64, 256), "standard": standard,
              "research": tuple(range(1, 161)) + (192, 256, 384, 512)}[profile]
    return [(c, 1) for c in counts] + ([(c, 2) for c in standard] if profile == "research" else [])


def expected_t7(profile):
    """Test 7's grid in measurement order: (N, P, S, kind)."""
    ns, ss, ps = {
        "quick": ((64,), (8, 64), (0,)),
        "standard": ((64, 1024), (8, 16, 32, 64), (0, 28)),
        "research": ((16, 64, 256, 1024, 4096), (8, 16, 32, 64), (0, 4, 28, 60)),
    }[profile]
    return [(n, p, s, k) for n in ns for p in ps for s in ss for k in range(len(T7_KINDS))]


def layout_replicas(meta):
    """Mappings per layout geometry: the profile's replicas from revision 8,
    one before."""
    return REPLICAS[meta["profile"]] if meta["revision"] >= REPLICATED else 1


def replicated(grid, meta):
    """A layout grid's rows, row-major: every geometry cell, then replica."""
    return [c + (r,) for c in grid for r in range(layout_replicas(meta))]


def t7_budget(profile):
    return 1 << (18 if profile == "quick" else 24)


def t7_native(records):
    """Whether the build can execute generated layouts: its layout_chain
    kernel declares a generated backend for this machine's architecture."""
    kernels = {k["id"]: k for k in by_type(records, "kernel")}
    backend = kernels.get("layout_chain", {}).get("backend")
    check(backend in ("none", "generated-" + str(records[0].get("arch"))),
          f"layout_chain backend {backend!r} does not fit arch {records[0].get('arch')!r}")
    return backend != "none"


def expected_t8(profile):
    """Test 8's grid in measurement order: (N, S, order)."""
    ns, ss = {
        "quick": ((16, 256, 4096), (8, 64)),
        "standard": ((16, 64, 256, 1024, 2048, 4096, 8192, 16384, 32768), (8, 16, 64)),
        "research": (tuple(1 << k for k in range(4, 16)), (8, 16, 32, 64)),
    }[profile]
    return [(n, s, o) for n in ns for s in ss for o in (0, 1)]


def layout_variant_ids(records, variants, test, grid, cell, partner):
    """{cell: variant} of a layout test (7 or 8) after checking that
    measured rows come first in grid order and skipped rows after them,
    and that both rows of every pair (partner(cell)) agree."""
    native = t7_native(records)
    rows = {k: v for (t, k), v in variants.items() if t == test}
    by_cell = {}
    for k, v in rows.items():
        c = cell(v.get("params") or {})
        check(c in grid and c not in by_cell, f"Test {test} variant {k}: cell {c} is not one grid cell")
        by_cell[c] = k
    check(set(by_cell) == set(grid), f"Test {test}: rows differ from the grid")
    skipped = [c for c in grid if (rows[by_cell[c]].get("params") or {}).get("skipped")]
    order = [c for c in grid if c not in skipped] + skipped
    check([by_cell[c] for c in order] == list(range(len(grid))),
          f"Test {test}: variants are not numbered measured-first in grid order")
    for c in grid:
        prm = rows[by_cell[c]]["params"]
        other = rows[by_cell[partner(c)]]["params"]
        check(prm["skipped"] == other["skipped"], f"Test {test} {c}: pair is partly skipped")
        check(prm["reason"] in ((1, 2, 3) if prm["skipped"] else (0,)),
              f"Test {test} {c}: skip reason {prm['reason']}")
        check((prm["reason"] == 1) == (not native),
              f"Test {test} {c}: backend skip state differs from the build's layout backend")
    return by_cell


def t7_partner(kind):
    return [b for a, b in T7_PAIRS if a == kind] + [a for a, b in T7_PAIRS if b == kind]


def t7_variant_ids(records, variants):
    """{(N, P, S, kind, replica): variant} of Test 7 (replica 0 before
    revision 8)."""
    return layout_variant_ids(
        records, variants, 7, replicated(expected_t7(records[0]["profile"]), records[0]),
        lambda prm: (prm.get("N"), prm.get("placement"), prm.get("spacing"), prm.get("kind"),
                     prm.get("replica", 0)),
        lambda c: c[:3] + tuple(t7_partner(c[3])) + (c[4],))


def t8_variant_ids(records, variants):
    """{(N, S, order, replica): variant} of Test 8."""
    return layout_variant_ids(
        records, variants, 8, replicated(expected_t8(records[0]["profile"]), records[0]),
        lambda prm: (prm.get("N"), prm.get("spacing"), prm.get("order"), prm.get("replica", 0)),
        lambda c: c[:2] + (1 - c[2], c[3]))


def layout_skipped(variants, test, ids):
    return {(test, v) for v in ids.values() if variants[(test, v)]["params"]["skipped"]}


def check_structure(records):
    meta = records[0]
    check(meta.get("type") == "meta", "first record is not meta")
    unique_records(records, "meta", lambda r: 0)
    check(meta.get("schema") == 2, f"schema {meta.get('schema')}, want 2")
    check(meta.get("revision") in REVISIONS, f"revision {meta.get('revision')}, want one of {REVISIONS}")
    check(meta.get("profile") in PROFILES, f"profile {meta.get('profile')!r}, want one of {PROFILES}")
    if meta["revision"] >= REPLICATED:
        check(meta.get("profile_revision") == 4, f"profile_revision {meta.get('profile_revision')}, want 4")
        check(meta.get("replica_spread_limit") == REPLICA_SPREAD_LIMIT and
              meta.get("replica_range_limit") == REPLICA_RANGE_LIMIT,
              "meta replica thresholds differ from the checker's")
    check(meta.get("results_ok") is True,
          "meta results_ok is not true: a kernel result differed from its reference")
    check(type(meta.get("trials")) is int and 1 <= meta["trials"] <= 99, "invalid trial count")
    selected = meta.get("tests", [])
    check(selected and len(selected) == len(set(selected)) and set(selected) <= set(TEST_IDS),
          "invalid selected tests")
    for n, first in FIRST_REVISION.items():
        check(meta["revision"] >= first or n not in selected, f"Test {n} needs revision {first}")
    kernels = unique_records(records, "kernel", lambda r: r["id"])
    variants = unique_records(records, "variant", lambda r: (r["test"], r["variant"]))
    tests = unique_records(records, "test", lambda r: r["test"])
    pairs = unique_records(records, "pair", lambda r: r["pair"])
    unique_records(records, "trial", lambda r: r["seq"])
    unique_records(records, "trial", lambda r: (r["test"], r["pair"], r["variant"], r["trial"]))
    check(set(tests) == set(selected), f"test records {sorted(tests)} differ from selected tests {selected}")
    for n, t in tests.items():
        check(t.get("id") == TEST_IDS[n], f"Test {n}: incorrect test id")
    check(all(r.get("type") in ("meta", "test", "kernel", "variant", "trial", "pair") for r in records),
          "unknown record type")
    check(all(v["test"] in selected for v in variants.values()), "variant outside selected tests")
    wanted_pairs = set()
    skipped = set()
    for n in selected:
        count = {1: 2, 2: 17, 3: 14, 4: 4, 5: len(expected_t5(meta['profile'])),
                 6: len(expected_t6(meta['profile'])),
                 7: len(expected_t7(meta['profile'])) * layout_replicas(meta),
                 8: len(expected_t8(meta['profile'])) * layout_replicas(meta)}[n]
        size_skip = (n == 2 and meta["size"] % 16 != 0) or (n == 3 and meta["size"] % 64 != 0)
        want = set() if size_skip else set(range(count))
        got = {v for t, v in variants if t == n}
        check(got == want, f"Test {n}: variant set {sorted(got)}, expected {sorted(want)}")
        if size_skip:
            continue
        grid5 = expected_t5(meta['profile'], meta['kernel_backend'])
        layout_pairs = []
        if n == 7:
            ids = t7_variant_ids(records, variants)
            skipped |= layout_skipped(variants, 7, ids)
            # Each pair is measured or skipped on its own (layout_variant_ids()
            # checks that both members agree), so test its own control row.
            layout_pairs = [(ids[c[:3] + (a, c[4])], ids[c[:3] + (b, c[4])]) for c in ids if c[3] == 0
                            for a, b in T7_PAIRS if (7, ids[c[:3] + (a, c[4])]) not in skipped]
        if n == 8:
            ids = t8_variant_ids(records, variants)
            skipped |= layout_skipped(variants, 8, ids)
            layout_pairs = [(ids[c], ids[c[:2] + (1, c[3])]) for c in ids
                            if c[2] == 0 and (8, ids[c]) not in skipped]
        members = {1: [(0, 1)], 2: [(3*b+a, 3*b+2) for b in range(5) for a in (0, 1)],
                   3: [(2*i, 2*i+1) for i in range(7)], 4: [(0, 2), (0, 1), (2, 3)],
                   5: [(next(i for i, r in enumerate(grid5) if r[4] == 3 and r[1] == 32),
                        next(i for i, r in enumerate(grid5) if r[4] == 4))], 6: [],
                   7: layout_pairs, 8: layout_pairs}[n]
        wanted_pairs.update((n, a, b) for a, b in members)
        if n == 5:
            minimum = 1 << (16 if meta['profile'] == 'quick' else 22)
            budget = 1 << {'quick': 24, 'standard': 27, 'research': 28}[meta['profile']]
            for v, expected in enumerate(grid5):
                row = variants[(5, v)]
                prm = row.get('params') or {}
                keys = ('N', 'L', 'blocks', 'exposure', 'family', 'group')
                check(tuple(prm.get(k) for k in keys) == expected, f"Test 5 variant {v}: incorrect grid cell")
                sites, period, blocks, exposure, family, _ = expected
                passes = max((minimum + sites*blocks-1)//(sites*blocks),
                             (64*period + blocks-1)//blocks) if family == 0 else 64
                reason = 2 if meta['kernel_backend'] == 'c' and sites > 1 else (
                    1 if sites * (exposure*period + blocks*passes) > budget else 0)
                check(prm.get('passes') == passes, f"Test 5 variant {v}: incorrect passes")
                check(prm.get('reason') == reason and prm.get('skipped') == int(reason != 0),
                      f"Test 5 variant {v}: incorrect skip state")
                if reason:
                    skipped.add((5, v))
        if n == 6:
            budget = 1 << (18 if meta['profile'] == 'quick' else 24)
            for v, (c, body) in enumerate(expected_t6(meta['profile'])):
                prm = variants[(6, v)].get('params') or {}
                check((prm.get('C'), prm.get('body'), prm.get('loops')) == (c, body, budget//c),
                      f"Test 6 variant {v}: incorrect grid cell")
    comparisons = [(p['test'], p['a'], p['b']) for p in pairs.values()]
    check(len(comparisons) == len(set(comparisons)) and set(comparisons) == wanted_pairs,
          "pair comparisons differ from expected comparisons")
    expected_streams = {}
    for p in pairs.values():
        for v in (p['a'], p['b']):
            expected_streams[(p['test'], p['pair'], v)] = set(range(meta['trials']))
    for key, v in variants.items():
        if key in skipped:
            check(v['kernel'] is None and v['work'] == 0 and v['pass_items'] is None and
                  v['input_hash'] is None, f"skipped variant {key} has work, kernel or input")
            continue
        check(v['kernel'] in kernels, f"variant {key}: no kernel {v['kernel']}")
        if not any(t == key[0] and variant == key[1] for t, _, variant in expected_streams):
            expected_streams[(key[0], None, key[1])] = set(range(meta['trials']))
    observed = {}
    trials = by_type(records, 'trial')
    check(trials, 'export has no trial records')
    for t in trials:
        stream = (t['test'], t['pair'], t['variant'])
        check(stream in expected_streams, f"trial seq {t['seq']}: unexpected stream or pair member {stream}")
        observed.setdefault(stream, set()).add(t['trial'])
    check(set(observed) == set(expected_streams), 'missing measurement streams')
    for stream, indices in expected_streams.items():
        check(observed[stream] == indices, f"stream {stream}: trial indices {sorted(observed[stream])}, expected {sorted(indices)}")
    check(sorted(t['seq'] for t in trials) == list(range(len(trials))), 'trial sequence is not contiguous')
    ok('structure: unique records, selected tests, complete grids, comparisons and trial streams')
    return variants


def check_trials(records):
    """Valid trials: scaled counts follow raw counts and scheduling times;
    other trials have no counts at all."""
    n = 0
    results = {}
    for t in by_type(records, "trial"):
        where = f"trial seq {t['seq']}"
        key = (t["test"], t["variant"])
        result = int(t["result"])
        check(key not in results or results[key] == result,
              f"{where}: inconsistent result for variant {key}")
        results[key] = result
        if t["perf_status"] != "ok":
            check(all(v is None for v in t["counts"].values()) and
                  all(v is None for v in t["raw_counts"].values()),
                  f"{where}: status {t['perf_status']} but has counts")
            continue
        enabled, running = t["enabled_ns"], t["running_ns"]
        check(0 < running <= enabled, f"{where}: running {running} ns, enabled {enabled} ns")
        for name, raw in t["raw_counts"].items():
            scaled = t["counts"][name]
            check((raw is None) == (scaled is None), f"{where}: {name} raw/scaled mismatch")
            if raw is None:
                continue
            want = raw if running == enabled else int(float(raw) * (enabled / running))
            check(abs(scaled - want) <= 1, f"{where}: {name} scaled {scaled}, raw {raw} gives {want}")
        n += 1
    ok(f"{n} counted trials consistent with their raw counts and scheduling times")


def valid_counts(trial):
    """Counter values of a trial that read its counters, else None."""
    if trial["perf_status"] != "ok":
        return None
    return {k: v for k, v in trial["counts"].items() if v is not None}


def rebuild_pair(pair, trials):
    """Pair summary from its trials: matched by trial index within the pair."""
    mine = [t for t in trials if t["pair"] == pair["pair"]]
    a = {t["trial"]: t for t in mine if t["variant"] == pair["a"]}
    b = {t["trial"]: t for t in mine if t["variant"] == pair["b"]}
    pairs = valid = 0
    ms_a = ms_b = 0.0
    delta = {}
    open_names = None
    k = 0
    while k in a and k in b:
        pairs += 1
        ms_a += a[k]["time_ms"]
        ms_b += b[k]["time_ms"]
        ca, cb = valid_counts(a[k]), valid_counts(b[k])
        if ca is not None and cb is not None:
            valid += 1
            names = set(ca) & set(cb)
            open_names = names if open_names is None else open_names & names
            for name in names:
                delta[name] = delta.get(name, 0.0) + (float(cb[name]) - float(ca[name]))
        k += 1
    open_names = open_names or set()
    delta = {name: (delta[name] if name in open_names else None)
             for name in pair["delta"]}
    if not valid or not {"cycles", "misses"} <= open_names:
        status, cost = "unavailable", None
    elif delta["misses"] < COST_MIN_MISSES_PER_PAIR * valid:
        status, cost = "inconclusive", None
    else:
        status, cost = "resolved", delta["cycles"] / delta["misses"]
    slowdown = ms_b / ms_a if ms_a else None
    return {"pairs": pairs, "valid": valid, "time_ms_a": ms_a, "time_ms_b": ms_b,
            "slowdown": slowdown, "delta": delta, "effective_cost": cost,
            "cost_status": status}


def check_pairs(records):
    trials = by_type(records, "trial")
    pairs = by_type(records, "pair")
    for p in pairs:
        want = rebuild_pair(p, trials)
        where = f"pair {p['pair']} (test {p['test']})"
        for field in ("pairs", "valid", "cost_status"):
            check(p[field] == want[field], f"{where}: {field} {p[field]}, rebuilt {want[field]}")
        for field in ("time_ms_a", "time_ms_b", "slowdown", "effective_cost"):
            check(close(p[field], want[field]), f"{where}: {field} {p[field]}, rebuilt {want[field]}")
        for name, value in want["delta"].items():
            check(close(p["delta"][name], value),
                  f"{where}: delta {name} {p['delta'][name]}, rebuilt {value}")
    ok(f"{len(pairs)} pair records rebuilt from {len(trials)} trials")


def same_input_allowed(test, label, items):
    """Test 3's single-target sequence is all zeros, so shuffling it cannot
    change it; short inputs can be reordered into themselves."""
    return (test == 3 and label.startswith("T= 1 ")) or items < ORDER_MIN_ITEMS


def check_pair_inputs(records, variants):
    """Rows of the tests that record inputs have one; both sides of a pair
    do the same work on inputs of the same size and condition count; a
    kernel comparison sees one input, an order comparison two."""
    for (test, _), v in variants.items():
        if test in INPUT_TESTS and not (v.get("params") or {}).get("skipped"):
            check(v["pass_items"] is not None and v["input_hash"] is not None,
                  f"Test {test} {v['label']!r}: no input record")
    pairs = by_type(records, "pair")
    for p in pairs:
        a, b = variants[(p["test"], p["a"])], variants[(p["test"], p["b"])]
        where = f"pair {p['pair']} (test {p['test']})"
        check(a["work"] == b["work"], f"{where}: work {a['work']} vs {b['work']}")
        for field in ("pass_items", "cond_true"):
            if a[field] is not None and b[field] is not None:
                check(a[field] == b[field], f"{where}: {field} {a[field]} vs {b[field]}")
        if a["input_hash"] is None or b["input_hash"] is None:
            continue
        if a["kernel"] != b["kernel"]:
            check(a["input_hash"] == b["input_hash"],
                  f"{where}: {a['kernel']} and {b['kernel']} see different inputs")
        elif not same_input_allowed(p["test"], a["label"], a["pass_items"]):
            check(a["input_hash"] != b["input_hash"],
                  f"{where}: {a['label']!r} and {b['label']!r} have the same input")
    ok(f"{len(pairs)} pairs compare equal work and matching inputs")


def check_bias(variants):
    """Test 2: each row has exactly its bias's ones per pass, a periodic
    row's word has that bias, and one bias's three orders share one count."""
    rows = {k: v for k, v in variants.items() if k[0] == 2}
    if not rows:
        return
    check(len(rows) == T2_ROWS, f"Test 2: {len(rows)} rows, want {T2_ROWS}")
    per_bias = {}
    for v in rows.values():
        where = f"Test 2 {v['label']!r}"
        check(v["cond_true"] is not None and v["pass_items"] is not None, f"{where}: no input record")
        words = v["label"].split()
        check(len(words) >= 2, f"{where}: unexpected label")
        if words[0] == "Constant":
            want = 0 if words[1] == "0" else v["pass_items"]
            check(v["cond_true"] == want, f"{where}: cond_true {v['cond_true']}, want {want}")
            continue
        try:
            num, den = (int(x) for x in words[0].split("/"))
        except ValueError:
            raise Failure(f"{where}: label does not start with a bias")
        check(v["cond_true"] * den == v["pass_items"] * num,
              f"{where}: {v['cond_true']} of {v['pass_items']} is not {num}/{den}")
        if words[1] == "periodic":
            word = words[2]
            check(word.count("1") * den == len(word) * num, f"{where}: word {word} is not {num}/{den}")
        per_bias.setdefault(words[0], set()).add(v["cond_true"])
    for bias, counts in per_bias.items():
        check(len(counts) == 1, f"Test 2 bias {bias}: orders differ in ones per pass {sorted(counts)}")
    ok(f"Test 2: {len(rows)} rows have their exact bias")


def report_sections(path):
    """Report text per test number, from each "### Test N " heading on."""
    sections = {}
    current = None
    with open(path, encoding="utf-8") as f:
        for line in f:
            if line.startswith("### "):
                current = None
                words = line.split()
                if len(words) > 2 and words[1] == "Test" and words[2].isdigit():
                    current = int(words[2])
                    check(current not in sections, f"duplicate Test {current} section")
                    sections[current] = []
            if current is not None:
                sections[current].append(line)
    return {n: "".join(lines) for n, lines in sections.items()}


def representative(trials):
    """Lower-middle trial by time, as median_trial() picks it (stable sort)."""
    ordered = sorted(trials, key=lambda t: t["time_ms"])
    return ordered[(len(ordered) - 1) // 2], ordered[0], ordered[-1]


def cells(line):
    return [c.strip() for c in line.strip().strip("|").split("|")]


def variant_table(section, column):
    """All rows of tables with the requested Variant header column."""
    header = None
    rows = []
    for line in section.splitlines():
        if line.startswith('| Variant |'):
            header = cells(line)
        elif not line.startswith('|'):
            header = None
        elif header and column in header and not line.startswith('|---'):
            rows.append((header, cells(line)))
    return rows


def table_row(section, label, column="Time (ms)"):
    found = [(header, row) for header, row in variant_table(section, column) if row[0] == label]
    check(len(found) <= 1, f"duplicate table row {label!r}")
    return found[0] if found else (None, None)


def miss_rate_valid(meta, counts):
    """Miss % is shown only for counted branches and misses of one known
    population (branch_bench.c's miss_rate_valid())."""
    sem = {c["name"]: c["semantics"] for c in meta["counters"]}
    b, m = counts.get("branches"), counts.get("misses")
    return (b is not None and m is not None and b > 0 and
            sem.get("branches") == sem.get("misses") and
            sem.get("branches") not in (None, "unknown"))


def expected_cells(meta, trial, work, unit):
    """Counter, Miss % and misses-per-item cells as report_table() prints them."""
    counts = trial["counts"]
    want = {}
    for header, name in (("Cycles", "cycles"), ("Branches", "branches"), ("Misses", "misses")):
        want[header] = "–" if counts[name] is None else str(counts[name])
    if miss_rate_valid(meta, counts):
        want["Miss %"] = f"{100.0 * counts['misses'] / counts['branches']:.1f}%"
    else:
        want["Miss %"] = "–"
    misses = counts["misses"]
    if misses is None:
        want[f"Misses/{unit}"] = "–"
    else:
        want[f"Misses/{unit}"] = f"{misses / work:.3f}" if work else "0.000"
    return want


def cost_line(p):
    """The effective-cost line print_pair_cost() writes for a pair."""
    if p["cost_status"] == "inconclusive":
        return (f"{COST_LABEL} inconclusive (Δcycles {p['delta']['cycles']:+.0f}, "
                f"Δmisses {p['delta']['misses']:+.0f} over {p['valid']} valid pair(s))")
    text = f"{COST_LABEL} {p['effective_cost']:.1f} cycles"
    if p["valid"] < p["pairs"]:
        text += f" ({p['valid']} of {p['pairs']} pairs)"
    return text


LOOP_PARAMS = ("C", "loops", "iters", "body")
LOOP_CURVE = "**Loop-exit curve:**"


def check_loop_params(variants):
    """Test 6: every row is one trip count C run `loops` times, and its work
    is the completed loops."""
    rows = [v for (t, _), v in variants.items() if t == 6]
    for v in rows:
        where = f"Test 6 {v['label']!r}"
        prm = v.get("params") or {}
        check(all(k in prm for k in LOOP_PARAMS), f"{where}: params {prm}, want {LOOP_PARAMS}")
        check(prm["iters"] == prm["C"] * prm["loops"],
              f"{where}: iters {prm['iters']} is not C × loops = {prm['C'] * prm['loops']}")
        check(v["work"] == prm["loops"] and v["unit"] == "loop",
              f"{where}: work {v['work']} {v['unit']}, want {prm['loops']} loop")
    if rows:
        ok(f"Test 6: {len(rows)} rows have consistent loop parameters")


def curve_table(section):
    """The loop-exit curve's table lines (header first), or []."""
    check(section.count(LOOP_CURVE) <= 1, "duplicate loop-exit curve")
    if LOOP_CURVE not in section:
        return []
    lines = []
    for line in section[section.index(LOOP_CURVE):].splitlines()[1:]:
        if line.startswith("|"):
            lines.append(line)
        elif lines:
            break
    return lines


def check_loop_curve(records, variants, sections):
    """Test 6's curve: one row per variant, its cycles per inner iteration
    and misses per completed loop from the median trial; returns how many
    rows were compared."""
    lines = curve_table(sections.get(6, ""))
    check(lines, "Test 6: report lacks the loop-exit curve")
    curve = "\n".join(lines)
    trials = by_type(records, "trial")
    rows = 0
    for (test, variant), v in variants.items():
        if test != 6:
            continue
        where = f"Test 6 loop curve {v['label']}"
        prm = v["params"]
        mine = [t for t in trials if t["test"] == 6 and t["variant"] == variant]
        med = representative(mine)[0]
        header, row = table_row(curve, v["label"], "Cycles/iter")
        check(row is not None, f"{where}: no curve row")
        col = dict(zip(header, row))
        cycles, misses = med["counts"]["cycles"], med["counts"]["misses"]
        want = {
            "C": str(prm["C"]), "Iterations": str(prm["iters"]), "Loops": str(prm["loops"]),
            "Cycles/iter": "–" if cycles is None else f"{cycles / prm['iters']:.3f}",
            "Misses/loop": "–" if misses is None else f"{misses / prm['loops']:.3f}",
        }
        for name, cell in want.items():
            check(col.get(name) == cell, f"{where}: {name} {col.get(name)}, median trial gives {cell}")
        rows += 1
    check(len(lines) - 2 == rows, f"Test 6: curve has {len(lines) - 2} rows for {rows} variants")
    return rows


T5_PARAMS = ("N", "L", "blocks", "passes", "exposure", "family", "group", "data_bytes",
             "skipped", "reason")


def t5_variants(variants):
    return {k: v for (t, k), v in variants.items() if t == 5}


def check_t5_params(variants):
    """Test 5: each measured row runs N sites over whole periods of L, long
    enough, with the ones it recorded; each N keeps one data footprint
    across the periods of its group and exposure."""
    rows = t5_variants(variants)
    footprint = {}
    for v in rows.values():
        where = f"Test 5 {v['label']!r}"
        prm = v.get("params") or {}
        check(all(k in prm for k in T5_PARAMS), f"{where}: params {prm}, want {T5_PARAMS}")
        n, l, blocks, passes = prm["N"], prm["L"], prm["blocks"], prm["passes"]
        check(prm["data_bytes"] == n * blocks, f"{where}: data_bytes {prm['data_bytes']}, N × blocks {n * blocks}")
        footprint.setdefault((prm["group"], n, prm["exposure"]), set()).add(prm["data_bytes"])
        if prm["skipped"]:
            check(prm["reason"] in (1, 2), f"{where}: skipped with reason {prm['reason']}")
            continue
        check(v["work"] == n * blocks * passes and v["unit"] == "branch",
              f"{where}: work {v['work']} {v['unit']}, want N × blocks × passes = {n * blocks * passes} branch")
        check(blocks % l == 0, f"{where}: {blocks} blocks are not whole periods of {l}")
        check(v["pass_items"] == n * blocks and v["cond_true"] == prm["ones"],
              f"{where}: input {v['pass_items']} items, {v['cond_true']} ones; params say "
              f"{n * blocks}, {prm['ones']}")
        check(passes * blocks // l >= T5_MIN_MEASURE_PERIODS,
              f"{where}: {passes * blocks // l} measured periods, want ≥ {T5_MIN_MEASURE_PERIODS}")
        if T5_FAMILIES[prm["family"]] in ("de-bruijn", "balanced-ref"):
            check(prm["ones"] * 2 == n * blocks, f"{where}: {prm['ones']} ones, not half")
    for key, sizes in footprint.items():
        check(len(sizes) == 1, f"Test 5 group {key[0]} N={key[1]} E={key[2]}: footprints {sorted(sizes)}")
    if rows:
        ok(f"Test 5: {len(rows)} rows have consistent cell parameters and footprints")


def t7_le32(value):
    return (value & 0xFFFFFFFF).to_bytes(4, "little")


def t7_emit(arch, kind, n, spacing, placement, order=None):
    """A layout's bytes, built from the construction contract, not from the
    C emitter: sites visited in `order` (sequential when None), the last
    one jumping to the closure."""
    nodes = 64 + placement
    tail = nodes + n * spacing
    order = list(range(n)) if order is None else order
    route = {nodes + order[i] * spacing: (tail if i + 1 == n else nodes + order[i + 1] * spacing)
             for i in range(n)}
    if arch == "x86_64":
        setup, size = nodes - 2, tail + 18
        exit_at = size - 1
        code = bytearray(b"\x90" * size)
        code[0:15] = bytes.fromhex("f30f1efa31c04885ff0f8505000000")
        code[15:20] = b"\xe9" + t7_le32(exit_at - 20)
        code[20:22] = bytes.fromhex("31d2")
        code[22:27] = b"\xe9" + t7_le32(setup - 27)
        code[setup:setup + 2] = bytes.fromhex("85d2")
        code[tail:tail + 12] = bytes.fromhex("48ffc048ffcf0f8405000000")
        code[tail + 12:tail + 17] = b"\xe9" + t7_le32(setup - (tail + 17))
        code[exit_at] = 0xC3
        for at, target in route.items():
            if kind == 3:
                code[at:at + 6] = bytes.fromhex("66 0f 1f 44 00 00")
            elif kind == 0:
                code[at:at + 5] = b"\xe9" + t7_le32(target - at - 5)
            else:
                code[at:at + 6] = bytes((0x0F, 0x84 if kind == 1 else 0x85)) + t7_le32(target - at - 6)
        return bytes(code)
    setup, size = nodes - 4, tail + 20
    exit_at = size - 4
    words = [0xD503201F] * (size // 4)

    def put(at, word):
        words[at // 4] = word

    def b(at, target):
        put(at, 0x14000000 | (((target - at) // 4) & 0x3FFFFFF))

    for i, word in enumerate((0xD503245F, 0xAA0003E1, 0xD2800000, 0xB5000041)):
        put(4 * i, word)
    b(16, exit_at)
    b(20, setup)
    put(setup, 0xEB1F03FF)
    for i, word in enumerate((0x91000400, 0xF1000421, 0x54000040)):
        put(tail + 4 * i, word)
    b(tail + 12, setup)
    put(exit_at, 0xD65F03C0)
    for at, target in route.items():
        if kind == 0:
            b(at, target)
        elif kind in (1, 2):
            put(at, 0x54000000 | ((((target - at) // 4) & 0x7FFFF) << 5) | (kind - 1))
    return b"".join(w.to_bytes(4, "little") for w in words)


def fnv1a64(data):
    h = 0xCBF29CE484222325
    for byte in data:
        h = ((h ^ byte) * 0x100000001B3) & ((1 << 64) - 1)
    return h


def t7_crosses(at, length, line, ends):
    return at // line != (at + length - (0 if ends else 1)) // line


def t7_geometry(arch, kind, n, spacing, placement):
    """Expected code-derived parameters of one layout."""
    x86 = arch == "x86_64"
    site = 4 if not x86 else (5 if kind == 0 else 6)
    nodes = 64 + placement
    tail = nodes + n * spacing
    size = tail + (18 if x86 else 20)
    exit_at = size - (1 if x86 else 4)
    sites = [nodes + i * spacing for i in range(n)]
    if x86:
        other = [(6, 9), (15, 5), (22, 5), (tail + 3, 9), (tail + 12, 5), (exit_at, 1)]
    else:
        other = [(at, 4) for at in (12, 16, 20, tail + 8, tail + 12, exit_at)]
    return {
        "code_bytes": size, "site_bytes": site,
        "executed_padding": n * (spacing - site) if kind in (2, 3) else 0,
        "cross32_sites": sum(t7_crosses(at, site, 32, True) for at in sites),
        "cross32_other": sum(t7_crosses(at, length, 32, True) for at, length in other),
        "cross64_sites": sum(t7_crosses(at, site, 64, False) for at in sites),
    }


T7_BASE = ("kind", "N", "spacing", "placement", "traversals", "skipped", "reason")
T7_CODE = ("code_bytes", "site_bytes", "executed_padding", "generated_branches",
           "cross32_sites", "cross32_other", "cross64_sites", "code_hash", "entry")
REPLICA_PARAMS = ("replica", "mapping_order")


def layout_base(meta, base):
    return base + (REPLICA_PARAMS if meta["revision"] >= REPLICATED else ())


def layout_label(meta, geometry, prm):
    """A layout row's label: its geometry's, plus " r<replica>" from revision 8."""
    label = " ".join(geometry.split())
    return f"{label} r{prm['replica']}" if meta["revision"] >= REPLICATED else label


def check_t7_params(records, variants):
    """Test 7: each row's traversals and work follow the profile budget,
    its code parameters and hash match an independently emitted layout,
    its generated branch total follows the construction, and every timed
    call returned its traversal count."""
    meta = records[0]
    rows = {k: v for (t, k), v in variants.items() if t == 7}
    if not rows:
        return
    kernels = {k["id"]: k for k in by_type(records, "kernel")}
    results = {t["variant"]: set() for t in by_type(records, "trial") if t["test"] == 7}
    for t in by_type(records, "trial"):
        if t["test"] == 7:
            results[t["variant"]].add(t["result"])
    emitted = 0
    for k, v in rows.items():
        prm = v["params"]
        where = f"Test 7 {v['label']!r}"
        # Code is emitted wherever the build has an emitter (also on non-Linux
        # x86-64/AArch64, where it cannot run), so only measured rows need it.
        base = layout_base(meta, T7_BASE)
        check(set(prm) in (set(base), set(base + T7_CODE)) and
              (prm.get("skipped") or set(prm) == set(base + T7_CODE)),
              f"{where}: params {sorted(prm)}, want {sorted(base + T7_CODE)}")
        n, kind, traversals = prm["N"], prm["kind"], prm["traversals"]
        check(traversals == t7_budget(meta["profile"]) // n, f"{where}: {traversals} traversals")
        label = f"N={n:4d} S={prm['spacing']:2d} P={prm['placement']:2d} {T7_KINDS[kind]}"
        check(v["label"] == layout_label(meta, label, prm), f"{where}: label differs from its cell")
        if prm["skipped"]:
            check(prm.get("entry", 0) == 0, f"{where}: skipped row has a mapping")
            continue
        check(v["work"] == n * traversals and v["unit"] == "site",
              f"{where}: work {v['work']} {v['unit']}, want {n * traversals} site")
        check(kernels.get(v["kernel"], {}).get("backend") == "generated-" + meta["arch"],
              f"{where}: kernel {v['kernel']} is not this architecture's generated backend")
        check(prm["entry"] > 0, f"{where}: no runtime entry address")
        check(results.get(k) == {traversals}, f"{where}: results {results.get(k)}, want {traversals}")
        code = t7_emit(meta["arch"], kind, n, prm["spacing"], prm["placement"])
        check(prm["code_hash"] == fnv1a64(code), f"{where}: code hash differs from the re-emitted layout")
        want = t7_geometry(meta["arch"], kind, n, prm["spacing"], prm["placement"])
        want["generated_branches"] = ((0 if kind == 3 else n) + 2) * traversals + 2
        for name, value in want.items():
            check(prm[name] == value, f"{where}: {name} {prm[name]}, construction gives {value}")
        emitted += 1
    ok(f"Test 7: {len(rows)} rows have their grid parameters; {emitted} layouts re-emitted and matched")


def check_layout_curve(records, variants, sections, test, heading, kind_column, kind, unit):
    """A layout test's curve table (Test 7's throughput table, Test 8's
    working-set curve): one row per measured variant with its cell, code
    bytes and the median trial's cycles per unit and units per cycle (three
    decimals, "–" without cycles)."""
    section = sections.get(test, "")
    check(section.count(heading) == 1, f"Test {test}: report must have one {heading} table")
    lines = []
    for line in section[section.index(heading):].splitlines()[1:]:
        if line.startswith("|"):
            lines.append(line)
        elif lines:
            break
    table = "\n".join(lines)
    trials = by_type(records, "trial")
    per, rate = f"Cycles/{unit}", f"{unit.capitalize()}s/cycle"
    rows = 0
    for (t, variant), v in variants.items():
        prm = v.get("params") or {}
        if t != test or prm.get("skipped"):
            continue
        where = f"Test {test} curve {v['label']}"
        med = representative([r for r in trials if r["test"] == test and r["variant"] == variant])[0]
        header, row = table_row(table, v["label"], per)
        check(row is not None, f"{where}: no curve row")
        col = dict(zip(header, row))
        cycles = med["counts"]["cycles"]
        want = {
            kind_column: kind(prm), "N": str(prm["N"]), "S": str(prm["spacing"]),
            "P": str(prm.get("placement", 0)), "Code bytes": str(prm["code_bytes"]),
            per: "–" if not cycles else f"{cycles / v['work']:.3f}",
            rate: "–" if not cycles else f"{v['work'] / cycles:.3f}",
        }
        for name, cell in want.items():
            check(col.get(name) == cell, f"{where}: {name} {col.get(name)}, median trial gives {cell}")
        rows += 1
    check(len(lines) - 2 == rows, f"Test {test}: curve has {len(lines) - 2} rows for {rows} variants")
    return rows


def median(values):
    """Median as median_of() in C: the mean of the middle two for even n."""
    v = sorted(values)
    n = len(v)
    return v[n // 2] if n % 2 else (v[n // 2 - 1] + v[n // 2]) / 2


def replicated_ratio(records, test):
    """Revision 8: whether a layout test's pairs share one ratio line per
    geometry pair."""
    return test in (7, 8) and records[0]["revision"] >= REPLICATED


def layout_ratio_lines(records, test):
    """A replicated layout test's ratio lines: per geometry pair (pairs that
    share a ratio label), the median of the replica pairs' slowdowns and
    their range over replicas."""
    groups = {}
    for p in by_type(records, "pair"):
        if p["test"] == test:
            check(p["ratio_label"] is not None and p["slowdown"] is not None,
                  f"pair {p['pair']}: no ratio label or slowdown")
            groups.setdefault(p["ratio_label"], []).append(p["slowdown"])
    replicas = layout_replicas(records[0])
    lines = []
    for label, values in groups.items():
        check(len(values) <= replicas, f"Test {test} {label!r}: {len(values)} pairs share the label")
        tail = (" (1 replica)" if len(values) == 1 else
                f" (median of {len(values)} replicas, {min(values):.2f}–{max(values):.2f}×)")
        lines.append(f"**{label}:** {median(values):.2f}×{tail}")
    return lines


def trial_cycles(trial):
    return (valid_counts(trial) or {}).get("cycles")


def check_replica_curve(records, variants, sections, test, heading, kind_column, kind, unit):
    """A replicated layout test's curve table: one row per geometry with
    measured replicas: its cell and code bytes, the replica count, the
    median, min and max over replicas of each replica's median-trial cycles
    per unit, their spread (max / min), the replica-dependence flag (spread
    above the meta limit while every replica's trials agree within the
    range limit; "–" below three trials or without every trial's cycles),
    and units per cycle at the median."""
    section = sections.get(test, "")
    check(section.count(heading) == 1, f"Test {test}: report must have one {heading} table")
    lines = []
    for line in section[section.index(heading):].splitlines()[1:]:
        if line.startswith("|"):
            lines.append(line)
        elif lines:
            break
    table = "\n".join(lines)
    meta = records[0]
    trials = by_type(records, "trial")
    per, rate = f"Cycles/{unit}", f"{unit.capitalize()}s/cycle"
    rows = 0
    for cell, replicas in layout_geometries(records, variants, test):
        measured = [v for v in replicas.values() if not v["params"]["skipped"]]
        if not measured:
            continue
        prm = measured[0]["params"]
        label = measured[0]["label"].rsplit(" r", 1)[0]
        where = f"Test {test} curve {label}"
        values = []
        state = 1 if meta["trials"] >= 3 else -1
        for v in measured:
            mine = [t for t in trials if t["test"] == test and t["variant"] == v["variant"]]
            cycles = trial_cycles(representative(mine)[0])
            if cycles:
                values.append(cycles / v["work"])
            if state < 0:
                continue
            each = [trial_cycles(t) for t in mine]
            if not all(each):
                state = -1
            elif max(each) / min(each) - 1 > meta["replica_range_limit"]:
                state = 0
        want = {kind_column: kind(prm), "N": str(prm["N"]), "S": str(prm["spacing"]),
                "P": str(prm.get("placement", 0)), "Code bytes": str(prm["code_bytes"]),
                "Replicas": str(len(measured))}
        if values:
            mid, lo, hi = median(values), min(values), max(values)
            want.update({per: f"{mid:.3f}", "Min": f"{lo:.3f}", "Max": f"{hi:.3f}",
                         "Spread": f"{hi / lo:.2f}", rate: f"{1 / mid:.3f}",
                         "Replica-dependent": "–" if state < 0 else
                         ("yes" if state == 1 and hi / lo > meta["replica_spread_limit"] else "no")})
        else:
            want.update({name: "–" for name in (per, "Min", "Max", "Spread", rate,
                                                 "Replica-dependent")})
        header, row = table_row(table, label, per)
        check(row is not None, f"{where}: no curve row")
        col = dict(zip(header, row))
        for name, value in want.items():
            check(col.get(name) == value, f"{where}: {name} {col.get(name)}, replicas give {value}")
        rows += 1
    check(len(lines) - 2 == rows, f"Test {test}: curve has {len(lines) - 2} rows for {rows} geometries")
    return rows


def check_t7_curve(records, variants, sections):
    if records[0]["revision"] >= REPLICATED:
        return check_replica_curve(records, variants, sections, 7, T7_CURVE, "Kind",
                                   lambda prm: T7_KINDS[prm["kind"]], "site")
    return check_layout_curve(records, variants, sections, 7, T7_CURVE, "Kind",
                              lambda prm: T7_KINDS[prm["kind"]], "site")


def check_t8_curve(records, variants, sections):
    if records[0]["revision"] >= REPLICATED:
        return check_replica_curve(records, variants, sections, 8, T8_CURVE, "Order",
                                   lambda prm: T8_ORDERS[prm["order"]], "jump")
    return check_layout_curve(records, variants, sections, 8, T8_CURVE, "Order",
                              lambda prm: T8_ORDERS[prm["order"]], "jump")


def t8_route(seed, n, spacing):
    """Test 8's permuted route, rebuilt from the seed like t8_route() in C."""
    rng = stream_rng(seed, (n << 8) | spacing, 0, test=8)
    order = list(range(n))
    for i in range(n - 1, 1, -1):
        reject = ((1 << 64) - i) % i
        draw = next(rng)
        while draw < reject:
            draw = next(rng)
        j = 1 + draw % i
        order[i], order[j] = order[j], order[i]
    return order


T8_BASE = ("N", "spacing", "order", "traversals", "skipped", "reason")
T8_CODE = ("code_bytes", "mapped_bytes", "page_size", "generated_branches", "jump_bytes",
           "page_changes_4k", "entry")


def check_t8_params(records, variants):
    """Test 8: grid parameters and work; every measured layout re-emitted
    with its route rebuilt from the seed must equal the recorded input
    (FNV-1a of the generated bytes); route distances, 4 KiB page changes,
    mapping size and branch totals follow from it; every call returned its
    traversal count."""
    meta = records[0]
    rows = {k: v for (t, k), v in variants.items() if t == 8}
    if not rows:
        return
    kernels = {k["id"]: k for k in by_type(records, "kernel")}
    results = {}
    for t in by_type(records, "trial"):
        if t["test"] == 8:
            results.setdefault(t["variant"], set()).add(t["result"])
    emitted = 0
    for k, v in rows.items():
        prm = v["params"]
        where = f"Test 8 {v['label']!r}"
        base = layout_base(meta, T8_BASE)
        check(set(prm) in (set(base), set(base + T8_CODE)) and
              (prm.get("skipped") or set(prm) == set(base + T8_CODE)),
              f"{where}: params {sorted(prm)}, want {sorted(base + T8_CODE)}")
        n, spacing, traversals = prm["N"], prm["spacing"], prm["traversals"]
        check(traversals == t7_budget(meta["profile"]) // n, f"{where}: {traversals} traversals")
        label = f"N={n:4d} S={spacing:2d} P= 0 {T8_ORDERS[prm['order']]}"
        check(v["label"] == layout_label(meta, label, prm), f"{where}: label differs from its cell")
        if prm["skipped"]:
            check(prm.get("entry", 0) == 0, f"{where}: skipped row has a mapping")
            continue
        check(v["work"] == n * traversals and v["unit"] == "jump",
              f"{where}: work {v['work']} {v['unit']}, want {n * traversals} jump")
        check(kernels.get(v["kernel"], {}).get("backend") == "generated-" + meta["arch"],
              f"{where}: kernel {v['kernel']} is not this architecture's generated backend")
        check(prm["entry"] > 0, f"{where}: no runtime entry address")
        check(results.get(k) == {traversals}, f"{where}: results {results.get(k)}, want {traversals}")
        order = t8_route(meta["seed"], n, spacing) if prm["order"] else list(range(n))
        code = t7_emit(meta["arch"], 0, n, spacing, 0, order)
        check(v["input_hash"] == fnv1a64(code) and v["pass_items"] == len(code),
              f"{where}: input differs from the re-emitted layout")
        page = prm["page_size"]
        nodes, tail = 64, 64 + n * spacing
        sites = [nodes + i * spacing for i in order] + [tail]
        want = {
            "code_bytes": len(code), "generated_branches": (n + 2) * traversals + 2,
            "mapped_bytes": -(-len(code) // page) * page if page else None,
            "jump_bytes": sum(abs(b - a) for a, b in zip(sites, sites[1:])),
            "page_changes_4k": sum(a // 4096 != b // 4096 for a, b in zip(sites, sites[1:])),
        }
        check(page >= 4096 and page & (page - 1) == 0, f"{where}: page size {page}")
        for name, value in want.items():
            check(prm[name] == value, f"{where}: {name} {prm[name]}, construction gives {value}")
        emitted += 1
    ok(f"Test 8: {len(rows)} rows have their grid parameters; {emitted} routes rebuilt and matched")


def layout_geometries(records, variants, test):
    """Revision-8 rows of a layout test grouped by geometry, in grid order:
    [(geometry cell, {replica: variant record})]."""
    meta = records[0]
    if test == 7:
        ids, grid = t7_variant_ids(records, variants), expected_t7(meta["profile"])
    else:
        ids, grid = t8_variant_ids(records, variants), expected_t8(meta["profile"])
    return [(c, {r: variants[(test, ids[c + (r,)])] for r in range(layout_replicas(meta))})
            for c in grid]


def check_layout_replication(records, variants, test):
    """Revision 8: every geometry's replicas share their static parameters
    (bytes, route, sizes, boundary counts) and their page offset at distinct
    entry addresses; mapping order is replica-major (replica r of geometry
    g is mapping r * G + g); and the pairs were measured replica by
    replica, geometry pairs in grid order for even replicas and reversed
    for odd ones."""
    meta = records[0]
    if meta["revision"] < REPLICATED or not any(t == test for t, _ in variants):
        return
    geoms = layout_geometries(records, variants, test)
    static = {"replica", "mapping_order", "entry", "skipped", "reason"}
    for g, (cell, rows) in enumerate(geoms):
        where = f"Test {test} {cell}"
        for r, v in rows.items():
            check(v["params"]["mapping_order"] == r * len(geoms) + g,
                  f"{where} r{r}: mapping order {v['params']['mapping_order']}, "
                  f"replica-major gives {r * len(geoms) + g}")
        measured = [v for v in rows.values() if not v["params"]["skipped"]]
        if not measured:
            continue
        first = measured[0]
        for v in measured[1:]:
            same = {k: x for k, x in v["params"].items() if k not in static}
            check(same == {k: x for k, x in first["params"].items() if k not in static} and
                  v["input_hash"] == first["input_hash"],
                  f"{where}: replicas differ in their static parameters or input")
        entries = [v["params"]["entry"] for v in measured]
        page = first["params"].get("page_size", 4096)
        check(len(set(entries)) == len(entries), f"{where}: replicas share an entry address")
        check(len({e % page for e in entries}) == 1, f"{where}: replicas differ in page offset")
    # Ratio labels: each pair's names its control row's geometry, and the
    # replicas of one geometry pair share it.
    grid_row = {}
    for g, (cell, rows) in enumerate(geoms):
        for r, v in rows.items():
            grid_row[v["variant"]] = (g, r)
    pairs = [p for p in by_type(records, "pair") if p["test"] == test]
    for p in pairs:
        cell, b = geoms[grid_row[p["a"]][0]][0], geoms[grid_row[p["b"]][0]][0]
        if test == 7:
            want = f"N={cell[0]} S={cell[2]} P={cell[1]}: {T7_KINDS[b[3]]} vs {T7_KINDS[cell[3]]}"
        else:
            want = f"N={cell[0]} S={cell[1]} P=0: permuted vs sequential"
        check(p["ratio_label"] == want,
              f"Test {test} pair {p['pair']}: ratio label {p['ratio_label']!r}, geometry gives {want!r}")
    # Measurement order: every pair's trials are contiguous (no other pair's
    # trial between its first and last); pairs by their first trial, each
    # as its replica and the grid position of its control row.
    span = {}
    for t in by_type(records, "trial"):
        if t["test"] == test:
            lo, hi = span.get(t["pair"], (t["seq"], t["seq"]))
            span[t["pair"]] = (min(lo, t["seq"]), max(hi, t["seq"]))
    pairs.sort(key=lambda p: span[p["pair"]][0])
    for x, y in zip(pairs, pairs[1:]):
        check(span[x["pair"]][1] < span[y["pair"]][0],
              f"Test {test}: trials of pairs {x['pair']} and {y['pair']} are interleaved")
    actual = [(grid_row[p["a"]][1], grid_row[p["a"]][0]) for p in pairs]
    expected = []
    for r in range(layout_replicas(meta)):
        controls = sorted(g for rr, g in actual if rr == r)
        expected += [(r, g) for g in (controls[::-1] if r % 2 else controls)]
    check(actual == expected, f"Test {test}: pairs were not measured replica by replica in "
          "alternating grid order")
    ok(f"Test {test}: {len(geoms)} geometries x {layout_replicas(meta)} replicas: shared bytes "
       "and page offsets at distinct entries, replica-major mapping, geometry ratio labels, "
       "contiguous pairs in alternating measurement order")


MASK64 = (1 << 64) - 1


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


def reconstructed_stats(seed, prm):
    """Independent reconstruction of first-period statistics, in site order."""
    n, length, family = prm['N'], prm['L'], prm['family']
    result = []
    for site in range(n):
        if family == 0:
            rng = stream_rng(seed, (n << 20) | length, site)
            word = ''.join(f'{next(rng):064b}' for _ in range((length+63)//64))[:length]
        elif family == 4:
            rng = stream_rng(seed, 0x7fffffff, site)
            word = list('1' * (length//2) + '0' * (length//2))
            for i in range(length-1, 0, -1):
                bound = i+1
                reject = ((1 << 64) - bound) % bound
                draw = next(rng)
                while draw < reject:
                    draw = next(rng)
                j = draw % bound
                word[i], word[j] = word[j], word[i]
            word = ''.join(word)
        elif family == 3:
            # Every de Bruijn word has exactly half ones and full period.
            result.append({'ones': length//2, 'period': length})
            continue
        else:
            word = '0' * length if family == 1 else '01' * (length//2)
        period = next(p for p in range(1, length+1) if length % p == 0 and
                      word == word[:p] * (length//p))
        result.append({'ones': word.count('1'), 'period': period})
    return result


def check_site_stats(records, variants):
    version = records[0].get('site_stats_version')
    if version is None:     # Historical schema-2 exports precede this addition.
        return
    check(version == 1, f'unsupported site_stats_version {version}')
    for key, v in variants.items():
        stats = v.get('site_stats')
        prm = v.get('params') or {}
        if key[0] != 5 or prm.get('skipped'):
            check(stats is None, f'variant {key}: unexpected site statistics')
            continue
        want = reconstructed_stats(records[0]['seed'], prm)
        check(stats == want, f'variant {key}: site statistics differ from reconstructed streams')
        ones = sum(s['ones'] for s in want) * (prm['blocks']//prm['L'])
        short = sum(s['period'] < prm['L'] for s in want)
        check(prm['ones'] == ones and prm['short_period'] == short,
              f'variant {key}: aggregate statistics differ from site statistics')
    ok('per-site bias and fundamental periods match independently reconstructed streams')


def check_exposure(records, variants):
    """Replays Test 5's training and timed calls in run order: each trial's
    exposure_before is its kernel's per-site executions before the timed
    call (training of exactly E periods included)."""
    rows = t5_variants(variants)
    done = {}
    n = 0
    for t in sorted((t for t in by_type(records, "trial") if t["test"] == 5), key=lambda t: t["seq"]):
        prm = rows[t["variant"]]["params"]
        before = done.get(prm["N"], 0) + prm["exposure"] * prm["L"]
        check(t["exposure_before"] == before,
              f"Test 5 trial seq {t['seq']}: exposure_before {t['exposure_before']}, replay gives {before}")
        done[prm["N"]] = before + prm["blocks"] * prm["passes"]
        n += 1
    for t in by_type(records, "trial"):
        if t["test"] != 5:
            check(t.get("exposure_before") is None, f"trial seq {t['seq']}: exposure outside Test 5")
    if n:
        ok(f"Test 5: {n} trials' exposure matches the replayed training")


def t5_matrices(section):
    """{(what, blocks, E): [table lines]} from a Test 5 report section."""
    tables = {}
    key = None
    for line in section.splitlines():
        if line.startswith("**") and " per data branch (blocks " in line:
            what = line[2:].split()[0]
            inner = line[line.index("(") + 1:line.index(")")]
            blocks = int(inner.split(",")[0].split()[1])
            e = int(inner.split("E=")[1])
            key = (what, blocks, e)
            check(key not in tables, f"duplicate matrix {key}")
            tables[key] = []
        elif key and line.startswith("|"):
            tables[key].append(line)
        elif key and tables[key] and not line.strip():
            key = None
    return tables


def t5_expected_cells(records, variants):
    """{(what, blocks, E): {(N, L): cell}} as branch_bench.c prints Test 5's
    matrices: one table per group, exposure and counter, printed only when
    some cell of it holds a number."""
    trials = by_type(records, "trial")
    tables = {}
    for k, v in t5_variants(variants).items():
        prm = v["params"]
        if T5_FAMILIES[prm["family"]] != "random-words":
            continue
        med = None
        if not prm["skipped"]:
            med = representative([t for t in trials if t["test"] == 5 and t["variant"] == k])[0]
        for what, counter, fmt in (("Misses", "misses", "{:.3f}"), ("Cycles", "cycles", "{:.2f}")):
            if prm["skipped"]:
                cell = "skip"
            else:
                count = med["counts"][counter]
                cell = "–" if count is None else fmt.format(count / v["work"])
            tables.setdefault((what, prm["blocks"], prm["exposure"]), {})[(prm["N"], prm["L"])] = cell
    return {key: cells_ for key, cells_ in tables.items()
            if any(c not in ("skip", "–") for c in cells_.values())}


def check_t5_matrix(records, variants, sections):
    """Test 5's matrices are exactly the expected ones: every expected
    table present once, every cell of its group present once with its
    row's median misses (3 decimals) or cycles (2 decimals) per data-branch
    execution, "skip" or "–", and nothing else.  Returns how many cells."""
    want = t5_expected_cells(records, variants)
    got = t5_matrices(sections.get(5, ""))
    check(set(got) == set(want),
          f"Test 5 matrix tables {sorted(got)} differ from the expected {sorted(want)}")
    n_cells = 0
    for key, lines in got.items():
        what, blocks, e = key
        header = cells(lines[0])
        cols = [int(h[2:]) for h in header[1:]]
        seen = {}
        for line in lines[2:]:
            row = cells(line)
            for l, cell in zip(cols, row[1:]):
                nl = (int(row[0]), l)
                where = f"Test 5 matrix {what.lower()} blocks {blocks} E={e} N={nl[0]} L={l}"
                check(nl not in seen, f"{where}: repeated")
                check(nl in want[key], f"{where}: no such row in the export")
                check(cell == want[key][nl], f"{where}: {cell}, median trial gives {want[key][nl]}")
                seen[nl] = cell
                n_cells += 1
        missing = sorted(set(want[key]) - set(seen))
        check(not missing, f"Test 5 {what} table blocks {blocks} E={e}: missing cells {missing}")
    return n_cells


def check_threshold_note(variants, sections, test):
    """Tests 1 and 4: every row has the same multiset, and the report states
    its condition-true count; returns how many lines were compared."""
    rows = [v for (t, _), v in variants.items() if t == test]
    check(all(v["cond_true"] is not None for v in rows), f"Test {test}: a row has no cond_true")
    check(len({(v["cond_true"], v["pass_items"]) for v in rows}) == 1,
          f"Test {test}: rows differ in cond_true or pass_items")
    c, n = rows[0]["cond_true"], rows[0]["pass_items"]
    want = f"_Elements > 128: {c} of {n} per pass ({100.0 * c / n:.1f}%)._"
    check(sections.get(test, "").count(want) == 1, f"Test {test}: report must show {want!r} once")
    return 1


def check_report(records, variants, path):
    sections = report_sections(path)
    trials = by_type(records, "trial")
    several = records[0]["trials"] > 1
    check(set(sections) == set(records[0]['tests']), 'report sections differ from selected tests')
    rate_lines = [line for section in sections.values() for line in section.splitlines()
                  if line.startswith('**Effective user-cycle rate during measurements:**')]
    rate = records[0].get('effective_user_cycle_ghz')
    expected_rate = [f'**Effective user-cycle rate during measurements:** {rate:.2f} GHz'] if rate else []
    check(rate_lines == expected_rate, 'effective user-cycle rate summary differs (missing, unexpected or duplicate summary)')
    for test, section in sections.items():
        expected = [v['label'] for (t, _), v in variants.items() if t == test and
                    not (v.get('params') or {}).get('skipped')]
        actual = [row[0] for _, row in variant_table(section, 'Time (ms)')]
        check(sorted(actual) == sorted(expected), f'Test {test}: report row labels differ from variants (missing or duplicate table row)')
        summaries = layout_ratio_lines(records, test) if replicated_ratio(records, test) else []
        for p in by_type(records, 'pair'):
            if p['test'] != test:
                continue
            if p['ratio_label'] and p['slowdown'] is not None and not replicated_ratio(records, test):
                summaries.append(f"**{p['ratio_label']}:** {p['slowdown']:.2f}×")
            if p['cost_shown']:
                summaries.append(cost_line(p))
        actual = [line for line in section.splitlines() if line.startswith('**') and
                  ' per data branch (blocks ' not in line and line not in (LOOP_CURVE, T7_CURVE, T8_CURVE) and
                  not line.startswith('**Effective user-cycle rate during measurements:**')]
        check(sorted(actual) == sorted(summaries), f'Test {test}: summary lines differ (missing, unexpected or duplicate summary)')
    rows = 0
    for (test, variant), v in variants.items():
        mine = [t for t in trials if t["test"] == test and t["variant"] == variant]
        if not mine:
            continue
        check(test in sections, f"report lacks a Test {test} section")
        header, row = table_row(sections[test], v["label"])
        check(row is not None and header is not None, f"Test {test}: no table row for {v['label']!r}")
        check(len(row) == len(header), f"Test {test} {v['label']!r}: {len(row)} cells, header has {len(header)}")
        col = dict(zip(header, row))
        med, lo, hi = representative(mine)
        check(col["Time (ms)"] == f"{med['time_ms']:.1f}",
              f"Test {test} {v['label']!r}: time {col['Time (ms)']}, median of trials {med['time_ms']:.1f}")
        if several:
            want = f"{lo['time_ms']:.1f}–{hi['time_ms']:.1f}"
            check(col.get("Range (ms)") == want,
                  f"Test {test} {v['label']!r}: range {col.get('Range (ms)')}, trials {want}")
        unit = header[-1].split("/", 1)[1]
        for name, want in expected_cells(records[0], med, v["work"], unit).items():
            check(col.get(name) == want,
                  f"Test {test} {v['label']!r}: {name} {col.get(name)}, median trial gives {want}")
        rows += 1
    lines = 0
    for test in (7, 8):
        if replicated_ratio(records, test) and test in sections:
            for want in layout_ratio_lines(records, test):
                check(want + "\n" in sections[test], f"Test {test}: report lacks {want!r}")
                lines += 1
    for p in by_type(records, "pair"):
        section = sections.get(p["test"], "")
        if p["ratio_label"] and p["slowdown"] is not None and not replicated_ratio(records, p["test"]):
            want = f"**{p['ratio_label']}:** {p['slowdown']:.2f}×"
            check(want in section, f"Test {p['test']}: report lacks {want!r}")
            lines += 1
        if p["cost_shown"]:
            check(p["cost_status"] != "unavailable",
                  f"pair {p['pair']}: cost line shown although unavailable")
            want = cost_line(p)
            check(want + "\n" in section, f"Test {p['test']}: report lacks {want!r}")
            lines += 1
    for test in (1, 4):
        if any(t["test"] == test for t in trials):
            lines += check_threshold_note(variants, sections, test)
    if any(t["test"] == 6 for t in trials):
        lines += check_loop_curve(records, variants, sections)
    if any(t["test"] == 7 for t in trials):
        lines += check_t7_curve(records, variants, sections)
    if any(t["test"] == 8 for t in trials):
        lines += check_t8_curve(records, variants, sections)
    if any(t["test"] == 5 for t in trials):
        lines += check_t5_matrix(records, variants, sections)
    check(rows, "report check compared no table rows")
    ok(f"report matches the export: {rows} table rows, {lines} summary lines")


def check_kernel_counts(records, path):
    kernels = {k["id"]: k for k in by_type(records, "kernel")}
    fields = ("data_branches", "indirect_calls", "inner_loop_branches")
    n = 0
    with open(path, encoding="utf-8") as f:
        for line in f:
            words = line.split()
            if not words:
                continue
            check(len(words) == 4, f"{path}: bad line {line.strip()!r}")
            check(words[0] in kernels, f"{path}: no kernel record for {words[0]}")
            k = kernels[words[0]]
            for field, measured in zip(fields, words[1:]):
                if k[field] is None:
                    continue
                check(k[field] == int(measured),
                      f"kernel {words[0]}: declared {field} {k[field]}, binary has {measured}")
            n += 1
    check(n, f"{path}: no kernel counts")
    measured = set()
    with open(path, encoding="utf-8") as f:
        measured = {line.split()[0] for line in f if line.split()}
    for k in kernels.values():
        declared = any(k[field] is not None for field in fields)
        check(not declared or k["id"] in measured,
              f"kernel {k['id']}: declared counts but {path} has none")
    ok(f"{n} kernel descriptors match the binary")


def check_code_manifest(records, path, binary):
    # Imported only for this optional ELF check, keeping ordinary exports
    # usable on POSIX hosts without binutils.
    sys.dont_write_bytecode = True
    from code_manifest import build_manifest, sha256
    from pathlib import Path
    import subprocess
    import struct
    try:
        encoded = Path(path).read_bytes()
        manifest = json.loads(encoded)
        check(records[0].get('code_manifest_sha256') == sha256(encoded),
              'code manifest hash differs from run metadata')
        check(records[0].get('binary_sha256') == manifest.get('binary_sha256'),
              'binary hash differs from run metadata')
        check(manifest == build_manifest(binary), 'code manifest differs from final binary')
    except (OSError, ValueError, struct.error, subprocess.CalledProcessError) as error:
        raise Failure(f'code manifest: {error}') from error
    ok('code manifest matches the run and final binary, including symbol extents and hashes')


def results(records, test):
    """A test's trial results and its variants' input hashes."""
    trials = [t for t in by_type(records, "trial") if t["test"] == test]
    hashes = {v["variant"]: v.get("input_hash") for v in by_type(records, "variant")
              if v["test"] == test}
    return ([(t["variant"], t["result"]) for t in sorted(trials, key=lambda t: (t["variant"], t["seq"]))],
            hashes)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("export")
    ap.add_argument("--report")
    ap.add_argument("--kernel-counts")
    ap.add_argument("--code-manifest")
    ap.add_argument("--binary")
    ap.add_argument("--same-results")
    ap.add_argument("--different-results")
    ap.add_argument("--test", type=int)
    args = ap.parse_args()
    try:
        check(bool(args.code_manifest) == bool(args.binary), '--code-manifest and --binary are required together')
        records = load(args.export)
        variants = check_structure(records)
        check_trials(records)
        check_pairs(records)
        check_pair_inputs(records, variants)
        check_bias(variants)
        check_loop_params(variants)
        check_t7_params(records, variants)
        check_t8_params(records, variants)
        check_layout_replication(records, variants, 7)
        check_layout_replication(records, variants, 8)
        check_t5_params(variants)
        check_site_stats(records, variants)
        check_exposure(records, variants)
        if args.report:
            check_report(records, variants, args.report)
        if args.code_manifest:
            check_code_manifest(records, args.code_manifest, args.binary)
        if args.kernel_counts:
            check_kernel_counts(records, args.kernel_counts)
        for other, same in ((args.same_results, True), (args.different_results, False)):
            if not other:
                continue
            check(args.test is not None, "--same-results/--different-results need --test")
            mine, theirs = results(records, args.test), results(load(other), args.test)
            check(mine[0], f"no Test {args.test} trials in {args.export}")
            check(theirs[0], f"no Test {args.test} trials in {other}")
            check((mine == theirs) == same,
                  f"Test {args.test} results {'differ' if same else 'are equal'}: {mine} vs {theirs}")
            ok(f"Test {args.test} results {'equal' if same else 'differ'}")
    except Failure as e:
        print(f"FAIL {e}")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
