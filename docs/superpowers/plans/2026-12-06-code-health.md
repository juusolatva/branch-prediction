# Code health improvement plan

Status: **in progress.** Decided on 2026-12-06: the single-file rule is
dropped, AGENTS.md gets the CodeScene workflow, and Phases 0–2 come
first, Phases 0 and 1 together in one pull request. Phases 0 and 1 were
implemented on 2026-12-06 (see "Phase 1 result", pull request #20),
Phase 2 on 2026-12-06 (see "Phase 2 result"), and Phases 3 and 5 on
2026-12-24 (see "Phases 3 and 5 result"). Phase 4 is open.

## Baseline (CodeScene, 2026-12-06)

CodeScene project `branch-prediction` (id 88702) is this repository:
code health 4.07 on average and 3.00 for hotspots, both down about 0.3
over the past month. It has two hotspots, both marked as recommended
refactoring targets:

| File | Code health | LoC | Revisions | Main findings |
|---|---|---|---|---|
| `branch_bench.c` | **1.59** | 4475 | 90 | 253 functions in one module; 34 complex methods (worst `layout_valid_ends` cc 26, `layout_geometry` 18, `layout_replica_summary`/`t5_matrix`/`t5_measure_all` 16); 24 bumpy roads; 11-term conditionals in `layout_geometry`/`layout_valid_ends`; 25 functions with 5–7 arguments; 3 duplicate pairs |
| `.github/scripts/check_export.py` | **2.66** | 1374 | 24 | 1288 LoC; `check_structure` cc 55 / 115 lines, `check_report` cc 45 / 80 lines, `check_layout_replication` cc 27; 14 bumpy roads; nesting depth 4; functions with 6–8 arguments |

The other analyzed files score 5.5–8.3: `perf_test.c` 6.93,
`placement_ab.py` 6.69, `layout_test.c` 7.64, `fake_perf.c` 7.75,
`code_manifest.py` 7.88, `check_layout.py` 7.93, `check_export_test.py` 8.28,
and `docs/hardware-evidence-2026-11-05/analyze.py` 5.55 (the 2026-11-01
copy could not be scored). CodeScene does not analyze shell scripts.

### Probe: what a split alone gives

`branch_bench.c` was cut at its natural section boundaries (no other
changes) and each piece scored on its own:

| Piece (current lines) | Score |
|---|---|
| core: types, perf, trial log, measurement, RNG, cpuinfo, report output (1–1400) | 6.78 |
| kernels and Tests 1–4 (1401–2200) | 8.61 |
| Test 5 (2201–3060) | 6.36 |
| Test 6 (3061–3300) | 9.02 |
| layout emitter, validator, mapping, layout rows (3301–4250) | **3.69** |
| Tests 7–8 (4251–4700) | 9.68 |
| JSON export (4701–5130) | 8.41 |
| CLI, banner, report header, outputs, `main` (5131–5618) | 6.27 |

So the module-level penalty (253 functions, overall complexity) costs
most of the score. The rest sits in a few function clusters: the
layout code, Test 5's summary/measurement loop, the measurement core and
the CLI/header code.

## Constraints

- **Measured code must not change silently.** Kernel placement is
  first order (hardware evidence 2026-11-05/-18/-19): any edit can move
  kernels, and on Haswell `loop_exit` changes with its absolute address.
  Every step must show that the kernels' normalized disassembly is
  unchanged (`check_kernels.sh`, `check_jcc.sh`, the `objdump` comparison
  in AGENTS.md) and state whether the binary changed.
- **The asm kernels stay as they are.** CodeScene's duplicate pairs
  `sum_threshold`/`count_decisions` and `loop_exit`/`loop_exit_body2` are
  measured instruction sequences; merging their sources gains little and
  risks the kernels.
- **Output formats, exports and `BENCH_REVISION` stay as they are**
  unless a step explicitly changes what is measured.
- The single-file rule ("keep the codebase self-contained within
  `branch_bench.c`") was a leftover from the public 1.0.0 version and is
  dropped (decided 2026-12-06). Phase 1 still keeps one translation unit,
  for the byte-identical binary rather than because of a rule.

## Phase 0: safety net (small, enabling)

1. Add a local script (e.g. `.github/scripts/codegen_identity.sh BASE HEAD`)
   that builds both commits with run.sh's flags and a fixed
   `BUILD_COMMIT`, then compares the SHA-256 of the binaries, the
   normalized kernel disassembly (reusing `placement_ab.py kernels`) and
   the kernels' link addresses and 64-byte line offsets (16-byte phases on
   AArch64).
2. Record the default console output, numbers masked, as the baseline for
   the "output unchanged" check.

## Phase 1: split `branch_bench.c` into a single-TU build (largest gain, no measurement risk)

Keep one translation unit: `branch_bench.c` becomes a short file that
`#include`s fragments under `src/` **in the current text order**, so the
preprocessed token stream stays the same. The file uses no `__LINE__`,
`__FILE__` or `assert`, so the expected result is a **byte-identical
binary**. Phase 0's script verifies that, which makes the question of a
revision bump moot. `run.sh`, the release build, `perf_test.c`/`layout_test.c`
(`#include "../../branch_bench.c"`) and the static-function design keep
working unchanged. Separate compilation is out of scope: it changes
inlining and link order, and every `static` would have to go.

Proposed fragments, following the existing order:

| Fragment | Content |
|---|---|
| `src/config.h` | feature macros, tunables, build provenance, run-time settings, types |
| `src/perf.c` | perf_event group, counter descriptors, scaling |
| `src/measure.c` | trial log, variants, pairs, `MEASURE*` macros, stats, cost |
| `src/rng.c`, `src/sysinfo.c` | PRNG, `test_seed`; cpuinfo/sysfs |
| `src/report.c` | `report_table`, `print_row`, `emit_*` |
| `src/test1_4.c` | kernels and Tests 1–4 (or one file per test, if the order allows) |
| `src/test5.c` | Test 5 (grids, fill, validate, train, measure, matrices) |
| `src/test6.c` | loop kernels and Test 6 |
| `src/layout_emit.c` | emitter and validator |
| `src/layout_rows.c` | mapping, replication, measurement, curve, ratios |
| `src/test7.c`, `src/test8.c` | grids, pairs, notes |
| `src/export.c` | JSON export |
| `src/cli.c`, `src/output.c` | options; banner, report header, outputs, `main` |

Fragment names stay `.c` so CodeScene, SonarQube and editors treat them
as C. Each starts with a comment saying that `branch_bench.c` includes it
and that it is never compiled on its own.

Tooling that follows the split:

- `sonar-project.properties`: `sonar.sources` and the S5145 ignore's
  `resourceKey` to include `src/**`.
- CI: the gcovr filter `branch_bench\.c$` → `(branch_bench\.c|src/.*\.c)$`
  (otherwise coverage silently drops to the main file only);
  `release.yml`'s `paths:` gains `src/**`; `clang --analyze` is unchanged
  (it follows includes).
- AGENTS.md / README: describe the layout ("one translation unit;
  `branch_bench.c` includes `src/` in a fixed order, and fragment order
  is part of placement") and update the section pointers in AGENTS.md.

Expected: `branch_bench.c` leaves the hotspot list; the hotspots become
the fragments above (≈3.7–9.7, LoC-weighted roughly 6.5–7).

One PR. Acceptance: identical binary SHA-256 on x86-64 GCC (and the
AArch64 cross build), smoke test, `check_kernels.sh`, `check_jcc.sh`,
`perf_test`, `layout_test`, coverage still ≥ 80% across all fragments.

### Phase 1 result (2026-12-06)

The cut follows the existing section boundaries. Test 2's kernel and
Test 5's kernels sat between Test 1 and the rest of Test 2, so they became
parts of their own (`test2_kernel.c`, `test5_kernels.c`), and Test 5 was
split at its "Test 5 grids" heading. The 23 parts are listed in AGENTS.md,
Code Architecture section 0. The only text removed was a stale trailing
comment ("Stage 4 development foundation…").

- `codegen_identity.sh --require-identical main`: binaries byte-identical
  (x86-64 GCC with run.sh's flags). Clang binaries and AArch64 cross
  objects are identical as well, and `gcc -E -P` output is identical with
  `-DBRANCH_BENCH_C_KERNELS`, `-U__linux__` and ASan/UBSan.
- Local coverage (CI's recipe without the layout harness) is 95.1% of
  lines over `branch_bench.c` and `src/`.
- CodeScene, per part: `layout_emit.c` 4.2; `cli.c` 7.29, `test5.c` 7.26,
  `measure.c` 7.61, `main.c` 7.79, `layout_rows.c` 7.8, `report.c` 7.91;
  `test5_input.c` 8.17, `export.c` 8.41, `test2.c` 8.67; `test6.c` 9.02,
  `perf.c` 9.23, `test3.c` 9.61, `test7.c` 9.68; 10 for `test1.c`,
  `test2_kernel.c`, `test4.c`, `test5_kernels.c`, `test8.c`, `inputs.c`,
  `registry.c` and `rng.c`. `branch_bench.c` and `config.c` have no
  functions and get no score. The kernel duplicates no longer count,
  because they now sit in different files.

## Phase 2: `check_export.py` (no measurement risk)

1. Make it a package (`.github/scripts/check_export/`: records and
   structure, pairs and costs, Tests 1–4, Test 5, Test 6, layouts
   (Tests 7–8 emitter, routes, replication, curves), report parsing,
   CLI) with `check_export.py` as a thin entry point, so the documented
   command lines stay the same.
2. Turn `check_structure` (cc 55) into per-record-type validators in a
   dispatch table, and `check_report` (cc 45) into a list of per-section
   checkers.
3. Replace the 6–8-argument functions (`check_layout_curve`,
   `check_replica_curve`, `t7_emit`, `layout_variant_ids`) with small
   dataclasses (curve spec, layout geometry).
4. Flatten nesting depth 4 in `reconstructed_stats` and `t5_expected_cells`
   with early `continue`s and helpers.

Acceptance: `check_export_test.py` (negative fixtures with their
specific `FAIL` messages), the smoke test's corrupted-report cases, and
re-checking the committed `examples/*.jsonl` and a fresh `--hard` export
with identical output. 1–2 PRs.

### Phase 2 result (2026-12-06)

`check_export.py` (1560 lines, CodeScene 2.66) is now a 14-line command
line over the `.github/scripts/export_check/` package: `common`, `grids`,
`structure`, `pairs`, `test5`, `test6`, `layouts`, `curves`, `tables`,
`report`, `provenance` and `cli`. `check_structure` (cc 55),
`check_report` (cc 45), `check_layout_replication`, `check_replica_curve`
and the Tests 7–8 parameter checks were split into helpers that run the
same checks in the same order. Named tuples (`LayoutGrid`, `Layout`,
`RowSpec`, `Curve`) replace the 5–8-argument signatures, and the three
copies of the curve-table reader are now one (`table_after()`).

Behaviour is unchanged, measured as follows:

- A golden corpus of 30 runs, every one byte-identical before and after:
  the four committed examples, fresh default, `-n 1`, `--hard` (two
  seeds), odd `--size`, C-kernel, standard Tests 7–8, faked-counter runs
  (all, misses only, branches and cycles), `--kernel-counts`,
  `--code-manifest`, `--same-results`/`--different-results` and the
  argument errors.
- 2,709 seeded mutants (export fields changed, report cells changed,
  report lines dropped or repeated) over nine of those exports. Each one
  gives the same exit code and final `ok`/`FAIL` line before and after,
  including the 23 where the old checker raised an exception.
- `check_export_test.py` (41 tests), `code_manifest_test.py` and
  `smoke_test.sh` pass.

CodeScene scores every module 10, and the pre-commit safeguard passes.

## Phase 3: function-level work in non-kernel C code (moves kernels)

These change harness code, so the binary changes and kernels can move,
as they do with any ordinary edit since revision 7. Each PR records
Phase 0's comparison: kernel instructions identical; line offsets
unchanged, or the change listed in the PR (`loop_exit`'s absolute address
too, for Haswell Test 6).

Priority by score impact:

1. **Layout fragment (3.69):** `layout_valid_ends` (cc 26) and
   `layout_geometry` (cc 18) into named predicates per architecture/kind
   or a descriptor table; `layout_branch`, `layout_emit`,
   `layout_emit_ends`, `layout_map`, `layout_prepare_all`,
   `layout_replica_summary` decomposed; a `LayoutSet` struct (rows, count,
   replicas, pairs, text) for the 5–6-argument `layout_*` functions.
   Tests 7–8 are covered by `check_export.py`'s independent re-emitter
   and `check_layout.py`, so regressions show up.
2. **Report emission:** an `Emit` context (`report`, title, description,
   work) for `report_table`, `emit_rows`, `emit_ratio`, `emit_pair_ratio`,
   `emit_pair_summary` (6 arguments each); console/Markdown output
   unchanged byte for byte.
3. **Test 5:** `t5_matrix` (5 bumps), `t5_measure_all`, `t5_emit_skipped`,
   `t5_fill`, `t5_validate`, `measure_t5_pair`/`t5_summary` arguments.
4. **CLI and headers:** a table-driven `apply_option`/`apply_run_option`;
   one header-line model that feeds both `print_banner` and
   `write_report_header` (cc 13/14); `open_outputs` (cc 15) split into
   open, alias check and truncate; `option_number` (7 arguments) through
   an option-spec struct.
5. **Core:** `perf_stop` (cc 14), `log_input`'s 5-term condition,
   `variant_entry`, `pair_stats`, `cpuinfo_model_value`.
6. **Duplication:** a shared numbering helper for `t5_number` and
   `layout_number`.

Acceptance per PR: default and `--hard` console and report output
identical with numbers masked; `check_export.py` passes on the new
export; no CodeScene decline on any touched fragment
(`pre_commit_code_health_safeguard` / `analyze_change_set`); SonarQube
gate green.

### Phases 3 and 5 result (2026-12-24)

Every file of `src/` and `.github/scripts/` that CodeScene scores is now
at 10, except `test6.c` at 9.38: its one finding is the accepted duplicate
of the asm kernels `loop_exit`/`loop_exit_body2`.

| File | Before | After | | File | Before | After |
|---|---:|---:|---|---|---:|---:|
| `layout_emit.c` | 4.2 | 10 | | `perf.c` | 9.23 | 10 |
| `test5.c` | 7.26 | 10 | | `test3.c` | 9.61 | 10 |
| `cli.c` | 7.29 | 10 | | `test7.c` | 9.68 | 10 |
| `measure.c` | 7.61 | 10 | | `placement_ab.py` | 6.69 | 10 |
| `report.c` | 7.67 | 10 | | `perf_test.c` | 6.93 | 10 |
| `main.c` | 7.79 | 10 | | `layout_test.c` | 7.64 | 10 |
| `layout_rows.c` | 7.8 | 10 | | `fake_perf.c` | 7.75 | 10 |
| `test5_input.c` | 8.17 | 10 | | `code_manifest.py` | 7.88 | 10 |
| `export.c` | 8.41 | 10 | | `check_layout.py` | 7.93 | 10 |
| `test2.c` | 8.67 | 10 | | `check_export_test.py` | 8.28 | 10 |
| `test6.c` | 9.02 | 9.38 | | | | |

What replaced the long argument lists: `RowTable`, `TrialId`, `InputInfo`,
`T5Grid`/`T5Table`, `LayoutBranch`/`LayoutBuffer`/`LayoutPairs`. Options
are a table. `src/alloc.c` holds the checked allocators, and
`perf_test_workloads.c` the Tests 5–8 part of `perf_test.c`. The numbering
of `t5_number()` and `layout_number()` was simplified in place, not shared,
because their row types differ.

Kernels (`codegen_identity.sh main`, x86-64 GCC with run.sh's flags): the
instructions are identical. All 76 symbols moved, and one has a new
64-byte line offset: `loop_exit`'s entry, `0x4062a0` (+32) to `0x405d00`
(+0). Its loop stays on its 64-byte boundary, but at another absolute
address, which can change Haswell's Test 6 curve. Clang's kernel
instructions are identical too, and AArch64's differ only in the data
address `dispatch_indexed` loads (`add …, #lo12`).

Moving `len` into a struct made GCC add a zero-length check to
`dispatch_indexed()`: it had known from the caller that `len` is not 0.
`measure_targets()` therefore keeps `len` as an argument.

Behaviour was compared with `main` as follows:

- Console output, stderr, exit status, report and export of 78 runs, with
  a deterministic clock and faked counters: byte-identical, both with the
  full work budgets and with reduced ones. They cover the assembly,
  C-kernel and non-Linux builds.
- `layout_test`'s 85 dumps per architecture: byte-identical.
- `check_layout.py` on 720 corrupted layouts: the same verdict and message,
  but for two where the old script raised a `KeyError` and the new one
  reports `fill site is not a nop`.
- `placement_ab.py`: 33 cases over every command, verdict and error,
  including `analysis.json`: byte-identical.

## Phase 4 (optional, changes what is measured): isolate the kernels

Put the static kernels and leaves in their own section
(`__attribute__((section(".text.bb_kernels")))`, the first one page
aligned), so harness edits no longer move kernels at all. This makes
every later refactor placement-neutral. It changes kernel addresses
once, so it needs `BENCH_REVISION` 9, the placement A/B on the four
machines, a README migration section and `check_kernels.sh` checks of
the section. Worth doing before Phase 3 if Phase 3 is large; otherwise
it can wait.

## Phase 5: smaller files (low priority)

`placement_ab.py` (6.69), `perf_test.c` (6.93), `layout_test.c`,
`fake_perf.c`, `code_manifest.py`, `check_layout.py`: fix their worst
functions only when touched anyway.

`docs/hardware-evidence-*/analyze.py` are frozen reproducibility
artefacts for published analyses. Do not refactor them. Exclude
`docs/` from the CodeScene project in its settings instead, so they
stop counting in the average.

## Explicitly not planned

- Rewriting asm kernels to remove CodeScene's duplicate findings.
- Raising CodeScene thresholds or disabling rules to lift the score.
- Separate compilation units or a build system beyond `run.sh`.
