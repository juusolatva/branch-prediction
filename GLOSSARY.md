# Branch benchmark glossary

This context describes controlled branch workloads, their measurements, and the evidence used to interpret comparisons.

## Language

### Experiment and measurement

**Benchmark revision**:
The identity of a measurement protocol, including its workloads, preparation, comparisons, and summaries; results from different benchmark revisions are not directly comparable.
_Avoid_: Release version as a synonym for benchmark revision.

**Test**:
A named experiment containing variants and any comparisons between them; it is identified by its test id (such as `pattern-matrix` or `loop-exits`) and the benchmark revision, because a test number can be reused for a different experiment.
_Avoid_: Kernel, variant, or run as a synonym for test; a bare test number without its revision.

**Skipped test**:
A selected test that measures nothing because the run's settings violate its size rule (such as a `--size` that is not a multiple of the test's period or target count); it registers no variants.
_Avoid_: Skipped variant as a synonym for skipped test.

**Run**:
One execution of the selected tests with a shared set of experiment settings.
_Avoid_: Trial or pass as a synonym for run.

**Profile**:
A predefined selection of pattern-matrix and loop-exit configurations, including their training and work budgets.

**Kernel**:
The workload routine exercised by a variant; the same kernel can serve several variants or tests.
_Avoid_: Test or variant as a synonym for kernel; kernel for the operating-system kernel without saying so.

**Kernel backend**:
The implementation a kernel was built from: hand-written assembly that fixes its branches, or a C fallback whose branches depend on the compiler.
_Avoid_: Assuming every build runs the same instructions for a kernel.

**Variant**:
One configuration within a test, defined by its workload, input, and experiment parameters; it can participate in more than one comparison or be skipped without measurements.
_Avoid_: Trial as a synonym for variant.

**Skipped variant**:
A configured variant registered with zero work, no trials, and an explicit skip reason (such as exceeding the point budget or lacking a kernel in this kernel backend).
_Avoid_: Failed trial, omitted variant, or skipped test.

**Trial**:
One timed kernel invocation for a variant, with its elapsed time, computed result, and any usable hardware counts; preparation is outside the trial's measured interval.
_Avoid_: Pass, training run, or repetition without specifying the unit.

**Usable counts**:
A trial's hardware counts when its counter group started, stopped, was read, and ran successfully; a trial without usable counts keeps its elapsed time but is excluded from counter summaries.
_Avoid_: Treating an open counter as proof that every trial's counts are usable.

**Pass**:
One complete traversal of a variant's input, in tests whose kernels traverse an input repeatedly; a trial can contain multiple passes.
_Avoid_: Trial as a synonym for pass.

**Training**:
Untimed workload execution immediately before a trial, giving the predictor recent experience of that variant without resetting prior predictor state.
_Avoid_: Predictor reset or guaranteed steady state.

**Paired comparison**:
An ordered comparison of variants A and B using matched trial indices and alternating measurement order; one variant may belong to several paired comparisons.
_Avoid_: Trial pair when referring to the whole comparison.

**Trial pair**:
The two measured observations, one from A and one from B, at the same trial index within a paired comparison.
_Avoid_: Paired comparison when referring to an individual pair of observations.

**Representative trial**:
The actual trial with the median elapsed time across all measurements of a variant, including its different comparisons; an even trial count uses the lower middle trial, and its time and counts remain together.
_Avoid_: Average trial, per-counter median.

**Pooled row**:
A reported variant row whose representative trial and fastest–slowest range are drawn from the pooled trials of multiple paired comparisons (such as the revision-4 Test 2 shuffled and Test 4 branch rows); each comparison's ratio and effective cost still use only that comparison's trial pairs.
_Avoid_: Assuming every reported row contains exactly -n measured trials, or that pair statistics are pooled.

**Work per trial**:
The workload quantity used to normalize a variant's measurements: processed elements across all passes, indirect calls, data-branch executions, or completed executions of an inner loop (not its iterations), depending on the test.
_Avoid_: Branch count as a synonym for every work unit.

**Reference result**:
The expected value computed independently of the measured kernel, against which every measured observation's result is checked.
_Avoid_: Balanced reference as a synonym for reference result.

### Branch workloads and patterns

**Static branch site**:
One branch instruction at a particular code location, regardless of how many times it executes; several sites can encounter identical condition streams.
_Avoid_: Branch execution or distinct pattern as a synonym for static branch site.

**Hardware branch**:
A user-mode control-transfer instruction (including loop branches, function calls, returns, and indirect jumps) counted by the hardware branch event; whether that event counts retired or speculatively executed branches depends on the architecture and the event used.
_Avoid_: Data branch as a synonym for total hardware branches; assuming the same event population on every CPU.

**Data branch**:
A conditional branch whose direction depends on an input value, distinguished from branches that control traversal or repetition.
_Avoid_: Every conditional branch as a synonym for data branch.

**Indirect branch**:
A call or jump whose target address comes from a register or memory location rather than an immediate displacement; returns also have dynamic targets but are predicted separately and are not counted as indirect branches here.
_Avoid_: Conditional data branch as a synonym for indirect branch.

**Indirect dispatch**:
Selecting a target from a table by a loaded index and calling it through one indirect call site; the index load, the call, the target's return, and the loop branch are all part of the dispatch workload.
_Avoid_: Treating the indirect call as the only branch in the dispatch workload.

**Bias**:
The fraction of input conditions that are true; it describes frequency without specifying their order, the fraction of taken branches, or a misprediction probability.
_Avoid_: Miss rate or taken rate as a synonym for bias.

**Ordering**:
The arrangement of an unchanged collection of input values, such as periodic, clustered, cyclic, sorted, or shuffled order.
_Avoid_: Different bias as a synonym for different ordering.

**Per-site stream**:
The sequence of source-condition values encountered by one static data-branch site; true and false describe the source condition, which need not match taken and not-taken branch directions.
_Avoid_: Taken-branch stream as a synonym for condition values.

**Pattern word**:
A finite sequence of condition values repeated to form a per-site stream; different sites may share a word, and a word may itself contain a shorter repeating pattern.
_Avoid_: Unique pattern when distinctness has not been established.

**Word length**:
The configured number of condition values in a pattern word; for example, the word 01010101 has length eight even though its fundamental period is two.
_Avoid_: Fundamental period as a synonym for word length.

**Fundamental period**:
The length of the shortest prefix whose whole repeats reproduce the entire pattern word; it always divides the word length, so a word with no such shorter prefix has a fundamental period equal to its length.
_Avoid_: Configured word length when a shorter repeating sequence exists.

**Matrix cell**:
A pattern-matrix input configuration comprising a static site count, word length, blocks per pass, and pattern family; the same cell can be measured at several training exposures.
_Avoid_: Point budget or matrix group as a synonym for matrix cell.

**Pattern family**:
The rule that generates a matrix cell's per-site streams: independent random words (the main family) or one of the controls.
_Avoid_: Word length or bias as a synonym for pattern family.

**Control**:
A pattern-matrix cell with a known construction (constant, alternating, de Bruijn, or balanced reference), measured at one site and one training exposure to anchor the random-word matrix.
_Avoid_: Calling a control's result a predictor property.

**Matrix group**:
A set of random-word matrix cells sharing one list of site counts, one list of word lengths, and one block count, so each site count keeps one data footprint across word lengths; each group is reported as its own matrices per training exposure.
_Avoid_: Matrix cell or profile as a synonym for matrix group.

**Block**:
One step through a pattern-matrix input, supplying one condition value to each static data-branch site.
_Avoid_: Pass or pattern word as a synonym for block.

**Training exposure**:
The immediate untimed preparation for a pattern-matrix trial, expressed as complete configured word lengths per site; it is an additional preparation amount rather than a total or a guarantee of convergence.
_Avoid_: Cumulative exposure, fundamental-period count, or steady state as a synonym for training exposure.

**Cumulative exposure**:
The number of executions per site of a particular pattern kernel before a trial's timed invocation, including its immediate training and earlier training and measured calls across variants in the run.
_Avoid_: Training exposure for the current variant alone.

**Point budget**:
The maximum data-branch executions allowed for one pattern-matrix trial together with its immediate training; an over-budget configuration remains a skipped variant.
_Avoid_: Whole-run budget or measured work alone.

**Balanced reference**:
The pattern-matrix control consisting of one shuffled word with exactly equal numbers of true and false conditions.
_Avoid_: Reference result or guaranteed unpredictable pattern.

**Loop trip count**:
The number of inner iterations in each completed loop of the loop-exit workload; changing it changes the work per completed loop.
_Avoid_: Predictor limit as a synonym for an observed transition at a trip count.

**Generated layout**:
Machine code that the benchmark emits, validates and maps at run time for the branch-throughput workload: N sites of one kind at a fixed spacing and placement, a flag setup, and a counted closure that repeats the traversal.
_Avoid_: Kernel compiled from source, or a layout whose bytes were not validated before execution.

**Site kind**:
What every site of one generated layout contains: an unconditional jump, a conditional taken branch, a conditional not-taken branch, or a fill site (a no-operation instruction of the not-taken site's length, with no branch).
_Avoid_: Branch type for the fill kind, which has no branch.

**Traversal**:
One pass through all sites of a generated layout from the first site to the closure; work per trial is sites times traversals.
_Avoid_: Pass (a data workload's walk over its input) or loop iteration.

**Route**:
The order in which a generated layout's sites are visited in one traversal: sequential, or a seeded permutation that starts at the first site and visits every site exactly once before the closure.
_Avoid_: Random jumps, which suggests sites can repeat or be skipped.

**Site spacing and placement**:
The distance in bytes between consecutive sites of a generated layout, and the offset of the first site from a 64-byte line start within its page-aligned mapping.
_Avoid_: Alignment as a synonym for placement, or an address that includes the run-time mapping base.

### Comparisons and interpretation

**Paired time ratio**:
The sum of B's elapsed times divided by the sum of A's elapsed times within one paired comparison; a value below one means B is faster.
_Avoid_: Ratio of representative times.

**Effective extra cycles per additional miss**:
The sum of signed cycle differences (B − A) divided by the sum of signed miss differences across trial pairs whose trials both have usable counts, in the one selected equal-work, same-kernel comparison of a test; it requires both counters, at least one such pair, and at least 1000 additional misses per pair. Short form: effective cost.
_Avoid_: Pipeline recovery latency, universal misprediction penalty, or branchless-versus-branch cost.

**Inconclusive effective cost**:
An effective cost whose summed miss difference is below the resolution threshold, reported with its raw cycle and miss differences instead of a ratio; the comparison's time ratio is still reported normally.
_Avoid_: Zero cost, negligible misprediction penalty, or inconclusive comparison.

**Miss percentage**:
Measured hardware misses as a percentage of measured hardware branches, meaningful only when both counters describe the same known event population.
_Avoid_: Bias or percentage of data branches mispredicted as a synonym for the aggregate miss percentage.

**Cycles per site**:
Measured cycles divided by the site executions of a branch-throughput trial; it includes the flag setup, closure and executed padding of the construction, and its inverse is sites per cycle.
_Avoid_: Branch latency, port count, or pure branch-unit throughput.

**Working-set curve**:
Cycles per jump of generated jump chains against their jump count, spacing and route; a step in it is an observed transition of that construction.
_Avoid_: Branch target buffer size, cache size or any table capacity read from a step.

**Misses per data branch**:
Aggregate measured hardware misses divided by the known data-branch executions in a pattern-matrix trial; the numerator also includes loop and other branches in the measurement window.
_Avoid_: Per-site miss rate or attributed data-branch misses.

**Effective user-cycle rate during measurements**:
Total measured user-mode cycles divided by total elapsed wall time over trials with usable cycle counts, excluding training; preemption and operating-system kernel time can lower this rate.
_Avoid_: Core clock, boost clock, or instantaneous frequency.

**Code layout**:
The arrangement of a workload's instructions and branch sites in memory, including their placement and spacing; a different layout is a separate experimental source of variation from input seed and repeated trials.
_Avoid_: Predictor capacity inferred from one placement.
