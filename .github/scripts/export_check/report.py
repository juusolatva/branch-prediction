"""The Markdown report against the export: sections, table rows, counter
cells, summary lines and each test's own tables."""
from .common import (COST_LABEL, LOOP_CURVE, T7_CURVE, T8_CURVE, by_type, check, ok,
                     representative, variant_trials)
from .curves import check_t7_curve, check_t8_curve, layout_ratio_lines, replicated_ratio
from .tables import report_sections, table_row, variant_table
from .test5 import check_t5_matrix
from .test6 import check_loop_curve

RATE_LABEL = '**Effective user-cycle rate during measurements:**'
# Bold lines that are table headings, not summaries.
TABLE_HEADINGS = (LOOP_CURVE, T7_CURVE, T8_CURVE)
MATRIX_TITLE = ' per data branch (blocks '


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
    want = {header: "–" if counts[name] is None else str(counts[name])
            for header, name in (("Cycles", "cycles"), ("Branches", "branches"), ("Misses", "misses"))}
    want["Miss %"] = miss_rate_cell(meta, counts)
    want[f"Misses/{unit}"] = misses_per_item_cell(counts["misses"], work)
    return want


def miss_rate_cell(meta, counts):
    if not miss_rate_valid(meta, counts):
        return "–"
    return f"{100.0 * counts['misses'] / counts['branches']:.1f}%"


def misses_per_item_cell(misses, work):
    if misses is None:
        return "–"
    return f"{misses / work:.3f}" if work else "0.000"


def cost_line(p):
    """The effective-cost line print_pair_cost() writes for a pair."""
    if p["cost_status"] == "inconclusive":
        return (f"{COST_LABEL} inconclusive (Δcycles {p['delta']['cycles']:+.0f}, "
                f"Δmisses {p['delta']['misses']:+.0f} over {p['valid']} valid pair(s))")
    text = f"{COST_LABEL} {p['effective_cost']:.1f} cycles"
    if p["valid"] < p["pairs"]:
        text += f" ({p['valid']} of {p['pairs']} pairs)"
    return text


def has_ratio(p):
    return bool(p['ratio_label']) and p['slowdown'] is not None


def ratio_line(records, p):
    """A pair's own ratio line, or None (no label or slowdown, or a
    replicated layout test, whose pairs share a line per geometry)."""
    if has_ratio(p) and not replicated_ratio(records, p['test']):
        return f"**{p['ratio_label']}:** {p['slowdown']:.2f}×"
    return None


def check_rate_line(records, sections):
    """The effective user-cycle rate line appears once, when the export has
    a rate."""
    rate_lines = [line for section in sections.values() for line in section.splitlines()
                  if line.startswith(RATE_LABEL)]
    rate = records[0].get('effective_user_cycle_ghz')
    expected_rate = [f'{RATE_LABEL} {rate:.2f} GHz'] if rate else []
    check(rate_lines == expected_rate, 'effective user-cycle rate summary differs (missing, unexpected or duplicate summary)')


def section_summaries(records, test):
    """The bold summary lines a test's section must have: its ratio lines
    and the cost lines its pairs printed."""
    summaries = layout_ratio_lines(records, test) if replicated_ratio(records, test) else []
    for p in by_type(records, 'pair'):
        if p['test'] != test:
            continue
        line = ratio_line(records, p)
        if line:
            summaries.append(line)
        if p['cost_shown']:
            summaries.append(cost_line(p))
    return summaries


def is_summary(line):
    return (line.startswith('**') and MATRIX_TITLE not in line and line not in TABLE_HEADINGS and
            not line.startswith(RATE_LABEL))


def check_section_lines(records, variants, test, section):
    """A section's table rows are its measured variants, and its bold
    summary lines exactly the expected ones."""
    expected = [v['label'] for (t, _), v in variants.items() if t == test and
                not (v.get('params') or {}).get('skipped')]
    actual = [row[0] for _, row in variant_table(section, 'Time (ms)')]
    check(sorted(actual) == sorted(expected), f'Test {test}: report row labels differ from variants (missing or duplicate table row)')
    summaries = section_summaries(records, test)
    actual = [line for line in section.splitlines() if is_summary(line)]
    check(sorted(actual) == sorted(summaries), f'Test {test}: summary lines differ (missing, unexpected or duplicate summary)')


def check_table_row(records, sections, v, mine):
    """One variant's results-table row: the median trial's time, the range
    over trials (with several trials) and its counter cells."""
    test, label = v["test"], v["label"]
    check(test in sections, f"report lacks a Test {test} section")
    header, row = table_row(sections[test], label)
    check(row is not None and header is not None, f"Test {test}: no table row for {label!r}")
    check(len(row) == len(header), f"Test {test} {label!r}: {len(row)} cells, header has {len(header)}")
    col = dict(zip(header, row))
    med, lo, hi = representative(mine)
    check(col["Time (ms)"] == f"{med['time_ms']:.1f}",
          f"Test {test} {label!r}: time {col['Time (ms)']}, median of trials {med['time_ms']:.1f}")
    if records[0]["trials"] > 1:
        want = f"{lo['time_ms']:.1f}–{hi['time_ms']:.1f}"
        check(col.get("Range (ms)") == want,
              f"Test {test} {label!r}: range {col.get('Range (ms)')}, trials {want}")
    unit = header[-1].split("/", 1)[1]
    for name, want in expected_cells(records[0], med, v["work"], unit).items():
        check(col.get(name) == want,
              f"Test {test} {label!r}: {name} {col.get(name)}, median trial gives {want}")


def check_table_rows(records, variants, sections, trials):
    """Every variant with trials has its table row; returns how many."""
    rows = 0
    for (test, variant), v in variants.items():
        mine = variant_trials(trials, test, variant)
        if mine:
            check_table_row(records, sections, v, mine)
            rows += 1
    return rows


def check_replicated_lines(records, sections):
    """Tests 7 and 8 from revision 8: every geometry pair's ratio line is in
    the section; returns how many."""
    lines = 0
    for test in (7, 8):
        if not (replicated_ratio(records, test) and test in sections):
            continue
        for want in layout_ratio_lines(records, test):
            check(want + "\n" in sections[test], f"Test {test}: report lacks {want!r}")
            lines += 1
    return lines


def check_lines_of_pair(records, p, section):
    """A pair's own ratio line and its cost line, where it has them, are in
    its section; returns how many."""
    lines = 0
    want = ratio_line(records, p)
    if want:
        check(want in section, f"Test {p['test']}: report lacks {want!r}")
        lines += 1
    if p["cost_shown"]:
        check(p["cost_status"] != "unavailable",
              f"pair {p['pair']}: cost line shown although unavailable")
        want = cost_line(p)
        check(want + "\n" in section, f"Test {p['test']}: report lacks {want!r}")
        lines += 1
    return lines


def check_pair_lines(records, sections):
    """Every ratio and cost line is in its section; returns how many."""
    lines = check_replicated_lines(records, sections)
    for p in by_type(records, "pair"):
        lines += check_lines_of_pair(records, p, sections.get(p["test"], ""))
    return lines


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


def check_test_tables(records, variants, sections, trials):
    """The tables and notes of the tests that ran: Tests 1 and 4's
    threshold notes, Test 6's curve, Tests 7 and 8's curves and Test 5's
    matrices; returns how many lines or cells were compared."""
    ran = {t["test"] for t in trials}
    tables = ((1, lambda: check_threshold_note(variants, sections, 1)),
              (4, lambda: check_threshold_note(variants, sections, 4)),
              (6, lambda: check_loop_curve(records, variants, sections)),
              (7, lambda: check_t7_curve(records, variants, sections)),
              (8, lambda: check_t8_curve(records, variants, sections)),
              (5, lambda: check_t5_matrix(records, variants, sections)))
    return sum(check_tables() for test, check_tables in tables if test in ran)


def check_report(records, variants, path):
    sections = report_sections(path)
    trials = by_type(records, "trial")
    check(set(sections) == set(records[0]['tests']), 'report sections differ from selected tests')
    check_rate_line(records, sections)
    for test, section in sections.items():
        check_section_lines(records, variants, test, section)
    rows = check_table_rows(records, variants, sections, trials)
    lines = check_pair_lines(records, sections)
    lines += check_test_tables(records, variants, sections, trials)
    check(rows, "report check compared no table rows")
    ok(f"report matches the export: {rows} table rows, {lines} summary lines")
