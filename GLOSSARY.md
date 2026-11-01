# Branch benchmark glossary

This context describes controlled branch workloads, their measurements, and the evidence used to interpret comparisons.

## Language

### Experiment and measurement

**Benchmark revision**:
The identity of a measurement protocol, including its workloads, preparation, comparisons, and summaries; results from different benchmark revisions are not directly comparable.
_Avoid_: Release version as a synonym for benchmark revision.

**Test**:
A named experiment containing variants and any comparisons between them; its identity includes the benchmark revision because a test number can be reused for a different experiment.
_Avoid_: Kernel, variant, or run as a synonym for test.

**Run**:
One execution of the selected tests with a shared set of experiment settings.
_Avoid_: Trial or pass as a synonym for run.

**Profile**:
A predefined selection of pattern-matrix and loop-exit configurations, including their training and work budgets.

**Kernel**:
The workload routine exercised by a variant; the same kernel can serve several variants or tests.
_Avoid_: Test or variant as a synonym for kernel.

**Variant**:
One configuration within a test, defined by its workload, input, and experiment parameters; it can participate in more than one comparison or be skipped without measurements.
_Avoid_: Trial as a synonym for variant.

**Skipped variant**:
A configured variant registered with zero work, no trials, and an explicit skip reason (such as exceeding the point budget or lacking backend kernel support).
_Avoid_: Failed trial or omitted variant.

**Trial**:
One timed kernel invocation for a variant, with its elapsed time, computed result, and any usable hardware counts; preparation is outside the trial's measured interval.
_Avoid_: Pass, training run, or repetition without specifying the unit.

**Pass**:
One complete traversal of a variant's input; a trial can contain multiple passes.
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
A reported variant row whose representative trial and summary statistics are drawn from the pooled trials of multiple paired comparisons (such as Test 2 shuffled or Test 4 branch rows).
_Avoid_: Assuming every reported row contains exactly -n measured trials.

**Work per trial**:
The workload quantity used to normalize a variant's measurements: processed elements across all passes, indirect calls, data-branch executions, or completed inner loops, depending on the test.
_Avoid_: Branch count as a synonym for every work unit.

**Reference result**:
The expected value computed independently of the measured kernel, against which every measured observation's result is checked.
_Avoid_: Balanced reference as a synonym for reference result.

### Branch workloads and patterns

**Static branch site**:
One branch instruction at a particular code location, regardless of how many times it executes; several sites can encounter identical condition streams.
_Avoid_: Branch execution or distinct pattern as a synonym for static branch site.

**Hardware branch**:
Any control-transfer instruction executed by the CPU pipeline (including loop branches, function calls, returns, and indirect jumps) counted by hardware performance counters.
_Avoid_: Data branch as a synonym for total hardware branches.

**Data branch**:
A conditional branch whose direction depends on an input value, distinguished from branches that control traversal or repetition.
_Avoid_: Every conditional branch as a synonym for data branch.

**Indirect dispatch**:
A control-transfer instruction whose target address is resolved dynamically from a register or memory location rather than an immediate displacement.
_Avoid_: Conditional data branch as a synonym for indirect dispatch.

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
The length of the shortest sequence whose repetition reproduces the entire pattern word.
_Avoid_: Configured word length when a shorter repeating sequence exists.

**Matrix cell**:
A pattern-matrix input configuration comprising a static site count, word length, blocks per pass, and pattern family; the same cell can be measured at several training exposures.
_Avoid_: Point budget or matrix group as a synonym for matrix cell.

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

### Comparisons and interpretation

**Paired time ratio**:
The sum of B's elapsed times divided by the sum of A's elapsed times within one paired comparison; a value below one means B is faster.
_Avoid_: Ratio of representative times.

**Effective extra cycles per additional miss**:
The sum of signed cycle differences divided by the sum of signed miss differences across usable trial pairs in a selected equal-work, same-kernel comparison, available when the additional misses are sufficient to resolve it.
_Avoid_: Pipeline recovery latency, universal misprediction penalty, or branchless-versus-branch cost.

**Inconclusive comparison**:
An equal-work paired comparison whose miss difference is insufficient to reliably compute an effective cycle penalty, reported with raw counter deltas instead of a resolved ratio.
_Avoid_: Zero cost or negligible misprediction penalty.

**Miss percentage**:
Measured hardware misses as a percentage of measured hardware branches, meaningful only when both counters describe the same known event population.
_Avoid_: Bias or percentage of data branches mispredicted as a synonym for the aggregate miss percentage.

**Misses per data branch**:
Aggregate measured hardware misses divided by the known data-branch executions in a pattern-matrix trial; the numerator also includes loop and other branches in the measurement window.
_Avoid_: Per-site miss rate or attributed data-branch misses.

**Effective user-cycle rate during measurements**:
Total measured user-mode cycles divided by total elapsed wall time over trials with usable cycle counts, excluding training; preemption and time in the kernel can lower this rate.
_Avoid_: Core clock, boost clock, or instantaneous frequency.

**Code layout**:
The arrangement of a workload's instructions and branch sites in memory, including their placement and spacing; a different layout is a separate experimental source of variation from input seed and repeated trials.
_Avoid_: Predictor capacity inferred from one placement.
