# Plan for improving branch-bench

Repository context: this roadmap continues in `branch-prediction` (developed privately as `branch-bench-private` before it was renamed and made public), created from `branch-bench` (previously `branch_bench`). The `branch-bench` repository remains at version 1.0.0. The release stages below concern continued development here.

Status (2026-11-05): historical roadmap with Stages 1–3 shipped in benchmark
revision 4. Stage 4's development-only layout foundation is complete, including native
AArch64 and static execution in CI (2026-11-05). Test 7 (branch throughput)
shipped in benchmark revision 5 and Test 8 (taken-branch working set) in
revision 6; placement replication, front-end diagnostic groups and Stage 5
remain proposed. Current implementation guidance is
in README.md and AGENTS.md; do not replay historical implementation steps.

The audit follow-up validates every measured checksum, enforces complete
export/report structure, adds independently reconstructed per-site Test 5
statistics and an optional final-binary ELF manifest, and corrects protocol
wording. These are validation/metadata changes; workloads remain revision 4.
The manifest is required evidence for future Stage 4 layout experiments.
Runtime addresses under ASLR, placement replication and emitted-code graph
validation remain Stage 4 work.

The original i5-8350U/Pi pilot exports remain unavailable. Replacement evidence
from 2026-11-01 now covers native i5-8350U, i7-4770 and Raspberry Pi 4 GCC
builds, plus Ryzen 5 9600X under WSL2: standard/research profiles, three seeds,
six trials, 24 runs with matching reports, exports, manifests and binaries.
[The analysis](docs/hardware-evidence-2026-11-01/README.md) records archive hashes,
checks and acceptance limits. Raw archives remain local, excluded from Git.
This closes the missing replacement-evidence task for those configurations;
it does not certify native AMD, native Clang, layout replication or universal
steady-state training. The revision-4 profiles remain unchanged.

PRNG/profile identity and expanded Test 5 budgets now have explicit export
fields. Richer model-specific PMU configuration and code-validation artifacts
remain gates for future diagnostic events and generated code. The static
manifest identifies bytes/layout; it does not certify code generation.

Baseline: commit `0c07d1ae4fd3e02c999050eca5419ba9946fb20f`.

## 1. Goal and release scope

Make branch-bench produce reproducible measurements whose interpretation follows from the executed machine code, workload, training protocol, and available performance counters.

Retain and improve Tests 1–4. Replace Test 5's narrow period sweep with a controlled pattern-learnability matrix, keeping de Bruijn patterns as controls. Replace the current Test 6 with a loop-exit test. Add four further tests in stages, for ten tests in total. Reintroduce correlation experiments only as the last, explicitly experimental test.

The first release contains six tests. The second adds branch throughput and taken-branch working-set experiments. Calls/returns and correlation reach follow only when their measurement controls are validated on hardware.

The default selection remains Tests 1–4. Changes to kernels, inputs, warm-up, or aggregation create a new benchmark revision, even when test numbers remain the same. Historical results remain historical; retaining the default selection does not establish numerical comparability with the old implementation.

### Priority and final test numbering

Priority describes usefulness and implementation value. Test numbers preserve the familiar first four tests.

| Priority | Test | Purpose | Release |
| --- | --- | --- | --- |
| 1 | 1 — Threshold sum | Predictable versus shuffled conditional filtering | First |
| 2 | 4 — Branch versus branchless | Whether a specific scalar branchless implementation helps | First |
| 3 | 3 — Indirect dispatch | Sensitivity to target count and target sequence | First |
| 4 | 5 — Pattern learnability | Sensitivity to period, static branch count, and training | First |
| 5 | 2 — Bias and ordering | Separate outcome frequency from sequence structure | First |
| 6 | 6 — Loop exits | Prediction behavior across loop trip counts | First |
| 7 | 7 — Branch throughput and density | Throughput under controlled branch type and placement | Second |
| 8 | 8 — Taken-branch working set | Front-end behavior as branch and code footprints grow | Second |
| 9 | 9 — Calls and returns | Call/return throughput and depth sensitivity | Later |
| 10 | 10 — Correlation reach | Whether injected path information helps a later probe | Experimental |

## 2. Findings that the implementation must address

The supplied research and `bp_proto.c` provide hypotheses and construction ideas. Their recommendations are not substitutes for validating the resulting benchmark.

| Finding | Required response |
| --- | --- |
| C conditions can become conditional moves or arithmetic, particularly with Clang | Verify data-dependent branches in the final binary; use controlled architecture-specific kernels where needed |
| `asm volatile` does not prevent a surrounding C loop from being unrolled or duplicated | Put the complete measured loop under explicit control and verify its static sites and control-flow graph |
| Test 3's sequential and random kernels perform different indexing work at different call sites | Feed both sequences through one table-driven dispatch kernel |
| Test 3's zero-constant leaf has less work than other leaves | Use distinct, nonzero constants and verify uniform leaf instruction shapes |
| Test 2 uses nominally equal probabilities, rather than identical outcome counts | Construct the compared inputs from exactly the same number of zeros and ones |
| Test 4 uses separately generated sorted and random multisets | Derive every comparison cell from the same multiset |
| Current Test 6 includes filler conditionals, inner-loop branches, and exits | Replace it; do not interpret filler iterations as history bits or total miss differences as exact B-branch attribution |
| A fixed branch budget gives large pattern points less training | Record and control complete-period exposure independently from measured work |
| A pattern buffer of `N × L` bytes changes data footprint as the matrix grows | Use bounded sweeps and fixed-footprint controls; separate large-working-set results |
| PMU event names can conceal different branch classes or speculative/retired semantics | Gate derived metrics on known event capabilities and record the actual event configuration |
| The prototype ignores some perf failures and lacks the repository's scheduling-time handling | Extend the repository perf layer; do not replace it with the prototype layer |

Previous checks established functional and code-generation issues, including duplicated prototype jump chains under GCC optimization. They did not establish predictor capacities on the cloud VM. Missing hardware validation remains a release task.

## 3. Measurement contract for every test

Each test must define the following before its kernel is implemented:

1. The question answered and the parameter varied.
2. The invariant input, code, memory, and training properties within a comparison.
3. The input construction, seed derivation, and expected functional result.
4. The static branch sites, branch types, condition sources, and actual code footprint.
5. The dynamic work count and every denominator used in reporting.
6. The training protocol, measurement order, and prior exposure retained between trials.
7. The PMU capabilities required for each derived metric.
8. The positive controls, reference cases, and reasons a result can be inconclusive.
9. The permitted interpretation and known confounders.
10. The functional, code-generation, and hardware acceptance checks.

Maintain a kernel descriptor containing a stable ID and revision, architecture/backend, entry and code extent, static sites by type, work-count rules, input layout, and alignment policy. Validate the descriptor against the binary or emitted bytes. A descriptor generated by the same code as a faulty emitter is not independent verification.

## 4. Shared infrastructure

### 4.1 Controlled kernels and portability

- Keep C99/POSIX support and a self-contained runtime. Use small internal helpers and descriptors rather than introducing a framework or runtime dependency.
- Implement validated x86-64 and AArch64 kernels for tests whose branch structure must survive GCC and Clang. Keep complete hot loops in one assembly block when that is sufficient; account for repetition loops as well as inner loops.
- Use correct read/write operands, early-clobber constraints when outputs are modified before other inputs are consumed, condition-code and memory clobbers, and ABI preservation. Keep setup and dispatch outside the measured inner loop.
- Retain `noinline` boundaries and consume results outside measurement. Do not rely on `noinline` alone to prevent cloning, folding, or loop transformations.
- Allow a verified C backend where appropriate. Mark the backend and validation status in results. An unverified fallback must not silently produce the same diagnostic claims as a validated kernel.
- Keep non-Linux timing-only builds. Unsupported diagnostic kernels must skip with a reason while supported tests continue.
- Use a small executable-code emitter only where controlled layout needs it, principally Tests 8 and 10 and, if needed, Test 9. Static templates are sufficient for the early releases.

### 4.2 Binary and generated-code verification

Extend `.github/scripts/check_kernels.sh` and add focused helpers/fixtures where needed:

- Identify the data-dependent condition and its branch, rather than accepting any forward branch inside a loop.
- Verify static site counts, branch types, targets, loop closure, and absence of unintended clones or unrolling.
- Verify indirect calls remain indirect and distinct leaf addresses survive compiler/linker folding.
- Verify Test 4's branchless kernel has no data-dependent control transfer; allow its documented scalar mask or conditional-selection instructions.
- Decode actual instruction lengths and padding for layout experiments. Calculate dynamic branch counts from the verified graph, including loop-control branches.
- Add negative fixtures for a lost data branch, a loop guard masquerading as a data branch, duplicated assembly bodies, merged targets, and incorrect jump spacing.
- Preserve the ordinary x86 JCC-boundary policy. Layout experiments may deliberately use different placement, but must declare that policy and verify their final bytes without hidden assembler padding.
- Validate generated buffers with an independent decoder in development/CI. Dump code bytes and layout metadata so hardware runs remain inspectable.
- For executable buffers, check size arithmetic, branch displacement ranges, target alignment, and graph termination before execution. Allocate writable memory, emit, synchronize the instruction cache as required, then change to executable permissions. On AArch64 use `__builtin___clear_cache` before execution. Skip cleanly if executable mappings are unavailable.

Assembler syntax, object format, entry requirements, and ABI support are backend-specific. Include applicable control-flow protection requirements in code-generation checks and metadata; do not assume a Linux ELF template works unchanged on every POSIX platform.

### 4.3 Inputs and work accounting

- Generate, shuffle, validate, allocate, and touch input buffers outside timing.
- Derive each input seed from an explicit base seed, test ID, configuration, and seed index. Selecting or reordering tests must not change another test's input.
- Use unbiased bounded draws for shuffling. Keep the PRNG algorithm/version in metadata.
- Preserve identical multisets within comparisons that should differ only in ordering.
- Record actual source-condition frequency and actual jump-taken polarity separately.
- Use overflow-checked arithmetic for sizes, repetitions, branch budgets, and expected checksums. Define accumulator overflow consistently as unsigned modular arithmetic if it is allowed.
- Report elements, dispatches, completed loops, returns, or probes as appropriate. Distinguish tested branches from all executed branches. Include entry/exit and harness contributions when validating PMU totals.

### 4.4 Training and measurement scheduling

Warm up ordinary steady-workload tests even with one measured trial. Do not describe a first invocation as a known cold predictor state.

Use balanced paired scheduling for comparisons: alternate AB and BA pairs, or equivalent ABBA blocks. Train the upcoming variant according to its declared protocol before measuring it. Store pair IDs and actual order. This reduces drift; it does not reset predictor state or eliminate carryover.

Separate three protocols:

| Protocol | Definition | Reporting requirement |
| --- | --- | --- |
| Fixed exposure | Measure after a specified number of complete training periods | Training periods, branch executions, and prior exposure |
| Steady-state candidate | A separate pilot checks stability across increasing exposure | Stability criterion, budget, outcome, and frozen measurement protocol |
| Adaptation | Observe successive bursts after changing a pattern | Burst index, cumulative exposure, old/new pattern identity |

Use fixed exposure as Test 5's foundation. Repeated invocations at the same PCs retain predictor state: record cumulative exposure and do not treat them as fresh replicas. Fresh patterns or placements also do not guarantee a fully reset predictor. If a steady-state pilot is used, define its criterion and maximum budget before collecting results, freeze the subsequent budget, and mark failure to stabilize explicitly.

Choose enough measured work to amortize timer/perf wrapper overhead. Establish this with duration-scaling checks. Preserve the current convention that perf wraps the wall-clock interval and record that the windows differ slightly. Tiny training bursts require separate overhead validation before being interpreted.

### 4.5 PMU capabilities and failures

Retain the current group reads, partial availability handling, enabled/running time deltas, and invalidation on failed reads or ioctls. Extend these rather than importing the prototype implementation.

Store counter availability and semantics with each result, not only in global state. Record event name, PMU/type, config/config1/config2 when applicable, branch class, speculative versus retired meaning, privilege filters, raw count, enabled/running times, scaled estimate, and validity reason.

Use a small baseline group for cycles, branches, and misses. Add instructions only where it fits and is useful. Collect optional diagnostics in small separate groups with their own matched runs. Do not combine counters from separate executions as if they described one execution. Prefer continuously scheduled groups for attribution and training experiments; retain multiplexed estimates with explicit scheduling fractions, but exclude them from claims requiring complete coverage.

Gate metrics by capability:

| Available evidence | Permitted output |
| --- | --- |
| Timing only | Time per declared operation and paired timing comparisons |
| Core cycles | Cycles per declared operation |
| Aggregate branch misses | Aggregate misses per operation; no automatic attribution to one site/type |
| Compatible branch and miss events | Clearly named miss percentage for their matching population |
| Appropriate typed events plus controlled other sites | Conditional, indirect, or return-specific diagnostics as justified by the kernel |

ARM generic and raw events need explicit treatment. A speculative miss event divided by a retired branch count is not a retired-branch miss percentage. Architectural direct-branch events are not necessarily conditional-only, and optional events are not universally implemented. On heterogeneous systems select events for the pinned core/PMU. Do not copy raw encodings between CPU generations or omit extended event fields.

Validate retired branch events against known execution counts. Approximately 50% misses on long random binary input is a sanity check, not a known-count oracle: repeated patterns can be learned. Use multiple seeds, predictable controls, and event documentation. Unsupported, unknown, failed, and measured-zero states must remain distinct.

### 4.6 Repetition, estimates, and uncertainty

Keep every measured trial. A display row may retain the existing representative actual trial selected by median time, but derived comparisons must use the paired observations rather than subtracting unrelated representative rows.

For equal-work matched pairs, preserve signed `delta_cycles` and `delta_misses`. Define the effective-cost summary as the ratio of summed cycle differences to summed miss differences over valid, equally weighted pairs within one configuration. Do not silently drop pairs with negative differences. Require a sufficiently resolved positive denominator before publishing the ratio; retain raw differences when it is inconclusive. For unequal work, normalize explicitly before comparison or reject the pairing.

Label this quantity **effective extra cycles per additional miss**. It is workload-dependent and is not a universal pipeline recovery latency. Avoid a median of unstable per-pair ratios. An absolute minimum miss difference can be a guard, but cannot replace uncertainty analysis.

Separate repeated measurements, independent input seeds, and independent code placements. Report within-configuration spread and between-seed/layout variation separately. Research analysis should resample independent seed/layout units while preserving their paired observations, rather than treating every repeated trial as independent. A single-seed quick run must not imply population-level confidence.

Preserve signed differences and anomalous values. Never clamp correlation improvements to 0–100% in raw results. Undefined ratios and unavailable counters are `null`/n/a, not zero.

### 4.7 Environment and result metadata

- Add CPU affinity selection on supported systems; verify requested affinity. Record an explicit failure rather than pretending the run was pinned.
- Record CPU model and identifying information, logical CPU/core type, architecture, kernel, compiler, flags, benchmark commit/revision, backend, and microcode where available.
- Record virtualization, SMT sibling information, governor/frequency policy where readable, and whether frequency metadata is unavailable.
- Record seed, layout ID/addresses, code/input footprints, parameters, warm-up protocol, work counts, trial/pair order, event configuration, and scheduling fractions.
- Qualify user cycles divided by wall time as an effective user-cycle rate. Preemption and kernel execution can depress it; it is not a precise instantaneous core-frequency measurement.
- Add a versioned machine-readable export, preferably JSON Lines, with metadata, configuration, trial, and summary records. Preserve 64-bit counters losslessly and document the schema. Retain console and Markdown output.
- Keep allocations, file writes, metadata collection, and printing outside measured regions. Derive summaries from the retained trial records and verify that exported observations reproduce them.

## 5. Test implementation specifications

### Test 1 — Threshold sum

**Question:** How does ordering affect scalar conditional filtering of the same byte multiset?

Generate one byte array, copy it, sort one copy, and shuffle the other. Use one shared branch kernel, also used by Test 4, with one data-dependent conditional branch per element plus explicit loop control. Preserve the threshold `value > 128`. For uniformly distributed bytes its expected true fraction is `127/256`; report the actual count instead of calling it exactly 50%.

Use identical lengths, passes, loads, arithmetic, and accumulator types within the pair. Keep input addresses stable where practical, and use buffer-role swaps as a research control for address/cache effects. Optional descending order provides another predictable arrangement, with separate versioned metadata.

Report time/cycles per element, aggregate misses per element, compatible event percentages, and the paired shuffled/sorted comparison. Report effective cost only under the shared validity rules. Sorted versus shuffled also changes the distribution of accumulator updates over time, so this remains a workload measurement.

**Acceptance:** Both orders match an independent reference sum; boundary values 0, 128, 129, and 255 behave correctly; final code contains the intended data branch; every row uses exactly `length × passes` elements.

### Test 2 — Bias and ordering

**Question:** How much do bias and sequence structure affect prediction at one static conditional site?

Reuse a controlled `count_decisions` kernel. For each bias, construct exactly the same counts of zero and one in periodic, clustered, and shuffled arrangements. Start with biases `1/16`, `1/4`, `1/2`, `3/4`, and `15/16`. Use whole construction periods; report or reject incompatible lengths explicitly rather than silently changing them.

Define the periodic word for each bias in code and output metadata. For example, the 1/4 case repeats `1000`; clustered input puts the same total ones together; shuffled input permutes that multiset. Include constant-zero and constant-one controls. Research mode can vary periodic phase and use additional seeds.

Report per-element metrics and comparisons within each bias. Do not predict a universal random miss rate of `p` or assume that a periodic input defeats a particular predictor type.

**Acceptance:** Verify counts, periodic structure, fundamental period, shuffle preservation, and reference checksum. Ensure the same branch PC and work are used within every ordering comparison. Confirm source-one fraction and branch-taken fraction are correctly distinguished.

### Test 3 — Indirect dispatch

**Question:** How does indirect-call behavior change with target count and sequence structure?

Replace the separate arithmetic-index and loaded-index kernels with one kernel that loads precomputed indices and performs an indirect call through the same call site. Compare target counts `1, 2, 4, 8, 16, 32, 64`. At each count, use cyclic and shuffled sequences with exactly equal target frequencies; require whole target-count multiples or explicitly report the chosen valid length.

Create distinct leaf functions using nonzero constants with uniform instruction shapes. Verify their addresses, instruction lengths/shapes, arithmetic, and returns after compilation/linking. Use the same target table, index representation, and accumulator dependency within each pair. Avoid devirtualization and folding. Record code footprint and target placement; repeat placements for layout-sensitive conclusions.

A dedicated monomorphic call site may serve as an additional control because a formerly polymorphic site can retain predictor state. Its different PC is a confounder: it is not a substitute for the matched comparisons at one site.

Report cycles/time per call and aggregate misses per call. Add indirect-call-specific rates only with suitable events and controls. Returns, loop branches, target loads, and the accumulator dependency remain part of this workload.

**Acceptance:** Validate every generated index and equal target counts; compare against a reference computation; verify one intended indirect call site in the hot loop, all distinct targets, uniform leaf bodies, and correct call count. Ensure compiler hardening transformations are detected and recorded.

### Test 4 — Branch versus branchless

**Question:** Does a defined scalar branchless threshold-sum implementation outperform the branch implementation for each ordering?

Prepare one multiset and its sorted/shuffled arrangements, sharing preparation with Test 1. Run all four cells: sorted/branch, sorted/branchless, shuffled/branch, shuffled/branchless. The branch kernel is the same implementation as Test 1.

Define the branchless algorithm as unsigned masking for the initial revision. Permit compiler scalar lowering such as conditional selection when validated and recorded. Treat materially different lowering/backend variants as distinct kernel revisions. Exclude SIMD from this scalar comparison; a vectorized benchmark would be a separate extension.

Report branch versus branchless for sorted input and for shuffled input directly. Also report the branch kernel's shuffled/sorted comparison. Do not call branch-minus-branchless cycles divided by misses a pure misprediction penalty: their instruction streams differ.

**Acceptance:** All four cells match the same reference sum, including threshold boundary cases. Validate the data branch in the branch kernel and absence of data-dependent control flow in the branchless kernel. Balance the four-cell schedule across trials and record its order.

### Test 5 — Pattern learnability matrix

**Question:** How does the measured workload respond to period, number of static conditional sites, training exposure, and placement?

Use fixed kernels for `N = 1, 4, 16, 64, 256, 512` static data branches per block. Each site reads its own pattern bit. Use block-major storage, `data[block * N + site]`, and explicit assembly loop control. Record all non-data branches as part of the construction. Verify that every branch consumes its designated stream.

Start standard-profile development with a bounded matrix: `N = 1, 4, 16, 64` against `L = 8, 16, 32, 64, 128, 256`, plus `N = 256, 512` against `L = 16, 32, 48`. These are initial profile choices to validate for runtime and usefulness before release, not CPU capacity assumptions. Research sweeps add intermediate lengths such as 12, 24, 96 and longer periods through 65536, subject to explicit work and memory budgets. Do not make the full Cartesian product the default.

Use reproducible independent random words as the main pattern family. Record each stream's bias, fundamental period, and duplicate-pattern statistics. An `L`-bit random word may have a shorter fundamental period; 512 streams of length 8 cannot all be unique because only 256 words exist. If an exact-period or balanced-pattern family is added, give it a separate ID and document the conditioned sampling distribution. Never silently reject patterns until a desired hardware outcome appears.

Keep constants, alternating patterns, and validated de Bruijn sequences as controls. The existing de Bruijn generator/validator can be retained after functional review. A long random reference is useful, but no fixed length, including 65536, proves unlearnability on every CPU.

Separate period sweeps at fixed `N`, branch-count sweeps at selected `L`, and large-working-set experiments. For fixed-footprint period controls, tile patterns into the same input length, divisible by all compared periods, while keeping the kernel and wrap behavior identical. Bound this length; split incompatible period groups instead of allocating an enormous least-common-multiple buffer.

Record data and code footprints. `512 × 65536` bytes is 32 MiB, so a full-size point changes cache behavior substantially. Cache residency must be supported by measurements/controls rather than inferred from allocation size alone. Keep large-buffer results separate from compact-pattern comparisons.

Training must count complete periods per site. Measurement must contain enough complete periods and total work to amortize overhead. A fixed execution budget alone is insufficient. Use an explicit fixed-exposure series, with pilot values such as 8, 64, and 512 periods, to identify continued learning; choose and freeze the release profile after pilot validation. Budget exhaustion produces a skipped/inconclusive point with a reason, not a silently reduced training protocol. Record cumulative exposure across repeated invocations.

Report cycles and aggregate misses per data-branch execution, where tested executions are `N × blocks × passes`, with loop-branch contamination clearly identified. Use typed/site-controlled attribution only where supported. Present learning curves and miss-rate surfaces; do not label a knee as physical table capacity, entry count, or exact history length.

**Acceptance:** Reconstruct per-site streams independently; validate bias, period, duplicates, and checksum; verify exactly `N` static data sites and exact dynamic work; compare fixed-footprint controls; repeat seeds and selected placements; show exposure checks for any row called approximately steady.

### Test 6 — Loop exits

**Question:** How does prediction of a counted loop change with its trip count?

Replace the existing correlation-distance test with a small counted loop. Use a runtime trip-count input so the same branch PC and body serve all counts. Implement the measured inner and outer loops explicitly; prevent unrolling, constant-specialized clones, or compiler replacement of the loop with arithmetic.

For an inner loop that decrements after each body execution and branches while nonzero, one completed loop at count `C` executes `C` inner conditional branches: `C - 1` taken and one not taken. Include the outer branch and invocation overhead in total branch accounting.

Use a dense sweep from 2 through 160, then 192, 256, 384, and 512 in research mode; select a smaller standard sweep after pilot runs. Include `C = 1` as a correctness/control case. Repeat with a small second body shape only as a separately identified control. Keep enough outer loops at every count to observe exits reliably and report the actual work instead of comparing raw times across different work amounts.

Report cycles per inner iteration and aggregate misses per completed loop. The latter includes outer-loop and wrapper contributions unless attribution is established. Published loop limits are reference observations, not expected assertions or architectural guarantees.

**Acceptance:** Check total iterations and checksum; verify a stable inner branch PC across counts and both loop-control structures; validate dynamic branch totals where compatible counters exist; inspect exposure dependence and nearby counts before describing a transition.

### Test 7 — Branch throughput and density

**Question:** What throughput does the front end sustain for controlled branch types and layouts?

Build separate unconditional-taken, conditional-taken, and conditional-not-taken kernels. Make conditional operands ready without data-cache misses or a long dependency chain dominating the experiment. Specify setup instructions and flag dependencies. Avoid adding a serial accumulator update to every branch merely to keep the kernel alive.

Vary branch count, spacing, and placement relative to fetch/cache boundaries. Use a small resident body and larger bodies as separately labeled configurations. Taken targets must skip actual bytes; a branch to the immediately following instruction is a separate special case. Record executed versus skipped padding and all loop-control instructions.

Use only encodings legal for each architecture and spacing. Keep the branch type, encoding size, and executed non-branch work explicit when comparing layouts.

Report cycles per tested branch and tested branches per cycle alongside aggregate miss counts. Describe throughput of the full construction. A low miss count does not exclude target-delivery or instruction-fetch bottlenecks, and throughput does not directly reveal the number of execution ports.

**Acceptance:** Decode every layout; verify outcomes, distances, static/dynamic counts, and branch boundaries; confirm that bookkeeping/dependencies do not set the observed limit through matched controls; repeat selected placements.

### Test 8 — Taken-branch working set

**Question:** How does taken-branch throughput change as branch count, spacing, target order, and code footprint grow?

Generate direct-jump chains with explicit repetition/termination control. Sweep branch counts from approximately 16 to 32768, adding points around observed changes. Vary legal spacing, for example 4, 8, 16, 32, and 64 bytes where the chosen encoding fits. Compare sequential target order with permutations that form one complete visiting cycle.

On x86, an arbitrary long-distance permutation cannot generally fit the same slots as two-byte short jumps. Use compatible encodings for matched comparisons, or identify the encoding change as another factor. On AArch64 validate instruction alignment and branch displacement limits. Record actual bytes, pages, branch/target addresses, closure instructions, and the exact control-flow graph.

Verify that each intended node is visited exactly once per traversal, and that the special termination node exits after the requested number of traversals. Include its branches in the dynamic denominator. Do not repeat the prototype's assumption that a source `.rept N` implies `N` hot static branches after compilation.

Use count, spacing, placement, and target-order sweeps to investigate transitions. Where available, collect suitable redirect/front-end events in separate validated groups. A timing knee may involve the BTB, instruction cache/TLB, decoded-op cache, or fetch bandwidth. Near-zero branch misses do not prove that target delivery is free.

Report working-set curves and supported observations. Do not automatically write MSRs or change system predictor/cache controls. Any separately arranged lab experiment that changes such controls needs its state recorded and is not part of the ordinary benchmark.

**Acceptance:** Independently decode the graph and actual footprint; verify traversal/termination counts and legal encodings; repeat placements; investigate changes with multiple spacing/footprint controls before assigning a mechanism.

### Test 9 — Calls and returns

**Question:** How do call/return throughput and return prediction vary with nesting depth and layout?

Implement a shallow call/return throughput case separately from a depth sweep. Use real calls and returns, explicit ABI-correct stack handling, and distinguishable return addresses. Prevent tail calls and compiler elimination. Count actual hardware call nesting, including root/wrapper calls that contribute to depth.

Begin with a validated linear nested-call construction over depths through 256. Treat additional randomized return-address sequences as separate controls with precomputed choices; include their selector branches in accounting. Record stack footprint, code footprint, and placement. Include a layout with call/return sites separated by at least a cache line where testing spacing sensitivity is relevant.

Report cycles per pair for shallow throughput, and return-specific misses per return where the event is available and validated. With aggregate events, report aggregate workload measurements only. A recursive-versus-flat subtraction does not isolate return misses because their branch structures differ.

Do not estimate RAS capacity with `depth - 2 × misses`. Accurate deep returns can reflect fallback predictors, and a transition can depend on call-site layout and prior state.

**Acceptance:** Verify stack restoration, register preservation, calls/returns, actual maximum depth, and total returns. Validate controls and typed-event behavior on hardware before releasing return-specific conclusions. Test emitted/assembly stack behavior independently because sanitizers do not fully instrument it.

### Test 10 — Correlation reach, experimental

**Question:** Can information injected through one branch's target help predict a later conditional probe after a controlled path?

Use an indirect branch to one of two targets selected from precomputed bits, followed by `K` distinct taken direct branches and one conditional probe. Compare a probe outcome correlated with the injection bit against an independent reference with matched outcome counts and memory access structure. Keep separate input buffers with the same aliasing/layout in both variants; do not compare an aliased `fn(a, a)` call with a non-aliased `fn(a, b)` call.

Hold injection/probe PCs fixed across distance changes where practical by reserving a code region and controlling the intervening route. Count every route, merge, and loop branch that can affect history. If a backend cannot keep endpoints fixed, record the changed addresses and require layout replication. Rewriting code requires the same cache-synchronization and training protocol for every variant.

Use coarse distance sweeps followed by fine sweeps around reproducible changes. Repeat injection target address differences, input seeds, and code placements. Begin every configuration family with a near-distance correlated positive control and an independent reference. Failure of the positive control makes a reach claim inconclusive, not evidence of short history.

Typed conditional events can exclude indirect-injection misses but still include conditional loop branches. Design and validate those contributions. Preserve raw signed differences; do not divide by an assumed universal 0.5 misses per probe or clamp percentages. Report the measured reference and any normalization explicitly.

Describe the result as correlation reach for this construction. Neither a sharp transition nor its distance proves exact history bits, predictor table count, or the same history-update rule across vendors.

**Acceptance:** Verify routes, branch types/counts, fixed endpoint addresses or documented exceptions, matched buffer accesses, and intended probe sequences. Require functioning controls, adequate attribution, multiple seeds/layouts, and real-hardware evidence before presenting reach summaries.

## 6. CLI, profiles, and compatibility

- Preserve `-t`, `--hard`, `--size`, `--reps`, `-n`, and Markdown output where their meanings remain valid. Document test-specific work units; do not silently reuse array length as a different diagnostic parameter.
- Add explicit base-seed, CPU-affinity, profile, and machine-readable-output options. Add diagnostic parameter selection only with validation, overflow checks, and complete report metadata.
- Provide `quick`, `standard`, and `research` profiles. Quick supports functional checks and exploratory timing; standard uses a bounded documented configuration set; research enables broader sweeps, seed/layout replication, and exposure studies. All expanded parameter values and budgets must be exported.
- Keep default test selection at 1–4. Let `--hard` select all implemented stable tests; experimental Test 10 requires explicit selection until promoted. Print the resolved test set and skips. Update the old meaning of `--hard` in help and documentation when this changes.
- Validate memory/work budgets before execution. Report skipped points and reasons. Do not silently truncate periods, reduce training, or change bias to fit a budget.
- Introduce benchmark, kernel, profile, and output-schema revisions. Reusing Test 6 for loop exits requires an explicit migration note. Old correlation results must retain their old identity.
- Keep historical `RESULTS.md` data intact. Add new results under clearly versioned sections when collected. Do not relabel or regenerate old measurements.
- Update `README.md` and `AGENTS.md` with each implemented behavior change. This plan's proposed changes to warm-up, output, counter groups, and CLI require corresponding updates to their current implementation guidance; writing this plan alone changes no runtime behavior.

## 7. Implementation stages and completion gates

### Stage 1 — Measurement foundation

- [x] Introduce kernel/work descriptors and per-result counter metadata.
- [x] Retain all trials and implement balanced pairing with explicit training records.
- [x] Add event-capability checks, raw/scheduling metadata, and signed derived differences.
- [x] Add deterministic per-test seeds, affinity support, and versioned machine-readable export.
- [x] Extend code-generation checks and negative fixtures for the early kernels.
- [x] Update perf mocks for partial events, failed reset/enable/disable/read, zero scheduling, multiplexing, incompatible semantics, and unavailable diagnostics.

**Gate:** Existing functional checks still pass; invalid counters cannot produce derived metrics; exported trials reproduce reported summaries; pairing and seed generation are deterministic. Benchmark revision changes are explicit.

### Stage 2 — Tests 1–4

- [x] Share threshold data preparation and the branch kernel between Tests 1 and 4.
- [x] Match Test 2 outcome counts and add the bounded bias/ordering sweep.
- [x] Replace Test 3's unmatched indexing kernels and normalize leaf shapes.
- [x] Add direct branch/branchless comparisons for both input orders.
- [x] Preserve all standard-profile pairs in the hardware-analysis summary, including Test 4's ratio-only branchless comparisons.
- [x] Archive and analyze replacement native multi-machine evidence: GCC on i5-8350U, i7-4770 and Raspberry Pi 4, plus AMD under WSL2 (2026-11-01). GCC/Clang code-generation coverage still comes from CI; these hardware runs cover GCC and the recorded layouts only.
- [x] Update documentation, CLI/report fixtures, and comparison labels.

**Gate:** Independent references, intended branches/calls, equal-work comparisons, and denominator checks pass. Clang acceptance changes from detecting known lost branches to requiring the new validated kernels to preserve them. Different machine-code backends are identified, not assumed numerically interchangeable.

### Stage 3 — First six-test release

- [x] Implement bounded Test 5 sweeps, pattern validators, exposure records, and fixed-footprint controls.
- [x] Retain de Bruijn controls with accurate learnability labels.
- [x] Replace old Test 6 with same-PC loop-exit experiments.
- [x] Pilot and freeze standard-profile grids, exposure budgets, and measurement lengths.
- [x] Collect and analyze replacement hardware evidence (2026-11-01); preserve local archives and document their hashes and limitations. Fixed exposure remains explicit: the Pi still changes between 64 and 512 periods, and repeated trials retain predictor state. Historical pilot exports remain unavailable.
- [x] Publish the version migration notes and a reproducible example report/export.

**Gate:** Every first-release test has a complete measurement contract. No standard output claims physical predictor capacity or pure recovery latency. Test 5 reports unresolved training/cache effects; Test 6 reports its actual loop construction. Hardware-specific conclusions are limited to validated events and machines.

### Stage 4 — Layout infrastructure and Tests 7–8

- [x] Implement development-only checked x86-64/AArch64 code emission and independent byte/graph validation ([milestone contract and checks](docs/superpowers/plans/2026-11-01-stage4-layout-foundation.md)). This is a correctness harness, not new benchmark measurements; revision 4 and Tests 1–6 remain unchanged. Native AArch64 execution and static linking have since passed in hosted CI.
- [x] Add branch type/density experiments with controlled conditions and dependencies: Test 7 (revision 5, [milestone contract and pilot](docs/superpowers/plans/2026-11-05-stage4-test7-throughput.md)), with the nop-fill matched control, whole-pair skips and independent re-emission in `check_export.py`. Hardware evidence is one i5-8350U pilot; AArch64 and AMD timing acceptance remain open.
- [x] Add working-set sweeps with matched legal jump encodings and exact termination accounting: Test 8 (revision 6, [contract and pilot](docs/superpowers/plans/2026-11-05-stage4-test8-working-set.md)), rel32 jumps for both orders, seeded single-visit routes rebuilt from the seed by `check_export.py`. Hardware evidence is one i5-8350U pilot; front-end events and other machines remain open.
- [x] Collect and analyze revision-6 hardware evidence for Tests 1–8 on the same four machines ([2026-11-05 analysis](docs/hardware-evidence-2026-11-05/README.md)). Against the archived revision-4 binaries, identical kernels at another line offset differed in Tests 1–4 ratios by up to a third (placement is the best-supported explanation, not isolated). Under WSL2 and on the Pi, some Tests 7–8 layouts kept a run-long slow state that other runs did not reproduce. Both findings raise the priority of layout replication.
- [ ] Add layout replication and optional validated front-end diagnostic groups. `placement-ab.sh` (no revision change) tests placement as the cause of the revision-6 differences: the same kernels at another line offset, alternated in one pinned session, with a same-offset control. The [2026-11-05 A/B](docs/placement-ab-2026-11-05/README.md) on all four machines confirmed line offset as a first-order variable on x86-64 (front-end cost of `count_decisions` at offset 32, Haswell indirect misses for `dispatch_indexed` at offset 0); a 32-byte shift had no effect on the Pi, but the [2026-11-18 `ALIGN=4` A/B](docs/placement-ab-2026-11-18/README.md) showed that the phase within a 16-byte block matters there and explains the Pi's campaign difference. The [revision-7 contract](docs/superpowers/plans/2026-11-18-stage4-layout-replication.md) (decided 2026-11-19) replicates Tests 7–8 layouts over four mappings per row and fixes the asm kernels' inner loops at 64-byte alignment, accepted only after an aligned-build placement A/B on the four machines. The alignment is implemented as `BENCH_REVISION` 7 (2026-11-19) and passed its [aligned-build A/B](docs/placement-ab-2026-11-19/README.md) the same day; the replication is `BENCH_REVISION` 8 (2026-11-20; every Tests 7–8 layout mapped R times, replica summaries and a replica-dependence flag), pending its hardware campaign on the four machines.
- [ ] Update static release-build checks and generated-code skip paths.

**Gate:** Final bytes match the declared layouts; dynamic counts match verified graphs; encoding/padding changes cannot silently alter comparisons. Hardware reports distinguish observed transitions from proposed mechanisms.

### Stage 5 — Tests 9–10

- [ ] Implement and validate ABI-correct call/return kernels and depth accounting.
- [ ] Establish return-event support and separate shallow throughput from depth experiments.
- [ ] Implement controlled path injection and probe layouts with matched references.
- [ ] Validate positive controls and conditional-event attribution for correlation experiments.
- [ ] Collect seed/layout/exposure evidence before promoting either diagnostic's stronger summaries.

**Gate:** Return and correlation claims have adequate attribution and working controls. Unsupported hardware receives clearly limited output. Test 10 remains experimental until these requirements are met.

## 8. Validation strategy

Run checks appropriate to each implementation stage, rather than benchmarking every possible matrix point in CI.

| Layer | Required evidence |
| --- | --- |
| Functional | Independent reference calculations, input invariants, work counts, overflow/range handling, and ABI checks |
| Code generation | GCC/Clang and x86-64/AArch64 branch/call structure, counts, layouts, and negative fixtures |
| Perf/reporting | Mocked complete/partial/missing counters, syscall failures, scheduling, semantic compatibility, and export reconstruction |
| Portability | Non-Linux timing build, unsupported-backend skips, failed affinity/executable mappings, and static release builds |
| Runtime correctness | Existing smoke tests, ASan/UBSan/MSan and static analysis where supported; explicit assembly/emitter checks beyond sanitizer coverage |
| Hardware methodology | Known execution counts with suitable retired events, timing-overhead scaling, training checks, seeds/layouts, and matched controls |

Extend `.github/scripts/perf_test.c`, `fake_perf.c`, `smoke_test.sh`, `check_kernels.sh`, and `check_jcc.sh` alongside implementation. Update `.github/workflows/ci.yml` and release checks when kernels or build requirements change. Preserve the existing quality gates without writing tests that merely duplicate the implementation.

Use VM/emulator runs for correctness and code generation. Timing or mock-PMU success in CI does not validate hardware mechanisms. Before claiming cross-vendor diagnostic support, collect evidence on real Intel, AMD, and AArch64 machines for the relevant events and kernels. If a machine is unavailable, record that coverage gap and limit the claim instead of inventing expected values.

Do not use universal numerical assertions such as “random must miss exactly 50%,” “this CPU must have a knee at N,” or “all returns below depth D must be correct.” Hardware acceptance checks construction and interpretation, with published measurements providing hypotheses to investigate.

## 9. Research basis and remaining limits

This plan incorporates the supplied `branch-bench-review.md`, `branch-prediction-research.md`, corrected `review.md`, and `bp_proto.c`, together with the repository review and subsequent plan review. Export-damaged logical operators in the research's embedded C were formatting defects, separate from its substantive claims. The attachments are background material and are not runtime dependencies.

Keep hardware numbers as model-specific, source-qualified observations. In particular, a decoded-op-cache or instruction-cache transition can resemble a BTB limit; indirect target delivery and returns may use fallback mechanisms; published history reconstructions do not automatically apply across generations; and event encodings require the complete PMU definition.

Useful primary references for implementation and interpretation:

- [GCC extended assembly documentation](https://gcc.gnu.org/onlinedocs/gcc/Extended-Asm.html): operand/clobber requirements and limits of `volatile` assembly.
- [Linux Arm PMUv3 driver](https://github.com/torvalds/linux/blob/master/drivers/perf/arm_pmuv3.c): generic event mappings and model-dependent support.
- [Linux Arm common PMU event definitions](https://github.com/torvalds/linux/blob/master/tools/perf/pmu-events/arch/arm64/common-and-microarch.json): event semantics; absence here alone does not prove an architectural event is invalid.
- [Intel perfmon event definitions](https://github.com/intel/perfmon): model-specific masks, extended fields, and event restrictions.
- [AMD Zen 5 Software Optimization Guide](https://docs.amd.com/v/u/en-US/58455_1.00): documented front-end and prediction behavior.
- [Jia Jie's Zen 5 measurements](https://jia.je/hardware/2024/11/11/amd-zen5/): interacting op-cache, instruction-cache, and branch-working-set limits.
- [Chen et al., branch-predictor reverse engineering](https://arxiv.org/html/2411.13900v1): controlled history injection and conditional-probe methodology.
- [Half & Half](https://halfandhalf.cpusec.org/index_files/halfhalf_hoseinyavarzadeh_sp23.pdf): predictor organization observations and their model-specific scope.
- [Agner Fog's microarchitecture measurements](https://www.agner.org/optimize/microarchitecture.pdf): loop and branch observations to use as references, not architectural guarantees.

Pin the document revision or repository commit of any event definition adopted during implementation. The first useful outcome is improved Tests 1–4 with matched work, surviving branches, and reconstructable metrics; the later tests must meet the same standard before joining the suite.
