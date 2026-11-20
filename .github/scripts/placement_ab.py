#!/usr/bin/env python3
"""Helpers for placement-ab.sh: kernel placement signatures, normalized
kernel disassembly and the analysis of a same-session placement A/B.

Usage:
  placement_ab.py signature MANIFEST     offsets (link address % GRANULE) of
                                         every kernel and leaf in the manifest
  placement_ab.py summary MANIFEST       the same for the main kernels only
  placement_ab.py kernels BINARY         kernel instructions without
                                         addresses, displacements or padding
  placement_ab.py order BUILDS ROUNDS    run order, one line of build
                                         indices per round (Williams design)
  placement_ab.py analyze DIRECTORY      Markdown summary of the runs, and
                                         DIRECTORY/analysis.json

The runs are DIRECTORY/round-R-pad-P.jsonl with matching .code.json
manifests. Every metric is taken per run, so each placement has one value
per round; a placement difference is "separated" when the placements'
ranges over the rounds do not overlap and their midpoints differ by at
least MIN_CHANGE. Each metric is judged against the line offsets of the
kernels it measures (a row's kernel, both kernels of a pair, Test 3's caller
with its 64 leaves), so two pads that move other kernels but not these count
as the same placement for it; a metric whose kernels are not in the manifest
(Tests 7-8's generated code) falls back to every symbol. A metric missing from
any run (an unresolved effective cost, a representative trial without cycles)
is "incomplete" and gets no verdict. Standard library only; OBJDUMP selects a
cross objdump.

GRANULE is 64 (line offsets, the default) or 4096 (page offsets): signature
and summary take it from the PLACEMENT_GRANULE environment variable, analyze
from DIRECTORY/granule.txt, which placement-ab.sh writes. With 4096 the pads
are multiples of 64, so every build keeps pad 0's line offsets and only the
absolute address (the offset within a 4 KiB page) changes; the verdict for a
fully separated metric is then "page offset".
"""
import collections
import json
import math
import os
from pathlib import Path
import re
import subprocess
import sys

# Kernels shown in summaries (Test 3's leaves by leaf_0); placement
# comparisons use every symbol in the manifest.
KERNELS = ('sum_threshold', 'count_decisions', 'dispatch_indexed', 'leaf_0', 'sum_branchless',
           'pattern_sites_1', 'loop_exit', 'loop_exit_body2')
RUN_NAME = re.compile(r'round-(\d+)-pad-(\d+)$')
# Symbols a kernel's timing depends on besides its own: Test 3's caller
# reaches its leaves through the indirect call.
CALLEES = {'dispatch_indexed': re.compile(r'leaf_\d+')}
# Smallest change between two placements' midpoints that counts, even when
# their ranges are disjoint; the 2026-11-05 placement effects were 9-33%.
MIN_CHANGE = 0.02
GRANULES = {64: 'line', 4096: 'page'}


def granule_from(value, where):
    try:
        granule = int(value)
    except ValueError:
        granule = 0
    if granule not in GRANULES:
        raise SystemExit(f'{where}: granule must be 64 or 4096, not {value!r}')
    return granule


def env_granule():
    return granule_from(os.environ.get('PLACEMENT_GRANULE', '64'), 'PLACEMENT_GRANULE')


def signature(manifest, granule=64):
    return ' '.join(f"{s['name']}={s['link_address'] % granule}"
                    for s in sorted(manifest['symbols'], key=lambda s: s['name']))


def kernel_offsets(manifest, granule=64):
    """Offsets per kernel: its own symbols plus its callees'."""
    by_kernel = collections.defaultdict(list)
    for s in manifest['symbols']:
        by_kernel[s['kernel']].append((s['name'], s['link_address'] % granule))
    offsets = {}
    for kernel, own in by_kernel.items():
        callees = CALLEES.get(kernel)
        extra = ([x for k, xs in by_kernel.items() if callees.fullmatch(k) for x in xs]
                 if callees else [])
        offsets[kernel] = tuple(sorted(own + extra))
    return offsets


def summary_line(manifest, granule=64):
    symbols = {s['kernel']: s['link_address'] for s in manifest['symbols']}
    return ' '.join(f'{k}={symbols[k] % granule}' for k in KERNELS if k in symbols)


def kernels(binary):
    """Kernel instructions, with everything a whole-text shift may change
    removed: addresses, branch targets, PC-relative displacements, and the
    assembler's JCC padding (nops and redundant segment prefixes)."""
    names = '|'.join(re.escape(k) for k in KERNELS if k != 'leaf_0')
    names += r'|pattern_sites_\d+|leaf_\d+'
    dump = subprocess.check_output([os.environ.get('OBJDUMP', 'objdump'), '-d', '--no-show-raw-insn',
                                    binary], text=True)
    # On AArch64 '#' starts an immediate operand and comments start with '//';
    # in x86-64 AT&T syntax '#' only starts a comment.
    arm = re.search(r'file format \S*aarch64', dump[:1000]) is not None
    comment = r'\s+//.*$' if arm else r'\s+(#|//).*$'
    out, inside = [], False
    for line in dump.splitlines():
        header = re.match(r'^[0-9a-f]+ <([^>]+)>:$', line)
        if header:
            inside = re.fullmatch(rf'({names})(\.[^>]*)?', header.group(1)) is not None
            if inside:
                out.append(header.group(1) + ':')
            continue
        if not inside or not re.match(r'^\s*[0-9a-f]+:\s', line):
            continue
        insn = re.sub(r'^\s*[0-9a-f]+:\s*', '', line)
        insn = re.sub(comment, '', insn)                          # objdump comments
        insn = re.sub(r'\b(cs|ds)\s+', '', insn)                  # JCC padding prefixes
        if re.fullmatch(r'(data16\s+)*(nop[wl]?|xchg\s+%ax,%ax)\b.*', insn):
            continue
        insn = re.sub(r'\b[0-9a-f]+ <[^>]+>', 'ADDR', insn)       # branch/adrp targets
        insn = re.sub(r'-?0x[0-9a-f]+\(%rip\)', 'DISP(%rip)', insn)
        if not arm:
            # Non-PIE builds address static data absolutely: a displacement
            # without a base register (call *0x41b3a0(,%rax,8)) or a bare
            # memory operand (mov 0x41b3a0,%eax). Immediates ($0x…) and
            # displacements from a base register stay.
            insn = re.sub(r'(?<![\w$])-?0x[0-9a-f]+(?=\(,|,|$)', 'ABS', insn)
        # objdump pads the mnemonic column only when no prefix precedes it,
        # so stripping a padding prefix leaves different spacing.
        out.append(re.sub(r'\s+', ' ', insn).strip())
    if not out:
        raise SystemExit(f'{binary}: no kernels found')
    return '\n'.join(out) + '\n'


def williams(n):
    """Williams design: every build once in every position, and every build
    directly after every other equally often (n rows for even n, 2n for odd)."""
    first, low, high = [0], 1, n - 1
    while len(first) < n:
        first.append(low)
        low += 1
        if len(first) < n:
            first.append(high)
            high -= 1
    rows = [[(x + r) % n for x in first] for r in range(n)]
    return rows + [row[::-1] for row in rows] if n % 2 else rows


def order(builds, rounds):
    design = williams(builds)
    for r in range(rounds):
        print(' '.join(map(str, design[r % len(design)])))
    if rounds % builds:
        print(f'warning: {rounds} rounds do not give every build every position '
              f'equally often (use a multiple of {builds})', file=sys.stderr)
    elif rounds % len(design):
        print(f'warning: {rounds} rounds balance positions but not which build follows '
              f'which (use a multiple of {len(design)})', file=sys.stderr)


def spread(values):
    values = sorted(values)
    return {'min': values[0], 'max': values[-1], 'n': len(values)}


def load_run(path):
    rows = [json.loads(line) for line in path.open()]
    meta = rows[0]
    variants = {(v['test'], v['variant']): v for v in rows if v['type'] == 'variant'}
    trials = collections.defaultdict(list)
    for t in rows:
        if t['type'] == 'trial':
            trials[t['test'], t['variant']].append(t)
    metrics, measured = {}, {}  # metric -> value, metric -> kernels it measures
    shared = collections.defaultdict(list)  # Tests 7-8 replicas share a ratio label
    for p in rows:
        if p['type'] != 'pair':
            continue
        label = f"T{p['test']} {p['ratio_label']}"
        kernels_ = {variants[p['test'], p[side]]['kernel'] for side in ('a', 'b')}
        if p['slowdown'] is not None:
            shared[f'ratio: {label}'].append(p['slowdown'])
        measured[f'ratio: {label}'] = kernels_
        if p['effective_cost'] is not None and p['cost_status'] == 'resolved':
            metrics[f'cost: {label}'] = p['effective_cost']
            measured[f'cost: {label}'] = kernels_
    for name, values in shared.items():  # one pair, or the median over replicas as reported
        if not values:
            continue
        values.sort()
        n = len(values)
        metrics[name] = values[n // 2] if n % 2 else (values[n // 2 - 1] + values[n // 2]) / 2
    for key, ts in trials.items():
        rep = sorted(ts, key=lambda t: t['time_ms'])[(len(ts) - 1) // 2]
        v = variants[key]
        cycles = (rep.get('counts') or {}).get('cycles')
        if cycles is not None and rep.get('perf_status') == 'ok':
            name = f"cycles/item: T{key[0]} {v['kernel']} {v['label'].strip()}"
            metrics[name] = cycles / v['work']
            measured[name] = {v['kernel']}
    return meta, metrics, measured


def chance_separation(rounds):
    """Probability that two placements without a real difference get disjoint
    ranges: with exchangeable values, 2 of the C(2r, r) orderings of the
    two placements' r values each put one set entirely below the other."""
    return 2 / math.comb(2 * rounds, rounds)


def analyze(directory):
    directory = Path(directory)
    granule_file = directory / 'granule.txt'
    granule = (granule_from(granule_file.read_text().strip(), granule_file)
               if granule_file.exists() else 64)
    unit = GRANULES[granule]
    placements = {}  # pad -> signature (every symbol)
    offsets_by_pad = {}  # pad -> kernel -> line offsets of it and its callees
    measured = {}  # metric -> kernels it measures
    offsets_text = {}  # pad -> summary line
    shifts = {}  # pad -> sum_threshold link address
    values = collections.defaultdict(lambda: collections.defaultdict(dict))  # metric, pad, round
    runs_by_pad = collections.defaultdict(set)
    metas = []
    for path in sorted(directory.glob('round-*-pad-*.jsonl')):
        match = RUN_NAME.fullmatch(path.stem)
        if not match:
            continue
        round_, pad = int(match.group(1)), int(match.group(2))
        runs_by_pad[pad].add(round_)
        manifest = json.loads(path.with_suffix('.code.json').read_text())
        placements.setdefault(pad, signature(manifest, granule))
        offsets_text.setdefault(pad, summary_line(manifest, granule))
        offsets_by_pad.setdefault(pad, kernel_offsets(manifest, granule))
        shifts.setdefault(pad, next(s['link_address'] for s in manifest['symbols']
                                    if s['kernel'] == 'sum_threshold'))
        if placements[pad] != signature(manifest, granule):
            raise SystemExit(f'{path.name}: placement differs from other runs of pad {pad}')
        meta, metrics, run_measured = load_run(path)
        if not meta.get('results_ok'):
            raise SystemExit(f'{path.name}: results_ok is false')
        metas.append(meta)
        for name, kernels_ in run_measured.items():
            if measured.setdefault(name, kernels_) != kernels_:
                raise SystemExit(f'{path.name}: {name} measures other kernels than in other runs')
        for name, value in metrics.items():
            values[name][pad][round_] = value
    if not placements:
        raise SystemExit(f'{directory}: no round-R-pad-P.jsonl runs')
    pads = sorted(placements)
    pairs = [(a, b) for i, a in enumerate(pads) for b in pads[i + 1:]]
    if len({frozenset(rounds) for rounds in runs_by_pad.values()}) != 1:
        raise SystemExit(f'{directory}: the pads were not run in the same rounds')
    rows, incomplete = [], []
    for name, by_pad in sorted(values.items()):
        if any(set(by_pad.get(pad, {})) != runs_by_pad[pad] for pad in pads):
            incomplete.append(name)
            continue
        ranges = {pad: spread(by_pad[pad].values()) for pad in pads}
        mid = {pad: (r['min'] + r['max']) / 2 for pad, r in ranges.items()}
        separated = [(a, b) for a, b in pairs
                     if (ranges[a]['max'] < ranges[b]['min'] or ranges[b]['max'] < ranges[a]['min'])
                     and abs(mid[a] - mid[b]) >= MIN_CHANGE * min(abs(mid[a]), abs(mid[b]))]
        kernels_ = sorted(measured[name])
        if all(k in offsets_by_pad[pad] for k in kernels_ for pad in pads):
            key = {pad: tuple(offsets_by_pad[pad][k] for k in kernels_) for pad in pads}
            basis = kernels_
        else:
            key, basis = placements, None  # kernels outside the manifest: every symbol
        by_key = collections.defaultdict(list)  # pads with equal offsets of the measured kernels
        for pad in pads:
            by_key[key[pad]].append(pad)
        groups = list(by_key.values())
        moved = [(a, b) for a, b in pairs if key[a] != key[b]]
        if any(key[a] == key[b] for a, b in separated):
            verdict = 'same-offset pair separated'
        elif separated and len(separated) == len(moved):
            verdict = f'{unit} offset'
        elif separated:
            verdict = 'partial'
        else:
            verdict = 'none'
        mids = list(mid.values())
        within = max((r['max'] - r['min']) / ((r['max'] + r['min']) / 2)
                     for r in ranges.values() if r['max'] + r['min'])
        between = (max(mids) - min(mids)) / min(mids) if min(mids) else 0.0
        rows.append(dict(metric=name, kernels=basis, groups=groups, ranges=ranges,
                         separated=separated, verdict=verdict,
                         within_fraction=within, between_fraction=between))
    rounds = sorted({int(RUN_NAME.fullmatch(p.stem).group(1))
                     for p in directory.glob('round-*-pad-*.jsonl') if RUN_NAME.fullmatch(p.stem)})
    # The pad header (-include placement-pad-P.h) is the only intended difference.
    flags = {re.sub(r'\s*-include placement-pad-\d+\.h', '', m.get('build_flags') or '')
             for m in metas}
    if len(flags) != 1:
        raise SystemExit(f'{directory}: the runs record different build flags')
    summary = dict(granule=granule, host=metas[0].get('cpu'), compiler=metas[0].get('compiler'),
                   commit=metas[0].get('commit'), build_flags=flags.pop(),
                   rounds=len(rounds), runs=len(metas),
                   placements={str(p): offsets_text[p] for p in pads},
                   signatures={str(p): placements[p] for p in pads},
                   shift_bytes={str(p): shifts[p] - shifts[pads[0]] for p in pads},
                   min_change=MIN_CHANGE, chance_separation=chance_separation(len(rounds)),
                   metrics=rows, incomplete=incomplete)
    (directory / 'analysis.json').write_text(json.dumps(summary, indent=2) + '\n')

    print(f"# Placement A/B: {summary['host']}\n")
    print(f"{summary['runs']} runs, {summary['rounds']} rounds, compiler {summary['compiler']}, "
          f"commit {summary['commit']}.\n")
    print(f"Build flags (besides the pad header): `{summary['build_flags']}`.\n")
    print(f'| Pad (bytes) | Shift (bytes) | Kernel {unit} offsets (link address % {granule}) |\n'
          '| ---: | ---: | --- |')
    for pad in pads:
        print(f"| {pad} | {summary['shift_bytes'][str(pad)]} | {offsets_text[pad]} |")
    for pad in pads:
        same = [p for p in pads if p > pad and placements[p] == placements[pad]]
        if same and all(placements[q] != placements[pad] for q in pads if q < pad):
            print(f'\nPad {pad} and pad(s) {", ".join(map(str, same))} share {unit} offsets at '
                  'other absolute addresses (controls).')
    order = {f'{unit} offset': 0, 'partial': 1, 'same-offset pair separated': 2}
    shown = sorted((r for r in rows if r['verdict'] != 'none'),
                   key=lambda r: (order[r['verdict']], -r['between_fraction']))
    print('\nMetrics with a separated pair of placements (ranges over the rounds disjoint, '
          f'midpoints at least {100 * MIN_CHANGE:.0f}% apart). '
          'Offsets are those of the kernels the metric measures (Test 3: the caller and its '
          'leaves); "Groups" lists the pads that share them. '
          f'"{unit} offset": every pair with different offsets separated and no pair with equal '
          'offsets; "partial": only some pairs with different offsets; "same-offset pair '
          f'separated": absolute address beyond the {unit} offset, or drift.\n')
    header = ' | '.join(f'pad {p}' for p in pads)
    print(f'| Metric | {header} | Groups | Separated pairs | Verdict | Between | Within |\n| --- |'
          + ' ---: |' * len(pads) + ' --- | --- | --- | ---: | ---: |')
    for r in shown:
        cells = ' | '.join(f"{r['ranges'][p]['min']:.3f}–{r['ranges'][p]['max']:.3f}" for p in pads)
        pairs_text = ', '.join(f'{a}/{b}' for a, b in r['separated'])
        groups = ' '.join('{' + ','.join(map(str, g)) + '}' for g in r['groups'])
        if r['kernels'] is None:
            groups += ' (all symbols)'
        print(f"| {r['metric']} | {cells} | {groups} | {pairs_text} | {r['verdict']} | "
              f"{100 * r['between_fraction']:.1f}% | {100 * r['within_fraction']:.1f}% |")
    if not shown:
        print('| (none) |' + ' |' * (len(pads) + 5))
    counts = collections.Counter(r['verdict'] for r in rows)
    print(f"\nOf {len(rows)} metrics: {counts[f'{unit} offset']} {unit} offset, {counts['partial']} "
          f"partial, {counts['same-offset pair separated']} same-offset pair separated, "
          f"{counts['none']} none; {len(incomplete)} incomplete (missing from some run, "
          'no verdict). Between: spread of the placement midpoints over the smallest; '
          'Within: the largest range over its midpoint within one placement. With few rounds a '
          'separated metric is a candidate, not a proof: confirm it with more rounds or on a '
          'second day.')
    chance = summary['chance_separation']
    expected = chance * len(rows) * len(pairs)
    print(f"\nChance: with {summary['rounds']} rounds, two placements without a real difference "
          f'have disjoint ranges with probability {100 * chance:.3g}% (2 of C(2r, r) orderings), '
          f'before the {100 * MIN_CHANGE:.0f}% filter. Over {len(rows)} metrics and {len(pairs)} '
          f'pairs that is about {expected:.1f} chance separations, fewer after the filter; '
          'metrics of one kernel are correlated, so they are not independent tests.')


def main():
    commands = {'signature': 3, 'summary': 3, 'kernels': 3, 'analyze': 3, 'order': 4}
    if len(sys.argv) < 2 or commands.get(sys.argv[1]) != len(sys.argv):
        print(__doc__, file=sys.stderr)
        return 2
    command, argument = sys.argv[1:3]
    if command == 'order':
        order(int(argument), int(sys.argv[3]))
    elif command == 'signature':
        granule = env_granule()
        print(signature(json.loads(Path(argument).read_text()), granule))
    elif command == 'summary':
        granule = env_granule()
        print(summary_line(json.loads(Path(argument).read_text()), granule))
    elif command == 'kernels':
        sys.stdout.write(kernels(argument))
    else:
        analyze(argument)
    return 0


if __name__ == '__main__':
    sys.exit(main())
