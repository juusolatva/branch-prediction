# Placement A/B, 2026-11-05

The [revision-6 campaign](../hardware-evidence-2026-11-05/README.md) found
that identical kernels at another offset within their 64-byte line gave
different Tests 1–4 ratios and effective costs than five days earlier, and
named placement as the best-supported explanation without isolating it.
`./placement-ab.sh` isolates it: on each machine it builds the same source
with the kernels shifted by a `.skip` at the start of `.text`, checks that
the kernels' instructions are unchanged, and alternates the builds in one
pinned session (Williams design), with pad 64 as a control that keeps pad 0's
line offsets at other absolute addresses.

**Result:** on the three x86-64 machines, a kernel's line offset alone
changes equal-work ratios and costs by up to a factor of four, and the
same-offset control reproduces pad 0. On both Intel machines one pad
recreates the 2026-11-01 build's offsets for every Tests 1–4 symbol, so the
earlier campaign's placement and the later one ran side by side; most of the
differences between the campaigns reappear, but not all. On the Raspberry
Pi 4 a 32-byte shift changes nothing. Its earlier difference came from a
4-byte move that GCC's default alignment cannot reproduce. The
[2026-11-18 follow-up](../placement-ab-2026-11-18/README.md) reproduced it
with `ALIGN=4`: on the Pi, the phase within a 16-byte block matters.

## Runs and integrity

All four machines ran commit `aab3422` (the same `branch_bench.c` and
`run.sh` as the revision-6 campaign's `16c9c71`), Tests 1–4 at the defaults
with `-n 6`, pinned to CPU 0 (read back in every export). Every run passed
`check_export.py` against its report, code manifest and binary, every build
passed `check_kernels.sh` (and `check_jcc.sh` on x86-64), and every build's
normalized kernel disassembly equals pad 0's. Re-running `placement_ab.py
analyze` from `aab3422` (the analyzer the runs used) on the extracted
archives reproduces each archived `analysis.md`. The current analyzer gives
the per-kernel verdicts, Groups, build flags and chance estimate used
below, so its output differs from the archived files.

| Host | CPU | Compiler | Pads kept | Rounds | Runs |
| --- | --- | --- | --- | ---: | ---: |
| licepad | i5-8350U | GCC 16.2.1 (Fedora) | 0, 4, 20, 64 | 4 | 16 |
| palvelin | i7-4770 | GCC 16.2.1 (openSUSE) | 0, 4, 20, 64 | 4 | 16 |
| seuranta | Raspberry Pi 4 (Cortex-A72) | GCC 14.2.0 | 0, 20, 64 | 6 | 18 |
| taistelu | Ryzen 5 9600X (WSL2) | GCC 15.2.0 | 0, 20, 64 | 6 | 18 |

**Step size depends on the compiler.** Each script scans pads 0, 4, …, 60
and keeps those that give new line offsets. With GCC 14 (AArch64) and
GCC 15 (x86-64), pads 4–16 are absorbed and pads 20–48 give a single
placement, a 32-byte shift of every kernel. With GCC 16 on x86-64, pad 4
already shifts by 16 bytes (the reason was not investigated).

**Campaign placements.** Pad 0 is the revision-6 campaign's build on every
host (identical line offsets for all Tests 1–4 kernels and leaves). On
licepad and palvelin, pads 4–16 give exactly the 2026-11-01 build's offsets
for all 68 Tests 1–4 symbols. On taistelu both campaigns already shared pad
0's offsets. On the Pi the 2026-11-01 build had `sum_threshold` and
`count_decisions` at offset 36, which no pad reaches under default
alignment.

| Host | Pad | `sum_threshold` | `count_decisions` | `dispatch_indexed` / leaves | `sum_branchless` |
| --- | --- | ---: | ---: | ---: | ---: |
| licepad, palvelin | 0 (= 2026-11-05 build), 64 | 32 | 16 | 32 | 32 |
| | 4 (= 2026-11-01 build) | 48 | 32 | 0 | 0 |
| | 20 | 0 | 48 | 0 | 0 |
| seuranta | 0 (= 2026-11-05 build), 64 | 32 | 32 | 32 | 0 |
| | 20 | 0 | 0 | 0 | 32 |
| taistelu | 0 (= both campaigns), 64 | 48 | 32 | 0 | 48 |
| | 20 | 16 | 0 | 32 | 16 |

(Leaves alternate between two offsets; the column shows `leaf_0`.)

## How to read the verdicts

A pair of placements is *separated* for a metric when their ranges over the
rounds do not overlap and their midpoints are at least 2% apart.
`placement_ab.py analyze` judges each metric against the line offsets of
the kernels it measures (a row's kernel, both kernels of a pair, Test 3's
caller together with its 64 leaves) and prints the pads that share them as
**Groups**; the counts below come from that analysis. The archived
`analysis.md` files predate it and compared the whole signature, so on the Intel
hosts pads 4 and 20, which differ in `sum_threshold` and `count_decisions`
but not in Test 3's code, counted as different placements for Test 3.

- **line offset:** every pair whose measured kernels' offsets differ is
  separated, and no pair with equal offsets.
- **partial:** some but not all of the differing pairs are separated. On the
  Intel hosts most Test 2 metrics are partial because only
  `count_decisions` at offset 32 (pad 4) is slow, while offsets 16 and 48
  behave alike. That is still a line-offset effect, but a property of one
  offset, not of any move.
- **same-offset pair separated:** a pair with equal offsets (the pad 0/64
  control) is separated: other address bits, drift, or chance.

**Chance level.** With r rounds and no real difference, two placements have
disjoint ranges with probability 2 / C(2r, r): 2.9% for 4 rounds, 0.22% for
6. Across the Intel hosts' 75–76 metrics and 6 pairs that is about 13 chance
separations before the 2% filter; the analysis now prints this estimate. The
two same-offset separations on each Intel host are within it. The 6-round
hosts expect about 0.5 and show none.

| Host | Metrics | line offset | partial | same-offset | none |
| --- | ---: | ---: | ---: | ---: | ---: |
| licepad | 76 | 3 | 41 | 2 | 30 |
| palvelin | 75 | 2 | 24 | 2 | 47 |
| seuranta | 71 | 1 | 0 | 0 | 70 |
| taistelu | 76 | 31 | 1 | 0 | 44 |

(One metric each on licepad and palvelin is incomplete: an effective cost
that is not resolved in every run.)

## Findings

### Two mechanisms

**Front end, not prediction (Test 2, all x86-64 hosts).** `count_decisions`
at line offset 32 is slow on Zen 5 and on both Intel cores, and its misses do
not change:

| Host | Row | Offset 32 | Other offsets | Misses per element |
| --- | --- | ---: | ---: | --- |
| taistelu | 1/16 periodic | 1.956–1.987 cycles/elem | 1.020–1.054 (offset 0) | ≤ 0.00002 at both |
| taistelu | Constant 0 | 2.005–2.015 | 1.058–1.087 | ≤ 0.00002 |
| palvelin | 1/16 periodic | 3.005–3.010 | 2.017–2.025 (offsets 16, 48) | ≤ 0.0004 |
| licepad | 3/4 periodic | 3.114–3.211 | 1.865–2.012 | ≤ 0.0002 |

Every predictable Test 2 row on taistelu runs at about one cycle per element
at offset 0 and up to two at offset 32, so Test 2's ratios move by 6–58%
and its effective costs by about 4% (1/2 shuffled vs periodic: 8.55–8.91 at
offset 32, 12.52–12.80 at offset 0). On palvelin the effective cost of
1/16 shuffled vs periodic halves (31.8–32.0 → 14.9–15.3) because the
periodic side slows, not because a miss gets cheaper. The data show a
fetch/decode-side effect of where the loop sits; they do not identify which
structure (uop cache, loop buffer, fetch block) causes it.

**Indirect prediction (Test 3, palvelin).** With `dispatch_indexed` and its
leaves at offset 0 (pads 4 and 20), the T = 2 cyclic sequence mispredicts on
nearly every call: 0.954 misses per dispatch and 26.0–26.6 cycles, against
0.000 and 6.0 at offset 32 (pads 0 and 64). Its shuffled/cyclic ratio is
0.634–0.648 against 2.73–2.88. This is exactly the 2026-11-01 anomaly
(0.904–0.923 misses per dispatch, ratio 0.65), now reproduced in one
session by placement alone: a Haswell indirect-predictor outcome that
depends on the addresses of the call site or targets, not a property of a
two-target cycle. licepad's Test 3 rows at T = 1 are likewise about 35% faster
with the code at offset 0 (verdict `line offset`), with misses near zero.

### The campaign differences

Ranges over the rounds (pad 4 = the 2026-11-01 offsets, pad 0 = the
2026-11-05 build), next to the revision-6 report's campaign ranges:

| Host | Metric | 2026-11-01 → 2026-11-05 | A/B pad 4 → pad 0 | Reproduced |
| --- | --- | --- | --- | --- |
| palvelin | T3 T = 2 shuffled/cyclic | 0.65 → 2.81 | 0.636–0.639 → 2.817–2.875 | yes |
| palvelin | T1 effective cost | 21.39–21.46 → 21.65–21.67 | 21.18–21.22 → 21.64–21.70 | yes (direction; pad 0 equal) |
| palvelin | T1 shuffled/sorted | 7.086–7.143 → 7.218–7.274 | 6.447–7.172 → 7.087–7.316 | direction only, overlapping |
| palvelin | T3 T = 64 shuffled/cyclic | 4.011–4.060 → 3.584–3.712 | 3.558–3.712 → 3.676–3.949 | **no** |
| licepad | T1 shuffled/sorted | 5.188–5.249 → 5.723–6.282 | 4.469–5.153 → 6.437–6.694 | yes |
| licepad | T1 effective cost | 21.48–21.57 → 23.02–23.25 | 21.57–22.93 → 23.05–23.34 | yes |
| licepad | T4 sorted branchless/branch | 0.790–0.801 → 1.047–1.092 | 0.792–0.869 → 0.869–1.038 | yes (direction; ranges touch) |
| licepad | T3 T = 64 shuffled/cyclic | 5.033–5.124 → 4.257–4.769 | 4.198–4.760 → 4.212–4.796 | **no** |
| taistelu | T2 1/2 shuffled/periodic | 8.751–8.973 → 8.625–8.880 (no move) | pad 0 8.551–8.910, pad 20 12.520–12.798 | consistent: unchanged offset, unchanged ratio |
| seuranta | T1 shuffled/sorted | 4.367–4.386 → 3.845–3.859 (4-byte move) | pad 0 3.850–3.876, pad 20 3.838–3.867 | not testable with 32-byte steps |

So placement explains most of the Intel differences, including the sign
change of licepad's sorted branchless/branch comparison and the Haswell
Test 3 anomaly. Both Intel hosts' Test 3 T = 64 ratio drop is **not**
explained by line offsets: pad 4 recreates the 2026-11-01 offsets of the
caller and all leaves, yet gives the 2026-11-05 ratio. Something else
changed between the campaigns for that metric (absolute addresses beyond the
line, data placement, environment); this A/B cannot tell which.

licepad's timing is noisy (powersave governor, laptop; within-placement
ranges up to 31% for Test 3 rows), so its single-pair separations are
candidates, not proofs. palvelin's within-placement ranges are mostly a few
percent.

### The Pi

Of 71 metrics only Test 3 T = 4 cyclic separates (2.9%, within-placement
range 4.5%). Moving every kernel by 32 bytes does not change Tests 1–4 on the
Cortex-A72, and pad 0 reproduces the revision-6 campaign's Pi values to
within their ranges (T1 shuffled/sorted 3.850–3.876 against 3.845–3.859, T1
cost 20.20–20.21 against 20.20–20.21). The 2026-11-01 difference (T1 ratio
4.37 → 3.85, T2 1/2 ratio 2.39 → 2.61, T4 sorted 0.83 → 0.72) came with a
4-byte move of `sum_threshold` and `count_decisions` (36 → 32), a change of
phase within a 16-byte fetch block that a 32-byte shift preserves. The
[2026-11-18 follow-up](../placement-ab-2026-11-18/README.md) showed that this
move explains it.

## Conclusions

- A kernel's line offset alone is a first-order variable on Zen 5, Skylake
  and Haswell: up to 2× in a predictable row's cycles and 4.4× in a
  shuffled/cyclic ratio, with identical instructions and inputs, in one
  session. Two mechanisms are visible: a fetch/decode-side cost of where
  `count_decisions`' loop sits (cycles only), and Haswell's indirect
  predictor failing on a two-target cycle at one placement (misses).
- Effective costs move too (palvelin 1/16 cost halves, taistelu Test 2 costs
  shift about 4%), so a cost belongs to one build's placement. Compare
  builds only at matching line offsets, as the revision-6 report already
  advises; offset 32 for `count_decisions` is the slow one on every x86-64
  machine here.
- Not everything that changed between the campaigns is placement: both Intel
  hosts' Test 3 T = 64 ratios did not follow the offsets.
- These results strengthen the case for placement replication (several
  placements per kernel, reported as a distribution) in the planned
  revision-7 contract, before Tests 7–8 replication is specified.

## Follow-up

`placement-ab.sh` now takes `ALIGN=N`, which adds `-falign-functions`,
`-falign-loops`, `-falign-jumps` and `-falign-labels` with N to every build,
pad 0 included (recorded in the build flags and printed by the analysis). On
AArch64, `ALIGN=4` moves every kernel by exactly the pad (checked with a cross
build; CI's arm64 job now checks it), and the kernels' normalized instructions equal
the default build's. The builds then no longer match `run.sh`'s, so their
absolute numbers are not campaign numbers; only the comparison between pads
counts. To test whether 4-byte phases matter on the Pi, run on seuranta:

```sh
ALIGN=4 PADS="0 4 8 12" MAX_PLACEMENTS=4 ./placement-ab.sh
```

[Run on 2026-11-18](../placement-ab-2026-11-18/README.md): every Pi
difference between the campaigns reappeared with the 4-byte move alone.
The run covers every 4-byte phase within a 16-byte block for every kernel,
plus the pad-64 control: five builds, a full Williams design of ten rounds
(about 5.5 hours at 6.5 minutes per run). `ROUNDS=5` halves that but
balances only the positions. On x86-64, `ALIGN` does not give exact shifts,
because the JCC padding still moves code to keep jumps off 32-byte
boundaries.

## Local archive identities

The archives stay local, like the evidence archives.

| Archive | SHA-256 |
| --- | --- |
| `placement-ab-licepad-20261105-183818.tar.gz` | `fdbdf88a60ed6855bd2f8647dc980214c0823d24bef43e6b322fdc3ae22dd160` |
| `placement-ab-palvelin-20261105-183832.tar.gz` | `2f87d5e6704882c1cf8845db9dfcdea5c79de6dfbc70cdf1fc81875a4d096c30` |
| `placement-ab-seuranta-20261105-183824.tar.gz` | `3a9dcd7259b52d8ee67693f9cc13cff8dbd83d85cfcc9f18ffa9134eeaf35cfd` |
| `placement-ab-taistelu-20261105-183810.tar.gz` | `1d93bcf114aebde3fe8ab4fa4fb0b86b24b3a3bea6fbf82d0aa55173961dc73e` |
