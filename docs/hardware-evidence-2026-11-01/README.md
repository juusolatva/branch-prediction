# Revision 4 hardware evidence, 2026-11-01

The replacement campaign supplies inspectable multi-machine, multi-seed evidence
for the first six tests. The recorded GCC builds pass functional/export and
static code checks on native Intel and AArch64 machines and on AMD under WSL2.
It supports retaining the current profiles and proceeding to Stage 4. It does
not establish steady-state training, predictor capacities, native AMD behavior,
or equivalent behavior for every compiler and placement.

## Collection and integrity

All runs identify benchmark revision 4, profile revision 1, commit `21684ba`,
assembly kernels, CPU 0 with verified affinity, default size/repetitions,
and six trials per comparison or unpaired row. Each machine ran all six tests
with `standard`, then Tests 5–6 with `research`, for each of the default seed,
1 and 2. This gives six runs and 8,334 measured trials per machine: **24 runs,
33,336 trials total**. These are observations from one collection campaign,
not independent process/layout replications for each configuration.

| Host | CPU / environment | Recorded compiler | Governor | Counter population |
| --- | --- | --- | --- | --- |
| licepad | ThinkPad X280, Core i5-8350U, native Linux | GCC 16.2.1 (Red Hat) | powersave | Generic branches/misses recorded as retired |
| palvelin | Core i7-4770, native Linux | GCC 16.2.1 | schedutil | Generic branches/misses recorded as retired |
| seuranta | Raspberry Pi 4 2GB, AArch64 Linux | GCC 14.2.0 | schedutil | Raw branches `0x12`, generic misses, both recorded as speculative |
| taistelu | Ryzen 5 9600X, WSL2 | GCC 15.2.0 | unavailable | Generic branches/misses recorded as retired, virtualized environment |

Power-source details, background load and host SMT activity were not recorded
by the collection script. Governors differ; comparisons describe each recorded
configuration. Guest CPU affinity does not prove exclusive use of a physical
core. The metadata's event classifications are declarations, not independent
certification of all PMU semantics.

Every export was rechecked with its Markdown report, manifest, archived binary
and disassembly-derived kernel counts. All 24 checks passed, including
independent stream reconstruction, per-variant result consistency, grids,
pair reconstruction, exposure replay and report values. The benchmark reports
that all trial checksums passed its independent references. All trials have `perf_status: ok`,
`running_ns == enabled_ns`, and `results_ok: true`. No collection stderr was
recorded. Full perf scheduling coverage does not establish absence of
preemption, interference or virtualization effects.

The four distinct archived binaries pass `check_kernels.sh`, including all
pattern site counts, both loop bodies and the 64 dispatch leaves. The three
x86 binaries pass `check_jcc.sh` with no hits. AArch64 verification used
`ARCH=aarch64`, `OBJDUMP=aarch64-linux-gnu-objdump` and
`NM=aarch64-linux-gnu-nm`; the binaries were inspected, not executed here.
A static manifest records one link layout, without ASLR-adjusted runtime PCs.

## Analysis method

For each measured variant, select the actual trial with the lower median time,
as the benchmark does. Normalize that trial's aggregate misses by the declared
work. Test 5 summaries use the median and full range of the three seed-specific
representatives. Exposure differences are calculated **within each seed**,
then summarized across seeds; a median difference need not equal a difference
of medians. Ratios and effective costs come from exported pairs, preserving all
paired observations and signed differences, rather than subtracting displayed
rows.

The 0.01 misses-per-data-branch screen below is a descriptive screen, also used
in the historical profile discussion. It was not a preregistered acceptance
threshold, significance test or definition of convergence. Three seeds do not
support broad population-level confidence intervals. Trial spread, seed spread,
and machine/compiler/layout differences must remain separate.

[analyze.py](analyze.py) reads the local archives without extraction and
reproduces the numerical summaries using Python's standard library:

```sh
python3 docs/hardware-evidence-2026-11-01/analyze.py . /tmp/branch-evidence-analysis
```

It writes `summary.json` and the tables [test5.csv](test5.csv) and
[test6.csv](test6.csv). The CSVs here are derived summaries, not raw archives.
`summary.json` retains every standard-profile pair in `standard_pairs`, including
Test 4's branchless/branch ratios, which have no effective-cost line.
The script assumes the campaign's complete grids; validate inputs first using
`check_export.py EXPORT --report REPORT --code-manifest MANIFEST --binary BINARY`,
and `--kernel-counts COUNTS` from `check_kernels.sh --counts BINARY`.

## Test 5: fixed exposure remains necessary

Each research run has 55 random-word cells at E = 8, 64 and 512, followed by ten
controls at E = 512. The standard and research groups have different footprints
for some N, so their rows are not pooled as equivalent exposure experiments.

| Host | Cells with absolute median paired change > 0.01, E64 → E512 | Median seed range at E512 | Largest seed range at E512 | Cell/exposure/seed streams changing > 0.01 from first to sixth trial |
| --- | ---: | ---: | ---: | ---: |
| licepad | 0 / 55 | 0.000396 | 0.017145 | 24 / 495 |
| palvelin | 0 / 55 | 0.000447 | 0.020155 | 36 / 495 |
| seuranta | 3 / 55 | 0.005255 | 0.038699 | 171 / 495 |
| taistelu (WSL2) | 1 / 55 | 0.000098 | 0.052882 | 19 / 495 |

The Pi's strongest consistent late decrease is **N = 64, L = 64**:
E64 → E512 changes by −0.011106 misses per data branch at the median of
seed-matched differences; every seed decreases by more than 0.01
(range −0.013347 to −0.010917). N = 16, L = 256 also decreases in every seed
(median −0.010489), though one decrease is smaller than 0.01. N = 256, L = 16
is nonmonotonic: medians at E8/E64/E512 are 0.036830/0.008706/0.021783;
all three seed-matched E64 → E512 differences are positive. More immediate
preparation does not guarantee lower observed misses in this retained-state
protocol.

Under WSL2, the flagged cell is N = 1, L = 65536. Its median paired late change
is −0.015886, but the seed-specific differences range from −0.052891 to
+0.011110. Its E512 seed range is 0.052882. This is variable behavior of this
long repeated stream, not a clean convergence result.

The Intel machines have no cells exceeding the screen in the median paired
late difference, but individual seeds can exceed it and first-to-sixth-trial
changes remain visible. Replacing the time-selected representative with the
median miss count across all six trials gives 0/0/4/1 flagged cells for
licepad/palvelin/seuranta/taistelu. This sensitivity check reinforces the
qualitative conclusion, while showing that exact screen counts depend on the
summary rule.

**Exposure is cumulative.** At N = 1, L = 8, E = 8, the default-seed research
run records `exposure_before` = 64 before trial 0, but 4,194,944 before trial 1
and 20,974,464 before trial 5. Each timed call itself supplies millions of
additional per-site executions. Later cells and exposures also reuse the same
kernel PCs. The samples therefore cannot isolate fresh-predictor effects of
8 versus 64 versus 512 training periods. The within-stream declines are
consistent with retained-state/adaptation effects, but do not isolate their
cause from the execution history and other interference.

Retain 512 periods as the existing **fixed preparation budget**. These data do
not justify reducing it globally or labeling E512 universally steady.

The controls also work as useful contrasts:

| Host | de Bruijn 32 misses/data branch | Balanced reference 65536 misses/data branch |
| --- | ---: | ---: |
| licepad | 0.000027 | 0.499198 |
| palvelin | 0.000430 | 0.499621 |
| seuranta | 0.000033 | 0.498720 |
| taistelu (WSL2) | 0.000028 | 0.378057 |

These are medians across the three research representatives. Constant-zero
and alternating controls are also low on all four machines. The WSL2
reference's 0.357106–0.395135 range demonstrates why an exactly balanced,
shuffled but repeated buffer is not an oracle for exactly 50% misses.
Longer de Bruijn periods are not monotonic on the Pi: the research medians
at 512/1024/2048 are 0.423619/0.181046/0.391001. None of these observations
identifies a history length or table capacity.

## Test 6: curves depend on the construction

The following values summarize research representatives across the three
runs. Test 6 does not use seeded inputs: its three runs are repeat observations,
not three independent input samples. Misses include both loop branches and
measurement-window contributions.

| Host | Body 1 observations, aggregate misses/completed loop | Body 2 control |
| --- | --- | --- |
| licepad | Isolated peaks at C35 ≈ 1.334, C40 ≈ 2.000, C42 ≈ 1.000, C44 ≈ 1.335; C75–92 ≈ 1.333; C93–94 low; C95 and higher sampled counts ≈ 1.000 | The tested peaks persist; C75 ≈ 1.414 and C92 ≈ 1.441; C94 low, C96 ≈ 1.000 |
| palvelin | Peaks at C35 ≈ 1.037, C40/C42 ≈ 0.999, C44 ≈ 1.404; rise between C52 ≈ 0.023 and C53 ≈ 0.984; higher sampled counts near 1 | C35 ≈ 1.444; C48 ≈ 0.029; C64 and higher sampled counts near 1 |
| seuranta | C3 ≈ 0.879; low through C34 otherwise; C35 ≈ 1.000, C36 ≈ 2.000, higher sampled counts near 1 | C3 low; change bracketed by C32 (low) and C34 (≈ 1.000); C36 ≈ 1.000 |
| taistelu (WSL2) | Low through C19; variable C20–23 (medians 0.400/0.597/0.458/0.323); C24 ≈ 1.000; later sampled points alternate near 1 and 1.12 | Sampled C values through 96 stay below 0.001 at the median; C256 ≈ 1.122 |

The dense research sweep confirms that some changes missed by the sparse
standard grid exist, especially on the i7 and under WSL2. It does not require
expanding the bounded standard grid: research already supplies those points.
At the 20 common body-1 counts, all 60 seed-matched standard/research differences
per machine are below 0.1 misses per loop (largest 0.097 on the Pi at C3).
That is descriptive agreement of the main features, not a universal tolerance.

Body 2 has a separate branch address and different instructions. The comparison
therefore demonstrates sensitivity to body/placement together. It cannot
attribute a difference solely to the added arithmetic. No curve establishes a
loop predictor's capacity, and misses above one per loop cannot be assigned
exclusively to the inner-loop exit.

## Tests 1–4 and effective costs

All three seeds preserve the main equal-work ordering contrasts. Below are
ranges of the pair-derived time ratios across the three standard runs:

| Host | T1 shuffled/sorted | T2 1/2 shuffled/periodic | T3 T64 shuffled/cyclic | T4 sorted branchless/branch | T4 shuffled branchless/branch |
| --- | ---: | ---: | ---: | ---: | ---: |
| licepad | 5.188–5.249 | 4.623–4.733 | 5.033–5.124 | 0.790–0.801 | 0.152–0.154 |
| palvelin | 7.086–7.143 | 8.341–8.450 | 4.011–4.060 | 1.393–1.424 | 0.197–0.199 |
| seuranta | 4.367–4.386 | 2.393–2.399 | 0.958–0.967 | 0.831–0.836 | 0.190–0.191 |
| taistelu (WSL2) | 12.904–13.202 | 8.751–8.973 | 6.147–6.652 | 1.309–1.315 | 0.101–0.101 |

Branchless wins on shuffled input everywhere in this campaign, but on sorted
input it loses on palvelin and taistelu. Its different instruction sequence
means those differences are not pure misprediction penalties.

Test 3 also warns against assuming cyclic order is always easy. On palvelin,
`T = 2` cyclic has 0.904–0.923 aggregate misses/dispatch, whereas `T = 4` cyclic is low.
On the Pi, cyclic `T = 4` through `T = 64` is near 1 miss/dispatch. Its `T = 64` shuffled
variant is slightly faster and has fewer misses than cyclic: the summed
six-pair differences are −393,609, −390,637 and −393,088 misses for the three
seeds. All three effective costs correctly remain **inconclusive**, with signed
differences retained. This is not a failed functional test or proof of a
particular predictor design.

Test 1's effective extra cycles per additional miss ranges across seeds are
21.48–21.57 (licepad), 21.39–21.46 (palvelin), 20.49 (seuranta, rounded), and
24.72–24.77 (taistelu). Other workloads differ: on the Pi, Test 2 is about
15.43–15.44 and Test 5 about 17.21–17.25. These quantities describe their paired
workloads and event populations; they do not estimate a universal recovery
latency or rank cores independently of compiler, layout and environment.

## Counter and duration checks

Hot-loop branch totals were independently counted from the checked loop
structures. The expectations used are:

- Threshold and decision kernels: `2 × work + reps`.
- Dispatch: `3 × calls` (indirect call, leaf return, loop branch).
- Pattern kernels: `N × blocks × passes + blocks × passes + passes`.
- Loop exits: `iters + loops`.

These exclude entry/exit and measurement-wrapper branches. Test 4's branchless
rows are excluded from this particular count check. For the three x86 binaries,
every measured branch total tested exceeds the corresponding hot-loop count
by less than 24 parts per million. This is strong construction/count agreement
for these cases, including WSL2; it is not proof of individual miss attribution.

On the Pi, both loop bodies agree closely (largest surplus 38.1 ppm), while
other workloads show much larger surpluses: up to 18.79% in Test 1, 25.92% in
Test 2, 35.55% in Test 3, and 12.93% in Test 5. These observations are consistent
with a speculative event including branches beyond the retired path. The
cause is not isolated here. **Do not use raw `0x12` as a retired-total oracle**,
or present Pi percentages as retired-branch miss percentages.

Research trial timing ranges are also informative:

| Host | Shortest Test 5 trial | Median within-row `(max−min)/median` time range, research |
| --- | ---: | ---: |
| licepad | 1.321 ms | 1.58% |
| palvelin | 1.366 ms | 4.66% |
| seuranta | 5.649 ms | 3.56% |
| taistelu (WSL2) | 0.430 ms | 9.79% |

The within-row ranges include adaptation as well as timing noise. All trials
were retained. These durations do not replace a duration-scaling/empty-wrapper
experiment: the campaign did not vary the measured-work budget independently,
so timer/perf overhead amortization is not independently established by it.

## Acceptance decision and remaining work

The missing replacement-hardware-artifact task for Stages 2–3 is satisfied for
these recorded configurations. Keep the revision-4 workload and profiles
unchanged; proceed with Stage 4's checked emission and independent byte/graph
validation. The evidence does not reveal a functional failure that requires a
new benchmark revision.

Retain explicit limits: native compiler coverage here is GCC, native AMD is
absent, only one static layout per machine was measured, cache residency is
unmeasured, event attribution is aggregate, and no universal steady-state or
capacity claim is supported. Fresh Clang hardware runs, native AMD runs,
duration-scaling controls and layout replication would expand acceptance;
they are not prerequisites for starting the Stage 4 implementation. The old
pilot exports remain unavailable and their historical numerical statements
have not been recreated exactly by this campaign.

## Local archive identities

The archives and extracted raw artifacts stay local and are excluded from
Git. The hashes below identify precisely what this analysis used; the derived
report cannot replace the originals for future full verification.

| Archive | SHA-256 |
| --- | --- |
| `hardware-evidence-licepad-20261101-002744.tar.gz` | `ed64c60ff3c40117a10e64e3d32c045e4c8c0342ba3b78dec6b7e143894d93e8` |
| `hardware-evidence-palvelin-20261101-002451.tar.gz` | `12cae5411d435242551c4ee9cf76fcf20a69789cfbbd00cd7c72f333d7ec300b` |
| `hardware-evidence-seuranta-20261101-002605.tar.gz` | `56812543061dd7960333c3f6bcc51ee8e26151f52863564a3a4617a764491038` |
| `hardware-evidence-taistelu-20261101-002448.tar.gz` | `8dd78a48645c66206b7d877f4aa991394802de0ef688a3906c752542b7aab2ca` |
