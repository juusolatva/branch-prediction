"""Tests 7 and 8: layouts re-emitted from the construction contract, their
parameters, Test 8's routes and revision 8's replication."""
from collections import namedtuple

from .common import (REPLICATED, T7_KINDS, T8_ORDERS, by_type, check, fnv1a64, ok,
                     rng_below, stream_rng, test_results, test_variants)
from .grids import layout_geometries, layout_replicas, t7_budget

# One layout: architecture, site kind (T7_KINDS index), N sites, spacing S
# and placement P.
Layout = namedtuple("Layout", "arch kind n spacing placement")

T7_BASE = ("kind", "N", "spacing", "placement", "traversals", "skipped", "reason")
T7_CODE = ("code_bytes", "site_bytes", "executed_padding", "generated_branches",
           "cross32_sites", "cross32_other", "cross64_sites", "code_hash", "entry")
T8_BASE = ("N", "spacing", "order", "traversals", "skipped", "reason")
T8_CODE = ("code_bytes", "mapped_bytes", "page_size", "generated_branches", "jump_bytes",
           "page_changes_4k", "entry")
REPLICA_PARAMS = ("replica", "mapping_order")
# Parameters a geometry's replicas may differ in.
REPLICA_VARYING = {"replica", "mapping_order", "entry", "skipped", "reason"}
X86_NOP6 = bytes.fromhex("66 0f 1f 44 00 00")
A64_NOP = 0xD503201F


def t7_le32(value):
    return (value & 0xFFFFFFFF).to_bytes(4, "little")


def layout_route(layout, order):
    """{site offset: target offset}: sites visited in `order` (sequential
    when None), the last one jumping to the closure."""
    nodes = 64 + layout.placement
    tail = nodes + layout.n * layout.spacing
    order = list(range(layout.n)) if order is None else order
    return {nodes + order[i] * layout.spacing:
            (tail if i + 1 == layout.n else nodes + order[i + 1] * layout.spacing)
            for i in range(layout.n)}


def x86_site(kind, at, target):
    if kind == 3:
        return X86_NOP6
    if kind == 0:
        return b"\xe9" + t7_le32(target - at - 5)
    return bytes((0x0F, 0x84 if kind == 1 else 0x85)) + t7_le32(target - at - 6)


def emit_x86(layout, route):
    nodes = 64 + layout.placement
    tail = nodes + layout.n * layout.spacing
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
        site = x86_site(layout.kind, at, target)
        code[at:at + len(site)] = site
    return bytes(code)


def a64_b(at, target):
    return 0x14000000 | (((target - at) // 4) & 0x3FFFFFF)


def a64_site(kind, at, target):
    """A site's instruction, or None for a fill site (the nop stays)."""
    if kind == 0:
        return a64_b(at, target)
    if kind in (1, 2):
        return 0x54000000 | ((((target - at) // 4) & 0x7FFFF) << 5) | (kind - 1)
    return None


def emit_a64(layout, route):
    nodes = 64 + layout.placement
    tail = nodes + layout.n * layout.spacing
    setup, size = nodes - 4, tail + 20
    exit_at = size - 4
    words = [A64_NOP] * (size // 4)

    def put(at, word):
        words[at // 4] = word

    for i, word in enumerate((0xD503245F, 0xAA0003E1, 0xD2800000, 0xB5000041)):
        put(4 * i, word)
    put(16, a64_b(16, exit_at))
    put(20, a64_b(20, setup))
    put(setup, 0xEB1F03FF)
    for i, word in enumerate((0x91000400, 0xF1000421, 0x54000040)):
        put(tail + 4 * i, word)
    put(tail + 12, a64_b(tail + 12, setup))
    put(exit_at, 0xD65F03C0)
    for at, target in route.items():
        word = a64_site(layout.kind, at, target)
        if word is not None:
            put(at, word)
    return b"".join(w.to_bytes(4, "little") for w in words)


def t7_emit(layout, order=None):
    """A layout's bytes, built from the construction contract, not from the
    C emitter: sites visited in `order` (sequential when None), the last
    one jumping to the closure."""
    route = layout_route(layout, order)
    return emit_x86(layout, route) if layout.arch == "x86_64" else emit_a64(layout, route)


def t7_crosses(at, length, line, ends):
    return at // line != (at + length - (0 if ends else 1)) // line


def t7_geometry(layout):
    """Expected code-derived parameters of one layout."""
    x86 = layout.arch == "x86_64"
    n, spacing, kind = layout.n, layout.spacing, layout.kind
    site = 4 if not x86 else (5 if kind == 0 else 6)
    nodes = 64 + layout.placement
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


def layout_base(meta, base):
    return base + (REPLICA_PARAMS if meta["revision"] >= REPLICATED else ())


def layout_label(meta, geometry, prm):
    """A layout row's label: its geometry's, plus " r<replica>" from revision 8."""
    label = " ".join(geometry.split())
    return f"{label} r{prm['replica']}" if meta["revision"] >= REPLICATED else label


# A layout test's rows: the test, its parameters (always, and measured
# rows' code parameters) and its work unit.
RowSpec = namedtuple("RowSpec", "test base code unit")
T7_ROWS = RowSpec(7, T7_BASE, T7_CODE, "site")
T8_ROWS = RowSpec(8, T8_BASE, T8_CODE, "jump")
# What a layout test's rows share: the spec's fields with the base
# parameters of this revision, its kernels by id and every variant's
# trial results.
LayoutRows = namedtuple("LayoutRows", "test meta base code unit kernels results")


def layout_rows(records, spec):
    meta = records[0]
    return LayoutRows(spec.test, meta, layout_base(meta, spec.base), spec.code, spec.unit,
                      {k["id"]: k for k in by_type(records, "kernel")}, test_results(records, spec.test))


def check_layout_row(rows, k, v, label):
    """What every layout row must have: its parameter set, traversals from
    the budget and its cell's label; a skipped row no mapping; a measured
    row its work, this architecture's generated kernel, an entry address
    and every call's traversal count.  Returns whether it was measured."""
    meta, prm, base, code = rows.meta, v["params"], rows.base, rows.code
    where = f"Test {rows.test} {v['label']!r}"
    # Code is emitted wherever the build has an emitter (also on non-Linux
    # x86-64/AArch64, where it cannot run), so only measured rows need it.
    check(set(prm) in (set(base), set(base + code)) and
          (prm.get("skipped") or set(prm) == set(base + code)),
          f"{where}: params {sorted(prm)}, want {sorted(base + code)}")
    n, traversals = prm["N"], prm["traversals"]
    check(traversals == t7_budget(meta["profile"]) // n, f"{where}: {traversals} traversals")
    check(v["label"] == layout_label(meta, label(prm), prm), f"{where}: label differs from its cell")
    if prm["skipped"]:
        check(prm.get("entry", 0) == 0, f"{where}: skipped row has a mapping")
        return False
    check(v["work"] == n * traversals and v["unit"] == rows.unit,
          f"{where}: work {v['work']} {v['unit']}, want {n * traversals} {rows.unit}")
    check(rows.kernels.get(v["kernel"], {}).get("backend") == "generated-" + meta["arch"],
          f"{where}: kernel {v['kernel']} is not this architecture's generated backend")
    check(prm["entry"] > 0, f"{where}: no runtime entry address")
    check(rows.results.get(k) == {traversals}, f"{where}: results {rows.results.get(k)}, want {traversals}")
    return True


def check_wanted(prm, want, where):
    for name, value in want.items():
        check(prm[name] == value, f"{where}: {name} {prm[name]}, construction gives {value}")


def t7_label(prm):
    return f"N={prm['N']:4d} S={prm['spacing']:2d} P={prm['placement']:2d} {T7_KINDS[prm['kind']]}"


def check_t7_layout(meta, v):
    """A measured Test 7 row's code hash and code-derived parameters match
    an independently emitted layout, and its branch total the construction."""
    prm = v["params"]
    where = f"Test 7 {v['label']!r}"
    layout = Layout(meta["arch"], prm["kind"], prm["N"], prm["spacing"], prm["placement"])
    check(prm["code_hash"] == fnv1a64(t7_emit(layout)), f"{where}: code hash differs from the re-emitted layout")
    want = t7_geometry(layout)
    want["generated_branches"] = ((0 if layout.kind == 3 else layout.n) + 2) * prm["traversals"] + 2
    check_wanted(prm, want, where)


def check_t7_params(records, variants):
    """Test 7: each row's traversals and work follow the profile budget,
    its code parameters and hash match an independently emitted layout,
    its generated branch total follows the construction, and every timed
    call returned its traversal count."""
    rows = test_variants(variants, 7)
    if not rows:
        return
    shared = layout_rows(records, T7_ROWS)
    emitted = 0
    for k, v in rows.items():
        if check_layout_row(shared, k, v, t7_label):
            check_t7_layout(shared.meta, v)
            emitted += 1
    ok(f"Test 7: {len(rows)} rows have their grid parameters; {emitted} layouts re-emitted and matched")


def t8_route(seed, n, spacing):
    """Test 8's permuted route, rebuilt from the seed like t8_route() in C."""
    rng = stream_rng(seed, (n << 8) | spacing, 0, test=8)
    order = list(range(n))
    for i in range(n - 1, 1, -1):
        j = 1 + rng_below(rng, i)
        order[i], order[j] = order[j], order[i]
    return order


def t8_label(prm):
    return f"N={prm['N']:4d} S={prm['spacing']:2d} P= 0 {T8_ORDERS[prm['order']]}"


def route_stats(order, n, spacing):
    """Summed jump distances and 4 KiB page changes along a route, the
    closure included."""
    sites = [64 + i * spacing for i in order] + [64 + n * spacing]
    steps = list(zip(sites, sites[1:]))
    return sum(abs(b - a) for a, b in steps), sum(a // 4096 != b // 4096 for a, b in steps)


def check_t8_layout(meta, v):
    """A measured Test 8 row's input equals its layout re-emitted with the
    route rebuilt from the seed; sizes, route statistics and branch totals
    follow from it."""
    prm = v["params"]
    where = f"Test 8 {v['label']!r}"
    n, spacing = prm["N"], prm["spacing"]
    order = t8_route(meta["seed"], n, spacing) if prm["order"] else list(range(n))
    code = t7_emit(Layout(meta["arch"], 0, n, spacing, 0), order)
    check(v["input_hash"] == fnv1a64(code) and v["pass_items"] == len(code),
          f"{where}: input differs from the re-emitted layout")
    page = prm["page_size"]
    distance, page_changes = route_stats(order, n, spacing)
    want = {
        "code_bytes": len(code), "generated_branches": (n + 2) * prm["traversals"] + 2,
        "mapped_bytes": -(-len(code) // page) * page if page else None,
        "jump_bytes": distance, "page_changes_4k": page_changes,
    }
    check(page >= 4096 and page & (page - 1) == 0, f"{where}: page size {page}")
    check_wanted(prm, want, where)


def check_t8_params(records, variants):
    """Test 8: grid parameters and work; every measured layout re-emitted
    with its route rebuilt from the seed must equal the recorded input
    (FNV-1a of the generated bytes); route distances, 4 KiB page changes,
    mapping size and branch totals follow from it; every call returned its
    traversal count."""
    rows = test_variants(variants, 8)
    if not rows:
        return
    shared = layout_rows(records, T8_ROWS)
    emitted = 0
    for k, v in rows.items():
        if check_layout_row(shared, k, v, t8_label):
            check_t8_layout(shared.meta, v)
            emitted += 1
    ok(f"Test 8: {len(rows)} rows have their grid parameters; {emitted} routes rebuilt and matched")


def static_params(v):
    return {k: x for k, x in v["params"].items() if k not in REPLICA_VARYING}


def check_replicas_share(measured, where):
    """A geometry's measured replicas share their static parameters and
    input and their page offset at distinct entry addresses."""
    first = measured[0]
    for v in measured[1:]:
        check(static_params(v) == static_params(first) and v["input_hash"] == first["input_hash"],
              f"{where}: replicas differ in their static parameters or input")
    entries = [v["params"]["entry"] for v in measured]
    page = first["params"].get("page_size", 4096)
    check(len(set(entries)) == len(entries), f"{where}: replicas share an entry address")
    check(len({e % page for e in entries}) == 1, f"{where}: replicas differ in page offset")


def check_replica_params(geoms, test):
    """Replica r of geometry g is mapping r * G + g, and every geometry's
    measured replicas share what they must (check_replicas_share())."""
    for g, (cell, rows) in enumerate(geoms):
        where = f"Test {test} {cell}"
        for r, v in rows.items():
            check(v["params"]["mapping_order"] == r * len(geoms) + g,
                  f"{where} r{r}: mapping order {v['params']['mapping_order']}, "
                  f"replica-major gives {r * len(geoms) + g}")
        measured = [v for v in rows.values() if not v["params"]["skipped"]]
        if measured:
            check_replicas_share(measured, where)


def ratio_label(test, cell, b):
    """The ratio label a pair of control cell `cell` and tested cell `b` has."""
    if test == 7:
        return f"N={cell[0]} S={cell[2]} P={cell[1]}: {T7_KINDS[b[3]]} vs {T7_KINDS[cell[3]]}"
    return f"N={cell[0]} S={cell[1]} P=0: permuted vs sequential"


def check_ratio_labels(pairs, geoms, grid_row, test):
    """Each pair's label names its control row's geometry, so the replicas
    of one geometry pair share it."""
    for p in pairs:
        cell, b = geoms[grid_row[p["a"]][0]][0], geoms[grid_row[p["b"]][0]][0]
        want = ratio_label(test, cell, b)
        check(p["ratio_label"] == want,
              f"Test {test} pair {p['pair']}: ratio label {p['ratio_label']!r}, geometry gives {want!r}")


def pair_spans(records, test):
    """{pair: (first seq, last seq)} of a test's trials."""
    span = {}
    for t in by_type(records, "trial"):
        if t["test"] == test:
            lo, hi = span.get(t["pair"], (t["seq"], t["seq"]))
            span[t["pair"]] = (min(lo, t["seq"]), max(hi, t["seq"]))
    return span


def check_measurement_order(records, pairs, grid_row, test):
    """Every pair's trials are contiguous (no other pair's trial between
    its first and last), and the pairs, by their first trial, went replica
    by replica, control rows in grid order for even replicas and reversed
    for odd ones."""
    span = pair_spans(records, test)
    pairs.sort(key=lambda p: span[p["pair"]][0])
    for x, y in zip(pairs, pairs[1:]):
        check(span[x["pair"]][1] < span[y["pair"]][0],
              f"Test {test}: trials of pairs {x['pair']} and {y['pair']} are interleaved")
    actual = [(grid_row[p["a"]][1], grid_row[p["a"]][0]) for p in pairs]
    expected = []
    for r in range(layout_replicas(records[0])):
        controls = sorted(g for rr, g in actual if rr == r)
        expected += [(r, g) for g in (controls[::-1] if r % 2 else controls)]
    check(actual == expected, f"Test {test}: pairs were not measured replica by replica in "
          "alternating grid order")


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
    check_replica_params(geoms, test)
    grid_row = {v["variant"]: (g, r) for g, (_, rows) in enumerate(geoms) for r, v in rows.items()}
    pairs = [p for p in by_type(records, "pair") if p["test"] == test]
    check_ratio_labels(pairs, geoms, grid_row, test)
    check_measurement_order(records, pairs, grid_row, test)
    ok(f"Test {test}: {len(geoms)} geometries x {layout_replicas(meta)} replicas: shared bytes "
       "and page offsets at distinct entries, replica-major mapping, geometry ratio labels, "
       "contiguous pairs in alternating measurement order")
