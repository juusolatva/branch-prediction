"""Each test's grid, enumerated independently of the C code, and the layout
tests' variant numbering."""
from collections import namedtuple

from .common import (REPLICAS, REPLICATED, T7_KINDS, T7_PAIRS, by_type, check,
                     test_variants)

_T5_SMALL, _T5_LARGE = (1, 4, 16, 64), (256, 512)
# Per profile: (N values, L values, blocks) of each group.
T5_GROUPS = {
    "quick": ((_T5_SMALL, (8, 32), 256), (_T5_LARGE, (16,), 96)),
    "standard": ((_T5_SMALL, (8, 16, 32, 64, 128, 256), 256), (_T5_LARGE, (16, 32, 48), 96)),
    "research": ((_T5_SMALL, (8, 12, 16, 24, 32, 48, 64, 96, 128, 192, 256), 768),
                 (_T5_LARGE, (16, 32, 48), 96), ((1,), (512, 1024, 4096, 16384, 65536), 65536)),
}
T5_EXPOSURES = {"quick": (8,), "standard": (512,), "research": (8, 64, 512)}
T5_DE_BRUIJN = {"quick": (32, 2048), "standard": (32, 64, 128, 256, 512, 1024, 2048),
                "research": (32, 64, 128, 256, 512, 1024, 2048)}
T6_STANDARD = (1, 2, 3, 4, 8, 16, 32, 34, 35, 36, 40, 44, 48, 64, 74, 75, 92, 94, 96, 256)
T6_COUNTS = {"quick": (1, 2, 4, 16, 64, 256), "standard": T6_STANDARD,
             "research": tuple(range(1, 161)) + (192, 256, 384, 512)}
# Per profile: (N values, S values, P values).
T7_GRIDS = {
    "quick": ((64,), (8, 64), (0,)),
    "standard": ((64, 1024), (8, 16, 32, 64), (0, 28)),
    "research": ((16, 64, 256, 1024, 4096), (8, 16, 32, 64), (0, 4, 28, 60)),
}
# Per profile: (N values, S values).
T8_GRIDS = {
    "quick": ((16, 256, 4096), (8, 64)),
    "standard": ((16, 64, 256, 1024, 2048, 4096, 8192, 16384, 32768), (8, 16, 64)),
    "research": (tuple(1 << k for k in range(4, 16)), (8, 16, 32, 64)),
}

# A layout test's grid: its test number, cells in measurement order, the
# cell a row's parameters name, and the cell its pair partner has.
LayoutGrid = namedtuple("LayoutGrid", "test grid cell partner")


def expected_t5(profile, backend=None):
    """Revision 4 grids, independently enumerated from the release contract."""
    groups, exposures = T5_GROUPS[profile], T5_EXPOSURES[profile]
    rows = t5_matrix_cells(groups, exposures) + t5_controls(profile, exposures[-1], len(groups))
    if backend == 'c':
        rows = [r for r in rows if r[0] == 1] + [r for r in rows if r[0] > 1]
    return rows


def t5_matrix_cells(groups, exposures):
    """Random-word cells (N, L, blocks, E, family 0, group), exposure-major."""
    return [(n, l, blocks, e, 0, g) for e in exposures
            for g, (ns, ls, blocks) in enumerate(groups) for n in ns for l in ls]


def t5_controls(profile, exposure, group):
    """The N = 1 controls over 65536 blocks at the final exposure."""
    controls = [(1, 2), (2, 2)] + [(3, l) for l in T5_DE_BRUIJN[profile]] + [(4, 65536)]
    return [(1, l, 65536, exposure, family, group) for family, l in controls]


def expected_t6(profile):
    research = profile == "research"
    return [(c, 1) for c in T6_COUNTS[profile]] + ([(c, 2) for c in T6_STANDARD] if research else [])


def expected_t7(profile):
    """Test 7's grid in measurement order: (N, P, S, kind)."""
    ns, ss, ps = T7_GRIDS[profile]
    return [(n, p, s, k) for n in ns for p in ps for s in ss for k in range(len(T7_KINDS))]


def expected_t8(profile):
    """Test 8's grid in measurement order: (N, S, order)."""
    ns, ss = T8_GRIDS[profile]
    return [(n, s, o) for n in ns for s in ss for o in (0, 1)]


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


def check_layout_skips(spec, rows, by_cell, native):
    """Both rows of every pair agree on skipping, with a valid reason, and
    only a build without a layout backend skips for reason 1."""
    test = spec.test
    for c in spec.grid:
        prm = rows[by_cell[c]]["params"]
        other = rows[by_cell[spec.partner(c)]]["params"]
        check(prm["skipped"] == other["skipped"], f"Test {test} {c}: pair is partly skipped")
        check(prm["reason"] in ((1, 2, 3) if prm["skipped"] else (0,)),
              f"Test {test} {c}: skip reason {prm['reason']}")
        check((prm["reason"] == 1) == (not native),
              f"Test {test} {c}: backend skip state differs from the build's layout backend")


def layout_variant_ids(records, variants, spec):
    """{cell: variant} of a layout test (7 or 8) after checking that
    measured rows come first in grid order and skipped rows after them,
    and that both rows of every pair (spec.partner(cell)) agree."""
    test, grid = spec.test, spec.grid
    native = t7_native(records)
    rows = test_variants(variants, test)
    by_cell = {}
    for k, v in rows.items():
        c = spec.cell(v.get("params") or {})
        check(c in grid and c not in by_cell, f"Test {test} variant {k}: cell {c} is not one grid cell")
        by_cell[c] = k
    check(set(by_cell) == set(grid), f"Test {test}: rows differ from the grid")
    skipped = [c for c in grid if (rows[by_cell[c]].get("params") or {}).get("skipped")]
    order = [c for c in grid if c not in skipped] + skipped
    check([by_cell[c] for c in order] == list(range(len(grid))),
          f"Test {test}: variants are not numbered measured-first in grid order")
    check_layout_skips(spec, rows, by_cell, native)
    return by_cell


def t7_partner(kind):
    return [b for a, b in T7_PAIRS if a == kind] + [a for a, b in T7_PAIRS if b == kind]


def t7_variant_ids(records, variants):
    """{(N, P, S, kind, replica): variant} of Test 7 (replica 0 before
    revision 8)."""
    return layout_variant_ids(records, variants, LayoutGrid(
        7, replicated(expected_t7(records[0]["profile"]), records[0]),
        lambda prm: (prm.get("N"), prm.get("placement"), prm.get("spacing"), prm.get("kind"),
                     prm.get("replica", 0)),
        lambda c: c[:3] + tuple(t7_partner(c[3])) + (c[4],)))


def t8_variant_ids(records, variants):
    """{(N, S, order, replica): variant} of Test 8."""
    return layout_variant_ids(records, variants, LayoutGrid(
        8, replicated(expected_t8(records[0]["profile"]), records[0]),
        lambda prm: (prm.get("N"), prm.get("spacing"), prm.get("order"), prm.get("replica", 0)),
        lambda c: c[:2] + (1 - c[2], c[3])))


def layout_skipped(variants, test, ids):
    return {(test, v) for v in ids.values() if variants[(test, v)]["params"]["skipped"]}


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
