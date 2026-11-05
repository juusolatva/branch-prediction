# Stage 4, second milestone: Test 7 — Branch throughput and density

This milestone implements the second Stage 4 checklist item in `PLAN.md`:
branch type/density experiments with controlled conditions and
dependencies. It turns the checked layout emitter from the first milestone
(`2026-11-01-stage4-layout-foundation.md`) into an opt-in benchmark test.
Test 8 (working-set sweeps, permuted orders), placement replication and
optional front-end PMU groups remain later Stage 4 work.

## Identity and compatibility

- Test 7, id `branch-throughput`, test revision 1; opt-in like Tests 5–6
  (`-t 7` or `--hard`). The default selection stays Tests 1–4.
- `BENCH_REVISION` 5 and `profile_revision` 2. Tests 1–6 keep their
  revision-4 kernels, inputs, grids and protocol, but the emitter now
  links into every build, so kernel addresses move; revision-4 and
  revision-5 numbers are not comparable under the revision rule. The
  export stays schema 2: Test 7 adds values, not record types or fields.
- `check_export.py` accepts revision 4 exports (without Test 7) and
  revision 5 exports.

## Measurement contract

1. **Question:** what throughput does the front end sustain for one branch
   type at a given site count N, spacing S and placement P? Parameters
   varied: type, N, S, P.
2. **Invariants within a comparison:** both layouts of a pair share N, S,
   P, traversal count and therefore site executions; the not-taken/fill
   pair also shares every byte position and instruction count. No data
   memory is read; conditions read flags set once per traversal.
3. **Construction:** the first milestone's emitter. Kinds: `jump`
   (unconditional taken, x86 `jmp rel32`, A64 `B`), `taken` (conditional
   taken, `je rel32` / `B.EQ`), `not-taken` (`jne rel32` / `B.NE`, falls
   through into its padding) and the new control `fill` (no branch: x86
   six-byte `nopw 0x0(%rax,%rax,1)`, A64 `NOP`, then the same padding as
   not-taken). Sites are in sequential order; permutations are Test 8.
   No input seed: `seed_test(7)` only keeps the convention.
   Expected result: the generated function returns its traversal count.
4. **Static sites and footprint:** N sites of one kind at
   `64 + P + i·S`, mapped page-aligned, so each site's offset within a
   64-byte line is `(P + i·S) mod 64`. Code bytes, site instruction
   length, executed padding per traversal, and the sites (and other
   generated branches) whose instruction crosses or ends on a 32-byte
   boundary, plus site instructions crossing a 64-byte line, are exported.
   Generated code has no assembler/JCC padding: the boundary counts
   describe it; they are not hidden.
5. **Dynamic work:** T = budget / N traversals per call, work =
   N × T site executions (unit `site`). Generated branches per call:
   (N + 2)·T + 2 for branch kinds, 2·T + 2 for fill (guard, entry route,
   closure, return; the caller's indirect call is excluded).
6. **Training and order:** all layouts are emitted, validated and mapped
   before the first measurement, so every layout has its own address
   during the test. One untimed call (`TRAIN_RUNS`) precedes each timed
   call; pairs run AB/BA.
7. **PMU:** cycles per site and sites per cycle need the cycle counter;
   misses per site the miss counter. Without counters only time is
   reported. No retired-branch validation is claimed from the generic
   branch event; `generated_branches` is exported for that analysis.
8. **Controls and pairs:** per (N, S, P): `jump` → `taken` (conditional vs.
   unconditional taken, both skip their padding; on x86 the encodings are
   5 vs. 6 bytes) and `fill` → `not-taken` (same bytes and instruction
   count, branch vs. no branch). Closure overhead is two branches and
   three or four instructions per traversal, bounded by comparing N
   (research adds N = 16). No effective-cost line: no pair contrasts
   mispredictions.
9. **Interpretation:** throughput of the full construction on this
   machine. A low miss count does not exclude target-delivery or fetch
   limits; throughput does not reveal port counts; a large body can leave
   the instruction cache or decoded-op cache, so code bytes label every
   row. Executed padding differs by type (taken types skip it).
10. **Acceptance:** functional (results equal T, validator before
    mapping, checker re-emits every layout and compares its FNV-1a hash
    and geometry), codegen (harness decoding through `check_layout.py`
    now includes fill layouts), and a hardware pilot on the i5-8350U.

## Grids

| Profile | N | S (bytes) | P (bytes) | Site budget | Rows |
| --- | --- | --- | --- | --- | ---: |
| quick | 64 | 8, 64 | 0 | 2¹⁸ | 8 |
| standard | 64, 1024 | 8, 16, 32, 64 | 0, 28 | 2²⁴ | 64 |
| research | 16, 64, 256, 1024, 4096 | 8, 16, 32, 64 | 0, 4, 28, 60 | 2²⁴ | 320 |

Rows are enumerated N, then P, then S, then kind (jump, taken, not-taken,
fill). P = 28 puts x86 sites across 32-byte boundaries at every spacing
(every fourth site at S = 8); P = 0 puts none there.

## Skips

Rows are skipped, never truncated: reason 1 when the host cannot execute
generated code (not little-endian Linux ELF64 on x86-64/AArch64), 2 when
`mmap` fails, 3 when `mprotect` fails. A skipped pair registers both rows
after the measured ones with zero work and no kernel, like Test 5.

## Deliverables

- [ ] Fill kind in the emitter, restricted validator, work counts,
  harness (85 layouts) and `check_layout.py`, with a fill negative fixture.
- [ ] Emitter compiled into every build; Test 7 rows, pairs, curve table
  and notes; `kernel_descs[]` entry `layout_chain` (backend
  `generated-x86_64`/`generated-aarch64`/`none`).
- [ ] `check_export.py`: grid, params, re-emitted code hashes, boundary
  counts, branch totals, pairs and the throughput table; a negative
  fixture in `smoke_test.sh`.
- [ ] Smoke, perf_test, CI and documentation updates; revision 5.
- [ ] Hardware pilot on the i5-8350U (`--profile standard -n 6`),
  recorded below with its limits.
