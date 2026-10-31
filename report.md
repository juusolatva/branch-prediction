# Repository review after version 1.1.0

## Follow-up status — 2026-10-31

This is a historical review of `1b4b4a1`. The evidence, line numbers,
validation tables and reproduction scripts below describe that checkout;
they are not claims about the current implementation. Original temporary
artifacts are not durable repository evidence.

The audit-fix branch addresses the code findings with separate commits:

| Finding | Resolution |
| --- | --- |
| Nonmedian checksum validation | Every logged observation is checked against its independent reference before its row/comparisons are published; the checker also rejects inconsistent repeated results. |
| Export completeness | Unique identities, complete selected-test grids, exact comparisons and full trial-index sets are required. Legitimate size and backend skips remain supported. |
| Duplicate visible report values | Duplicate sections, matrix keys, rows, curve headings and comparison summaries are rejected. |
| Code footprint and placement | Optional final-binary ELF64 manifest captures extents, static placement and hashes; export metadata binds the run to it. ASLR runtime PCs and layout replication remain outside this static evidence. |
| Per-site statistics | Test 5 exports each site's ones/L bias and actual period; the checker independently reconstructs statistics from the seed. |
| Protocol wording | Help/banner/report identify per-comparison counts, pooling and Test 5's period-based preparation. |
| Documentation | Source comments and result contribution guidance are corrected; roadmap and stage plans distinguish delivered code, historical steps and open acceptance gates. |

Raw historical pilot exports remain unavailable in this checkout. Fresh
multi-machine acceptance, runtime placement replication and future emitter
validation are still open gates, rather than fixed or newly certified by
this follow-up. See README.md for manifest/statistics usage and plan.md for
remaining work. Original false-acceptance scripts below now fail as intended.

See audit.md’s follow-up verification for checks rerun against the fixes.


Review date: 2026-10-29.

Reviewed changes after `d2224921a52f736cb4599a6a02c5a14fe9da32d3`, through `1b4b4a1753f937288414b1e3fa52422df7009848` (`HEAD` at review time). The baseline is an ancestor of HEAD, so `git diff d222492...HEAD` covers the requested range: 31 commits, 24 changed files, 6,920 insertions and 1,185 deletions. The checkout was clean before the review.

The review used `AGENTS.md` and `README.md` for documented behavior and conventions, and the local `plan.md` for implementation intent. The Standards and Spec reviews ran independently, followed by verification of the findings. Specification omissions below are distinguished from demonstrated validation defects.

## Overall assessment

The changes substantially improve measurement control and reproducibility. They retain measured trials, train variants before measurement, alternate paired execution order, preserve signed counter differences, distinguish counter semantics, and export observations and summaries. Tests 1–4 now compare matched work and inputs through controlled kernels. Test 5 adds explicit period exposure and bounded footprints; Test 6 replaces the earlier correlation experiment with a counted loop-exit workload. Revision and migration documentation distinguishes these measurements from historical results.

I found three validation gaps and two partially implemented specification requirements. No P0/P1 issue or existing kernel arithmetic failure was observed. Passing the current checks does not establish that malformed exports or reports will always be rejected: the reproductions below demonstrate cases that receive a false validation success.

## Standards

### 1. [P2] Duplicate trials are silently discarded during pair reconstruction

Location: [.github/scripts/check_export.py:155](.github/scripts/check_export.py), with missing structural checks at [.github/scripts/check_export.py:104](.github/scripts/check_export.py).

`rebuild_pair()` builds dictionaries keyed by each side's trial index. If an export contains duplicate trial records, later records overwrite earlier ones. `check_structure()` checks that trials refer to registered variants, but does not reject duplicate sequence numbers or duplicate measurement identities. It also does not establish complete trial-index sets against the declared trial count.

This weakens the `AGENTS.md` measurement-log contract: every measured trial is retained, and the export checker “rebuilds every pair record from the trial records.” The checker can instead accept additional observations while silently excluding them from pair reconstruction.

**Verified reproduction:** duplicate all 12 Test 1 trial records in `examples/i5-8350U-standard.jsonl`, preserving their sequence and trial identifiers. Checking this modified export against the unchanged example report exits 0. It reports 636 counted trials instead of the original 624, while accepting the unchanged 22 pair summaries and report.

**Recommended correction:** reject duplicate run-wide `seq` values and duplicate measurement keys, including test, pair, variant and trial index. Require the expected trial-index sets for every measured stream before reconstructing summaries. Add a negative case that duplicates a trial record.

Reproduction artifact: `/tmp/standards-duplicated-trials.jsonl`.

```sh
python3 .github/scripts/check_export.py /tmp/standards-duplicated-trials.jsonl \
  --report examples/i5-8350U-standard.md
```

### 2. [P2] A repeated Test 5 matrix can hide incorrect report values

Location: [.github/scripts/check_export.py:484](.github/scripts/check_export.py).

`t5_matrices()` identifies a matrix by counter, block count and exposure. When the same heading occurs again, `tables[key] = []` discards the earlier table. The later exact-coverage checks therefore see only the final occurrence.

This defeats the documented matrix-verification contract and the requirement that each expected table appear once. Existing smoke cases reject a missing matrix and a repeated matrix row, but do not cover a repeated complete matrix.

**Verified reproduction:** change the first example misses matrix's `N=1, L=8` value from `0.008` to `9.999`, then insert a correct duplicate of that complete table after it. The checker exits 0 and prints “report matches the export,” despite the incorrect value remaining visible in the report.

**Recommended correction:** reject an already-seen matrix key before assigning its table contents. Add a negative case containing an incorrect matrix followed by a correct duplicate.

Reproduction artifact: `/tmp/standards-corrupt-then-correct-table.md`.

```sh
python3 .github/scripts/check_export.py examples/i5-8350U-standard.jsonl \
  --report /tmp/standards-corrupt-then-correct-table.md
```

No additional consequential style or code-smell findings were identified. The documented single-file design and direct kernel-call requirements justify structures that generic style heuristics might otherwise flag.

## Spec

### 1. [P2, partial requirement] Test 5 does not retain per-stream bias and period statistics

Location: [branch_bench.c:2340](branch_bench.c) and [branch_bench.c:2610](branch_bench.c).

`plan.md:231` requires: “Record each stream's bias, fundamental period, and duplicate-pattern statistics.”

The validator calculates each stream's ones and fundamental period, but retains only aggregate `ones`, the number of distinct patterns, and the number of streams with a shorter period. The export cannot show which sites have particular biases or periods. Different mixtures of easy and difficult streams can share these aggregate statistics; investigating them requires regenerating the input from the source and seed.

**Recommended correction:** export per-stream statistics, or distributions of actual bias and fundamental period with enough detail to support the intended analysis. This is an observability gap; the current input validation and work counts remain correct.

### 2. [P2, partial requirement] Actual kernel code footprints are not recorded

Location: [branch_bench.c:3270](branch_bench.c) and [branch_bench.c:3530](branch_bench.c).

`plan.md:237` requires: “Record data and code footprints.” The shared descriptor requirement also calls for entry and code extent.

The implementation exports data footprints and static branch counts, but no actual code extent or byte footprint. `entry` is deliberately `null` to avoid changing compiler behavior by taking kernel addresses. That decision is documented and reasonable, but does not provide the missing code-footprint evidence.

Compiler choices and assembler padding can change the size of the larger Test 5 kernels. Without a companion binary artifact, reports cannot establish those sizes when investigating code-footprint effects.

**Recommended correction:** produce a build-side artifact containing symbol extents, code sizes and relevant placement information using `nm` or disassembly, and associate it with the run. This can preserve the runtime's direct calls and avoid taking kernel addresses in C. Placement replication itself is already disclosed as deferred work.

### 3. [P2] A wrong nonmedian checksum can be exported with `results_ok:true`

Location: [branch_bench.c:1461](branch_bench.c), with aggregation of all paired observations at [branch_bench.c:868](branch_bench.c). The export checker trusts the success flag at [.github/scripts/check_export.py:96](.github/scripts/check_export.py).

`MEASURE_PAIR` returns representative trials, and the test checks only those representative results against the independent reference. The other measured checksums remain in the log without equivalent reference checks. Pair summaries nevertheless consume all paired trials. Similar representative-only checks occur in the other test measurement paths.

`README.md` describes `results_ok` as false “when a kernel result differed from its reference.” Its current meaning is narrower: it reflects the checked representative rows. The literal `AGENTS.md` promise to check every row is satisfied, but the exported success certificate does not cover every measured trial.

**Verified fault injection:** in a temporary copy of the source, change the first logged Test 1 sorted checksum with `t->r.result ^= 1` and set that trial's recorded time to zero so it cannot be the median of three trials. Run `-t 1 -n 3 --size 64K --reps 2`. The process exits 0; sorted trial checksums are `12478247, 12478246, 12478246`; the export contains `results_ok:true`; and export/report validation passes.

This demonstrates incomplete validation, not an existing kernel producing an incorrect result.

**Recommended correction:** compare every measured trial's result with its variant's independent reference outside the timed region, before certifying the run. The export checker can also reject inconsistent repeated checksums for deterministic variants, while retaining the independent reference checks in C.

Fault-injection source and outputs: `/tmp/spec-fault-bench.c`, `/tmp/spec-fault.jsonl`, `/tmp/spec-fault.md`.

```sh
python3 .github/scripts/check_export.py /tmp/spec-fault.jsonl \
  --report /tmp/spec-fault.md
```

No unexpected scope expansion was identified. Tests 7–10 are correctly deferred. Code-placement replication, cache attribution and broader hardware validation are disclosed limitations, rather than newly discovered implementation defects.

## Validation performed

All build products and reproduction artifacts were placed under `/tmp`; reviewed source files were not modified.

| Check | Result |
| --- | --- |
| GCC 16.2.1 build with canonical flags, JCC alignment and `-Wall -Wextra -pedantic -Werror` | Passed |
| GCC assembly-backend kernel checks and JCC-boundary checks | Passed |
| Full smoke suite on the GCC binary | Passed, including the quick `--hard -n 99` case with 6,435 trial records |
| Full smoke suite with the fake-perf preload | Passed, including existing counter, matrix and loop-curve corruption cases |
| Perf regression tests for assembly and C backends | Passed |
| C-backend kernel checks and quick all-tests export/report round trip | Passed; unsupported Test 5 site counts were skipped |
| Exported kernel descriptors checked against binary counts, assembly and C backends | Passed |
| Non-Linux compilation path using `-U__linux__` | Passed |
| Clang 22.1.8 strict build and kernel checks | Passed |
| Clang static analyzer with analyzer warnings treated as errors | Passed |
| Clang AddressSanitizer/UBSan, all six tests, quick profile, three trials, export/report round trip | Passed with leak detection disabled |
| Independent replay of the three validation-gap reproductions | All incorrectly pass current validation, as described above |

LeakSanitizer could not run because the execution environment uses tracing; the successful sanitizer run used `ASAN_OPTIONS=detect_leaks=0`. GCC's sanitizer build could not link because its runtime libraries were missing, so Clang supplied the sanitizer run. These results do not establish leak freedom.

An AArch64 cross-build was attempted, but the installed cross toolchain lacks the target C headers (`stdio.h` was unavailable). AArch64 execution, the full research profile, cross-machine timing comparisons and independent hardware acceptance of predictor interpretations were not performed during this review. Sanitizers do not instrument the inline assembly itself; assembly coverage came from kernel checks and the existing edge-case regression tests.

Minor cleanup outside the substantive findings: the source-file header still describes the former Test 5/6 workloads, and `git diff --check` reports an extra blank line at the end of `examples/i5-8350U-standard.md`.

Standards: 2 findings, with false acceptance of malformed observations and matrices the main concern. Spec: 3 findings, with incomplete checksum validation the main concern and two metadata requirements still partial.
