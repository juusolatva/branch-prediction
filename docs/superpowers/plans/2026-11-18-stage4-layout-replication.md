# Stage 4, fourth milestone: layout replication for Tests 7 and 8, fixed kernel loop alignment

Status: **decided 2026-11-19.** This contract covers the fourth Stage 4
checklist item in `PLAN.md`, layout replication, for the generated-code
tests (Tests 7 and 8). For the static asm kernels of Tests 1–6, which
cannot be moved at run time, it instead fixes the inner loops' alignment,
so that placement stops changing between builds (see "Static kernels:
fixed loop alignment"). The optional front-end PMU groups are not part of
it.

It ships in two benchmark revisions, so that every revision number names
one measured protocol:

- **Revision 7:** the fixed loop alignment (implemented 2026-11-19).
- **Revision 8:** Tests 7–8 layout replication (implemented 2026-11-20).

## Why

The [revision-6 evidence](../../hardware-evidence-2026-11-05/README.md)
found Test 7 and Test 8 rows that stayed slow for a whole run and then
did not reproduce in the next run of the same binary. Every trial of such
a run agreed within 10%. Examples:

- WSL2: Test 7 N = 256, S = 32, P = 4 jump ran at 23.5 cycles per site
  against 0.54 in the other runs.
- Raspberry Pi 4: the N = 64 jump rows were either about 2.1 or 3.05
  cycles per site.

Under WSL2, Test 8 pair ratios spanned 0.12–0.95 across runs. Misses did
not reveal the state. Each row is mapped once per run, so one run gives
one sample of a row's placement state and reports it as if it were the
row's value. The [placement A/B](../../placement-ab-2026-11-05/README.md)
showed that placement alone moves static kernels by up to 2× on x86-64.
Generated code is the cheap place to measure that variation directly,
because the benchmark chooses its addresses at run time.

## Identity and compatibility

- Tests 7 and 8 keep their ids (`branch-throughput`, `taken-working-set`)
  and go to test revision 2. They stay opt-in; the default selection is
  still Tests 1–4.
- `BENCH_REVISION` 7: Tests 1–8 keep their inputs, grids and protocol,
  and their kernels keep their instructions, but the asm kernels' loops
  get a fixed alignment, so revision-6 and revision-7 numbers of every
  test are not comparable. `profile_revision` stays 3.
- `BENCH_REVISION` 8, `profile_revision` 4: Tests 7–8 replication.
  Revision-7 Test 7/8 rows are one replica each and are not comparable
  with revision-8 rows; comparing them would compare one sample with a
  distribution. Tests 1–6 are unchanged from revision 7, but kernel
  addresses can move; with their loops aligned, only Test 3's placement
  can change.
- The export stays schema 2. Replication adds variants, pairs and
  parameters, not new record types. `MAX_PARAMS` grows from 16 to 20,
  because Test 7 already uses all 16. `pair_info[]` becomes growable like
  `trial_log[]` (research Test 7 needs 160 × R pairs against today's
  `MAX_PAIRS` 256).
- `check_export.py` accepts revisions 4–8 (7 since revision 7). Revision
  6 and 7 exports keep their current checks (R = 1, no replica
  parameter).

## Measurement contract

1. **Question:** how much does a Test 7 or Test 8 row's rate depend on
   where its code is mapped, with its bytes, route and line offsets fixed?
   Varied: the mapping (replica r = 0 … R − 1). The existing grid axes
   (kind, N, S, P, order) stay as they are.
2. **Invariants within a row:** every replica of a row has identical
   bytes, route, traversal count and page offset. So line offsets, 32-byte
   crossings, `jump_bytes` and `page_changes_4k` are equal across
   replicas, and every replica has the same `code_hash` and Test 8 input
   hash. Only the virtual address, and with it the physical pages, differs.
3. **Construction:** each row is emitted and validated once. Its one host
   copy is mapped R times, each time as a separate `mmap`/validate/
   `mprotect` with its own cache synchronization. Mapping order is
   replica-major: every row's replica 0, then every row's replica 1, and
   so on. That way a row's replicas are not neighbours in the address
   space, and replica r of different rows was mapped at about the same
   point of the run.
4. **Static description:** per replica, `replica` (0-based), `entry`
   (runtime address, as now) and `mapping_order` (its position in the
   mapping sequence) are logged. The checker requires a row's replicas to
   have pairwise distinct entries whose page offsets are equal, and the
   static parameters above to be equal. Physical addresses are not
   recorded: `/proc/self/pagemap` hides frame numbers from unprivileged
   processes, and a privileged-only field would make exports uneven.
5. **Dynamic work:** unchanged per replica: T = budget / N traversals,
   work N × T, generated branches (N + 2)·T + 2 (2·T + 2 for fill).
6. **Pairs and order:** a pair is (control, replica r) → (variant,
   replica r). Both sides use the same replica index but are separate
   mappings, measured AB/BA as now. `-n` stays a count per comparison:
   each replica pair gets n trials, so a row gets R·n. Measurement order
   alternates direction by replica: grid order for even r, reversed for
   odd r. Every geometry then averages over early and late positions,
   and a drift along the run cannot pose as a replica effect for a single
   row. One untimed call precedes each timed call, as now.
7. **Variants:** one variant per (row, replica), so every per-variant
   record (entry, result, input hash, representative trial) keeps
   describing exactly one mapped address. Variants are numbered row-major
   (row, then replica), measured first, then skipped rows, as now. Labels
   gain the suffix ` r<r>`.
8. **PMU:** unchanged. Cycles need the cycle counter. Misses are
   reported but are not expected to see the state, which the 2026-11-05
   evidence showed directly.
9. **Summaries:** per geometry and kind (or order), the replica
   distribution of the representative cycles per unit: minimum, median
   and maximum over replicas, and the spread (max ÷ min). A row is
   flagged **replica-dependent** when its spread exceeds 1.25 while every
   replica's trial range is within 10%. These are the thresholds of the
   2026-11-05 analysis; they go into the export meta so the checker uses
   the same ones. The flag needs `-n` ≥ 3 and is "–" otherwise. A pair's
   ratio line gives the median per-replica ratio (each replica's summed
   time ratio from `pair_stats()`) with its range over replicas. No
   effective cost, as before.
10. **Interpretation:** a replica-dependent row means the same bytes ran
    at different rates at different mappings in one process. That
    describes this construction on this machine; it does not identify the
    mechanism (BTB index or alias, TLB, page colouring, decoded-op cache,
    hypervisor paging). A row whose replicas agree has not been shown
    placement-independent, only independent of the mapping variation this
    test produces. Process-level variation still needs several runs (see
    Acceptance).
11. **Acceptance:** results equal T for every replica. The validator runs
    on every mapping. The checker re-emits each row once and requires
    every replica to match it, rebuilds Test 8 routes from the seed as
    now, checks entries distinct with equal page offsets, mapping order a
    permutation that is replica-major, variant and pair numbering, R
    replicas for every measured row, and the replica summary and flags
    from the median trials. Hardware acceptance: at least two processes
    on each of the four evidence machines (`collect-evidence.sh` already
    runs three seeds; for Test 7, which has no seeded input, those are
    three process replicas), with the 2026-11-05 slow-state rows included
    in the grid.

## Grids

The geometry grids of `t7_profiles[]` and `t8_profiles[]` stay unchanged;
each profile gains a replica count.

| Profile | R | Test 7 variants | Test 8 variants |
| --- | ---: | ---: | ---: |
| quick | 2 | 16 | 24 |
| standard | 4 | 256 | 216 |
| research | 4 | 1280 | 384 |

Cost: the standard i5-8350U pilots took 29 s (Test 7) and 40 s (Test 8)
at `-n 6`. With R = 4 and `-n 5`, the trial count planned for new
RESULTS.md entries, that makes about 1.7 and 2.2 minutes. Research scales the
same way. Mapped memory is R times today's: about 5 MiB for Test 7 and
44 MiB for Test 8 in standard, 44 and 60 MiB in research. Host copies are
shared, so they do not grow. Quick's R = 2 keeps small boards usable.
`R` comes only from the profile, never from `--size`/`--reps`.

## Skips

As now (reason 1 backend, 2 `mmap`, 3 `mprotect`), but per replica pair:
if either mapping of replica r of a pair fails, both are skipped and
logged with their replica index. The row's other replicas still run. A
row whose replicas are all skipped reports no summary; one with fewer
than R measured replicas reports the summary over those and its count.

## Alternatives considered

- **Shifting replicas by page offset** (line-preserving multiples of 64
  within a page): would vary address bits 6–11 too. Rejected for this
  revision: it changes Test 8's `page_changes_4k` per replica and blurs
  replication into a new P-like axis. It could be a separate axis later.
- **Remapping between passes** (map, measure, unmap per replica):
  R-fold less memory, but the kernel often hands back the same virtual
  range, so it would vary physical pages while keeping virtual addresses.
  That is a useful discriminator, but a different question. Consider it
  as an optional mode once the default shows replica dependence.
- **One variant per row with R pair streams:** fits the existing
  "variant in several pairs" machinery and keeps the rows table short.
  Rejected because `entry` and the representative trial would then mix
  addresses, which is exactly what replication is meant to separate.

## Decisions (2026-11-19)

1. **Report size:** every replica row is listed in the Markdown report,
   because the report is the evidence. The research Test 7 rows table
   then has 1280 lines. The curve table keeps one row per geometry, with
   the replica summary.
2. **R:** 4 for standard and research, 2 for quick. New RESULTS.md entries
   move from `-n 6` to `-n 5`.
3. **Replica-dependence flag:** kept, with the 2026-11-05 thresholds
   (spread above 1.25, every replica's trial range within 10%).
4. **Static-kernel placement:** fixed loop alignment, below. Generated
   copies of the static kernels (a new backend for Tests 1–6) and leaving
   the code as it is were rejected. `placement-ab.sh` stays the tool for
   measuring how much placement matters.

## Static kernels: fixed loop alignment

The placement A/Bs ([2026-11-05](../../placement-ab-2026-11-05/README.md),
[2026-11-18](../../placement-ab-2026-11-18/README.md)) showed that where a
static kernel's loop sits changes Tests 1–4 by up to 2× on x86-64 and 20%
on the Raspberry Pi 4, with identical instructions. Any unrelated edit
could move it, so two builds were comparable only after checking their
line offsets and 16-byte phases.

1. **Change** (instructions unchanged):
   - `sum_threshold`, `count_decisions` and every `pattern_sites_N` put
     `.p2align 6` before their inner (element or block) loop inside the
     asm block. The padding sits between the pass loop's `mov` and the
     inner loop, so it runs once per pass, not per element.
   - `loop_exit` and `loop_exit_body2` put it before their outer loop.
     Padding before the inner loop would run once per loop, up to 2²⁴
     times per call at C = 1. Their inner loop follows the outer loop's
     single `mov`: 4 bytes in on AArch64, 2–3 on x86-64 depending on the
     registers.
   - `sum_branchless` is a C function, so `.p2align` inside an asm block
     cannot reach its loop. It gets `__attribute__((aligned(64)))`, which
     fixes the function's line offset; its loop's offset then depends only
     on the compiler's code for this function, not on unrelated edits.
2. **Why 64 bytes:** a line boundary is also a 32- and 16-byte boundary,
   so the loop has the same phase at every granularity the A/Bs found to
   matter, and no loop shorter than 64 bytes crosses a line. The A/Bs
   recorded function offsets, so the loop phases follow from the
   disassembly:
   - Pi: phase 0 was fast for both 24-byte loops (`sum_threshold`,
     `sum_branchless`, two 16-byte blocks), but `count_decisions` at
     phase 0 runs at 5.5 cycles per element against 5.0 at phase 12.
   - x86-64: in today's build `count_decisions`' 19-byte loop starts 18
     bytes into the function, so the slow function offset 32 put the loop
     across a line boundary. At 64-byte alignment it cannot cross one.

   It is still one placement per kernel and may be slow on another core;
   the aligned-build A/B (item 6) records how it compares with today's.
3. **x86-64 JCC padding:** `run.sh`'s `-malign-branch` flags keep padding
   jumps off 32-byte boundaries. With the loop at a line boundary, the
   loop's position no longer depends on code before it, but jumps inside
   the loop may still get padding. `check_jcc.sh` must still list none.
4. **Not covered:** `dispatch_indexed` (Test 3) and its leaves are C;
   their placement stays as GCC chooses, and its line offsets stay
   in the manifests. The C fallback kernels keep their compiler placement.
5. **Checks:** `check_kernels.sh` requires the inner-loop start (latest
   backward-branch target) of `sum_threshold`, `count_decisions` and every
   `pattern_sites_N`, the outer-loop start (earliest) of both `loop_exit`
   kernels, and the function `sum_branchless` to be 64-byte aligned in the
   final binary. A C-kernel build checks only `sum_branchless`.
   `unaligned_fixture.c` (`count_decisions` without its `.p2align`) must
   fail it. The export does not declare the alignment; the kernel
   revisions went up instead.
6. **Acceptance before adopting it:** a placement A/B of the aligned build
   on the four machines (`placement-ab.sh` with pads that move the
   functions but, with the alignment, not the loops) must show that the
   pads no longer separate Tests 1, 2, 4 and 6. Test 3 is expected to
   still move. A placement A/B can also compare the aligned build with
   today's code to show which machines get faster or slower.
   [Result](../../placement-ab-2026-11-19/README.md): passed. The first
   `.p2align 6` absorbs every pad, so only `sum_threshold`'s entry moved
   and Test 3 did not move either. Against the earlier A/Bs, the aligned
   placement is the fast one for `count_decisions` on Zen 5 and Skylake
   and the slow phase on the Pi, and the slow one for `sum_threshold` on
   Skylake. On Haswell, Test 6's `loop_exit` separated between two
   builds with the same line offsets (its loop at a 4 KiB page start
   against 64 bytes later, misses unchanged): an absolute-address effect
   that line alignment cannot remove, accepted and documented on
   2026-11-20.

## Placement evidence

The [2026-11-18 `ALIGN=4` A/B](../../placement-ab-2026-11-18/README.md) on
the Raspberry Pi 4 found that a kernel's phase within a 16-byte block
changes Tests 1–4 by up to 20% in cycles and 38% in ratios. That explains
the Pi's difference between the 2026-11-01 and 2026-11-05 campaigns. For
this contract:

- **Test 7's P grid stays as it is.** Within a 16-byte block, standard
  P = {0, 28} covers phases 0 and 12, research P = {0, 4, 28, 60} phases 0,
  4 and 12. The static-kernel effect concerns how many 16-byte blocks a
  short loop spans. Test 7's chains are not short loops, and the revision-6
  Pi rows did not change between P = 0 and P = 28. Phase 8 is not covered;
  add it only if a run shows a phase effect in Test 7.
- **Static kernels:** placement is now isolated as a first-order
  variable for Tests 1–4 on all four machines, which is why revision 7
  fixes the asm kernels' loop alignment (decision 4).

## Deliverables

- [x] Fixed 64-byte loop alignment in the asm kernels and
  `sum_branchless`, its `check_kernels.sh` rule and negative fixture,
  `BENCH_REVISION` 7 (2026-11-19).
- [x] The aligned-build placement A/B on the four machines (accepted
  before the rest ships): [2026-11-19](../../placement-ab-2026-11-19/README.md),
  passed for line offset and phase on all four machines; palvelin's
  Test 6 separated between equal line offsets (absolute address).

Revision 8:

- [x] Replica mapping (`layout_prepare_all()` maps R copies,
  replica-major), per-replica variants, pairs and parameters, alternating
  measurement order, growable `pair_info[]`, `MAX_PARAMS` 20.
- [x] Replica summary in the curve tables and the ratio lines (median and
  range over replicas), replica-dependence flag, thresholds in meta.
- [x] `check_export.py`: revision 8, replica grid and numbering, equal
  static parameters and re-emitted bytes per replica, distinct entries
  with equal page offsets, mapping order, summaries and flags; negative
  fixtures in `check_export_test.py` and `smoke_test.sh` (a changed
  replica summary cell, a duplicated entry, a missing replica).
- [x] `perf_test.c` (replica grids, partial replica skips after injected
  `mmap`/`mprotect` failures, order), smoke/CI greps, README Profiles
  table and revision-8 migration section, AGENTS.md, PLAN.md.
- [ ] Hardware: a revision-8 `collect-evidence.sh` campaign on the four
  machines, compared with the 2026-11-05 slow-state rows.
