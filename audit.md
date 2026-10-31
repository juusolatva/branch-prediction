# Repository audit — implementation, documentation, and roadmap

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

Follow-up verification: strict GCC assembly/C-backend and non-Linux-path
builds; native GCC/Clang kernel checks; JCC checks; unchanged kernel
instruction sequences apart from relocated addresses; full smoke suites
with native and fake counters (including 99 trials); both perf regression
backends; export/report corruption regressions; real-binary manifest
round trips and mutations; Clang analyzer and ASan/UBSan quick all-tests
runs; and the research Tests 5–6 grid all pass. Sanitizers used
`detect_leaks=0`; no new native ARM or multi-machine acceptance is claimed.
Builds and logs are under `/tmp/audit-fixes`, not durable release evidence.


Date: 2026-10-29. Reviewed checkout: `1b4b4a1753f937288414b1e3fa52422df7009848` (benchmark revision 4, export schema 2).

The implementation passes the exercised functional and code-generation checks, but its validation can certify incomplete or inconsistent measurements. Fix the three validation findings below before relying on a checker pass as a complete integrity check. Two measurement-metadata requirements remain partial. Documentation and plan status also need reconciliation before the next implementation stage.

No naturally occurring kernel arithmetic failure or P0/P1 defect was found. Fault injection demonstrates missing validation, not that the unmodified kernels currently return wrong answers. This audit is broader than a diff review, but is not proof of correctness on every compiler, architecture, or PMU.

Only this file was added. Builds, modified fixtures, fault-injection sources, exports, and logs are under `/tmp/branch-audit`; the repository's existing binary was not rebuilt or replaced.

## Scope and evidence

The audit covered the runtime's measurement, input, kernel, reporting, export, CLI, and output-file paths; the regression tests, mocks and code-generation checkers; CI/release configuration and dependency-update setup; README, AGENTS, historical results and examples; `plan.md`, `report.md`, and all three plans under `docs/superpowers/plans/`. Agent guidance and repository housekeeping files were included in the inventory.

`report.md` reviews the same HEAD as this audit. Its five substantive findings remain applicable. The three demonstrated validation defects were independently reproduced here. Additional probes established that the checker also accepts a false trial count and omission of an entire selected test. These are extensions of the structural-validation finding, not separate root causes.

This is a local source and artifact audit. Remote CI history, release attestations, dependency advisories, and the research papers cited by the roadmap were not independently checked. The roadmap's external attachments are not present in the repository and were not treated as inspected evidence.

## Findings

### A1 — P2: `results_ok` does not cover every measured checksum

**Evidence:** `branch_bench.c:784` (`MEASURE_PREPARED`), `:806` (`MEASURE`), `:817` (`MEASURE_PAIR`), `:1461`, `:2641`, and `:3129`; `.github/scripts/check_export.py:96`.

Measurement macros retain every trial but return a representative result. Tests compare the representative row with the independent reference; they do not validate every logged checksum. Pair summaries nevertheless consume all paired trials. `write_meta()` certifies the run using `sanity_failed`, and the checker trusts that flag without checking the deterministic repeated results.

**Reproduced:** in a temporary source copy, immediately after `t->r = *r` in `log_trial()`, insert:

```c
if (current_test == 1 && variant == 0 && trial == 0) {
    t->r.result ^= 1;
    t->r.time_ms = 0;
}
```

Build and run that copy with `-t 1 -n 3 --size 64K --reps 2`. The zero time makes the injected result nonmedian. The program exits 0, exports `results_ok:true`, and its export/report pass validation. Files: `/tmp/branch-audit/fault.c`, `fault.jsonl`, `fault.md`.

**Impact:** an intermittent wrong result outside the selected median can contribute to published comparisons without invalidating the run. README's description of `results_ok` is stronger than its implementation.

**Correction:** validate every measured result against its variant's independent reference outside timing, before certifying or publishing the run. Add a nonmedian fault regression. The Python checker should additionally reject inconsistent results for a deterministic variant; consistency alone cannot replace the independent C reference.

### A2 — P2: export structure checks allow duplicate, missing, and miscounted observations

**Evidence:** `.github/scripts/check_export.py:89` (`check_structure`) and `:155` (`rebuild_pair`).

The checker verifies references for records that exist, but does not establish the complete expected record set. Dictionary construction overwrites duplicate identities. Pair reconstruction stops at the first absent trial index. The declared trial count and selected tests are not reconciled with all observed streams.

**Independently reproduced against the checked-in example and its unchanged report:**

| Mutation | Observed result |
| --- | --- |
| Append duplicates of all 12 Test 1 trial records | Exit 0; 636 counted trials accepted instead of 624 |
| Change `meta.trials` from 6 to 99 | Exit 0 despite only six trials per stream |
| Remove every record with `test == 6`, retaining `meta.tests` and the report's Test 6 section | Exit 0; the selected test disappears from the export unnoticed |

**Impact:** truncation, duplication, or missing test execution can receive a successful validation result. This matters because export reconstruction is a principal acceptance gate in the plans and CI.

**Correction:** require unique metadata/kernel/test/variant/pair identities, unique run-wide sequence numbers, and unique `(test, pair, variant, trial)` measurement keys. Reconcile selected tests, explicit skip states, expected streams and complete trial-index sets with metadata. Reject unexpected pair members and orphan/missing observations before aggregation. Preserve valid size-based skips; do not simply demand trials for every selected test.

### A3 — P2: a correct duplicate matrix masks an incorrect visible matrix

**Evidence:** `.github/scripts/check_export.py:474` (`t5_matrices`), particularly `tables[key] = []` at `:485`.

Repeated matrix headings replace earlier tables with the same `(counter, blocks, exposure)` key. The later exact-coverage checks see only the final occurrence.

**Reproduced:** change the example's first misses matrix value `0.008` to `9.999`, then append the original correct table immediately after it. The checker exits 0 with “report matches the export,” although the incorrect table is still visible. Artifact: `/tmp/branch-audit/duplicate-matrix.md`.

**Correction:** reject duplicate matrix keys before storing the table, with a regression for a corrupted table followed by a correct duplicate. Extend exact multiplicity checks to report sections, ordinary rows, and summary lines: the current first-match/substring approach is not a general guarantee that every displayed value was checked.

### A4 — P2, partial plan requirement: actual code footprints and placement are absent

**Evidence:** `plan.md:69`, `:201` and `:237`; `branch_bench.c:3282` (`kernel_descs`) and `:3522` (`write_kernels`).

The roadmap requires actual code extent/footprint and placement evidence. Current descriptors export declared branch counts and backend identities, but no symbol size or actual placement; `entry` is deliberately null. Avoiding function addresses in C is a justified code-generation precaution, not a replacement for the missing evidence.

**Impact:** the export records data footprint but cannot establish how much code the larger Test 5 kernels occupy, or how Test 3's targets are placed. Compiler and assembler padding can change these properties. This limits analysis of layout and footprint effects; it does not invalidate the existing arithmetic checks.

**Correction:** create a build-side manifest from the final binary with symbol extents, relevant offsets/alignment, binary identity, and disassembly or byte hashes. Associate it with the run without taking kernel addresses in runtime C. Distinguish static offsets from runtime addresses when ASLR applies. Make this a prerequisite for the Stage 4 layout experiments.

### A5 — P2, partial plan requirement: Test 5 discards per-stream statistics

**Evidence:** `plan.md:231`; `branch_bench.c:2210` (`T5Stats`), `:2340` (`t5_validate`) and `:2592` (`t5_params`).

The master plan asks for each stream's bias and fundamental period. Validation computes these but retains only total ones, distinct-pattern count and the number of shorter-period streams. The Stage 3 implementation plan specifies that aggregate structure, so the detailed plan narrowed the master requirement without explicitly recording the exception.

**Impact:** two cells can have identical exported aggregates but different distributions of easy and difficult streams. The input can be regenerated from the exact implementation and seed, but the observations are not directly inspectable in the export.

**Correction:** export per-site statistics or adequate bias/period distributions, with a schema decision and independent reconstruction test. Alternatively, explicitly accept and document aggregate-only reporting as a scoped deviation; do not mark the original requirement complete unchanged.

### A6 — P3: emitted protocol text overstates uniform trial counts and training

**Evidence:** `branch_bench.c:3776`, `:3940`, `:4010`; `README.md:118` onward; measurement calls in `measure_bias()` and `run_test4()`.

The help/banner/report say that each variant has N trials and every trial follows one untimed training run. In Test 2, each shuffled row combines two pairs, giving 2N trials. Test 4's branch rows likewise combine two pairs. Test 5 instead trains an explicit number of periods; `t5_train()` can use both full passes and a prefix, not necessarily one call. README makes the Test 5 exception, but the generated report header does not.

**Impact:** readers can misunderstand the sample count behind a row and the training protocol when reading a standalone report.

**Correction:** describe N trials per measurement stream/pair, explicitly identify pooled rows, and qualify Test 5's period-based preparation. Preserve the existing measured protocol; this is a reporting correction.

### A7 — P3: current and historical documentation need clearer boundaries

**Evidence:** `branch_bench.c:11`, `:26`, `:68`, `:540`; `README.md:253`; `RESULTS.md:3`; `plan.md:3` and the unchecked stage plans.

- The source header still describes the old de Bruijn sweep and Correlation Distance, including obsolete claims about Clang's Test 6. Size/repetition and `Work` comments also refer to the former workloads.
- README's contribution instructions direct new reports into RESULTS.md, while that file says **all entries** are revision 1. A new revision-4 report needs a clearly separated revision section and an updated historical notice when added.
- The master plan remains “proposed” and all stage task checkboxes remain unchecked although Stages 1–3 have largely shipped. Some historical instructions would now regress the implementation if replayed, including schema/revision values and old Test 6 expectations.

**Correction:** update current source comments, define revision-separated result contribution instructions, and mark stage plans as historical implementation records with completed/deferred/changed requirements. Preserve old measurements rather than relabelling them.

## Plan reconciliation and future readiness

The ten-test sequence is coherent: improve measurement foundations first, ship the six controlled workloads, then add layout-dependent tests and finally attribution-sensitive diagnostics. Tests 7–10 being absent is expected scope, not an implementation defect.

| Area | Current evidence | Remaining decision or gate |
| --- | --- | --- |
| Stage 1: measurement foundation | Per-trial log, paired order, signed differences, per-result counter status, seed derivation, affinity readback, export and mocks exist | Close A1–A3; complete or explicitly defer descriptor/provenance requirements |
| Stage 2: Tests 1–4 | Matched inputs, one dispatch site, uniform leaves, exact bias counts, shared threshold kernel and four Test 4 cells exist | Record accepted deviations from the broader master contract; retain code-generation gates |
| Stage 3: Tests 5–6 | Fixed kernels, independent input validation, exposure replay, profiles, loop curves, migration notes and a consistent example exist | A4–A5 remain partial; preserve auditable pilot evidence and document status |
| Stage 4: Tests 7–8 | A design-level proposal exists; no emitter or layout framework is implemented | Specify the emitter/decoder interface, layout identity, executable-memory failure paths, branch denominators and byte-level negative fixtures before coding |
| Stage 5: Tests 9–10 | Explicitly deferred, with sensible ABI, positive-control and attribution requirements | Define supported PMU/backend combinations and measurable promotion criteria; keep Test 10 explicit-only until those gates pass |

The following are planning gaps or disclosed limits, rather than demonstrated runtime defects:

1. **Pilot evidence is summarized, not archived in this checkout.** README's Profile choices records i5-8350U/Pi observations and the frozen choices. The checked-in example is one standard-profile i5 run, not the research-profile, three-seed evidence for both machines used to choose the grid. The Stage 3 plan explicitly placed pilots in a scratchpad. Preserve those exports in a durable evidence location, with commands, build identity, PMU configuration and a small reproduction of the selection calculation. This audit cannot independently certify the reported hardware acceptance from the repository alone.
2. **Metadata promises exceed the schema.** Besides A4–A5, the master plan asks for PRNG algorithm/version, profile revisions, validation status, expanded budgets, and richer PMU identity/configuration. The export has a benchmark revision and commit but no separate PRNG/profile revision, point-budget fields, or code-validation artifact. Current fixed generic/raw events do not need every future extended event field; settle the schema before adding typed or model-specific events.
3. **Research mode is a broader grid, not automatic independent replication.** Seeds can be changed manually, but code placements are not replicated. Test 5 trials retain predictor exposure and other workloads intervene between exposure groups. The existing exposure record and limitations are valuable; do not treat increasing E as isolated fresh-start experiments or repeated trials as independent seed/layout samples. Stage 4 should define orchestration and export identity for those independent units.
4. **Keep attribution gates explicit.** Duration-scaling checks, known dynamic branch counts with compatible retired events, layout replication and seed variation need retained evidence before stronger claims. The 1,000-extra-miss threshold is a denominator guard, not uncertainty analysis. Current workload-dependent wording appropriately avoids claiming recovery latency or predictor capacity.
5. **Make the future emitter auditable.** The plan already requires writable-then-executable memory, instruction-cache synchronization and independent decoding. Turn those into an acceptance matrix covering range/size overflow, illegal targets, graph termination, allocation/protection failures, ABI preservation and applicable control-flow protection. Do not infer correctness from the emitter's own descriptor. Keep Linux ELF assumptions separate from other POSIX backends.
6. **Keep scope and persistence explicit.** At audit time, `.gitignore` ignored `plan.md`, `report.md`, `audit.md`, and the entire `docs/` directory. That appeared intentional for local notes; these files would not accompany a normal clone or PR. No ignore rules were changed by the audit. Follow-up: in `branch-bench-private`, those ignore rules have now been removed so these records can be shared in the private repository.

The existing limitations correctly identify missing placement/cache attribution and limited hardware coverage. AMD and the planned Cortex-A53/OpenWrt validation remain outside the documented two-machine acceptance. Historical AMD results are not validation of revision 4's new workloads. No new hardware-capacity or cross-vendor claim is justified by this audit.

## Validation performed during this audit

| Check | Result |
| --- | --- |
| GCC 16.2.1 strict canonical build, including JCC alignment and `-Wall -Wextra -pedantic -Werror` | Passed |
| Native assembly kernel checker and JCC boundary checker | Passed; no JCC hits |
| Full smoke suite, including quick `--hard -n 99` | Passed |
| Full smoke suite with fake perf counters | Passed |
| Partial fake counters: misses only; branches and cycles only | Export/report checks passed |
| Perf regression suite, assembly and C backends | Passed |
| C fallback strict build, kernel checks and quick all-tests three-trial export/report | Passed, with unsupported N > 1 Test 5 rows skipped |
| Non-Linux preprocessing path (`-U__linux__`) | Strict compile passed; not a native non-Linux execution test |
| Clang 22.1.8 strict build and kernel checks | Passed |
| Clang static analyzer with analyzer warnings fatal | Passed |
| Clang ASan/UBSan, quick all-tests three-trial export/report | Passed with `detect_leaks=0` |
| Research profile, Tests 5–6, one trial | Passed: 175 Test 5 rows and 184 Test 6 rows; export/report and exposure reconstruction passed |
| Checked-in standard example report/export | Passed: 624 counted trials, 97 displayed rows |
| Export kernel descriptors versus native binary counts | Passed: 12 descriptors |
| Branchless, loop-guard, unrolled C/asm, merged/uneven leaves, loop-unrolled and duplicate-site fixtures | Each emitted its intended rejection message |
| A1–A3 fault/corruption probes, plus missing Test 6 and false trial count | All incorrectly accepted as described above |

Build and test outputs are temporary. Leak detection, MSan, native AArch64/macOS/OpenWrt execution, static release-container builds, live CI/SonarQube checks, the 99-trial research profile, and fresh multi-machine pilot validation were not performed. Sanitizers do not instrument inline assembly; its evidence comes from disassembly checks and functional edge cases. Local counter availability does not establish the accuracy of a hardware interpretation.

## Reproducing export-checker false acceptance

From the repository root, this creates only temporary files and checks them against the original report:

```python
import copy, json, pathlib, subprocess

out = pathlib.Path('/tmp/branch-audit-reproduce')
out.mkdir(exist_ok=True)
source = pathlib.Path('examples/i5-8350U-standard.jsonl')
report = pathlib.Path('examples/i5-8350U-standard.md')
records = [json.loads(line) for line in source.read_text().splitlines()]
cases = {'duplicates': records + [r for r in records
                                 if r['type'] == 'trial' and r['test'] == 1]}
wrong_count = copy.deepcopy(records)
wrong_count[0]['trials'] = 99
cases['trial-count'] = wrong_count
cases['missing-test6'] = [r for r in records if r.get('test') != 6]
for name, rows in cases.items():
    path = out / (name + '.jsonl')
    path.write_text(''.join(json.dumps(r) + '\n' for r in rows))
    rc = subprocess.run(['python3', '.github/scripts/check_export.py',
                         str(path), '--report', str(report)]).returncode
    print(name, rc)  # Current bug: all exit 0.

text = report.read_text()
start = text.index('**Misses per data branch')
end = text.index('\n\n', text.index('|', start))
table = text[start:end]
bad = table.replace('0.008', '9.999', 1)
assert bad != table
path = out / 'duplicate-matrix.md'
path.write_text(text[:start] + bad + '\n\n' + table + text[end:])
subprocess.run(['python3', '.github/scripts/check_export.py',
                str(source), '--report', str(path)], check=True)
```

Suggested order of follow-up work: validate every checksum; enforce complete export/report structure; reconcile plan status and metadata exceptions; preserve pilot evidence; then specify and implement Stage 4. No fixes were applied as part of this audit.
