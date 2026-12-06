"""Reading the Markdown report: sections, tables and their cells."""
from .common import check


def section_number(heading):
    """N of a "### Test N ..." heading, else None."""
    words = heading.split()
    is_test = len(words) > 2 and words[1] == "Test" and words[2].isdigit()
    return int(words[2]) if is_test else None


def report_sections(path):
    """Report text per test number, from each "### Test N " heading on."""
    sections = {}
    current = None
    with open(path, encoding="utf-8") as f:
        for line in f:
            if line.startswith("### "):
                current = section_number(line)
                if current is not None:
                    check(current not in sections, f"duplicate Test {current} section")
                    sections[current] = []
            if current is not None:
                sections[current].append(line)
    return {n: "".join(lines) for n, lines in sections.items()}


def cells(line):
    return [c.strip() for c in line.strip().strip("|").split("|")]


def is_data_row(header, column, line):
    return column in header and not line.startswith('|---')


def variant_table(section, column):
    """All rows of tables with the requested Variant header column."""
    header = None
    rows = []
    for line in section.splitlines():
        if line.startswith('| Variant |'):
            header = cells(line)
        elif not line.startswith('|'):
            header = None
        elif header and is_data_row(header, column, line):
            rows.append((header, cells(line)))
    return rows


def table_row(section, label, column="Time (ms)"):
    found = [(header, row) for header, row in variant_table(section, column) if row[0] == label]
    check(len(found) <= 1, f"duplicate table row {label!r}")
    return found[0] if found else (None, None)


def table_after(section, heading):
    """The table lines (header first) of the first table after `heading`,
    which the section must contain."""
    lines = []
    for line in section[section.index(heading):].splitlines()[1:]:
        if line.startswith("|"):
            lines.append(line)
        elif lines:
            break
    return lines


def check_cells(col, want, where, source="median trial gives"):
    """Every wanted cell of a table row (column → text) is as computed;
    `source` names where the wanted text came from."""
    for name, cell in want.items():
        check(col.get(name) == cell, f"{where}: {name} {col.get(name)}, {source} {cell}")
