"""The export's structure: metadata, unique records, complete grids, the
expected comparisons and complete trial streams."""
from .common import (FIRST_REVISION, PROFILES, REPLICATED, REPLICA_RANGE_LIMIT,
                     REPLICA_SPREAD_LIMIT, REVISIONS, TEST_IDS, T7_PAIRS, by_type, check,
                     ok, unique_records)
from .grids import (expected_t5, expected_t6, expected_t7, expected_t8, layout_replicas,
                    layout_skipped, t7_variant_ids, t8_variant_ids)

T5_GRID_KEYS = ('N', 'L', 'blocks', 'exposure', 'family', 'group')
T5_MIN_EXECS = {'quick': 1 << 16, 'standard': 1 << 22, 'research': 1 << 22}
T5_POINT_BUDGET = {'quick': 1 << 24, 'standard': 1 << 27, 'research': 1 << 28}
KERNEL_BACKENDS = ("asm-x86_64", "asm-aarch64", "c")
RECORD_TYPES = ("meta", "test", "kernel", "variant", "trial", "pair")


def check_replica_meta(meta):
    """Revision 8 adds profile_revision 4 and the replica thresholds."""
    if meta["revision"] < REPLICATED:
        return
    check(meta.get("profile_revision") == 4, f"profile_revision {meta.get('profile_revision')}, want 4")
    check(meta.get("replica_spread_limit") == REPLICA_SPREAD_LIMIT and
          meta.get("replica_range_limit") == REPLICA_RANGE_LIMIT,
          "meta replica thresholds differ from the checker's")


def check_selected(meta):
    """The selected tests: known, each once, each in a revision that has it."""
    selected = meta.get("tests", [])
    check(selected and len(selected) == len(set(selected)) and set(selected) <= set(TEST_IDS),
          "invalid selected tests")
    for n, first in FIRST_REVISION.items():
        check(meta["revision"] >= first or n not in selected, f"Test {n} needs revision {first}")
    return selected


def check_meta(records):
    meta = records[0]
    check(meta.get("type") == "meta", "first record is not meta")
    unique_records(records, "meta", lambda r: 0)
    check(meta.get("schema") == 2, f"schema {meta.get('schema')}, want 2")
    check(meta.get("revision") in REVISIONS, f"revision {meta.get('revision')}, want one of {REVISIONS}")
    check(meta.get("profile") in PROFILES, f"profile {meta.get('profile')!r}, want one of {PROFILES}")
    check(meta.get("kernel_backend") in KERNEL_BACKENDS,
          f"kernel_backend {meta.get('kernel_backend')!r}, want one of {KERNEL_BACKENDS}")
    check_replica_meta(meta)
    check(meta.get("results_ok") is True,
          "meta results_ok is not true: a kernel result differed from its reference")
    check(type(meta.get("trials")) is int and 1 <= meta["trials"] <= 99, "invalid trial count")
    return check_selected(meta)


def variant_count(n, meta):
    profile = meta['profile']
    return {1: 2, 2: 17, 3: 14, 4: 4, 5: len(expected_t5(profile)),
            6: len(expected_t6(profile)),
            7: len(expected_t7(profile)) * layout_replicas(meta),
            8: len(expected_t8(profile)) * layout_replicas(meta)}[n]


def size_skipped(n, meta):
    """Tests 2 and 3 skip when --size is not a multiple of their period."""
    return (n == 2 and meta["size"] % 16 != 0) or (n == 3 and meta["size"] % 64 != 0)


def t7_pairs(records, variants, skipped):
    """Test 7's measured pairs; adds its skipped rows to `skipped`.  Each pair
    is measured or skipped on its own (layout_variant_ids() checks that both
    members agree), so test its own control row."""
    ids = t7_variant_ids(records, variants)
    skipped |= layout_skipped(variants, 7, ids)
    return [(ids[c[:3] + (a, c[4])], ids[c[:3] + (b, c[4])]) for c in ids if c[3] == 0
            for a, b in T7_PAIRS if (7, ids[c[:3] + (a, c[4])]) not in skipped]


def t8_pairs(records, variants, skipped):
    """Test 8's measured pairs; adds its skipped rows to `skipped`."""
    ids = t8_variant_ids(records, variants)
    skipped |= layout_skipped(variants, 8, ids)
    return [(ids[c], ids[c[:2] + (1, c[3])]) for c in ids
            if c[2] == 0 and (8, ids[c]) not in skipped]


def t5_pair(meta):
    """Test 5's one pair: de Bruijn 32 vs the balanced reference."""
    grid5 = expected_t5(meta['profile'], meta['kernel_backend'])
    return [(next(i for i, r in enumerate(grid5) if r[4] == 3 and r[1] == 32),
             next(i for i, r in enumerate(grid5) if r[4] == 4))]


def test_pairs(n, records, variants, skipped):
    """The (a, b) variant pairs test n must have measured."""
    meta = records[0]
    if n == 7:
        return t7_pairs(records, variants, skipped)
    if n == 8:
        return t8_pairs(records, variants, skipped)
    if n == 5:
        return t5_pair(meta)
    return {1: [(0, 1)], 2: [(3*b+a, 3*b+2) for b in range(5) for a in (0, 1)],
            3: [(2*i, 2*i+1) for i in range(7)], 4: [(0, 2), (0, 1), (2, 3)], 6: []}[n]


def t5_skip_reason(meta, cell, passes):
    sites, period, blocks, exposure, _, _ = cell
    if meta['kernel_backend'] == 'c' and sites > 1:
        return 2
    return 1 if sites * (exposure*period + blocks*passes) > T5_POINT_BUDGET[meta['profile']] else 0


def t5_passes(meta, cell):
    sites, period, blocks, _, family, _ = cell
    if family != 0:
        return 64
    minimum = T5_MIN_EXECS[meta['profile']]
    return max((minimum + sites*blocks-1)//(sites*blocks), (64*period + blocks-1)//blocks)


def check_t5_grid(meta, variants, skipped):
    """Test 5's rows are its grid cells with their passes and skip state;
    adds its skipped rows to `skipped`."""
    for v, expected in enumerate(expected_t5(meta['profile'], meta['kernel_backend'])):
        prm = variants[(5, v)].get('params') or {}
        check(tuple(prm.get(k) for k in T5_GRID_KEYS) == expected, f"Test 5 variant {v}: incorrect grid cell")
        passes = t5_passes(meta, expected)
        reason = t5_skip_reason(meta, expected, passes)
        check(prm.get('passes') == passes, f"Test 5 variant {v}: incorrect passes")
        check(prm.get('reason') == reason and prm.get('skipped') == int(reason != 0),
              f"Test 5 variant {v}: incorrect skip state")
        if reason:
            skipped.add((5, v))


def check_t6_grid(meta, variants):
    budget = 1 << (18 if meta['profile'] == 'quick' else 24)
    for v, (c, body) in enumerate(expected_t6(meta['profile'])):
        prm = variants[(6, v)].get('params') or {}
        check((prm.get('C'), prm.get('body'), prm.get('loops')) == (c, body, budget//c),
              f"Test 6 variant {v}: incorrect grid cell")


def expected_comparisons(records, selected, variants):
    """The comparisons the selected tests must have, and the rows they
    skipped, after checking each test's variant set and grid."""
    meta = records[0]
    wanted_pairs, skipped = set(), set()
    for n in selected:
        if not check_variant_set(n, meta, variants):
            continue
        wanted_pairs.update((n, a, b) for a, b in test_pairs(n, records, variants, skipped))
        if n == 5:
            check_t5_grid(meta, variants, skipped)
        if n == 6:
            check_t6_grid(meta, variants)
    return wanted_pairs, skipped


def check_variant_set(n, meta, variants):
    """Test n has all its rows, or none when its size rule skips it;
    returns whether it ran."""
    ran = not size_skipped(n, meta)
    want = set(range(variant_count(n, meta))) if ran else set()
    got = {v for t, v in variants if t == n}
    check(got == want, f"Test {n}: variant set {sorted(got)}, expected {sorted(want)}")
    return ran


def is_empty_row(v):
    return v['kernel'] is None and v['work'] == 0 and v['pass_items'] is None and v['input_hash'] is None


def measured_variants(variants, kernels, skipped):
    """The measured rows' keys, after checking that skipped rows have no
    work, kernel or input and measured rows a known kernel."""
    measured = []
    for key, v in variants.items():
        if key in skipped:
            check(is_empty_row(v), f"skipped variant {key} has work, kernel or input")
        else:
            check(v['kernel'] in kernels, f"variant {key}: no kernel {v['kernel']}")
            measured.append(key)
    return measured


def expected_streams(trials, pairs, measured):
    """{(test, pair, variant): trial indices} every measured stream must
    have: both members of each pair, and every unpaired measured row."""
    every = set(range(trials))
    streams = {(p['test'], p['pair'], v): every for p in pairs.values() for v in (p['a'], p['b'])}
    paired = {(t, variant) for t, _, variant in streams}
    streams.update({(t, None, v): every for t, v in measured if (t, v) not in paired})
    return streams


def check_streams(records, streams):
    """Every trial belongs to an expected stream, and every stream has
    exactly its trial indices; the run-wide sequence is contiguous."""
    observed = {}
    trials = by_type(records, 'trial')
    check(trials, 'export has no trial records')
    for t in trials:
        stream = (t['test'], t['pair'], t['variant'])
        check(stream in streams, f"trial seq {t['seq']}: unexpected stream or pair member {stream}")
        observed.setdefault(stream, set()).add(t['trial'])
    check(set(observed) == set(streams), 'missing measurement streams')
    for stream, indices in streams.items():
        check(observed[stream] == indices,
              f"stream {stream}: trial indices {sorted(observed[stream])}, expected {sorted(indices)}")
    check(sorted(t['seq'] for t in trials) == list(range(len(trials))), 'trial sequence is not contiguous')


def check_structure(records):
    selected = check_meta(records)
    kernels = unique_records(records, "kernel", lambda r: r["id"])
    variants = unique_records(records, "variant", lambda r: (r["test"], r["variant"]))
    tests = unique_records(records, "test", lambda r: r["test"])
    pairs = unique_records(records, "pair", lambda r: r["pair"])
    unique_records(records, "trial", lambda r: r["seq"])
    unique_records(records, "trial", lambda r: (r["test"], r["pair"], r["variant"], r["trial"]))
    check(set(tests) == set(selected), f"test records {sorted(tests)} differ from selected tests {selected}")
    for n, t in tests.items():
        check(t.get("id") == TEST_IDS[n], f"Test {n}: incorrect test id")
    check(all(r.get("type") in RECORD_TYPES for r in records), "unknown record type")
    check(all(v["test"] in selected for v in variants.values()), "variant outside selected tests")
    wanted_pairs, skipped = expected_comparisons(records, selected, variants)
    comparisons = [(p['test'], p['a'], p['b']) for p in pairs.values()]
    check(len(comparisons) == len(set(comparisons)) and set(comparisons) == wanted_pairs,
          "pair comparisons differ from expected comparisons")
    measured = measured_variants(variants, kernels, skipped)
    check_streams(records, expected_streams(records[0]['trials'], pairs, measured))
    ok('structure: unique records, selected tests, complete grids, comparisons and trial streams')
    return variants
