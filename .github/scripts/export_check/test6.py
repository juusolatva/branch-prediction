"""Test 6: loop parameters and the loop-exit curve."""
from .common import LOOP_CURVE, by_type, check, ok, representative, test_variants, variant_trials
from .tables import check_cells, table_after, table_row

LOOP_PARAMS = ("C", "loops", "iters", "body")


def check_loop_params(variants):
    """Test 6: every row is one trip count C run `loops` times, and its work
    is the completed loops."""
    rows = list(test_variants(variants, 6).values())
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
    return table_after(section, LOOP_CURVE) if LOOP_CURVE in section else []


def loop_cells(prm, med):
    """A loop-exit curve row as emit_loop_curve() prints it."""
    cycles, misses = med["counts"]["cycles"], med["counts"]["misses"]
    return {
        "C": str(prm["C"]), "Iterations": str(prm["iters"]), "Loops": str(prm["loops"]),
        "Cycles/iter": "–" if cycles is None else f"{cycles / prm['iters']:.3f}",
        "Misses/loop": "–" if misses is None else f"{misses / prm['loops']:.3f}",
    }


def check_loop_curve(records, variants, sections):
    """Test 6's curve: one row per variant, its cycles per inner iteration
    and misses per completed loop from the median trial; returns how many
    rows were compared."""
    lines = curve_table(sections.get(6, ""))
    check(lines, "Test 6: report lacks the loop-exit curve")
    curve = "\n".join(lines)
    trials = by_type(records, "trial")
    rows = 0
    for variant, v in test_variants(variants, 6).items():
        where = f"Test 6 loop curve {v['label']}"
        prm = v["params"]
        med = representative(variant_trials(trials, 6, variant))[0]
        header, row = table_row(curve, v["label"], "Cycles/iter")
        check(row is not None, f"{where}: no curve row")
        check_cells(dict(zip(header, row)), loop_cells(prm, med), where)
        rows += 1
    check(len(lines) - 2 == rows, f"Test 6: curve has {len(lines) - 2} rows for {rows} variants")
    return rows
