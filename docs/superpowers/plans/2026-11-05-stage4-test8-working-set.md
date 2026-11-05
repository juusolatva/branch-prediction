# Stage 4, third milestone: Test 8 — Taken-branch working set

This milestone implements the third Stage 4 checklist item in `PLAN.md`:
working-set sweeps with matched legal jump encodings and exact termination
accounting. It builds on the emitter, validator and mappings of the first
milestone and on Test 7's row handling, which now lives in shared
`LayoutRow` code used by both tests. Placement replication and optional
front-end PMU groups remain later Stage 4 work.

## Identity and compatibility

- Test 8, id `taken-working-set`, test revision 1; opt-in (`-t 8` or
  `--hard`). The default selection stays Tests 1–4.
- `BENCH_REVISION` 6 and `profile_revision` 3. Tests 1–7 keep their
  kernels, inputs, grids and protocol; Test 7's report and export are
  unchanged by the refactor. Kernel addresses move, so revision 5 and 6
  numbers are not comparable. The export stays schema 2.
- `check_export.py` accepts revisions 4–6; Test 7 needs 5, Test 8 needs 6.

## Measurement contract

1. **Question:** how does taken-jump throughput change as a chain of
   direct jumps grows, with its spacing and its visiting order? Varied: N,
   S, order.
2. **Invariants within a comparison:** both rows of a pair have the same
   N, S, P = 0, traversal count, bytes per site and encoding; only the
   route differs. No data memory is read.
3. **Construction:** the emitter's `jump` kind. x86 sites are always
   `jmp rel32` (5 bytes), whatever the distance, so a permuted route never
   needs another encoding than the sequential one; A64 sites are `B`
   (±128 MiB). The permuted route starts at site 0 and visits sites
   1 … N − 1 in a Fisher-Yates order from `test_seed(8, N << 8 | S, 0)`
   (`rng_below()`), then jumps to the closure: every site exactly once per
   traversal. Expected result: the traversal count.
4. **Static sites and footprint:** N sites at `64 + i·S` in a page-aligned
   mapping; code bytes, mapped bytes and page size are exported, as are the
   summed jump distances (`jump_bytes`) and the route jumps whose source
   and target lie in different 4 KiB pages (`page_changes_4k`), both
   including the last site's jump to the closure.
5. **Dynamic work:** T = budget / N traversals, work = N × T jump
   executions (unit `jump`); generated branches per call (N + 2)·T + 2.
6. **Training and order:** every layout is emitted, validated and mapped
   before the first measurement; one untimed call before each timed call;
   pairs run AB/BA.
7. **PMU:** cycles per jump need the cycle counter. Misses are reported
   but are not expected to see target-delivery costs.
8. **Controls and pairs:** sequential → permuted per (N, S). The
   sequential row is the reference for each size; the spacing sweep
   separates jump count from code bytes. No effective cost.
9. **Interpretation:** curves of one construction on one machine. A step
   may involve the BTB, instruction cache or TLB, decoded-op cache or fetch
   bandwidth; the test does not tell them apart and never measures a
   capacity. Near-zero misses do not make target delivery free.
10. **Acceptance:** results equal T; the validator walks every route
    before mapping; the checker rebuilds every permuted route from the
    seed, re-emits the layout and requires the recorded input hash, code
    size, route statistics, mapping size and branch totals; a hardware
    pilot on the i5-8350U.

## Grids

| Profile | N | S (bytes) | Jump budget | Rows |
| --- | --- | --- | --- | ---: |
| quick | 16, 256, 4096 | 8, 64 | 2¹⁸ | 12 |
| standard | 16, 64, 256, 1024, 2048, 4096, 8192, 16384, 32768 | 8, 16, 64 | 2²⁴ | 54 |
| research | every power of two from 16 to 32768 | 8, 16, 32, 64 | 2²⁴ | 96 |

Rows are enumerated N, then S, then sequential before permuted. The
largest layout is 2 MiB (N = 32768, S = 64), inside the emitter's 3 MiB
limit; all layouts of a profile are mapped at once (about 11 MiB in
standard, 15 MiB in research, plus host copies).

## Skips

As in Test 7: reason 1 when the build cannot execute generated code
(`layout_chain` backend `none`), 2 when `mmap` fails, 3 when `mprotect`
fails; whole pairs, registered after the measured rows, with no input.

## Deliverables

- [x] Shared layout-row code for Tests 7 and 8 (`LayoutRow`, `LayoutText`,
  `layout_prepare_all()`, `layout_run()`), Test 7 output unchanged.
- [x] Test 8 rows, seeded routes, pairs, parameters, input records,
  working-set curve and notes; `layout_chain` serves both tests.
- [x] `check_export.py`: grid, pairs, routes rebuilt from the seed,
  re-emitted bytes against the input hash, route statistics, mapping size,
  branch totals and the curve; generic layout-test helpers for 7 and 8.
- [x] `perf_test.c` (grids, routes, seed dependence, route statistics),
  `smoke_test.sh` (selected run, curve corruption, seed checks), six
  `check_export_test.py` rejections, CI greps, documentation; revision 6.
- [x] Hardware pilot on the i5-8350U, recorded below.

## Local verification (2026-11-05)

- GCC 16.2.1 and Clang 22.1.8 with `-Werror`; `clang --analyze` clean;
  `check_kernels.sh` (GCC and Clang) and `check_jcc.sh` pass; the
  revision-4 kernels are instruction-identical to `main` (only JCC padding
  moved).
- GCC ASan+UBSan and Clang MSan runs of Tests 4, 7 and 8; the `-U__linux__`
  build skips every row with reason 1; AArch64 cross build under
  `qemu-aarch64-static` runs Tests 4, 7 and 8 and its export passes the
  checker (12 routes rebuilt), functional only.
- `smoke_test.sh`, `perf_test` (asm and C kernels), `check_export_test.py`
  (28 tests), the layout harness (85 layouts, 13 negative fixtures) and the
  fake-perf partial-counter runs pass.

## Hardware pilot

`BRANCH_BENCH_MANIFEST=run.code.json ./run.sh -t 8 -n 6 --cpu 3`, commit
`0cdbef7`, i5-8350U, Fedora 44, GCC 16.2.1, `powersave` governor, load
average about 2.1. It took 40 s; export, report and manifest pass
`check_export.py --code-manifest`. Kept as
`examples/i5-8350U-test8-standard.{md,jsonl}`.

Median-trial cycles per jump:

| N | S = 8 seq / perm | S = 16 seq / perm | S = 64 seq / perm |
| ---: | ---: | ---: | ---: |
| 16 | 2.32 / 2.44 | 1.74 / 2.09 | 1.20 / 1.18 |
| 256 | 2.25 / 2.30 | 1.68 / 2.05 | 2.04 / 2.06 |
| 1024 | 2.04 / 2.16 | 2.02 / 2.07 | 4.13 / 4.16 |
| 2048 | 2.04 / 2.14 | 2.09 / 2.12 | 4.40 / 18.67 |
| 4096 | 2.50 / 5.94 | 2.19 / 14.01 | 10.17 / 35.46 |
| 8192 | 9.12 / 14.73 | 9.25 / 19.89 | 10.60 / 42.26 |
| 32768 | 9.28 / 26.76 | 9.49 / 39.75 | 11.63 / 66.44 |

- Sequential chains at S = 8 and 16 stayed near 2 cycles per jump up to
  N = 4096 (33 and 66 KiB of code) and took about 9 from N = 8192, so this
  step followed the jump count rather than the code bytes.
- At S = 64 the sequential curve followed code bytes instead: 2.0 at
  16 KiB, 4.1 at 64 KiB, about 10 from 256 KiB.
- Permuted routes cost little up to N = 1024 although 966 of their 1024
  jumps already changed 4 KiB page there, and far more from N = 2048
  (S = 64) or N = 4096 (S = 8, 16).
- Misses stayed at most 25 per call, so the miss counter saw none of this.
- Measured branch counts exceeded `generated_branches` by 46–483 per call
  (the harness call and wrapper, plus occasional larger excesses).

These are observations of one construction on one machine; they set no
capacity. AArch64 and AMD timing, seed and placement replication, and
front-end diagnostic events remain open.
