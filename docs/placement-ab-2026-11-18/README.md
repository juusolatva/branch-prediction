# Placement A/B on the Raspberry Pi 4 with 4-byte steps, 2026-11-18

The [2026-11-05 placement A/B](../placement-ab-2026-11-05/README.md) found no
effect of a 32-byte shift on the Raspberry Pi 4. That left the Pi's
difference between the two hardware campaigns unexplained: the 2026-11-01
build had `sum_threshold` and `count_decisions` at line offset 36, the
2026-11-05 build at 32, and GCC's default alignment cannot reproduce a
4-byte move. This run used `ALIGN=4`, which moves every kernel by exactly
the pad on AArch64.

**Result:** the 4-byte phase matters on the Cortex-A72, and it explains the
Pi's campaign difference. Within one session, the placement that puts
`sum_threshold`'s and `count_decisions`' inner loops at the 2026-11-05
build's 16-byte phase reproduces that campaign's Pi numbers. The other
placements reproduce the 2026-11-01 numbers. For the two 24-byte loops
measured here (`sum_threshold`, `sum_branchless`), the slow placement is
the one where the loop spans three 16-byte blocks instead of two. The
same-offset control (pad 64) never separated from pad 0.

## Run and integrity

```sh
ALIGN=4 PADS="0 4 8 12" MAX_PLACEMENTS=4 ./placement-ab.sh
```

- seuranta, Raspberry Pi 4 Model B Rev 1.5 (Cortex-A72), GCC 14.2.0,
  commit `ec956a9`. Tests 1–4 at the defaults with `-n 6`, pinned to CPU 0,
  read back in every export.
- Five builds (pads 0, 4, 8, 12 and the pad-64 control), ten rounds of a
  Williams design, 50 runs, from 21:46 on 2026-11-18 to 03:11 on
  2026-11-19. One-minute load average 1.0–2.6 before and after each run.
- Build flags besides the pad header: `-std=c99 -O2 -fno-tree-vectorize
  -fno-if-conversion -falign-functions=4 -falign-loops=4 -falign-jumps=4
  -falign-labels=4`. These are not `run.sh`'s builds, so only the comparison
  between pads counts. The absolute numbers are not campaign numbers.
- Every run passed `check_export.py` against its report, code manifest and
  binary. Every build passed `check_kernels.sh`, and every build's
  normalized kernel disassembly equals pad 0's. Re-running
  `placement_ab.py analyze` from `ec956a9` on the extracted archive
  reproduces the archived `analysis.md` exactly.

Every pad shifts every kernel by exactly the pad:

| Pad | `sum_threshold` | `count_decisions` | `dispatch_indexed`, `leaf_0` | `sum_branchless` |
| ---: | ---: | ---: | ---: | ---: |
| 0, 64 | 52 | 52 | 0 | 20 |
| 4 | 56 | 56 | 4 | 24 |
| 8 | 60 | 60 | 8 | 28 |
| 12 | 0 | 0 | 12 | 32 |

## Verdicts

Of 73 metrics, 49 are *partial* and 24 *none*. None is *line offset* and
none is *same-offset pair separated*. *Partial* is expected here: for each
kernel, one or two of the four placements differ from the rest, while the
verdict *line offset* requires every pair of differing offsets to separate.
With ten rounds, two placements without a real difference have disjoint
ranges with probability 0.001%, so the separations are not chance. In the
separated metrics, every within-placement range is at most 3.6% of its
midpoint, most of them below 0.5%.

## Findings

### The campaign difference, reproduced in one session

Pad 12 puts the two kernels at the 2026-11-05 build's 16-byte phase. Pads
0, 4 and 8 give other phases, and pad 0 matches the 2026-11-01 build's
phase (52 and 36 are both phase 4 within 16 bytes). Ranges over ten rounds:

| Metric | Pads 0, 4, 8 | Pad 12 | 2026-11-01 campaign | 2026-11-05 campaign |
| --- | --- | --- | ---: | ---: |
| T1 shuffled/sorted ratio | 4.302–4.406 | 3.849–3.879 | 4.37 | 3.85 |
| T1 sorted, cycles/elem | 3.015–3.018 | 3.505–3.507 (+16.2%) | | +16% |
| T2 1/2 periodic, cycles/elem | 5.501–5.503 | 5.001–5.003 (−9.1%) | | −9% |
| T2 1/2 shuffled/periodic ratio | 2.385–2.411 | 2.598–2.619 | 2.39 | 2.61 |
| T2 1/2 effective cost | 15.403–15.441 | 16.199–16.208 | 15.43–15.44 | 16.20–16.21 |
| T4 sorted, branchless/branch | 0.828–0.844 (8: 0.993–1.002) | 0.715–0.723 | 0.83 | 0.72 |

Every Tests 1–4 difference the [revision-6
report](../hardware-evidence-2026-11-05/README.md) listed for the Pi
reappears with the placement alone, in the same direction and size. On the
Pi, the campaign difference was the 4-byte move.

### 16-byte blocks

The Cortex-A72 fetches up to 16 bytes per cycle. The inner loops of
`sum_threshold` and `sum_branchless` are six instructions (24 bytes), so,
depending on their phase, they span two or three 16-byte blocks:

| Pad | `sum_threshold` loop phase, blocks | Sorted cycles/elem | `sum_branchless` loop phase, blocks | Cycles/elem |
| ---: | --- | ---: | --- | ---: |
| 0 | 0, 2 | 3.016 | 4, 2 | 2.514 |
| 4 | 4, 2 | 3.016 | 8, 2 | 2.514 |
| 8 | 8, 2 | 3.016 | 12, **3** | **3.005** |
| 12 | 12, **3** | **3.506** | 0, 2 | 2.514 |

(Phase: the loop's first instruction's address mod 16, from the builds'
disassembly.) In both kernels the three-block placement costs about half a
cycle more per element, and nothing else changes. On 2026-11-05,
`sum_threshold` at 32 put its loop at phase 12 (three blocks), while
2026-11-01's 36 put it at phase 0 (two blocks).

`count_decisions`' loop is five instructions (20 bytes) and spans two
blocks at every phase here, yet phase 12 is the *fast* placement (5.00
against 5.50 cycles per element in periodic rows; its loop branch is then
the last instruction of its second block). Block count does not explain
that case; this run does not identify why.

### Other kernels

- **Test 4 branchless vs. branch:** pad 8 (where `sum_branchless` is slow)
  gives a sorted ratio of 1.00 instead of 0.72–0.84, and a shuffled ratio of
  0.23 instead of 0.19.
- **Test 3:** `dispatch_indexed` and its leaves move together. At offset 12
  (pad 12) the T = 1 rows take 7.0 instead of 6.0 cycles per call, and the
  cyclic T = 2–8 rows 10.5 instead of 11.0. At offset 4 (pad 4) the cyclic
  T = 2–8 rows take 11.5. The T = 2–8 effective costs rise from 18.0
  (pads 0, 64) to 18.5 (pad 4) and 19.0–19.1 (pads 8, 12). This construction
  has 64 leaves at two alternating line offsets, so the mechanism is not
  separable from these runs.
- **T1 effective cost** moved only from 20.4–20.5 (pads 0, 4, 64) to 20.2
  (pads 8, 12), below the 2% separation threshold.

## Conclusions

- On the Cortex-A72, a kernel's phase within a 16-byte block is a
  first-order variable: up to 20% in a predictable row's cycles and 38% in
  an equal-work ratio, with identical instructions and inputs, and with
  misses unchanged. A 32-byte shift preserves the phase, which is why the
  2026-11-05 A/B saw nothing.
- The Pi's difference between the 2026-11-01 and 2026-11-05 campaigns is
  explained by the 4-byte move of `sum_threshold` and `count_decisions`.
  Together with the 2026-11-05 A/B, placement is now isolated as the cause
  on all four machines, except the Intel hosts' Test 3 T = 64 ratio.
- Comparing builds requires matching phases at the granularity the core
  fetches, not only 64-byte line offsets: 16 bytes on the Cortex-A72.

## Archive identity

The archive stays local, like the evidence archives.

| Archive | SHA-256 |
| --- | --- |
| `placement-ab-seuranta-20261118-214616.tar.gz` | `6f8d6f3f58812a151e14686b82b2ca7acda741f687ea7fd23438d265751421d0` |
