# Placement A/B of the aligned build (revision 7), 2026-11-19

The [revision-7 contract](../superpowers/plans/2026-11-18-stage4-layout-replication.md)
fixes the asm kernels' loops on 64-byte boundaries and accepts the change
only after a placement A/B of the aligned build on the four machines
(Static kernels, item 6): the pads must no longer separate Tests 1, 2, 4
and 6. This is that A/B, run on PR #14's head.

**Result:** the gate passes. No Tests 1, 2, 4 or 6 metric separated on
licepad, seuranta or taistelu; none separated at all there, Test 3
included. palvelin ran under a load average of 4–7 and separated 16
metrics, all between placements whose measured kernels sit at the same
addresses, so they are noise. The A/B is weaker than the contract
expected, though: the first `.p2align 6` absorbs every pad, so
`sum_threshold`'s entry is the only kernel code that moves between pads
0–20. The run shows that code before the kernels can no longer move them,
and that a whole 64-byte shift (the pad-64 control) changes nothing, but
not that the loops would be insensitive to a move that the alignment
cannot absorb.

## Runs and integrity

```sh
TESTS="1 2 3 4 6" ./placement-ab.sh                                         # x86-64
ALIGN=4 PADS="0 4 8 12" MAX_PLACEMENTS=4 TESTS="1 2 3 4 6" ./placement-ab.sh  # Pi
```

All at commit `31eb918` (revision 7), `-n 6`, Test 6 at the standard
profile, pinned to CPU 0 and read back in every export.

| Host | CPU | Compiler | Pads | Rounds, runs | Time (UTC+2) | Load (1 min) |
| --- | --- | --- | --- | --- | --- | --- |
| licepad | i5-8350U | GCC 16.2.1 | 0, 4, 20, 64 | 4, 16 | 08:38–09:21 | 1.0–2.5 |
| palvelin | i7-4770 | GCC 16.2.1 | 0, 4, 20, 64 | 4, 16 | 08:37–09:17 | 3.8–6.8 |
| seuranta | Raspberry Pi 4 | GCC 14.2.0, `ALIGN=4` | 0, 4, 8, 12, 64 | 10, 50 | 08:35–14:09 | 1.0–3.9 |
| taistelu | Ryzen 5 9600X (WSL2) | GCC 15.2.0 | 0, 20, 64 | 6, 18 | 08:35–09:00 | 0.3–1.1 |

taistelu has one placement besides pad 0: the script tried pads 4–60 and
only pad 20 gave new offsets. palvelin's 2026-11-05 run had a load of
0.5–3.2.

- Every run passed `check_export.py` against its report, code manifest
  and binary. Every build passed `check_kernels.sh` with all eleven
  64-byte boundary lines, and `check_jcc.sh` listed nothing on x86-64.
  Every build's normalized kernel disassembly equals pad 0's.
- Re-running `placement_ab.py analyze` from `31eb918` on each extracted
  archive reproduces its `analysis.md` exactly.

## What the pads moved

| Host | Pad | `sum_threshold` entry | Every other kernel |
| --- | ---: | ---: | --- |
| licepad, palvelin | 0 | 32 | base addresses |
| | 4, 20 | 48, 0 | base + 64 |
| | 64 | 32 | base + 64 |
| seuranta | 0, 4, 8, 12 | 12, 16, 20, 24 | base addresses |
| | 64 | 12 | base + 64 |
| taistelu | 0, 20 | 48, 16 | base addresses |
| | 64 | 48 | base + 64 |

(Entry: link address % 64. Base + 64: the same line offsets 64 bytes
later.) `sum_threshold` comes first in the file and contains the first
`.p2align 6`, so the padding before its inner loop absorbs every pad
below 64. Its inner loop, and every kernel after it, `dispatch_indexed`
and the leaves included, stay at the same absolute address. On x86-64,
pads 4 and 20 grow `sum_threshold` past its line, which moves everything
after it by 64 bytes, the same as the control. Every asm loop is at line
offset 0 in every build.

## Verdicts

| Host | Metrics | Separated | Verdict |
| --- | ---: | ---: | --- |
| licepad | 96 | 0 | none |
| palvelin | 96 | 16 | *same-offset pair separated* |
| seuranta | 93 | 0 | none |
| taistelu | 96 | 0 | none |

palvelin's 16 separations span Tests 2, 3, 4 and 6 and match the chance
expectation for four rounds (about 16.5 before the 2% filter). Their
within-placement ranges reach 15–41% of the midpoint, against at most
3.6% on the Pi. Every separated pair has identical kernel addresses
except for `sum_threshold`'s entry. For example, `count_decisions`
1/2 clustered separates pads 20 and 64, which share every address. The
same metrics gave narrow ranges on 2026-11-05 at a lower load. palvelin
therefore says nothing about placement this time; its runs passed every
check.

On the Pi the ranges over all five builds are as narrow as within one
placement on 2026-11-18. Examples: Test 1 sorted 3.015–3.020 cycles per
element, Test 2 1/2 periodic 5.501–5.507, `sum_branchless` 2.513–2.517.

## The aligned placement against the old ones

The kernel instructions are those of the 2026-11-05 and 2026-11-18 A/Bs
(their builds differ only in padding), so comparing their per-pad ranges
with today's shows which old placement the aligned build matches. These
are separate sessions, so treat differences of a few percent as day
effects. Loop: inner-loop start % 64, from each build's disassembly.

**Pi** (2026-11-18, `ALIGN=4`): every loop starts at 16-byte phase 0. The
aligned build reproduces the 2026-11-18 pad-0 placement in Tests 1, 2 and
4. `sum_threshold` and `sum_branchless` are fast (24-byte loops in two
16-byte blocks: T1 sorted 3.02 cycles, branchless 2.51), and
`count_decisions` takes 5.50 cycles per element in 1/2 periodic rows, not
the 5.00 of phase 12. The T2 1/2 effective cost is 15.43–15.46 and the
T4 sorted branchless/branch ratio 0.83–0.84. Test 3 matches the old pad-4
placement (T = 2 cyclic 11.5 cycles per call).

**x86-64** (2026-11-05, revision 6):

| Host | Metric | Old: loop at → value | Aligned (loop at 0) |
| --- | --- | --- | ---: |
| taistelu | T2 1/2 periodic, cycles/elem | `count_decisions` 50 → 1.59–1.72; 18 → 1.03–1.06 | 1.02–1.06 |
| taistelu | T2 1/2 shuffled/periodic | 50 → 8.53–8.91; 18 → 12.52–12.80 | 12.40–12.94 |
| licepad | T1 sorted, cycles/elem | `sum_threshold` 50 → 2.02–2.20; 2 → 2.61–2.74; 18 → 1.89–2.00 | 2.54–2.57 |
| licepad | T4 sorted branchless/branch | 50 → 0.87–1.04; 2 → 0.79–0.87; 18 → 1.14–1.23 | 0.79–0.81 |
| licepad | T2 1/2 periodic, cycles/elem | `count_decisions` 34, 2 → 2.79–2.92; 50 → 2.99–3.08 | 2.76–2.77 |
| palvelin | T1 sorted, T2 1/2 periodic | no placement effect on 2026-11-05 | lowest values equal the old ones |

- On Zen 5 the aligned build is the fast `count_decisions` placement.
- On Skylake `count_decisions` is at its fast placement, but
  `sum_threshold` at line offset 0 behaves like the old offset 2: about
  25% more cycles per element on sorted input than at offset 18. The
  Test 1 ratio and Test 4's sorted ratio follow from that. This is the
  case the contract allowed for ("may be slow on another core"): the
  alignment makes the placement fixed, not optimal.

## Conclusions

- The acceptance gate (item 6) passes on licepad, seuranta and taistelu.
  palvelin's run is inconclusive because of its load, not a failure;
  the reason it would have been informative (pads 4 and 20 moving
  `sum_threshold`'s entry) is covered by licepad's GCC 16 builds, which
  have the same layout.
- With the alignment, code before a kernel cannot move its loop, and
  neither can a compiler version: every loop is at a line boundary in
  every build, as `check_kernels.sh` enforces. Only changes inside the asm
  blocks can move them.
- Test 3 did not move in this A/B, because `dispatch_indexed` and its
  leaves follow aligned code. They are not aligned themselves, so an edit
  between the aligned kernels and them can still move them.
- Revision-7 numbers are one fixed placement. On the Pi it is the
  2026-11-01-like one (Test 1 ratio 4.3–4.4), and on Skylake it is a slow
  one for `sum_threshold`. Comparisons with revisions 4–6 must say which
  old placement they correspond to.

## Archive identity

The archives stay local, like the evidence archives.

| Archive | SHA-256 |
| --- | --- |
| `placement-ab-licepad-20261119-083833.tar.gz` | `568c0e2f8862bdb31871f4033fe1cdf82b5f459be97b672d896a9064c86b32d2` |
| `placement-ab-palvelin-20261119-083707.tar.gz` | `ef4348ee9c719db0af9339e6fe5f7b04bfbe5b64262e465f420a89965821f7fa` |
| `placement-ab-seuranta-20261119-083509.tar.gz` | `f4b47286139e865685771722a893f3c4b9e6909b09e24151a03e40704c4e0b56` |
| `placement-ab-taistelu-20261119-083526.tar.gz` | `70999fefc79d8569c012396102607da371c62f81cc89472345391bf41907747f` |
