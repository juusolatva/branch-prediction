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


def directory_granule(directory):
    """The granule placement-ab.sh recorded; older archives have none."""
    path = directory / 'granule.txt'
    return granule_from(path.read_text().strip(), path) if path.exists() else 64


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


def normalized(line, arm):
    """An objdump line's instruction without what a whole-text shift may
    change, or None for padding and lines that are no instruction."""
    if not re.match(r'^\s*[0-9a-f]+:\s', line):
        return None
    # On AArch64 '#' starts an immediate operand and comments start with '//';
    # in x86-64 AT&T syntax '#' only starts a comment.
    comment = r'\s+//.*$' if arm else r'\s+(#|//).*$'
    insn = re.sub(r'^\s*[0-9a-f]+:\s*', '', line)
    insn = re.sub(comment, '', insn)                          # objdump comments
    insn = re.sub(r'\b(cs|ds)\s+', '', insn)                  # JCC padding prefixes
    if re.fullmatch(r'(data16\s+)*(nop[wl]?|xchg\s+%ax,%ax)\b.*', insn):
        return None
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
    return re.sub(r'\s+', ' ', insn).strip()


def kernels(binary):
    """Kernel instructions, with everything a whole-text shift may change
    removed: addresses, branch targets, PC-relative displacements, and the
    assembler's JCC padding (nops and redundant segment prefixes)."""
    names = '|'.join(re.escape(k) for k in KERNELS if k != 'leaf_0')
    names += r'|pattern_sites_\d+|leaf_\d+'
    wanted = re.compile(rf'({names})(\.[^>]*)?')
    dump = subprocess.check_output([os.environ.get('OBJDUMP', 'objdump'), '-d', '--no-show-raw-insn',
                                    binary], text=True)
    arm = re.search(r'file format \S*aarch64', dump[:1000]) is not None
    # Text before the first "<symbol>:" line, then each symbol and its lines.
    _, *parts = re.split(r'^[0-9a-f]+ <([^>]+)>:$', dump, flags=re.M)
    out = []
    for name, body in zip(parts[::2], parts[1::2]):
        if wanted.fullmatch(name):
            out.append(f'{name}:')
            out.extend(filter(None, (normalized(line, arm) for line in body.splitlines())))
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


def of_type(rows, kind):
    return [r for r in rows if r['type'] == kind]


def by_variant(trials):
    """The trials of each (test, variant)."""
    groups = collections.defaultdict(list)
    for t in trials:
        groups[t['test'], t['variant']].append(t)
    return groups


def median(values):
    values = sorted(values)
    n = len(values)
    return values[n // 2] if n % 2 else (values[n // 2 - 1] + values[n // 2]) / 2


class Run:
    """One export's metrics: their values, and the kernels each measures."""

    def __init__(self, path):
        rows = [json.loads(line) for line in path.open()]
        self.meta = rows[0]
        self.values = {}    # metric -> value; one without a value is missing
        self.measured = {}  # metric -> kernels it measures
        self.variants = {(v['test'], v['variant']): v for v in of_type(rows, 'variant')}
        self.add_pairs(of_type(rows, 'pair'))
        for key, trials in by_variant(of_type(rows, 'trial')).items():
            self.add_cycles(key, trials)

    def add_pairs(self, pairs):
        shared = collections.defaultdict(list)  # Tests 7-8 replicas share a ratio label
        for p in pairs:
            label = f"T{p['test']} {p['ratio_label']}"
            kernels_ = {self.variants[p['test'], p[side]]['kernel'] for side in ('a', 'b')}
            self.measured[f'ratio: {label}'] = kernels_
            if p['slowdown'] is not None:
                shared[f'ratio: {label}'].append(p['slowdown'])
            if p['effective_cost'] is not None and p['cost_status'] == 'resolved':
                self.values[f'cost: {label}'] = p['effective_cost']
                self.measured[f'cost: {label}'] = kernels_
        for name, values in shared.items():  # one pair, or the median over replicas as reported
            self.values[name] = median(values)

    def add_cycles(self, key, trials):
        """Cycles per item of a variant's representative (median) trial."""
        rep = sorted(trials, key=lambda t: t['time_ms'])[(len(trials) - 1) // 2]
        cycles = (rep.get('counts') or {}).get('cycles')
        if cycles is None or rep.get('perf_status') != 'ok':
            return
        v = self.variants[key]
        name = f"cycles/item: T{key[0]} {v['kernel']} {v['label'].strip()}"
        self.values[name] = cycles / v['work']
        self.measured[name] = {v['kernel']}


def chance_separation(rounds):
    """Probability that two placements without a real difference get disjoint
    ranges: with exchangeable values, 2 of the C(2r, r) orderings of the
    two placements' r values each put one set entirely below the other."""
    return 2 / math.comb(2 * rounds, rounds)


class Placement:
    """Where one pad's builds put the kernels."""

    def __init__(self, manifest, granule):
        self.signature = signature(manifest, granule)   # every symbol
        self.offsets = kernel_offsets(manifest, granule)
        self.text = summary_line(manifest, granule)
        self.address = next(s['link_address'] for s in manifest['symbols']
                            if s['kernel'] == 'sum_threshold')


class Experiment:
    """All runs of a placement A/B directory."""

    def __init__(self, directory):
        self.directory = directory
        self.granule = directory_granule(directory)
        self.unit = GRANULES[self.granule]
        self.placements = {}  # pad -> Placement
        self.measured = {}    # metric -> kernels it measures
        self.values = collections.defaultdict(lambda: collections.defaultdict(dict))  # metric, pad, round
        self.rounds = collections.defaultdict(set)  # pad -> rounds
        self.metas = []
        self.add_runs()
        self.pads = sorted(self.placements)
        self.pairs = [(a, b) for i, a in enumerate(self.pads) for b in self.pads[i + 1:]]

    def add_runs(self):
        for path in sorted(self.directory.glob('round-*-pad-*.jsonl')):
            match = RUN_NAME.fullmatch(path.stem)
            if match:
                self.add_run(path, int(match.group(1)), int(match.group(2)))
        if not self.placements:
            raise SystemExit(f'{self.directory}: no round-R-pad-P.jsonl runs')
        if len({frozenset(rounds) for rounds in self.rounds.values()}) != 1:
            raise SystemExit(f'{self.directory}: the pads were not run in the same rounds')

    def add_run(self, path, round_, pad):
        self.rounds[pad].add(round_)
        placement = Placement(json.loads(path.with_suffix('.code.json').read_text()), self.granule)
        if self.placements.setdefault(pad, placement).signature != placement.signature:
            raise SystemExit(f'{path.name}: placement differs from other runs of pad {pad}')
        run = Run(path)
        if not run.meta.get('results_ok'):
            raise SystemExit(f'{path.name}: results_ok is false')
        self.metas.append(run.meta)
        self.add_measured(path, run)
        for name, value in run.values.items():
            self.values[name][pad][round_] = value

    def add_measured(self, path, run):
        """A metric must measure the same kernels in every run."""
        for name, kernels_ in run.measured.items():
            if self.measured.setdefault(name, kernels_) != kernels_:
                raise SystemExit(f'{path.name}: {name} measures other kernels than in other runs')

    def complete(self, name):
        """Whether the metric has a value from every round of every pad."""
        return all(set(self.values[name].get(pad, {})) == self.rounds[pad] for pad in self.pads)

    def build_flags(self):
        """The one set of flags all runs were built with, besides the pad
        header (-include placement-pad-P.h), the only intended difference."""
        flags = {re.sub(r'\s*-include placement-pad-\d+\.h', '', m.get('build_flags') or '')
                 for m in self.metas}
        if len(flags) != 1:
            raise SystemExit(f'{self.directory}: the runs record different build flags')
        return flags.pop()

    def offset_keys(self, kernels_):
        """Per pad, what two pads must share to place these kernels alike,
        and the kernels that decide it: None (every symbol) when one is not in
        the manifest."""
        if all(k in p.offsets for k in kernels_ for p in self.placements.values()):
            return {pad: tuple(p.offsets[k] for k in kernels_)
                    for pad, p in self.placements.items()}, kernels_
        return {pad: p.signature for pad, p in self.placements.items()}, None


def midpoint(r):
    return (r['min'] + r['max']) / 2


def is_separated(a, b):
    """Whether two ranges are disjoint and at least MIN_CHANGE apart."""
    if a['max'] >= b['min'] and b['max'] >= a['min']:
        return False
    return abs(midpoint(a) - midpoint(b)) >= MIN_CHANGE * min(abs(midpoint(a)), abs(midpoint(b)))


def verdict_of(separated, pairs, key, unit):
    """What the separated pairs of pads have in common; key gives each pad's
    offsets."""
    if any(key[a] == key[b] for a, b in separated):
        return 'same-offset pair separated'
    if not separated:
        return 'none'
    moved = [(a, b) for a, b in pairs if key[a] != key[b]]
    return f'{unit} offset' if len(separated) == len(moved) else 'partial'


def pads_by_key(key):
    """The pads that share each key, in pad order."""
    groups = collections.defaultdict(list)
    for pad in sorted(key):
        groups[key[pad]].append(pad)
    return list(groups.values())


def spread_within(ranges):
    """The largest range over its midpoint."""
    return max((r['max'] - r['min']) / midpoint(r) for r in ranges if r['max'] + r['min'])


def spread_between(ranges):
    """The spread of the midpoints over the smallest."""
    mids = [midpoint(r) for r in ranges]
    return (max(mids) - min(mids)) / min(mids) if min(mids) else 0.0


def compare(experiment, name):
    """One metric's ranges over the rounds and its verdict."""
    ranges = {pad: spread(experiment.values[name][pad].values()) for pad in experiment.pads}
    separated = [(a, b) for a, b in experiment.pairs if is_separated(ranges[a], ranges[b])]
    key, basis = experiment.offset_keys(sorted(experiment.measured[name]))
    return dict(metric=name, kernels=basis, groups=pads_by_key(key), ranges=ranges,
                separated=separated,
                verdict=verdict_of(separated, experiment.pairs, key, experiment.unit),
                within_fraction=spread_within(ranges.values()),
                between_fraction=spread_between(ranges.values()))


def summarize(experiment):
    """analysis.json's contents."""
    names = sorted(experiment.values)
    rows = [compare(experiment, name) for name in names if experiment.complete(name)]
    meta, pads, placements = experiment.metas[0], experiment.pads, experiment.placements
    rounds = len(experiment.rounds[pads[0]])
    return dict(granule=experiment.granule, host=meta.get('cpu'), compiler=meta.get('compiler'),
                commit=meta.get('commit'), build_flags=experiment.build_flags(),
                rounds=rounds, runs=len(experiment.metas),
                placements={str(p): placements[p].text for p in pads},
                signatures={str(p): placements[p].signature for p in pads},
                shift_bytes={str(p): placements[p].address - placements[pads[0]].address
                             for p in pads},
                min_change=MIN_CHANGE, chance_separation=chance_separation(rounds),
                metrics=rows, incomplete=[name for name in names if not experiment.complete(name)])


def print_placements(experiment, summary):
    unit, placements = experiment.unit, summary['placements']
    print(f"# Placement A/B: {summary['host']}\n")
    print(f"{summary['runs']} runs, {summary['rounds']} rounds, compiler {summary['compiler']}, "
          f"commit {summary['commit']}.\n")
    print(f"Build flags (besides the pad header): `{summary['build_flags']}`.\n")
    print(f'| Pad (bytes) | Shift (bytes) | Kernel {unit} offsets (link address % {experiment.granule}) |\n'
          '| ---: | ---: | --- |')
    for pad, text in placements.items():
        print(f"| {pad} | {summary['shift_bytes'][pad]} | {text} |")
    controls = collections.defaultdict(list)
    for pad, sig in summary['signatures'].items():
        controls[sig].append(pad)
    for pad, *same in controls.values():
        if same:
            print(f'\nPad {pad} and pad(s) {", ".join(same)} share {unit} offsets at '
                  'other absolute addresses (controls).')


def print_metric(row):
    cells = ' | '.join(f"{r['min']:.3f}–{r['max']:.3f}" for r in row['ranges'].values())
    pairs_text = ', '.join(f'{a}/{b}' for a, b in row['separated'])
    groups = ' '.join('{' + ','.join(map(str, g)) + '}' for g in row['groups'])
    if row['kernels'] is None:
        groups += ' (all symbols)'
    print(f"| {row['metric']} | {cells} | {groups} | {pairs_text} | {row['verdict']} | "
          f"{100 * row['between_fraction']:.1f}% | {100 * row['within_fraction']:.1f}% |")


def print_separated(experiment, summary):
    """The table of metrics with a separated pair, strongest verdict first."""
    unit, pads = experiment.unit, experiment.pads
    rank = {f'{unit} offset': 0, 'partial': 1, 'same-offset pair separated': 2}
    shown = sorted((r for r in summary['metrics'] if r['verdict'] != 'none'),
                   key=lambda r: (rank[r['verdict']], -r['between_fraction']))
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
    for row in shown:
        print_metric(row)
    if not shown:
        print('| (none) |' + ' |' * (len(pads) + 5))


def print_totals(experiment, summary):
    unit, rows = experiment.unit, summary['metrics']
    counts = collections.Counter(r['verdict'] for r in rows)
    print(f"\nOf {len(rows)} metrics: {counts[f'{unit} offset']} {unit} offset, {counts['partial']} "
          f"partial, {counts['same-offset pair separated']} same-offset pair separated, "
          f"{counts['none']} none; {len(summary['incomplete'])} incomplete (missing from some run, "
          'no verdict). Between: spread of the placement midpoints over the smallest; '
          'Within: the largest range over its midpoint within one placement. With few rounds a '
          'separated metric is a candidate, not a proof: confirm it with more rounds or on a '
          'second day.')
    chance, pairs = summary['chance_separation'], experiment.pairs
    expected = chance * len(rows) * len(pairs)
    print(f"\nChance: with {summary['rounds']} rounds, two placements without a real difference "
          f'have disjoint ranges with probability {100 * chance:.3g}% (2 of C(2r, r) orderings), '
          f'before the {100 * MIN_CHANGE:.0f}% filter. Over {len(rows)} metrics and {len(pairs)} '
          f'pairs that is about {expected:.1f} chance separations, fewer after the filter; '
          'metrics of one kernel are correlated, so they are not independent tests.')


def analyze(directory):
    experiment = Experiment(Path(directory))
    summary = summarize(experiment)
    (experiment.directory / 'analysis.json').write_text(json.dumps(summary, indent=2) + '\n')
    print_placements(experiment, summary)
    print_separated(experiment, summary)
    print_totals(experiment, summary)


def load_manifest(path):
    return json.loads(Path(path).read_text())


# Command -> its arguments' count and what it does with them.
COMMANDS = {
    'signature': (1, lambda path: print(signature(load_manifest(path), env_granule()))),
    'summary': (1, lambda path: print(summary_line(load_manifest(path), env_granule()))),
    'kernels': (1, lambda path: sys.stdout.write(kernels(path))),
    'order': (2, lambda builds, rounds: order(int(builds), int(rounds))),
    'analyze': (1, analyze),
}


def main():
    command, *arguments = sys.argv[1:] or ['']
    count, run = COMMANDS.get(command, (None, None))
    if len(arguments) != count:
        print(__doc__, file=sys.stderr)
        return 2
    run(*arguments)
    return 0


if __name__ == '__main__':
    sys.exit(main())
