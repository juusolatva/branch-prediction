# branch-prediction

[![CI](https://github.com/juusolatva/branch-prediction/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/juusolatva/branch-prediction/actions/workflows/ci.yml)
[![Quality Gate Status](https://sonarcloud.io/api/project_badges/measure?project=juusolatva_branch-bench-private&metric=alert_status)](https://sonarcloud.io/summary/new_code?id=juusolatva_branch-bench-private)
[![CodeScene Average Code Health](https://codescene.io/projects/88702/status-badges/average-code-health)](https://codescene.io/projects/88702)
[![Coverage](https://sonarcloud.io/api/project_badges/measure?project=juusolatva_branch-bench-private&metric=coverage)](https://sonarcloud.io/summary/new_code?id=juusolatva_branch-bench-private)

A more advanced benchmark for testing out gains from branch prediction or conversely losses from mispredictions.

## Repository history and development

This repository continues the development of [branch-bench](https://github.com/juusolatva/branch-bench) (previously named `branch_bench`), which remains at version **1.0.0** as a complete and simpler benchmark. It was created from `branch-bench` and developed privately as `branch-bench-private` before it was renamed `branch-prediction` and made public. The code and documentation here describe development beyond `branch-bench` 1.0.0; benchmark revision numbers identify measurement protocols separately from release versions.

Serena has been removed from this repository because its token usage outweighed its benefits. Agent guidance is maintained in [AGENTS.md](AGENTS.md); development does not require Serena or its memories.

## The tests

1. **Threshold Sum** sums the bytes above 128 in a sorted and a shuffled copy of the same random array, and prints how many bytes per pass are above 128 (about half).
2. **Bias and Ordering** counts the ones in 0/1 arrays with 1/16, 1/4, 1/2, 3/4 or 15/16 ones. Each bias has exactly the same number of ones in three orders, a repeating word (e.g. `1000`), all ones first, and shuffled, plus all-0 and all-1 controls: 17 rows.
3. **Indirect Dispatch** calls functions through a pointer table from one call site, for 1, 2, 4, … 64 targets, each in a repeating cycle (`i % T`) and in the same calls shuffled.
4. **Branch vs Branchless** computes Test 1's sum with Test 1's conditional-jump kernel and with an arithmetic mask, on a sorted and a shuffled copy of one random array, and compares branchless with branch for each order directly.
5. **Pattern Learnability Matrix** (opt-in) runs N = 1, 4, 16, 64, 256 or 512 conditional branches per block, each repeating its own random L-bit word, after a fixed number of training periods, and shows misses and cycles per data branch as N × L tables. Constant, alternating, de Bruijn and balanced-random patterns are controls.
6. **Loop Exits** (opt-in) runs one counted inner loop for profile-selected trip counts C (up to 512 in `research`), always on the same branch, and shows cycles per inner iteration and misses per completed loop.
7. **Branch Throughput** (opt-in) runs generated machine code: N sites of one kind (unconditional jump, conditional taken, conditional not taken, or a nop-fill control without branches) at spacing S and placement P, and shows cycles per site and sites per cycle. It runs on x86-64 and AArch64 Linux; elsewhere it skips.
8. **Taken-Branch Working Set** (opt-in) runs generated chains of N direct jumps (16 up to 32768) at spacing S, visited in order or in a seeded random order that still visits every jump once per pass, and shows cycles per jump as the chain grows. Same platforms as Test 7.

A run without `-t` runs Tests 1–4. It takes longer than before revision 3 (Test 2 measures 17 rows instead of 2): about 30 s instead of 10 s at the defaults on an i5-8350U laptop. Tests 5–8 run only when selected with `-t` or `--hard` (all eight tests); their grids come from `--profile` (see [Profiles](#profiles)). Results are comparable only within one benchmark revision; RESULTS.md holds revision 1 (see [Seeds and revisions](#seeds-and-revisions)).

## Notes

Use `./run.sh`, a [prebuilt binary](#prebuilt-binaries), or build with `gcc -std=c99 -O2 -fno-tree-vectorize -fno-if-conversion -o branch_bench branch_bench.c`, adding `-Wa,-mbranches-within-32B-boundaries,-malign-branch=jcc+fused+jmp+call+ret+indirect` on x86-64 as `./run.sh` does. `branch_bench.c` includes the rest of the source from `src/`, so it is the only file to compile. Keep these flags and the optimization level consistent when comparing runs within a benchmark revision. The x86-64 assembler flags keep jumps, calls and returns in the kernels off 32-byte boundaries, which Intel's JCC-erratum fix slows on Skylake-derived CPUs. `./run.sh` builds and then runs the benchmark with any options you give it (e.g. `./run.sh -n 5 -o report.md`); after that, `./branch_bench` runs it directly.

GCC is the reference compiler. The optimization flags prevent SIMD rewriting and conditional-move conversion in the C kernels; on x86-64 and AArch64 the branch kernels of Tests 1, 2 and 4–6 are assembly and retain their branches independently of those flags. Clang builds with `clang -std=c99 -O2 -fno-vectorize -fno-slp-vectorize -o branch_bench branch_bench.c` and retains the assembly kernels' branches, but has no equivalent of *-fno-if-conversion*. Other architectures, or builds with `-DBRANCH_BENCH_C_KERNELS`, use C kernels whose branches depend on the compiler, and Test 5 then measures only its N = 1 cells. The banner and report say which backend ran (`Kernels:`). Test 7's sites are generated at run time, so they do not depend on the compiler at all (see [Test 7's layouts](#layouts-of-tests-7-and-8)). See [AGENTS.md](AGENTS.md).

The benchmark builds on Linux with GCC; on Windows, use WSL2. Other POSIX systems build with GCC too but show times only. On macOS `gcc` is Clang, so install GCC (e.g. from Homebrew) and build with the command above using its versioned `gcc-<N>` (`./run.sh` calls plain `gcc`), without the `-Wa,...` flags: they need the GNU assembler (binutils 2.34 or later), which macOS does not use.

Branch, miss and cycle counts need Linux hardware performance counters, which require `/proc/sys/kernel/perf_event_paranoid` to be 2 or lower. Check it with `cat /proc/sys/kernel/perf_event_paranoid`; distributions such as Debian and Ubuntu default to a higher value, and `sudo sysctl kernel.perf_event_paranoid=2` lowers it until the next reboot. Without counters, and in most VMs and containers, only times are shown: a VM has counters only if its hypervisor provides a virtual PMU (WSL2 can). A counter that cannot be opened is left out of the console output and shows as – in the report. If the kernel time-shares the counters with other users, a note says the counts are scaled estimates.

If a trial's counter read fails or its group never gets scheduled, that
trial still reports its wall-clock time. Its hardware counts show as –
in the report and are excluded from the effective cost per miss and the cycle rate.

## Prebuilt binaries

The release workflow builds static Linux binaries for x86-64 and arm64 (aarch64), using the newest GCC release and the flags above. When published, they are available from this repository's [releases](https://github.com/juusolatva/branch-prediction/releases). `branch-bench`'s 1.0.0 release is the older, simpler benchmark. Build from this checkout with `./run.sh` to run the current development code.

Being static, the binaries run on any Linux of that architecture, including musl systems such as OpenWrt. The banner shows the compiler, flags and release tag. Each comes in a `.tar.gz` archive with this README, the license and the notices for the libraries linked into it. Download the archive for your machine (`uname -m`) and its `.sha256` file, set `tag` to that release, then:

```sh
tag=vX.Y.Z
name=branch_bench-$tag-linux-$(uname -m)
sha256sum -c "$name.tar.gz.sha256" && tar -xzf "$name.tar.gz" &&
  "./$name/branch_bench" -n 5 -o report.md
```

`gh attestation verify <file> --repo juusolatva/branch-prediction` checks that an archive, or the binary in it, was built by this repository's release workflow.

## Saving results

Console output is meant to be read as it scrolls by. To get a clean,
table-formatted Markdown report instead use `-o`/`--output`:

```sh
./branch_bench -o report.md
```

This writes the report file in addition to the normal
console output. An existing file is overwritten, and a new one is
readable only by you. The program exits with status 1 on errors,
including an invalid option or a kernel result that differs from the
reference computed without the kernel (Tests 1–8 check every measured trial's
result, including all comparisons contributing to a pooled row). A mismatch
also ends the console output and report with an ERROR line, so its numbers
are not mistaken for valid ones.

The report heading shows the CPU's maximum (turbo/boost) clock where
Linux reports it. Where it does not (WSL2, most VMs), the heading is the
model name as is, which on Intel CPUs may end in the base clock
(e.g. `@ 2.90GHz`). The CPU rarely holds its maximum clock under sustained load,
so the report also ends with the **effective user-cycle rate during
measurements**: user-mode cycles divided by wall time over all measured
trials with valid cycle counts, excluding training. It is close to the
clock the results were actually produced at,
and often explains why timings differ between runs on the same machine.
Time spent in the kernel or preempted lowers it, so it is not the core's
instantaneous clock.

## Machine-readable export

`--json <file>` writes every measured trial and every summary as JSON
Lines (one JSON object per line, schema 2), next to the console output
and any `-o` report. The two must be different files; naming the same
file (also via a hard link or `./`) is an error, and neither file is
emptied until both have opened:

```sh
./branch_bench -n 5 -o report.md --json run.jsonl
```

| `type` | One record per | Main fields |
|---|---|---|
| `meta` (first line) | run | `schema` 2, `revision`, `profile`, `results_ok` (false when a kernel result differed from its reference), CPU, microcode, arch, kernel, compiler, `kernel_backend` (`asm-x86_64`, `asm-aarch64` or `c`, for the data-branch kernels; each `kernel` record has its own `backend`), build flags, commit, `alignment_policy`, `seed` and `test_seeds`, size/reps/trials, `training_runs` (the untimed runs before each trial of Tests 1–4 and 6–8; Test 5 trains by exposure instead), `schedule` (`AB/BA`), `affinity`, `hypervisor`, `smt_siblings`, `governor`, `max_ghz`, `effective_user_cycle_ghz`, `profile_revision` (4 since revision 8), `replica_spread_limit` and `replica_range_limit` (Tests 7–8's replica-dependence thresholds, since revision 8), and per counter its event type, config and `semantics` (`retired`, `speculative`, `cycles`, `unknown`) |
| `test` | selected test | `test` number, `id` (`threshold-sum`, `bias-ordering`, `indirect-dispatch`, `branch-vs-branchless`, `pattern-matrix`, `loop-exits`, `branch-throughput`, `taken-working-set`), `revision` and `title`; the id says which test a number means, since Test 6 meant Correlation Distance up to revision 3 |
| `kernel` | kernel | `id`, `revision`, `backend` (`asm-…` or `c`; the `layout_chain` of Tests 7 and 8: `generated-x86_64`, `generated-aarch64` or `none`), `entry` (always `null`), unit, declared `data_branches`, `indirect_calls`, `inner_loop_branches`, `taken_when` (`"false"`: the asm data branch jumps, skipping the update, when its condition is false; `null` for C kernels), tests |
| `variant` | report row or skipped Test 5 cell or Test 7/8 layout | `test`, `variant` (row index), `label`, `kernel`, `work` and `unit` per trial; its input, recorded before measuring: `pass_items` (items per pass), `cond_true` (items per pass whose source condition holds) and `input_hash` (FNV-1a of the input buffer), each `null` where the test does not record it; `params`, the test's own parameters (Test 5: `N`, `L`, `blocks`, `passes`, `exposure`, `family`, `group`, `data_bytes`, `skipped`, `reason`, and, for measured cells, `ones`, `distinct`, `short_period`; Test 6: `C`, `loops`, `iters`, `body`; Test 7: `kind`, `N`, `spacing`, `placement`, `traversals`, `replica` and `mapping_order` (since revision 8: the mapping's index and its position in the replica-major mapping sequence), `skipped`, `reason` and, where emitted, `code_bytes`, `site_bytes`, `executed_padding` (bytes per traversal), `generated_branches` (per call), `cross32_sites`, `cross32_other`, `cross64_sites`, `code_hash`, `entry`; Test 8: `N`, `spacing`, `order` (0 sequential, 1 permuted), `traversals`, `replica`, `mapping_order`, `skipped`, `reason` and, for measured layouts, `code_bytes`, `mapped_bytes`, `page_size`, `generated_branches`, `jump_bytes` (summed jump distances along the route), `page_changes_4k` (route jumps whose source and target lie in different 4 KiB pages), `entry`; Test 8 records its generated bytes as its input, so `pass_items` is the code size and `input_hash` the code's FNV-1a), else `null` |
| `trial` | measured trial | `test`, `variant`, `pair`, run-wide `seq`, `trial`, `train_runs` (`null` in Test 5, which trains by exposure), `exposure_before` (Test 5: the kernel's executions per site before this trial's timed call, training included; else `null`), `time_ms`, `result` (the kernel's checksum), `perf_status`, `enabled_ns`/`running_ns`, `counts` (scaled) and `raw_counts` |
| `pair` | compared pair | `a`/`b` variants, `pairs`, `valid`, summed times, `slowdown`, signed `delta` per counter, `effective_cost` and `cost_status` (`resolved`, `inconclusive`, `unavailable`), `ratio_label` (the printed ratio line's label; since revision 8 the replica pairs of one Tests 7–8 geometry share it, and the line gives their median) and `cost_shown` (the cost line was printed) |

Counters print as exact integers; a value that does not exist (a counter
that is not open, a trial whose read failed, a ratio without data) is
`null`, never 0. `.github/scripts/check_export.py run.jsonl --report
report.md` rebuilds every pair summary from the trials and checks the
report's medians, ranges, counter columns, ratios, cost lines, Test 5's
matrices and exposure records, Test 6's loop-exit curve and the curve
tables of Tests 7 and 8 against them, checks that no pair hides a ratio or
cost line its test prints, and re-emits every Test 7 and 8
layout (Test 8's routes rebuilt from the seed). For revision 8 it also
checks the replicas: one geometry's replicas share their bytes, route and
page offset at distinct entries, mappings are replica-major, pairs are
measured replica by replica in alternating order, and the ratio lines and
curve summaries follow from the replicas' median trials. Seeds and counts are 64-bit integers, which exceed the 2⁵³ that
JavaScript numbers (and `jq`) hold exactly; read them with a parser that
keeps integers, such as Python's `json`.

Test 5's `family` is numeric: 0 = random word, 1 = constant 0,
2 = alternating, 3 = de Bruijn, 4 = balanced reference. Its skip `reason`
is 0 for measured cells, 1 for exceeding the point budget, or 2 for
an unavailable kernel backend. Skipped cells have no trials or input,
`kernel: null` and `work: 0`; their variants follow the measured rows.

Test 7's `kind` is numeric too: 0 = jump, 1 = taken, 2 = not-taken,
3 = fill. `cross32_sites` counts site instructions that cross or end on
a 32-byte boundary (the JCC-erratum condition), `cross64_sites` those that
cross a 64-byte line, and `cross32_other` the guard, closure (the fused
`dec` + `je` span on x86) and return branches that cross or end on a
32-byte boundary. `generated_branches` is the layout's own branch total per
call ((N + 2) × T + 2, or 2 × T + 2 for fill), without the call into it;
measured branch counts exceed it by a small constant for the harness.
Skipped layouts follow the measured rows, as in Test 5.

## Repeated measurements

The default trial count is 1. For steadier numbers use
`-n`/`--trials`:

```sh
./branch_bench -n 5 -o report.md
```

Each variant is then measured 5 times per comparison (or 5 times on its
own for an unpaired row). A row that participates in two comparisons—the
shuffled rows of Test 2 and the branch rows of Test 4—pools both sets of
trials. The trial with the median time (the lower middle for an even
count) is reported, together with the fastest–slowest range at `-n > 1`,
so you can see how noisy the run was. Help, the banner and the report header
describe this per-comparison count and Test 5’s preparation exception.

Every measured trial, also with the default `-n 1`, follows one untimed
training run of the same variant (Test 5 instead trains a fixed number of
complete periods of every branch; see [Profiles](#profiles)), so the predictor has seen that
variant's pattern just before it is timed. This does not reset predictor
state left by other variants; it gives each trial the same immediate
training for that variant. Test 5 records cumulative exposure separately.
For Tests 1–4 and 6–8, training roughly doubles the kernel execution time;
Test 5's training cost depends on its cell and profile.
The two variants of a comparison (e.g. sorted and shuffled)
are measured in alternating order, AB, BA, AB, ..., so slow drift such as
clock changes affects both alike, and each **Slowdown** is the summed
time of one variant's trials over the other's.

## Choosing tests and sizes

```sh
./branch_bench -t 3                 # run only Test 3 (repeat -t for more)
./branch_bench --size 1M --reps 8   # smaller, quicker run (e.g. small boards)
./branch_bench -t 5                 # opt-in Test 5 (pattern learnability matrix)
./branch_bench -t 6                 # opt-in Test 6 (loop exits)
./branch_bench -t 7                 # opt-in Test 7 (branch throughput)
./branch_bench -t 8                 # opt-in Test 8 (taken-branch working set)
./branch_bench --hard               # all eight tests
./branch_bench -t 5 --profile quick # a small Test 5 grid
```

Selected tests run in numeric order. `--hard` runs all eight even when
combined with `-t`.

Test 2 needs a `--size` that is a multiple of 16 (whole periods of
every bias pattern) and Test 3 a multiple of 64 (equal calls to every
target). At any other size such a test prints a skip note and the other
selected tests still run.

`--size` sets the elements per array of Tests 1, 2 and 4 (and the calls
per trial for Test 3); case-insensitive `K`/`M` suffixes mean powers of
1024. `--reps` sets the passes per trial for Tests 1, 2 and 4; Test 3
always makes `--size` calls. Neither option changes Tests 5–8, whose
sizes come from `--profile`. The defaults (`--size 4M --reps 64`)
match the sizes in [RESULTS.md](RESULTS.md), but those historical
revision 1 results are not directly comparable with revision 8.
`--cpu <N>` pins the whole run to CPU N before the counters open, which
keeps the scheduler from moving it between cores (e.g. P- and E-cores).
If the CPU cannot be used, a warning says so, the banner and report say
the pin failed, and the run continues unpinned.

Run `./branch_bench --help` for all options.

## Profiles

`--profile quick|standard|research` (default `standard`) picks what
Tests 5–8 measure; Tests 1–4 ignore it. Every expanded value is in
the export (`params`), and the banner and report name the profile.

| Profile | Test 5 cells (N × L, blocks per pass) | Test 5 training | Test 6 counts C |
|---|---|---|---|
| `quick` | {1, 4, 16, 64} × {8, 32} over 256 blocks; {256, 512} × {16} over 96 | 8 periods | 1, 2, 4, 16, 64, 256 (2¹⁸ inner iterations per row) |
| `standard` | {1, 4, 16, 64} × {8, 16, 32, 64, 128, 256} over 256 blocks; {256, 512} × {16, 32, 48} over 96 | 512 periods | 1–4, 8, 16, 32, 34, 35, 36, 40, 44, 48, 64, 74, 75, 92, 94, 96, 256 (2²⁴ per row) |
| `research` | {1, 4, 16, 64} × {8, 12, 16, 24, 32, 48, 64, 96, 128, 192, 256} over 768 blocks; {256, 512} × {16, 32, 48} over 96; {1} × {512, 1024, 4096, 16384, 65536} over 65536 | 8, 64 and 512 periods, each a separate table | every C from 1 to 160, then 192, 256, 384, 512, plus a second loop body at the standard counts (2²⁴ per row) |

The standard values were fixed from pilot runs (see [Profile choices](#profile-choices)). Test 5's controls (constant 0,
alternating, de Bruijn periods 32–2048 (only 32 and 2048 in `quick`), and a balanced random reference
of 65536 outcomes) run at N = 1 over 65536 blocks in every profile.
Controls use the profile's final exposure (8 periods in `quick`, 512 in
`standard` and `research`) and share one pass count: 64 passes, or 2²²
data-branch executions per trial, in every profile.

In Test 5, the blocks per pass are a multiple of every L in a group, so
a given N has the same data footprint (N × blocks bytes) at every period,
and every branch trains for exactly the profile's number of complete
periods before each trial. Each measured row runs at least 64 complete
periods per branch and 2²² data-branch executions (2¹⁶ in `quick`).
A cell whose training and measurement would exceed the profile's
execution budget (2²⁴ data-branch executions in `quick`, 2²⁷ in
`standard`, 2²⁸ in `research`, per trial including its training) is
skipped with a note, never shrunk; builds without the
assembly kernels skip every N > 1 cell.

Test 6 uses `loops = budget / C` with integer division, so a row's actual
inner iterations (`C × loops`) can be slightly below the table's budget.

Test 7 measures every kind (jump, taken, not-taken, fill) at every
combination of the profile's site counts N, spacings S and placements P,
with T = budget / N traversals, so every row executes the same number of
sites. Every layout (geometry) is mapped R times, and each mapping
(replica) is its own row:

| Profile | N | S (bytes) | P (bytes) | Site executions per row | Layouts | R | Rows |
|---|---|---|---|---|---:|---:|---:|
| `quick` | 64 | 8, 64 | 0 | 2¹⁸ | 8 | 2 | 16 |
| `standard` | 64, 1024 | 8, 16, 32, 64 | 0, 28 | 2²⁴ | 64 | 4 | 256 |
| `research` | 16, 64, 256, 1024, 4096 | 8, 16, 32, 64 | 0, 4, 28, 60 | 2²⁴ | 320 | 4 | 1280 |

Test 8 measures both orders at every combination of its N and S, all at
P = 0, with T = budget / N traversals, and the same replicas:

| Profile | N | S (bytes) | Jump executions per row | Layouts | R | Rows |
|---|---|---|---|---:|---:|---:|
| `quick` | 16, 256, 4096 | 8, 64 | 2¹⁸ | 12 | 2 | 24 |
| `standard` | 16, 64, 256, 1024, 2048, 4096, 8192, 16384, 32768 | 8, 16, 64 | 2²⁴ | 54 | 4 | 216 |
| `research` | every power of two from 16 to 32768 | 8, 16, 32, 64 | 2²⁴ | 96 | 4 | 384 |

The largest layout (N = 32768, S = 64) is 2 MiB. All of a profile's
mappings are made at once: about 5 MiB for Test 7 and 44 MiB for Test 8
in `standard`, 44 and 60 MiB in `research`, plus one host copy of each
layout, shared by its replicas.

### Profile choices

The standard profile was frozen from research-profile pilots (`-n 6`,
default seed and `--seed 1`/`2`, pinned) on an i5-8350U laptop and a
Raspberry Pi 4 (Cortex-A72):

- **Training: 512 periods.** On the i5-8350U only 1 of 55 matrix cells
  moved by more than 0.01 misses per data branch between 64 and 512
  periods, and not monotonically. On the Pi 12 did, most within the
  0.01–0.03 spread between seeds, but some kept falling well beyond it
  (N = 256, L = 16: 0.059, 0.045, 0.033 after 8, 64 and 512 periods;
  N = 16, L = 48: 0.028, 0.008, 0.000), so 64 periods is not steady on
  every machine.
- **Test 6 counts: dense where either machine changes.** The i5-8350U's
  misses per loop are about 0 up to C = 74 except at C = 35, 40, 42
  and 44 (1–2 per loop), 1.33 for C = 75–92, near 0 at 93–94 and 1.0
  from 95. The Pi's are about 0 except at C = 3 (0.87), and 1.0 from
  C = 35 (2.0 at 36). The second body shape changes between C = 64 and 96
  on the i5-8350U and between 32 and 48 on the Pi, so the shape matters.
- **Measurement lengths unchanged.** Tests 5 and 6 at the standard
  profile take about 0.7 s on the i5-8350U at `-n 1`, and about four
  times as long on the Pi.

These are observations on two machines that set the grid; they are not
expected values for other CPUs.

Test 7's grids come from its [measurement contract](docs/superpowers/plans/2026-11-05-stage4-test7-throughput.md),
not from multi-machine pilots: P = 28 puts x86 sites across 32-byte
boundaries (all of them at S = 32 and 64, half at S = 16, a quarter at
S = 8) while P = 0 puts none there, and N = 1024 at S = 32 and 64 makes
bodies of 32 and 64 KiB. One standard-profile pilot on the i5-8350U
(`-n 6`, pinned) took 29 s and is kept in [examples](examples/README.md).
Changing a grid still needs a revision bump.

Test 8's grid follows the plan's range of about 16 to 32768 jumps, with
denser counts between 1024 and 4096 where the i5-8350U pilot (40 s, in
[examples](examples/README.md)) showed changes. S = 8 and 16 pack many
jumps per line; S = 64 puts one jump per 64-byte line, so the same N
needs eight times the code.

The [2026-11-01 replacement evidence analysis](docs/hardware-evidence-2026-11-01/README.md)
checks 24 runs across native i5-8350U, i7-4770 and Raspberry Pi 4 systems,
plus Ryzen 5 9600X under WSL2, using three seeds and six trials with both
standard and research profiles. All reports, exports and archived binaries
pass reconstruction and code checks. The Pi still shows changes between
64 and 512 training periods, and later trials retain earlier measured
exposure: 512 is a fixed preparation budget, not a universal steady-state
claim. This evidence supports retaining the existing profiles; it does not
recreate the missing historical pilot exports. Raw archives stay local.

The [2026-11-05 revision-6 analysis](docs/hardware-evidence-2026-11-05/README.md)
repeats that campaign on the same machines, with Tests 7–8 (24 runs,
71,784 trials, all checks passing). Compared against the 2026-11-01
binaries, which have identical inputs and kernel instructions, it finds:

- Where a kernel had moved within its 64-byte line, Tests 1–4 ratios
  differed by up to a third. On the Pi, Test 1's slowdown went from 4.37 to
  3.85 after its kernel moved 4 bytes, while Pi kernels that did not move
  reproduced to a median 0.0%. On the i5-8350U, sorted branchless/branch
  crossed 1. Placement is the best-supported explanation; two campaigns five
  days apart do not isolate it.
- Some Tests 7–8 layouts entered a slow state for a whole run (up to 44×)
  under WSL2 and on the Pi, but not on the Intel machines.
- On the Pi, Test 7's fill control is about one cycle per site slower than
  a not-taken branch.

Compare kernel line offsets before comparing builds, and repeat Tests 7–8
rows across runs.

### Known limitations

- Code placement of the static kernels is not replicated: each kernel has
  one layout, so an alignment effect cannot be told apart from a predictor
  effect. Revision 7 fixes their loops on 64-byte boundaries so that
  edits and compilers no longer move them, and since revision 8 Tests 7–8
  map every layout R times in one run (see [Layouts of Tests 7 and
  8](#layouts-of-tests-7-and-8)). The
  2026-11-05 evidence suggests the effect is large: identical kernels at
  another line offset differed in equal-work ratios and effective costs by
  up to a third, and some layouts kept a run-long slow state that other runs
  did not reproduce. `./placement-ab.sh` tests the first finding on one
  machine: it builds the same kernels at different line offsets and
  alternates the builds in one pinned session (see below). Its
  [2026-11-05 results](docs/placement-ab-2026-11-05/README.md) confirm
  line offset as a first-order variable on the x86-64 machines; a 32-byte
  shift had no effect on the Raspberry Pi 4.
- Cache residency is not measured. Test 5's footprint per cell is fixed
  and reported, but larger N also means more code.
- In Test 5 the block and pass loop branches are counted with the data
  branches; there is no per-branch attribution.
- Test 5's seed spread limits how small a difference between cells means
  anything. In the replacement research runs, the largest E512 range
  across three seeds is about 0.039 misses per data branch on the Pi
  and 0.053 under WSL2.
- Native hardware evidence covers the recorded GCC builds on i5-8350U,
  i7-4770 and Raspberry Pi 4; AMD evidence is from WSL2. Native AMD and
  native Clang hardware acceptance remain unestablished by this campaign.
  On the Pi the branch counter uses speculative raw event 0x12 while
  misses and cycles use generic events; these branch totals cannot
  validate retired-branch counts.

For final-binary footprint and placement evidence on Linux ELF64 builds,
capture a companion manifest while running the benchmark:

```sh
BRANCH_BENCH_MANIFEST=run.code.json ./run.sh --hard --profile quick --json run.jsonl -o run.md
python3 .github/scripts/check_export.py run.jsonl --report run.md --code-manifest run.code.json --binary ./branch_bench
```

This optional path requires Python 3 and binutils (`nm`, `objdump`). It records
symbol extents and file offsets, link addresses and offsets modulo 32/64,
and hashes of the binary, symbol bytes and disassembly for every kernel
and all 64 leaf targets. The export binds the binary and manifest by SHA-256.
Keep all four artifacts together. For an existing build, use
`python3 .github/scripts/code_manifest.py ./branch_bench --output run.code.json -- --json run.jsonl`.
`NM` and `OBJDUMP` select cross tools when creating a manifest without running
it (omit `--`). Link addresses exclude the runtime load bias under PIE/ASLR;
this records one static layout, not replicated placements or a code-generation
validation certificate. Stripped binaries and unsupported formats fail explicitly.

To test whether placement alone changes a machine's Tests 1–4 results, run
`./placement-ab.sh` on a clean checkout. It builds run.sh's binary several
times, each with one top-level `.skip P` at the start of `.text` (through
`-include`, so the source is unchanged), keeps up to three pads that give new
line offsets (over every kernel and leaf in the code manifest) plus pad 64 as a control (pad 0's offsets at other
absolute addresses), and requires at least two distinct line offsets
before adding the control and every build's kernel instructions,
normalized for addresses, PC-relative displacements, a non-PIE build's
absolute data addresses and JCC padding (prefixes, `nop`s and the spacing
objdump adds), to equal pad 0's. It then runs the builds pinned in a Williams design (every build in
every position and directly after every other build equally often: n rounds
for n builds, 2n when n is odd), checks every run like `collect-evidence.sh`,
and writes `analysis.md`: each ratio, effective cost and row's cycles per
item, with the placement pairs whose ranges over the rounds are disjoint and
at least 2% apart. Each metric is judged against the line offsets of the
kernels it measures (a row's kernel, both kernels of a pair, Test 3's caller
with its leaves), and the pads that share them are listed as its groups;
the summary ends with the chance that two equal placements get disjoint
ranges with this many rounds (2.9% for 4 rounds, 0.22% for 6). A metric missing from some run (an unresolved cost, a
trial without cycles) is listed as incomplete, without a verdict. A metric where only
pairs with different line offsets separate is consistent with a line-offset
effect; one where pad 0 and pad 64 separate points to other address bits or
drift. Under GCC's default alignment a pad moves the code in 32-byte steps
with GCC 14–15 on x86-64 and AArch64 (two line offsets per kernel) and in
16-byte steps with GCC 16 on x86-64; other toolchains may differ.
`ALIGN=N` (a power of two up to 64) builds every pad, pad 0 included, with
`-falign-functions`, `-falign-loops`, `-falign-jumps` and `-falign-labels`
set to N, so smaller steps survive: on AArch64 `ALIGN=4` moves every kernel
by exactly the pad (on x86-64 the JCC padding still redistributes it). Those
builds are not run.sh's, so only the comparison between pads counts.
`GRANULE=4096` compares absolute addresses instead of line offsets: the pads
must be multiples of 64 (default 0, 64, 128, 192, 256, 512, 1024, 2048 and
4032, all kept), every build must keep pad 0's line offsets, the placements
are each kernel's offset within a 4 KiB page, and the control is pad 4096.
A pad that repeats an earlier pad's page offsets (4224 after 128) is kept
as a further control at another address.
It tests effects that line alignment cannot remove, such as Haswell's Test 6
`loop_exit` with its loop at a page start ([2026-11-19
A/B](docs/placement-ab-2026-11-19/README.md)); on palvelin,
`GRANULE=4096 TESTS=6 ./placement-ab.sh` covers that case.
`ROUNDS`, `TRIALS`, `TESTS`, `PADS`, `MAX_PLACEMENTS`, `CONTROL`, `ALIGN`,
`GRANULE` and `BENCH_CPU` override the defaults (both
scripts take `BENCH_CPU`, not `CPU`, because openSUSE's `/etc/profile`
exports `CPU` as the machine name). Pinning chooses the CPU but does not
keep other processes off it or off its hyperthread sibling, so run on an
idle machine: check `uptime` first, and read the archived `*.load.txt`
files afterwards. A Tests 1–4 run
with `-n 6` takes about 1.5 minutes on the Ryzen 5 9600X and 6.5 on the
Raspberry Pi 4. With GCC's two offsets plus the control, the defaults make
18 runs (three builds, six rounds), about 30 minutes and two hours
respectively; `ROUNDS=3` halves that but balances only the positions.

Test 5 exports `site_stats` in site order: each entry records the number of
ones in its first L bits (bias = ones/L) and its actual fundamental period.
New exports declare `site_stats_version: 1`; other tests and skipped cells
have `site_stats: null`. The checker independently reconstructs these
statistics from the seed. Historical schema-2 exports without the version
remain readable. Metadata also names the PRNG, profile revision and Test 5
minimum measured executions and point budget. These additive fields do not
change the workloads or benchmark revision.

## Seeds and revisions

Tests 1–5 and 8 build their inputs from their own seeds, derived from a base seed,
the test number and the input stream. Selecting or reordering tests
therefore never changes another test's input, and the same command gives
the same data on every run. `--seed <N>` (decimal, or hex after `0x`; `010` is ten) changes the
base seed; the banner and report show it when it is given. Test 6 has no
random input and is unaffected by `--seed`, and so is Test 7. Test 8's
permuted routes come from its own seeds, one per (N, S), so `--seed` changes
them and selecting other tests does not.

The banner and report also show the **benchmark revision**. It goes up
whenever a change alters what is measured (inputs, warm-up, pairing,
summaries), even when the test numbers stay the same. Results from
different revisions are not comparable; the entries in RESULTS.md so far
are revision 1, and this version is revision 8.

### Revision 8 migration

Revision 8 replicates the layouts of Tests 7 and 8, from the [layout
replication contract](docs/superpowers/plans/2026-11-18-stage4-layout-replication.md).
The 2026-11-05 evidence found Tests 7–8 rows that stayed slow for a whole
run and then did not reproduce, while each run mapped every layout once
and reported that one sample as the row's value. Now every layout is
emitted once and mapped R times (2 in `quick`, 4 in `standard` and
`research`), replica-major, and each mapping is its own row (`r0`, `r1`,
…) with identical bytes at another address. Pairs are per replica, measured
replica by replica, in grid order for even replicas and reversed for odd
ones. Ratio lines give the median over replicas with their range, and the
curve tables have one row per layout with the replicas' median, minimum
and maximum cycles per unit, their spread and a **replica-dependent** flag
(spread above 1.25 while every replica's trials agree within 10%; "–"
below `-n 3`). Tests 7–8 go to test revision 2 and `profile_revision` 4;
their grids are unchanged, and Tests 1–6 are unchanged from revision 7.
Revision-7 Tests 7–8 rows are one replica each, so they are not
comparable with revision-8 summaries. `MAX_PARAMS` is 20 and the pair table
grows as needed. The export stays schema 2; `check_export.py` reads
revisions 4–8.

### Revision 7 migration

Revision 7 fixes where the asm kernels' loops sit. The placement A/Bs
([2026-11-05](docs/placement-ab-2026-11-05/README.md),
[2026-11-18](docs/placement-ab-2026-11-18/README.md)) showed that a
kernel's offset within its 64-byte line, and on the Cortex-A72 within its
16-byte block, changes Tests 1–4 by up to 2× with identical instructions,
and any unrelated edit could move it. Now the inner loops of
`sum_threshold`, `count_decisions` and every `pattern_sites_N` start on a
64-byte boundary (`.p2align 6` inside their asm block; its padding runs
once per pass), as do the outer loops of `loop_exit` and
`loop_exit_body2` (padding once per call; their inner loop follows a
single `mov`). `sum_branchless`, a C function, is aligned to 64 bytes as
a whole. Instructions, inputs, grids and protocol are unchanged, but
timings can change, so revision 6 and 7 numbers are not comparable.
`dispatch_indexed` and its leaves (Test 3) and the C-kernel fallback keep
the compiler's placement. Tests 7–8 layout replication, from the same
[contract](docs/superpowers/plans/2026-11-18-stage4-layout-replication.md),
will be revision 8. The export stays schema 2;
`check_export.py` reads revisions 4–7. The [aligned-build placement
A/B](docs/placement-ab-2026-11-19/README.md) on the four machines found
no line-offset effect left in Tests 1, 2, 4 and 6 (Test 3's kernels did
not move; on Haswell, Test 6 still depends on `loop_exit`'s absolute
address), and records which old placement each machine's revision-7
numbers correspond to.

### Revision 6 migration

Revision 6 adds Test 8 (`taken-working-set`). Tests 1–7 keep their
kernels, inputs, grids, training and pairing; Test 7's row handling moved
into code it shares with Test 8, and its report and export are unchanged.
Kernel addresses moved again, so revision 5 and 6 numbers are not
comparable under the revision rule. `--hard` now runs eight tests. The
export stays schema 2, with `profile_revision` 3; `check_export.py` reads
revision 4, 5 and 6 exports (Test 7 from revision 5, Test 8 from 6).

### Revision 5 migration

Revision 5 adds Test 7 (`branch-throughput`) and changes nothing that
Tests 1–6 measure: their kernels, inputs, grids, training and pairing
are those of revision 4. The layout emitter now links into every build,
which moves the kernels to other addresses, so revision 4 and 5 numbers
are still not comparable under the revision rule. `--hard` now runs
seven tests. The export stays schema 2, with `profile_revision` 2;
`check_export.py` reads revision 4 exports (without Test 7) and
revision 5 exports.

### Revision 4 migration

Revision 4 replaces Tests 5 and 6 under the same numbers:

- **Test 5** was a de Bruijn period sweep over `--size` elements on
  Test 2's kernel. It is now the pattern learnability matrix
  (`pattern-matrix`, kernels `pattern_sites_N`), sized by `--profile`.
- **Test 6** was Correlation Distance (`correlate_distance`). It is now
  Loop Exits (`loop-exits`, kernels `loop_exit` and `loop_exit_body2`).

Results of the old tests keep their old identity: an export from
revision 3 or earlier (schema 1, or no export) with a Test 5 or 6 means the old
tests, and nothing of theirs is comparable with revision 4. Correlation
experiments are planned to return only as an explicitly experimental
Test 10. `--size` and `--reps` no longer affect Tests 5 and 6.

## Stage 4 development checks

The first [Stage 4 milestone](docs/superpowers/plans/2026-11-01-stage4-layout-foundation.md)
adds a development harness for generated jump layouts. It emits bounded
x86-64/AArch64 code with sequential or permuted routes, three branch types
and the fill control (Tests 7 and 8 measure the same emitter),
explicit spacing and placement, and counted termination. A restricted
instruction/graph validator runs before any generated code executes;
independent binutils disassembly checks the dumped instructions and graph.
Executable mappings transition from writable to executable permissions.

Run the native checks with GCC, Python 3 and binutils:

```sh
gcc -std=c99 -O2 -fno-tree-vectorize -fno-if-conversion -Wall -Wextra -pedantic -Werror \
    -o /tmp/layout_test .github/scripts/layout_test.c .github/scripts/layout_abi.S
python3 .github/scripts/check_layout.py /tmp/layout_test --output /tmp/layout-evidence
```

The output directory must be new or empty. It retains raw bytes, descriptors
(including actual mapped entry addresses when execution succeeds), a final
ELF manifest and `validated.json` binding the layouts to that harness binary.
Keep the harness binary with these artifacts. Without `--output`, temporary
artifacts are removed after the checks. The 85 layouts include large
32,768-site bodies and the fill kind; thirteen negative fixtures test the
independent checker.
The native assembly wrapper checks returned counts and integer callee-saved
registers/stack restoration. Unsupported execution backends and failed
executable mappings have explicit skip statuses.
Native CI uses `--require-execution` to reject unexpected skips.

This harness has no timing or PMU measurements; Tests 7 and 8 measure the
same emitter's layouts (below). Runtime support targets little-endian Linux
ELF64 ABIs. The emitter is part of every build of `branch_bench.c`.

### Layouts of Tests 7 and 8

Each test emits each layout into a buffer, validates its bytes and graph with
the restricted validator, copies it into a fresh anonymous mapping,
validates it again there, and only then makes the mapping read-execute
(never writable and executable at once). Since revision 8 each layout is
emitted once and mapped R times, each mapping validated and protected on
its own, replica-major (every layout's replica 0, then every replica 1,
…), so one layout's replicas are not neighbours in the address space.
All mappings are made before the first measurement, so each row has its
own address. The
export records each layout's bytes by FNV-1a (Test 7's `code_hash`,
Test 8's `input_hash`), size and runtime `entry` address, plus Test 7's
boundary counts and Test 8's route statistics; `check_export.py` builds
every layout again from the construction contract, independently of the
C emitter (Test 8's routes from the seed), and requires the same bytes. Rows skip, in pairs of one replica, with
`reason` 1 when the build cannot execute generated code (the
`layout_chain` kernel record then has backend `none`), 2 when `mmap`
fails and 3 when `mprotect` fails.

## Adding results

The current entries in [RESULTS.md](RESULTS.md) are default-size runs
with `-n 6` on an otherwise idle machine (except the older runs under
`# OLD RESULTS`). New entries use `-n 5`. Write the report to a separate
file (never `-o RESULTS.md`) and paste its `## <CPU>` section under
`# NEW RESULTS`, or under `# VPS RESULTS` for a virtual server. The report
records the compiler (and, when built by `./run.sh`, the flags and commit),
since codegen can change timings. `# OLD RESULTS` holds
runs from an earlier version (single trial, no cycle counter, older
Test 3 labels). Suffixes such as `(WSL2)` in headings, and clocks where
Linux reports none, were added by hand.

Keep revision 8 runs in a clearly labelled subsection, separate from the
historical revision 1 data. When adding the first newer entry, update the
RESULTS.md opening notice so “all entries” no longer describes revision 1.
For all eight tests use
`./run.sh --hard -n 5 -o hard.md` and give that run its own subsection;
its final effective user-cycle rate covers all eight tests.

## Interpreting the results

**Miss %** is misses ÷ branches, shown only when both counters have matching, known semantics. On x86 both are retired branches. On ARM, the program treats generic branches as retired and generic misses as speculative, so that combination shows "–". The raw branch fallback 0x12 is speculative and matches either generic misses or raw misses (0x10), so Miss % is shown with either. Misses per work unit are shown whenever the miss counter is valid.

A branch misprediction costs a pipeline flush: the work fetched down the
wrong path is thrown away and the front end restarts at the correct
target. The minimum penalty is roughly the pipeline depth, typically
~15–20 cycles on modern out-of-order x86 cores.

When the cycle and miss counters are available, Tests 1–5 can print the
**Effective extra cycles per additional miss**: the extra cycles divided
by the extra mispredictions between its predictable and unpredictable
variant, summed over the paired
trials whose counters both read correctly. Differences keep their sign,
so a pair where the unpredictable variant happened to be faster pulls
the figure down instead of being dropped. When the unpredictable variant
adds fewer than 1000 misses per valid pair, the figure would be noise, so
the line says "inconclusive" and shows the raw differences instead; with
some pairs invalid it says how many were used. The figure depends on the
workload around the branch, so it is not the pipeline's recovery latency.
The selected comparisons are shuffled vs sorted in Test 1, 1/2 shuffled
vs periodic in Test 2, 64-target shuffled vs cyclic in Test 3, branch
shuffled vs sorted in Test 4, and balanced reference vs de Bruijn 32 in
Test 5. Tests 6–8 have no effective-cost line. Branchless vs branch
in Test 4 compares different instructions, so its difference is not a
pure misprediction penalty.
Being measured in cycles, it is
far less affected by the clock speed the CPU happened to run at than the
times are, though not entirely: part of a miss's cost can be waiting on
memory, which takes a fixed time rather than a fixed number of cycles.
In [RESULTS.md](RESULTS.md) (revision 1, where it was called cost per
miss and came from the median trials) it is ~22 cycles for Test 1 on the Intel
machines and ~20 on the Raspberry Pi 4's Cortex-A72. For the older
results, which predate the cycle counter, estimates from the times and
listed clock speeds put it at ~20–25 cycles for Test 1.

The effective cost is only meaningful when the unpredictable variant adds
many misses. When the two variants miss almost equally often, as in
revision 1's Test 3 on cores that could not learn its 32-target cycle,
the small difference in work between the variants dominates and the
figure is inflated (~54 cycles for that Test 3 on the Raspberry Pi 4).
Since revision 3 both rows of a Test 3 pair run the same code, so only the
order differs; the figure comes from its 64-target pair.

**Miss %** is misses divided by *all* branches in the timed loop,
including the loop's own back-edge branch, which is almost always
predicted correctly. Test 1's shuffled branch is mispredicted ~50% of the
time, but with two branches per element that shows up as ~25%. The
**misses per element** figure (per call for Test 3, per data branch for
Test 5, per completed loop for Test 6, per site for Test 7, per jump for
Test 8) uses the test's work as the
denominator. It still includes misses from loop branches and other
branches in the measurement window; Test 1 shuffled is typically near
0.500 misses per element.

On ARM the branch counter may count speculatively executed branches,
including ones on the wrong path after a misprediction, so the
unpredictable variants show more branches than the predictable ones and
a lower Miss % (20.7% instead of 25% for Test 1 shuffled on the
Raspberry Pi 4). Misses per element is unaffected.

**Sanity check for Test 1** (default size): each repetition walks 4,194,304 elements. At
a 50% miss rate that is ~2.1M misses per repetition; at ~20 cycles each
that is ~42M cycles, or ~10 ms per repetition at 4 GHz. That matches
the measured shuffled-minus-sorted difference of ~9–14 ms per repetition
on the non-VPS x86 machines in RESULTS.md (the low end, ~9.5 ms, is the
Ryzen 5 9600X under WSL2).

- **Tests 1 and 2** use direct conditional branches (a jump inside the
  loop). Test 2 separates how often the branch goes one way (the bias)
  from the order: within a bias every row has the same number of ones,
  so a shuffled row's extra misses come from its order alone. The
  RESULTS.md entries (revision 1) still show the old Test 2, every 4th
  element vs. a random 25%.
- **Test 3** uses indirect calls through a function pointer, so the CPU
  must predict a target address, not just taken/not-taken. A plain branch
  target buffer (BTB) remembers only the last target of each branch and
  would miss on every call of a cyclic sequence of two or more targets;
  learning the cycle takes an indirect predictor that uses branch
  history. A shuffled sequence of T targets can be right only by chance,
  about 1 call in T; T = 1 is the single-target control. In RESULTS.md
  (revision 1, which compared a sequential 32-target cycle with random
  indices from two call sites), Haswell (i7-4770) and the newer x86 cores
  with counters predict the cycle almost perfectly, while the Ivy Bridge
  i5-3380M and the Cortex-A72 still miss ~27–28 of every 32 calls. The
  EPYC-Rome VPS (no counters; its QEMU model name hides the host core)
  shows only a 1.20× slowdown, like the i5-3380M's 1.17×, so it
  apparently does not learn the cycle, possibly because of hypervisor
  mitigations. On the Intel machines a missed indirect call costs about
  the same as a missed conditional branch (~23–26 cycles).
- **Test 4** removes the data-dependent branch but not the loop branch,
  which is why its branch count roughly halves. Since revision 3 it reports
  branchless vs branch for the sorted and the shuffled copy directly (below 1× means
  branchless is faster). Its time barely changes between sorted and
  shuffled data, but it is not automatically faster: in RESULTS.md
  (revision 1, sorted vs separately generated random data) the branching
  version wins on sorted data on the i7-4770 (144 ms vs 195 ms), the
  i5-3380M and the Ryzen 5 9600X, because a correctly predicted branch is
  nearly free while the branchless version always does the extra work.
  The i5-8350U and the Raspberry Pi 4 are exceptions, where branchless is
  faster even on sorted data. On the i5-8350U, front-end counters show
  that each correctly predicted *taken* branch costs about 2 cycles, at
  any clock speed, and the sorted branch loop takes 1.5 taken branches
  per element. The likely, but unconfirmed, reason is that Skylake and
  Kaby Lake have their loop stream detector disabled by microcode
  (`lsd.uops` reads 0 there), so short loops cannot hide the cost of their
  jumps as Haswell's can. The Skylake Xeon VPS shows branching winning
  on sorted data (319 ms vs 390 ms), but its QEMU model name hides the
  host's real core, so it neither confirms nor refutes this. The
  Raspberry Pi 4's reason has not been investigated.
- **Test 5** asks how the misses depend on the number of branches N and
  the pattern length L. Each of the N branches of a block reads its own
  byte of the block, and each repeats its own random L-bit word, so all
  N patterns must be learned at once. Read the matrices against the
  controls: the constant and alternating rows give a baseline, and the
  balanced reference (65536 random outcomes, about 0.5 misses per branch)
  an unpredictable reference. Where misses rise with N or L describes this
  kernel after this much training on this machine; it is not a
  predictor's table capacity, entry count or history length. Several
  things the matrix does not separate: the block loop's own branch (one
  per N data branches) and the pass loop's exit are in the counts; a
  larger N also means more code and a larger data footprint (N × blocks
  bytes), and cache effects are not measured; and training is fixed, so a
  row that is still learning looks worse than a steady one. The research
  profile repeats every random-word matrix cell after 8, 64 and 512
  training periods to show that. Random words are not filtered: branches
  can share a word (`distinct` in the export), and a word can have a
  shorter period than L (`short_period`). The de Bruijn controls contain
  every k-bit word once per period of 2^k, so a short history identifies
  the position; how well they are learned is again a property of this
  kernel and machine.
- **Test 6** runs one counted loop: the inner branch is taken C − 1 times
  and not taken once per completed loop, and the trip count is a
  run-time value, so every count uses the same branch address and body.
  Misses per loop are near 0 where the exit is predicted and approach 1
  where it is not; they include the outer loop branch and the call. A
  count at which misses rise describes this kernel on this machine; it is
  not a loop predictor's limit, and published loop-predictor sizes are
  reference observations, not expected values. Look at the neighbouring
  counts (the research profile measures every count up to 160) before
  describing a transition. Rows do different work (about 2²⁴ inner
  iterations, in C × loops), so compare the per-iteration and per-loop
  figures, not the times. The research profile's `body 2` rows repeat
  standard counts with a second loop body as a control.
- **Test 7** asks how many generated sites of one kind the front end gets
  through per cycle. Its pairs compare a control with the tested kind at
  one geometry: **taken vs jump** (a conditional taken branch against an
  unconditional one; on x86 they are 6 and 5 bytes) and **not-taken vs
  fill** (the same bytes and instruction count, with or without a
  branch). Taken kinds skip their padding, while not-taken and fill
  execute it as nops, so at larger spacings those two mostly measure nop
  throughput, and the fill control shows how much the branch itself adds.
  Read the cycles columns rather than the times, which follow the clock.
  On the i5-8350U pilot, taken branches ran at about one per cycle only
  when 32-byte aligned at S ≥ 32 (P = 0) and at about two cycles at
  P = 28, where every site crosses a 32-byte boundary, consistent with
  the JCC-erratum microcode, which generated code does not pad around;
  64 KiB bodies (N = 1024, S = 64) took about four cycles per jump.
  Those are observations of this construction on one machine: a low miss
  count does not exclude fetch or target-delivery limits, sites per cycle
  is not a port count, and the export's `cross32_sites`/`cross64_sites`
  and code bytes say where each layout sits. Each traversal also runs a
  flag setup, a counter update and two closure branches; compare N = 64
  with larger N (or N = 16 in `research`) to bound that overhead.
- **Test 8** asks how taken-jump throughput changes as a chain of direct
  jumps grows, and whether the visiting order matters. Its pairs compare
  **permuted vs sequential** at one N and S: the same jumps, bytes and
  encoding (x86 always uses the 5-byte `jmp rel32`, never the 2-byte short
  form, so no order needs a different encoding), visited in a different
  order. Read it as curves: cycles per jump against N for each S and order,
  and against code bytes. On the i5-8350U pilot, sequential chains at
  S = 8 and 16 stayed near 2 cycles per jump up to N = 4096 and took
  about 9 from N = 8192, whether the code was 33 or 66 KiB at N = 4096, so
  that step followed the jump count; at S = 64 sequential chains rose
  with code bytes instead (about 2 cycles at 16 KiB, 4 at 64 KiB, 10 from
  256 KiB). Permuted order cost little up to N = 1024 and far more beyond
  (18.7 against 4.4 cycles at N = 2048, S = 64; 66 against 12 at 2 MiB),
  although `page_changes_4k` shows nearly every permuted jump changing
  page already at N = 1024, where the order cost nothing. Misses
  stayed near zero throughout, so the miss counter did not see any of
  this. A step can involve the branch target buffer, instruction cache or
  TLB, decoded-op cache or fetch bandwidth; this test does not tell them
  apart and never measures a table's capacity. Compare several spacings
  and both orders, and other machines, before naming a mechanism.
- **Replicas (Tests 7 and 8, since revision 8)** ask how much a row's
  rate depends on where its code is mapped, with its bytes, route and
  page offset fixed: rows `r0`, `r1`, … of one layout are the same bytes at
  different addresses in one process. A **replica-dependent** layout ran
  at different rates at different mappings although each mapping's trials
  agreed; that describes this construction on this machine and does not
  identify a mechanism (branch target buffer index or alias, TLB, page
  colouring, decoded-op cache, hypervisor paging). Agreeing replicas do
  not make a layout placement-independent, only independent of this
  variation; process-level variation still needs several runs.

## License

[MIT](LICENSE)
