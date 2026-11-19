# Stage 4, fourth milestone: layout replication for Tests 7 and 8 (draft)

Status: **draft for review, not implemented.** This contract covers the
fourth Stage 4 checklist item in `PLAN.md`, layout replication, for the
generated-code tests only (Tests 7 and 8). It does not cover the optional
front-end PMU groups. Placement replication for the static kernels of
Tests 1–6 is out of scope here; "Placement evidence" below says what the
placement A/Bs mean for it.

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
- `BENCH_REVISION` 7, `profile_revision` 4. Tests 1–6 keep their kernels,
  inputs, grids and protocol, but kernel addresses can move, so the
  revision rule applies as usual. Revision-6 Test 7/8 rows are one
  replica each and are not comparable with revision-7 rows. Comparing
  them would compare one sample with a distribution.
- The export stays schema 2. Replication adds variants, pairs and
  parameters, not new record types. `MAX_PARAMS` grows from 16 to 20,
  because Test 7 already uses all 16. `pair_info[]` becomes growable like
  `trial_log[]` (research Test 7 needs 160 × R pairs against today's
  `MAX_PAIRS` 256).
- `check_export.py` accepts revisions 4–7. A revision-6 export keeps its
  current checks (R = 1, no replica parameter).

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
at `-n 6`, so R = 4 makes about 2 and 2.7 minutes. Research scales the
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

## Decisions for review

1. **Report size:** with one variant per replica, the research Test 7
   rows table has 1280 lines. Recommendation: list them all in the
   Markdown report (it is the evidence) and keep the curve table one row
   per geometry. The alternative is to list replica rows only in the
   export and give the report the summary table alone.
2. **R:** 4 for standard and research. Research could take 8 at about
   twice the run time. Recommendation: 4, decided after the first hardware
   run shows how often spread appears.
3. **Threshold flag:** keep the 2026-11-05 thresholds (1.25 spread, 10%
   range), or report the spread only, without a flag. Recommendation:
   keep the flag; it makes the run-long state visible within a single run.
4. **Static-kernel placement** (Tests 1–6), now that the placement A/Bs
   have isolated it:
   - (a) Align each asm kernel's inner loop to 64 bytes (`.p2align 6`
     inside the asm block). Placement then no longer moves with unrelated
     edits or compilers, so builds become comparable. It is still one
     placement per kernel and could be a slow one on some core. Phase 0 is
     fast for both 24-byte loops on the Pi and avoids `count_decisions`'
     slow offset 32 on x86-64. On x86-64 it has to stay compatible with
     the JCC padding, and it changes Tests 1–6 numbers (a revision bump,
     which revision 7 has anyway).
   - (b) Keep the code as it is. `placement-ab.sh` measures the
     distribution, and every comparison checks line offsets and 16-byte
     phases first.
   - (c) Replicate in the benchmark through generated copies of the
     kernels. That means a new backend for Tests 1–6 and new checks.

   Recommendation: (a) in revision 7 together with this contract, with
   `placement-ab.sh` kept for distributions. Choose it only after a
   placement A/B of the aligned build on the four machines.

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
- **Static kernels: decision 4 below.** Placement is now isolated as a
  first-order variable for Tests 1–4 on all four machines. Replication
  within one run is not possible for the static kernels, because they
  cannot be moved at run time without generated code.

## Deliverables (when approved)

- [ ] Replica mapping (`layout_prepare_all()` maps R copies,
  replica-major), per-replica variants, pairs and parameters, alternating
  measurement order, growable `pair_info[]`, `MAX_PARAMS` 20.
- [ ] Replica summary in the curve tables and the ratio lines (median and
  range over replicas), replica-dependence flag, thresholds in meta.
- [ ] `check_export.py`: revision 7, replica grid and numbering, equal
  static parameters and re-emitted bytes per replica, distinct entries
  with equal page offsets, mapping order, summaries and flags; negative
  fixtures in `check_export_test.py` and `smoke_test.sh` (a changed
  replica summary cell, a duplicated entry, a missing replica).
- [ ] `perf_test.c` (replica grids, partial replica skips after injected
  `mmap`/`mprotect` failures, order), smoke/CI greps, README Profiles
  table and revision-7 migration section, AGENTS.md, PLAN.md.
- [ ] Hardware: a revision-7 `collect-evidence.sh` campaign on the four
  machines, compared with the 2026-11-05 slow-state rows.
