# Revision 6 hardware evidence, 2026-11-05

This campaign repeats the [2026-11-01 collection](../hardware-evidence-2026-11-01/README.md)
on the same four machines at benchmark revision 6, which adds Tests 7 and 8.
All runs pass every functional, export and static code check. The archived
binaries let this analysis compare the earlier campaign directly, with the
same inputs and kernel instructions. Its main findings concern **code
placement**:

- Where unchanged kernels had moved within their 64-byte line, equal-work
  ratios of Tests 1–4 differed by up to a third on the Pi and Intel machines,
  with misses unchanged. Placement is the best-supported explanation; the
  campaigns, five days apart, do not isolate it. The
  [same-session placement A/B](../placement-ab-2026-11-05/README.md) since
  confirmed it on the Intel machines for most metrics (not Test 3's T = 64
  ratio) and found a 32-byte shift ineffective on the Pi, whose 4-byte move
  is still untested.
- Tests 7–8 layouts can enter a slow state that persists for every trial of a
  run but not across runs. This happened under WSL2 and on the Pi, never on
  the Intel machines.
- Test 8 cycles per jump rise up to about 60-fold while misses stay near zero.

None of this changes a profile or reveals a functional failure. It does limit
what a single build and a single mapping can show.

## Collection and integrity

Every run records benchmark revision 6, profile revision 3, commit `16c9c71`,
assembly kernels, `-n 6`, default size and repetitions, and affinity pinned to
CPU 0, read back. `./collect-evidence.sh` ran, per seed (default, 1, 2), all
eight tests with `standard` and Tests 5–8 with `research`. Each machine has
6 runs and 17,946 measured trials: **24 runs, 71,784 trials in total**. Each
machine built one binary, identical in all its runs.

| Host | CPU / environment | Compiler | Governor | Counter population |
| --- | --- | --- | --- | --- |
| licepad | ThinkPad X280, Core i5-8350U, native Fedora (kernel 7.2.13) | GCC 16.2.1 (Red Hat 16.2.1-3) | powersave; on AC, battery charging | Generic branches/misses, retired |
| palvelin | Core i7-4770, native openSUSE (kernel 7.3.0) | GCC 16.2.1 | schedutil | Generic branches/misses, retired |
| seuranta | Raspberry Pi 4 (Cortex-A72), Raspberry Pi OS (kernel 6.18.50) | GCC 14.2.0 | schedutil, boost off | Raw branches `0x12`, generic misses, both speculative |
| taistelu | Ryzen 5 9600X, WSL2 (kernel 6.18.54.1) | GCC 15.2.0 | unavailable | Generic branches/misses, retired; virtualized |

`environment.txt` now records what the exports lack. SMT is active on all
three x86 machines, and the pinned CPU 0 has a sibling (licepad `0,4`). Load
averages are recorded only before and after each run; they reached 2.4 on
licepad and 3.7 on the Pi, so other activity during the runs cannot be ruled
out. The OS kernel and microcode of each machine match the 2026-11-01 runs.
Only licepad's compiler package changed (16.2.1-2 → 16.2.1-3).

All 24 exports were rechecked here with `check_export.py --report
--code-manifest --binary --kernel-counts` (the Pi's with
`OBJDUMP=aarch64-linux-gnu-objdump NM=aarch64-linux-gnu-nm`). The checks
include re-emission of all 1,152 Test 7 layouts and 450 Test 8 layouts per
machine, and reconstruction of the Test 8 routes from the seed. All 24 passed.
Every trial has `perf_status: ok` and `running_ns == enabled_ns`, every run
`results_ok: true`, and no variant was skipped. The four binaries pass
`check_kernels.sh`, and the three x86 binaries pass `check_jcc.sh` with no
hits. Full scheduling coverage does not rule out preemption or
virtualization effects.

**Checker defect found.** On AArch64, `check_kernels.sh` passed `b\.[a-z]+`
through `awk -v`, which turns `\.` into "any character" (hence the `awk:
warning: escape sequence` lines in the Pi's archived output). Test 6's
inner-loop count therefore counted `blr`, `bic`, `bfi` or `bti` as
conditional branches. A scratch AArch64 `loop_exit` with a `bic` in its inner
loop failed with "found 2" and passes after the fix (`b[.][a-z]+`).
`.github/scripts/loop_lookalike_fixture.c` (`bic` and `bfi`, "found 3"
before the fix) now keeps this in CI as an acceptance check. The Pi
binaries of both campaigns contain no such instruction and give identical
verdicts and `--counts` before and after the fix, so no earlier result
changes.

## Analysis method

[analyze.py](analyze.py) reads the archives without extracting them, using
only Python's standard library:

```sh
python3 -I docs/hardware-evidence-2026-11-05/analyze.py . /tmp/branch-evidence-rev6
```

It analyzes the revision-6 archives. A same-host archive of another revision
in the same directory (here the 2026-11-01 revision-4 campaign) becomes that
host's baseline. The script writes `summary.json` and the derived tables
[test5.csv](test5.csv), [test6.csv](test6.csv), [test7.csv](test7.csv) and
[test8.csv](test8.csv). Representatives, normalizations, the 0.01 screen and
the per-seed differences follow the [earlier method](../hardware-evidence-2026-11-01/README.md#analysis-method).
Test 7 has no seeded input, and Test 8's sequential rows have none either, so
their three runs per profile are repeat observations, each with a fresh
mapping. Ratios come from the exported pair records.

## Code placement and equal-work results

Revisions 5 and 6 changed no Tests 1–6 kernel, but added code that moved
them. The analysis compares each machine's runs with its 2026-11-01 runs:

- **Inputs:** all 37 Tests 1–4 input hashes are identical.
- **Instructions:** `objdump` of the archived binaries, ignoring addresses
  and padding, shows identical kernel instructions. The only differences are
  the positions of JCC padding prefixes on Intel and one RIP-relative table
  address.
- **Placement:** every kernel changed its 4 KiB page offset. Changes to the
  **offset within the 64-byte line** (link addresses, from the code
  manifests) differ by machine:

| Host | Kernels whose line offset changed | Median cycle change of unmoved kernels' rows | Largest row changes |
| --- | --- | --- | --- |
| taistelu (WSL2) | none | Tests 1, 2 and 4 rows within 1.5%, Test 3 within 9.1% | Test 5/6 rows with variable misses |
| seuranta | `sum_threshold`, `count_decisions` (offset 36 → 32) | 0.0% (`dispatch_indexed`, `sum_branchless`, `pattern_sites_1`/`4`, both `loop_exit` bodies) | `sum_threshold` sorted +16%, `count_decisions` 1/2 periodic −9%, misses unchanged |
| palvelin | all | – | `pattern_sites_1` +43% median (up to +89%), Test 3 T = 2 cyclic −77% |
| licepad | all | – | `pattern_sites_1` −17% median, `sum_threshold` sorted −15%, Test 2 3/4 periodic −36% |

Equal-work ratios moved with the placement, by pair-derived ranges across the
three standard runs:

| Host | T1 shuffled/sorted | T2 1/2 shuffled/periodic | T3 T64 shuffled/cyclic | T4 sorted branchless/branch | T4 shuffled branchless/branch |
| --- | ---: | ---: | ---: | ---: | ---: |
| licepad, rev 4 → 6 | 5.188–5.249 → 5.723–6.282 | 4.623–4.733 → 4.773–4.792 | 5.033–5.124 → 4.257–4.769 | 0.790–0.801 → **1.047–1.092** | 0.152–0.154 → 0.162–0.173 |
| palvelin | 7.086–7.143 → 7.218–7.274 | 8.341–8.450 → 8.312–8.515 | 4.011–4.060 → 3.584–3.712 | 1.393–1.424 → 1.392–1.420 | 0.197–0.199 → 0.192–0.193 |
| seuranta | 4.367–4.386 → **3.845–3.859** | 2.393–2.399 → **2.606–2.616** | 0.958–0.967 → 0.951–0.973 | 0.831–0.836 → **0.717–0.721** | 0.190–0.191 → 0.185–0.187 |
| taistelu (WSL2) | 12.904–13.202 → 12.211–13.094 | 8.751–8.973 → 8.625–8.880 | 6.147–6.652 → 5.913–6.348 | 1.309–1.315 → 1.309–1.325 | 0.101–0.101 → 0.101–0.103 |

The Pi is the clearest case. Its OS kernel, compiler, inputs and
instructions are unchanged, and kernels that kept their line offset
reproduce to a median 0.0%. The ratios of the two kernels that moved by
4 bytes differ by 9–14%, far beyond their within-campaign seed range
(≤ 0.6%). On licepad, sorted branchless/branch crossed 1: branchless
lost on sorted input in this build after winning in the previous one. On
palvelin, the 2026-11-01 report's Test 3 anomaly (T = 2 cyclic at 0.904–0.923
misses per dispatch) disappeared. Its T = 2 shuffled/cyclic ratio went from
0.65 to 2.81 because the cyclic sequence became predictable. Test 3's caller
and leaves all moved, which is consistent with a placement-dependent predictor
outcome rather than a property of a two-target cycle.

These are two campaigns five days apart, not an A/B test of two builds. The
recorded conditions match on the Pi and taistelu (OS kernel, microcode,
compiler, governor). But the 2026-11-01 campaign did not record power source,
background load or host SMT activity, so those cannot be shown to match.
Placement is the explanation the data support best. Two observations hold
regardless of that: on the Pi, kernels that kept their line offset reproduce
while the two that moved do not, and under WSL2 nothing moved and Tests 1, 2
and 4 reproduce. Unrecorded conditions would have to affect only the moved
kernels to explain this. licepad's environment differed measurably (load,
charging, effective user-cycle rate 3.36–3.44 GHz against 3.53 GHz earlier),
so its changes cannot be attributed to placement even to that degree.
Alternating two builds with different kernel placements in one session would
isolate the effect. The [placement A/B](../placement-ab-2026-11-05/README.md)
did this: on licepad and palvelin one of its builds has exactly the
2026-11-01 offsets, and it reproduces the Test 3 T = 2 anomaly, Test 1's
ratio and cost changes and licepad's branchless/branch crossing, but not the
Test 3 T = 64 ratio change.

Effective costs moved too. Test 1's effective extra cycles per additional miss
are now 23.02–23.25 (licepad, was 21.48–21.57), 21.65–21.67 (palvelin, was
21.39–21.46), 20.20–20.21 (Pi, was 20.49) and 24.65–24.73 (taistelu, was
24.72–24.77). The Pi's Test 2 cost is 16.20–16.21 (was 15.43–15.44). Test 3's
T64 costs are 24.95–25.20 (licepad), 21.47–21.52 (palvelin) and 31.99–32.82
(taistelu); the Pi's stays inconclusive. A cost therefore likely depends on
one build's placement as well as on the workload. Compare two builds' costs or
ratios only after checking that their kernel line offsets match (or against a
measured placement distribution).

**Test 6** is the exception among the placement-sensitive tests. Every
research body-1 feature listed in the 2026-11-01 report reproduces within
0.03 misses per loop on all three native machines, although `loop_exit`
changed its line offset on Intel. Examples: licepad C35/40/42/44/75/92/95 at
1.334/1.977/1.010/1.342/1.334/1.336/1.000; palvelin's step between C52
(0.002) and C53 (1.000); the Pi's C3 0.912, C35 1.000, C36 2.000. The only
change above 0.1 is licepad C115 (1.000 → 1.158). Under WSL2 the variable
C20–23 band remains variable (0.231/0.168/0.582/0.497, against
0.400/0.597/0.458/0.323). No body-2 count changed by more than 0.1.

## Tests 7–8: run-dependent layout states

Every Test 7 and Test 8 row is mapped afresh in each run. For rows without
seeded input, the analysis compared the representative cycles of the three
runs per profile. A row is listed when they differ by more than 25% while
every run's six trials stay within 10%. Such a slowdown persists for a run
and then disappears.

| Host | Test 6 rows (static code) | Test 7 rows | Test 8 sequential rows |
| --- | ---: | ---: | ---: |
| licepad | 0 / 204 | 0 / 384 | 0 / 75 |
| palvelin | 0 / 204 | 0 / 384 | 0 / 75 |
| seuranta | 0 / 204 | 4 / 384 | 0 / 75 |
| taistelu (WSL2) | 0 / 204 | 14 / 384 | 9 / 75 |

Under WSL2 the largest case is the research row N = 256, S = 32, P = 4, jump.
All six trials of the default-seed run took 23.5 cycles per site, with about
90 misses per trial. The two other runs took 0.54. In the slow run, the taken
layout of the same geometry, three pages away and interleaved AB/BA with it,
stayed at 0.54. Other cases: Test 8 N = 1024, S = 64 sequential at 7.5
against 0.95 cycles per jump, and N = 2048, S = 16 sequential at 3.9 against
1.04. On the Pi, the N = 64 jump rows at S = 32/64 P = 0 and S = 8 P = 28 are
either about 2.1–2.2 or 3.05 cycles per site, consistent within a run.

The exports cannot identify the mechanism. They record only virtual entry
addresses, not physical placement, and nothing beyond branches, misses and
cycles. What matters for interpretation:

- A single Test 7 or Test 8 run can report a row, and the pair ratio built
  from it, that the same binary does not reproduce. Several WSL2 Test 8 pair
  ratios span 0.12–0.95 or 0.96–2.74 across runs.
- Misses do not reveal the state.
- The Intel machines show no persistent case in this campaign, but that does
  not establish that native x86 is immune.

Repeated processes, or several mappings per row (the open placement-replication
item), are needed before treating a Tests 7–8 row as a property of the
machine.

## Test 7: branch throughput

Medians of the research representatives, in cycles per site (P is the
placement offset):

| Host | Jump N=64 S=8 P=0 | S=32 P=0 | S=32 P=28 | S=64 P=0 | N=1024 S=64 P=0 | N=4096 S=64 P=0 | Taken/jump ratio, median [range] | Not-taken/fill ratio, median [range] |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | --- | --- |
| licepad | 2.26 | 1.03 | 2.04 | 1.05 | 4.03 | 9.71 | 0.997 [0.867, 1.116] | 1.017 [0.947, 1.402] |
| palvelin | 2.23 | 1.03 | 2.05 | 1.91 | 4.05 | 12.78 | 1.000 [0.966, 1.019] | 0.999 [0.975, 1.017] |
| seuranta | 2.56 | 3.06 | 3.05 | 3.05 | 16.71 | 19.35 | 1.002 [0.592, 1.034] | 0.874 [0.498, 0.988] |
| taistelu (WSL2) | 0.53 | 0.53 | 1.00 | 0.63 | 0.95 | 2.61 | 1.001 [0.811, 1.298] | 1.000 [0.983, 1.043] |

- **Taken conditional vs. jump:** equal at the median on every machine. The
  wide ranges come from the run-dependent rows above, not from systematic
  differences.
- **Placement:** on the x86 machines, P = 28 roughly doubles small-body jump
  cost at S = 32 (every site crosses a 32-byte boundary). The Pi is
  insensitive to it.
- **Code size:** N = 1024 at S = 64 is a 64 KiB body. It costs about 4 cycles
  per site on both Intel machines and 16.7 on the Pi, while the Ryzen under
  WSL2 stays below one cycle per site. The sizes coincide with first-level
  instruction-cache sizes, but the test does not isolate that mechanism.
- **Executed padding** dominates fill and not-taken rows. At N = 64, S = 64
  they cost 15.1–15.5 cycles per site on Intel, 7.4 under WSL2 and 15–16 on
  the Pi.
- **The fill control is not neutral on the Pi:** a fill site costs about one
  cycle more than a not-taken site at every spacing (2.02 against 1.03 at
  S = 8). Not-taken/fill is therefore 0.50–0.94 there, against about 1.00 on
  x86. Read the Pi's not-taken rows against their own spacing, not as a
  branch cost relative to fill.
- **Misses do not track cost on the Pi:** at N = 4096 with S = 32/64, its
  taken conditional rows record 0.89–1.00 misses per site, while the
  unconditional jump rows of the same geometry record about none. Both take
  the same time (ratio about 1, 15–20 cycles per site).

These are rates of generated code with executed padding and no JCC padding.
Do not read them as port counts, branch-unit limits or cache capacities.

## Test 8: taken-branch working set

Medians of the research representatives in cycles per jump, sequential /
permuted. Misses stay at or below 0.001 per jump in every row on every
machine.

| Host | S=8 N=2048 | S=8 N=4096 | S=8 N=8192 | S=8 N=32768 | S=64 N=512 | S=64 N=1024 | S=64 N=4096 | S=64 N=32768 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| licepad | 2.01 / 2.09 | 2.53 / 5.89 | 9.05 / 14.42 | 9.06 / 25.64 | 2.03 / 2.03 | 4.01 / 4.04 | 9.49 / 26.89 | 10.92 / 65.12 |
| palvelin | 2.13 / 2.08 | 2.15 / 10.49 | 12.01 / 17.61 | 12.01 / 25.07 | 2.00 / 2.00 | 4.04 / 18.21 | 12.97 / 28.88 | 13.98 / 59.03 |
| seuranta | 3.02 / 3.02 | 3.04 / 3.05 | 6.95 / 12.05 | 7.39 / 28.75 | 3.03 / 3.03 | 16.69 / 24.13 | 18.96 / 33.00 | 115.93 / 191.24 |
| taistelu (WSL2) | 1.04 / 1.04 | 1.05 / 1.05 | 1.63 / 1.80 | 2.07 / 14.95 | 0.60 / 0.65 | 0.96 / 0.86 | 1.70 / 2.48 | 6.14 / 51.69 |

- **Sequential routes** step where the code footprint grows: on Intel between
  32 and 64 KiB at both spacings (S = 8, N = 4096 → 8192; S = 64,
  N = 512 → 1024).
- **Permuted routes** step earlier on Intel at S = 8–32, at 2048–4096 jumps
  whatever the spacing, and keep rising with N long after sequential routes
  flatten.
- **Ryzen under WSL2** keeps both orders near one jump per cycle or faster up
  to tens of KiB, then shows the largest permuted/sequential ratios of the
  campaign at 32768 jumps (7.2–13).
- **On the Pi**, S = 64 at 32768 jumps (2 MiB) costs 116 cycles per sequential
  jump.

With misses near zero throughout, these costs are target-delivery and fetch
costs that a miss-based view cannot see. The steps can involve the BTB, the
instruction cache or TLB, a decoded-op cache or fetch. They do not identify a
table capacity, and the WSL2 rows carry the run-dependence shown above.

## Test 5: fixed exposure, as before

| Host | Cells with \|median paired change\| > 0.01, E64 → E512 (2026-11-01) | Median / largest seed range at E512 | First-to-sixth-trial changes > 0.01 (2026-11-01) |
| --- | ---: | ---: | ---: |
| licepad | 0 / 55 (0) | 0.000874 / 0.016198 | 21 / 495 (24) |
| palvelin | 0 / 55 (0) | 0.001297 / 0.046340 | 38 / 495 (36) |
| seuranta | 2 / 55 (3) | 0.006055 / 0.028320 | 188 / 495 (171) |
| taistelu (WSL2) | 1 / 55 (1) | 0.000216 / 0.035548 | 19 / 495 (19) |

The Pi's strongest consistent late decrease is now N = 512, L = 16: −0.0201
(all seeds −0.0164 to −0.0266). The previous campaign's leader, N = 64,
L = 64, still decreases in every seed, by −0.0093 at the median (range
−0.0234 to −0.0034). Under WSL2, N = 1, L = 65536 now decreases in every seed
(median −0.0192; the earlier range crossed zero). Using the median miss count
across all six trials instead of the time-selected trial gives 0/0/3/1
flagged cells. The conclusion is unchanged: keep 512 periods as the fixed
preparation budget, without calling E512 steady.

Controls reproduce: de Bruijn 32 stays at or below 0.00007 misses per data
branch everywhere. The balanced 65536 reference is 0.4989/0.4995/0.4985 on
the native machines and 0.3778 under WSL2 (previously 0.3781). Longer de
Bruijn periods remain machine-specific: the Pi's 512/1024/2048 are
0.408/0.180/0.397 (previously 0.424/0.181/0.391), and Intel's 2048 is
0.085 (licepad) and 0.070 (palvelin).

## Counter and duration checks

Branch totals were compared with construction counts. For Tests 1–6 the
expected totals are as in the earlier report. For Tests 7–8 they are the
recorded `generated_branches`, which include the guard, routing, closure and
return but not `layout_chain`'s indirect call. Every x86 trial in Tests 6–8
records a small fixed surplus: a median of 44–56 branches, at most 486. That
is below 30 ppm except on Test 7's fill rows, whose totals (2T + 2) are small
enough for the same surplus to reach 2.5%. On the Pi, Tests 6–8 agree within
0.9%. Tests 1–5 exceed by up to 35% (Test 3) because raw event `0x12` is
speculative. As before, do not use it as a retired-total oracle.

| Host | Shortest research trial, Test 5 / 7 / 8 (ms) | Median within-row time range, research Tests 5 / 6 / 7 / 8 | Effective user-cycle rate (GHz) |
| --- | --- | --- | --- |
| licepad | 1.29 / 3.53 / 4.79 | 7.9% / 12.6% / 9.8% / 8.7% | 3.36–3.44 |
| palvelin | 1.34 / 3.25 / 4.42 | 2.1% / 1.2% / 1.8% / 1.6% | 3.84–3.85 |
| seuranta | 5.44 / 10.52 / 21.69 | 8.3% / 4.8% / 4.3% / 4.8% | 1.52–1.54 |
| taistelu (WSL2) | 0.43 / 1.13 / 1.54 | 13.5% / 7.3% / 3.0% / 6.2% | 5.46–5.49 |

licepad's within-row ranges are several times wider than in the earlier
campaign (1.58% median for research Tests 5–6). Together with its lower cycle
rate and recorded load, that makes licepad's timing in this campaign the
least clean of the native machines. Ranges include adaptation as well as
noise. Durations still do not replace a duration-scaling experiment.

## Conclusions and remaining work

- Keep the revision-6 workload and profiles. No functional failure was found
  in the benchmark. The one defect was in `check_kernels.sh`'s AArch64
  pattern and is fixed.
- **Placement is likely a first-order variable.** A single build gives one
  sample of kernel placement. Ratios and effective costs of Tests 1–5 differed
  by tens of percent between builds whose code is identical; the
  same-session [placement A/B](../placement-ab-2026-11-05/README.md)
  confirmed line offset as the cause on the x86-64 machines. Before comparing builds,
  compare the kernels' line offsets: `code_manifest.py` records them, and
  `analyze.py` reports them for archived baselines. Placement replication
  (several placements of the same kernel in one build or campaign) remains the
  open way to turn this into a distribution. It needs its own contract and a
  revision bump.
- **Tests 7–8 need several runs, or several mappings, per row** on at least
  WSL2 and the Pi before a single row or ratio is interpreted.
- Native AMD, Clang hardware runs and duration-scaling controls remain
  missing. The raw archives stay local. The hashes below identify them.

## Local archive identities

| Archive | SHA-256 |
| --- | --- |
| `hardware-evidence-licepad-20261105-155434.tar.gz` | `39d30aa8efc8b5940321d563b71f14727c327b731efb04159946aa1246f53e9a` |
| `hardware-evidence-palvelin-20261105-155318.tar.gz` | `c2544ab0a094088679cadc3c302de2f67f54e967460574b615d8ea1bfa01c686` |
| `hardware-evidence-seuranta-20261105-155409.tar.gz` | `e8f8205907f1ca7d0cdea08d9a061bc74b075440c24dd55d8fc81e86dfc738c7` |
| `hardware-evidence-taistelu-20261105-155425.tar.gz` | `c823518a033435bb4b1bf1c62ab7ffd7fd18efd77190f5e22d3fcf0a03696062` |

The baseline archives are the 2026-11-01 ones; their hashes, listed in that
report, were verified before use.
