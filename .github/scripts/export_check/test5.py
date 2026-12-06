"""Test 5: cell parameters, per-site statistics, exposure and matrices."""
from .common import (T5_FAMILIES, T5_MIN_MEASURE_PERIODS, by_type, check, ok, representative,
                     rng_below, stream_rng, test_variants, variant_trials)
from .tables import cells

T5_PARAMS = ("N", "L", "blocks", "passes", "exposure", "family", "group", "data_bytes",
             "skipped", "reason")
T5_REF_CONFIG = 0x7fffffff
# (matrix title word, counter, cell format)
T5_MATRIX_COUNTERS = (("Misses", "misses", "{:.3f}"), ("Cycles", "cycles", "{:.2f}"))


def t5_variants(variants):
    return test_variants(variants, 5)


def check_t5_row(v, prm):
    """One measured Test 5 row: work, whole periods, recorded ones and
    enough measured periods; de Bruijn and reference rows are half ones."""
    where = f"Test 5 {v['label']!r}"
    n, l, blocks, passes = prm["N"], prm["L"], prm["blocks"], prm["passes"]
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
        n, blocks = prm["N"], prm["blocks"]
        check(prm["data_bytes"] == n * blocks, f"{where}: data_bytes {prm['data_bytes']}, N × blocks {n * blocks}")
        footprint.setdefault((prm["group"], n, prm["exposure"]), set()).add(prm["data_bytes"])
        if prm["skipped"]:
            check(prm["reason"] in (1, 2), f"{where}: skipped with reason {prm['reason']}")
            continue
        check_t5_row(v, prm)
    for key, sizes in footprint.items():
        check(len(sizes) == 1, f"Test 5 group {key[0]} N={key[1]} E={key[2]}: footprints {sorted(sizes)}")
    if rows:
        ok(f"Test 5: {len(rows)} rows have consistent cell parameters and footprints")


def random_word(seed, n, length, site):
    """A random-words site's L-bit word: the stream's bits, high bit first."""
    rng = stream_rng(seed, (n << 20) | length, site)
    return ''.join(f'{next(rng):064b}' for _ in range((length+63)//64))[:length]


def balanced_word(seed, length, site):
    """The balanced reference's word: half ones, Fisher-Yates shuffled."""
    rng = stream_rng(seed, T5_REF_CONFIG, site)
    word = list('1' * (length//2) + '0' * (length//2))
    for i in range(length-1, 0, -1):
        j = rng_below(rng, i + 1)
        word[i], word[j] = word[j], word[i]
    return ''.join(word)


def site_word(seed, prm, site):
    """Site `site`'s first period; None for de Bruijn words, whose
    statistics need no word (half ones, full period)."""
    n, length, family = prm['N'], prm['L'], prm['family']
    if family == 0:
        return random_word(seed, n, length, site)
    if family == 4:
        return balanced_word(seed, length, site)
    if family == 3:
        return None
    return '0' * length if family == 1 else '01' * (length//2)


def reconstructed_stats(seed, prm):
    """Independent reconstruction of first-period statistics, in site order."""
    length = prm['L']
    result = []
    for site in range(prm['N']):
        word = site_word(seed, prm, site)
        if word is None:
            result.append({'ones': length//2, 'period': length})
            continue
        period = next(p for p in range(1, length+1) if length % p == 0 and
                      word == word[:p] * (length//p))
        result.append({'ones': word.count('1'), 'period': period})
    return result


def check_variant_site_stats(seed, key, v):
    """A measured Test 5 row's site statistics equal the reconstructed
    streams', and its aggregate ones and short periods follow from them;
    any other row has none."""
    stats = v.get('site_stats')
    prm = v.get('params') or {}
    if key[0] != 5 or prm.get('skipped'):
        check(stats is None, f'variant {key}: unexpected site statistics')
        return
    want = reconstructed_stats(seed, prm)
    check(stats == want, f'variant {key}: site statistics differ from reconstructed streams')
    ones = sum(s['ones'] for s in want) * (prm['blocks']//prm['L'])
    short = sum(s['period'] < prm['L'] for s in want)
    check(prm['ones'] == ones and prm['short_period'] == short,
          f'variant {key}: aggregate statistics differ from site statistics')


def check_site_stats(records, variants):
    version = records[0].get('site_stats_version')
    if version is None:     # Historical schema-2 exports precede this addition.
        return
    check(version == 1, f'unsupported site_stats_version {version}')
    for key, v in variants.items():
        check_variant_site_stats(records[0]['seed'], key, v)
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


def matrix_key(line):
    """(what, blocks, E) from a matrix title such as "**Misses per data
    branch (blocks 256, E=8):**"."""
    what = line[2:].split()[0]
    inner = line[line.index("(") + 1:line.index(")")]
    return what, int(inner.split(",")[0].split()[1]), int(inner.split("E=")[1])


def is_matrix_title(line):
    return line.startswith("**") and " per data branch (blocks " in line


def t5_matrices(section):
    """{(what, blocks, E): [table lines]} from a Test 5 report section: a
    matrix's lines run from its title to the first blank line after its
    table."""
    tables = {}
    key = None
    for line in section.splitlines():
        if is_matrix_title(line):
            key = matrix_key(line)
            check(key not in tables, f"duplicate matrix {key}")
            tables[key] = []
        elif key is None:
            continue
        elif line.startswith("|"):
            tables[key].append(line)
        elif tables[key] and not line.strip():
            key = None
    return tables


def matrix_cell(prm, med, work, counter):
    """A matrix cell as t5_cell() prints it, for one (title, counter,
    format) of T5_MATRIX_COUNTERS."""
    if prm["skipped"]:
        return "skip"
    _, name, fmt = counter
    count = med["counts"][name]
    return "–" if count is None else fmt.format(count / work)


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
        med = None if prm["skipped"] else representative(variant_trials(trials, 5, k))[0]
        for counter in T5_MATRIX_COUNTERS:
            cell = matrix_cell(prm, med, v["work"], counter)
            tables.setdefault((counter[0], prm["blocks"], prm["exposure"]), {})[(prm["N"], prm["L"])] = cell
    return {key: cells_ for key, cells_ in tables.items()
            if any(c not in ("skip", "–") for c in cells_.values())}


def check_matrix(key, lines, want):
    """One matrix: every cell of its group present once with its expected
    text, and nothing else; returns how many cells."""
    what, blocks, e = key
    cols = [int(h[2:]) for h in cells(lines[0])[1:]]
    seen = {}
    for line in lines[2:]:
        row = cells(line)
        for l, cell in zip(cols, row[1:]):
            nl = (int(row[0]), l)
            where = f"Test 5 matrix {what.lower()} blocks {blocks} E={e} N={nl[0]} L={l}"
            check(nl not in seen, f"{where}: repeated")
            check(nl in want, f"{where}: no such row in the export")
            check(cell == want[nl], f"{where}: {cell}, median trial gives {want[nl]}")
            seen[nl] = cell
    missing = sorted(set(want) - set(seen))
    check(not missing, f"Test 5 {what} table blocks {blocks} E={e}: missing cells {missing}")
    return len(seen)


def check_t5_matrix(records, variants, sections):
    """Test 5's matrices are exactly the expected ones: every expected
    table present once, every cell of its group present once with its
    row's median misses (3 decimals) or cycles (2 decimals) per data-branch
    execution, "skip" or "–", and nothing else.  Returns how many cells."""
    want = t5_expected_cells(records, variants)
    got = t5_matrices(sections.get(5, ""))
    check(set(got) == set(want),
          f"Test 5 matrix tables {sorted(got)} differ from the expected {sorted(want)}")
    return sum(check_matrix(key, lines, want[key]) for key, lines in got.items())
