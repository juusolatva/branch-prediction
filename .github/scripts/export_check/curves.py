"""Tests 7 and 8 in the report: curve tables and replicated ratio lines."""
from collections import namedtuple

from .common import (REPLICATED, T7_CURVE, T7_KINDS, T8_CURVE, T8_ORDERS, by_type, check, median,
                     representative, trial_cycles, variant_trials)
from .grids import layout_geometries, layout_replicas
from .tables import check_cells, table_after, table_row

# A layout test's curve table: its test, the heading above it, the column
# naming each row's kind or order and how a row's parameters give it, and
# the work unit.
Curve = namedtuple("Curve", "test heading kind_column kind unit")
T7_CURVE_SPEC = Curve(7, T7_CURVE, "Kind", lambda prm: T7_KINDS[prm["kind"]], "site")
T8_CURVE_SPEC = Curve(8, T8_CURVE, "Order", lambda prm: T8_ORDERS[prm["order"]], "jump")


def curve_lines(sections, curve):
    """The curve table's lines; the test's section must have exactly one."""
    section = sections.get(curve.test, "")
    check(section.count(curve.heading) == 1, f"Test {curve.test}: report must have one {curve.heading} table")
    return table_after(section, curve.heading)


def per_rate(curve):
    """The cycles-per-unit and units-per-cycle column names."""
    return f"Cycles/{curve.unit}", f"{curve.unit.capitalize()}s/cycle"


def cell_columns(curve, prm):
    """The columns that identify a curve row's layout."""
    return {curve.kind_column: curve.kind(prm), "N": str(prm["N"]), "S": str(prm["spacing"]),
            "P": str(prm.get("placement", 0)), "Code bytes": str(prm["code_bytes"])}


def check_layout_curve(records, variants, sections, curve):
    """A layout test's curve table before revision 8 (Test 7's throughput
    table, Test 8's working-set curve): one row per measured variant with
    its cell, code bytes and the median trial's cycles per unit and units
    per cycle (three decimals, "–" without cycles)."""
    lines = curve_lines(sections, curve)
    table = "\n".join(lines)
    trials = by_type(records, "trial")
    per, rate = per_rate(curve)
    rows = 0
    for (t, variant), v in variants.items():
        prm = v.get("params") or {}
        if t != curve.test or prm.get("skipped"):
            continue
        where = f"Test {curve.test} curve {v['label']}"
        med = representative(variant_trials(trials, curve.test, variant))[0]
        header, row = table_row(table, v["label"], per)
        check(row is not None, f"{where}: no curve row")
        cycles = med["counts"]["cycles"]
        want = cell_columns(curve, prm)
        want[per] = "–" if not cycles else f"{cycles / v['work']:.3f}"
        want[rate] = "–" if not cycles else f"{v['work'] / cycles:.3f}"
        check_cells(dict(zip(header, row)), want, where)
        rows += 1
    check(len(lines) - 2 == rows, f"Test {curve.test}: curve has {len(lines) - 2} rows for {rows} variants")
    return rows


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


def replica_values(meta, trials, test, measured):
    """Each measured replica's median-trial cycles per unit (where it has
    cycles), and the replica-dependence state: -1 when it cannot be judged
    (below three trials, or a trial without cycles), 0 when a replica's
    trials disagree beyond the range limit, 1 otherwise."""
    values = []
    state = 1 if meta["trials"] >= 3 else -1
    for v in measured:
        mine = variant_trials(trials, test, v["variant"])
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
    return values, state


def replica_summary(meta, curve, values, state):
    """The summary columns of a replicated curve row."""
    per, rate = per_rate(curve)
    if not values:
        return {name: "–" for name in (per, "Min", "Max", "Spread", rate, "Replica-dependent")}
    mid, lo, hi = median(values), min(values), max(values)
    dependent = "–" if state < 0 else (
        "yes" if state == 1 and hi / lo > meta["replica_spread_limit"] else "no")
    return {per: f"{mid:.3f}", "Min": f"{lo:.3f}", "Max": f"{hi:.3f}",
            "Spread": f"{hi / lo:.2f}", rate: f"{1 / mid:.3f}", "Replica-dependent": dependent}


def check_replica_curve(records, variants, sections, curve):
    """A replicated layout test's curve table: one row per geometry with
    measured replicas: its cell and code bytes, the replica count, the
    median, min and max over replicas of each replica's median-trial cycles
    per unit, their spread (max / min), the replica-dependence flag (spread
    above the meta limit while every replica's trials agree within the
    range limit; "–" below three trials or without every trial's cycles),
    and units per cycle at the median."""
    lines = curve_lines(sections, curve)
    table = "\n".join(lines)
    meta = records[0]
    trials = by_type(records, "trial")
    per, _ = per_rate(curve)
    rows = 0
    for _, replicas in layout_geometries(records, variants, curve.test):
        measured = [v for v in replicas.values() if not v["params"]["skipped"]]
        if not measured:
            continue
        prm = measured[0]["params"]
        label = measured[0]["label"].rsplit(" r", 1)[0]
        values, state = replica_values(meta, trials, curve.test, measured)
        want = cell_columns(curve, prm)
        want["Replicas"] = str(len(measured))
        want.update(replica_summary(meta, curve, values, state))
        header, row = table_row(table, label, per)
        where = f"Test {curve.test} curve {label}"
        check(row is not None, f"{where}: no curve row")
        check_cells(dict(zip(header, row)), want, where, "replicas give")
        rows += 1
    check(len(lines) - 2 == rows, f"Test {curve.test}: curve has {len(lines) - 2} rows for {rows} geometries")
    return rows


def check_curve(records, variants, sections, curve):
    if records[0]["revision"] >= REPLICATED:
        return check_replica_curve(records, variants, sections, curve)
    return check_layout_curve(records, variants, sections, curve)


def check_t7_curve(records, variants, sections):
    return check_curve(records, variants, sections, T7_CURVE_SPEC)


def check_t8_curve(records, variants, sections):
    return check_curve(records, variants, sections, T8_CURVE_SPEC)
