## AMD Ryzen 5 9600X 6-Core Processor

_2026-11-20_

_Benchmark revision 8._

_Profile: quick._

_Kernels: asm-x86_64 for the branch kernels of Tests 1, 2 and 4–6; the other kernels are C._

| Array size | Repetitions | Perf counters | Compiler |
|---:|---:|---|---|
| 4194304 elements | 64/trial | available (hardware counts) | GCC 15.2.0 |

_Build flags: `-std=c99 -O2 -fno-tree-vectorize -fno-if-conversion -Wa,-mbranches-within-32B-boundaries,-malign-branch=jcc+fused+jmp+call+ret+indirect`_

_Commit: `8e8b701`_

_Median over 5 trials per comparison or unpaired row; rows in two comparisons pool both sets of trials (Test 2 shuffled and Test 4 branch rows). Each trial follows one untimed training run (Test 5: exact complete-period exposure); paired variants alternate AB/BA. Range is the fastest–slowest trial._

_Only test(s) 7, 8 were run._

_Pinned to CPU 2._

### Test 7 — Branch Throughput

N generated sites of one kind (jump, conditional taken, conditional not taken, nop fill) at spacing S and placement P; work is site executions.

| Variant | Time (ms) | Range (ms) | Cycles | Branches | Misses | Miss % | Misses/site |
|---|---:|---:|---:|---:|---:|---:|---:|
| N= 64 S= 8 P= 0 jump r0 | 0.0 | 0.0–0.0 | 141717 | 270379 | 4 | 0.0% | 0.000 |
| N= 64 S= 8 P= 0 jump r1 | 0.0 | 0.0–0.1 | 141719 | 270379 | 4 | 0.0% | 0.000 |
| N= 64 S= 8 P= 0 taken r0 | 0.0 | 0.0–0.0 | 141734 | 270379 | 5 | 0.0% | 0.000 |
| N= 64 S= 8 P= 0 taken r1 | 0.0 | 0.0–0.0 | 141708 | 270379 | 4 | 0.0% | 0.000 |
| N= 64 S= 8 P= 0 not-taken r0 | 0.0 | 0.0–0.0 | 102804 | 270379 | 4 | 0.0% | 0.000 |
| N= 64 S= 8 P= 0 not-taken r1 | 0.0 | 0.0–0.0 | 103172 | 270379 | 9 | 0.0% | 0.000 |
| N= 64 S= 8 P= 0 fill r0 | 0.0 | 0.0–0.0 | 102796 | 8235 | 4 | 0.0% | 0.000 |
| N= 64 S= 8 P= 0 fill r1 | 0.0 | 0.0–0.0 | 103498 | 8235 | 10 | 0.1% | 0.000 |
| N= 64 S=64 P= 0 jump r0 | 0.0 | 0.0–0.0 | 159790 | 270379 | 4 | 0.0% | 0.000 |
| N= 64 S=64 P= 0 jump r1 | 0.0 | 0.0–0.0 | 156246 | 270379 | 9 | 0.0% | 0.000 |
| N= 64 S=64 P= 0 taken r0 | 0.0 | 0.0–0.0 | 159813 | 270379 | 8 | 0.0% | 0.000 |
| N= 64 S=64 P= 0 taken r1 | 0.0 | 0.0–0.0 | 160271 | 270379 | 9 | 0.0% | 0.000 |
| N= 64 S=64 P= 0 not-taken r0 | 0.4 | 0.3–0.4 | 1938380 | 270380 | 15 | 0.0% | 0.000 |
| N= 64 S=64 P= 0 not-taken r1 | 0.3 | 0.3–0.4 | 1936346 | 270379 | 11 | 0.0% | 0.000 |
| N= 64 S=64 P= 0 fill r0 | 0.3 | 0.3–0.4 | 1936597 | 8235 | 8 | 0.1% | 0.000 |
| N= 64 S=64 P= 0 fill r1 | 0.3 | 0.3–0.4 | 1936799 | 8235 | 10 | 0.1% | 0.000 |

**N=64 S=8 P=0: taken vs jump:** 0.92× (median of 2 replicas, 0.84–1.00×)

**N=64 S=8 P=0: not-taken vs fill:** 1.00× (median of 2 replicas, 1.00–1.00×)

**N=64 S=64 P=0: taken vs jump:** 1.04× (median of 2 replicas, 1.00–1.08×)

**N=64 S=64 P=0: not-taken vs fill:** 1.02× (median of 2 replicas, 1.02–1.02×)

**Throughput by layout:**

| Variant | Kind | N | S | P | Code bytes | Replicas | Cycles/site | Min | Max | Spread | Replica-dependent | Sites/cycle |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|---:|
| N= 64 S= 8 P= 0 jump | jump | 64 | 8 | 0 | 594 | 2 | 0.541 | 0.541 | 0.541 | 1.00 | no | 1.850 |
| N= 64 S= 8 P= 0 taken | taken | 64 | 8 | 0 | 594 | 2 | 0.541 | 0.541 | 0.541 | 1.00 | no | 1.850 |
| N= 64 S= 8 P= 0 not-taken | not-taken | 64 | 8 | 0 | 594 | 2 | 0.393 | 0.392 | 0.394 | 1.00 | no | 2.545 |
| N= 64 S= 8 P= 0 fill | fill | 64 | 8 | 0 | 594 | 2 | 0.393 | 0.392 | 0.395 | 1.01 | no | 2.541 |
| N= 64 S=64 P= 0 jump | jump | 64 | 64 | 0 | 4178 | 2 | 0.603 | 0.596 | 0.610 | 1.02 | no | 1.659 |
| N= 64 S=64 P= 0 taken | taken | 64 | 64 | 0 | 4178 | 2 | 0.611 | 0.610 | 0.611 | 1.00 | no | 1.638 |
| N= 64 S=64 P= 0 not-taken | not-taken | 64 | 64 | 0 | 4178 | 2 | 7.390 | 7.387 | 7.394 | 1.00 | no | 0.135 |
| N= 64 S=64 P= 0 fill | fill | 64 | 64 | 0 | 4178 | 2 | 7.388 | 7.388 | 7.388 | 1.00 | no | 0.135 |

_Construction: flags are set once per traversal, just before site 0 (test edx,edx; cmp xzr,xzr on AArch64); each traversal ends with a counter update and two closure branches. Taken kinds skip their padding, not-taken and fill execute it as nops; on x86 jump sites are 5 bytes, the others 6._

_Placement: generated code has no assembler padding; the export counts the site instructions that cross or end on 32-byte boundaries (the x86 JCC-erratum condition) or cross 64-byte lines._

_These rates describe this construction on this machine: few misses do not rule out fetch or target-delivery limits, sites per cycle is not a port count, and code bytes label bodies that may exceed an instruction or decoded-op cache._

### Test 8 — Taken-Branch Working Set

N generated direct jumps at spacing S in sequential or seeded permuted order (one visit per site per traversal); work is jump executions.

| Variant | Time (ms) | Range (ms) | Cycles | Branches | Misses | Miss % | Misses/jump |
|---|---:|---:|---:|---:|---:|---:|---:|
| N= 16 S= 8 P= 0 sequential r0 | 0.0 | 0.0–0.0 | 159595 | 294955 | 5 | 0.0% | 0.000 |
| N= 16 S= 8 P= 0 sequential r1 | 0.1 | 0.1–0.1 | 354770 | 294955 | 4 | 0.0% | 0.000 |
| N= 16 S= 8 P= 0 permuted r0 | 0.0 | 0.0–0.0 | 159370 | 294955 | 4 | 0.0% | 0.000 |
| N= 16 S= 8 P= 0 permuted r1 | 0.1 | 0.1–0.1 | 354846 | 294955 | 11 | 0.0% | 0.000 |
| N= 16 S=64 P= 0 sequential r0 | 0.0 | 0.0–0.0 | 159467 | 294955 | 5 | 0.0% | 0.000 |
| N= 16 S=64 P= 0 sequential r1 | 0.1 | 0.1–0.1 | 354187 | 294955 | 12 | 0.0% | 0.000 |
| N= 16 S=64 P= 0 permuted r0 | 0.0 | 0.0–0.0 | 159453 | 294955 | 5 | 0.0% | 0.000 |
| N= 16 S=64 P= 0 permuted r1 | 0.1 | 0.1–0.1 | 354975 | 294955 | 11 | 0.0% | 0.000 |
| N= 256 S= 8 P= 0 sequential r0 | 0.0 | 0.0–0.0 | 134248 | 264235 | 4 | 0.0% | 0.000 |
| N= 256 S= 8 P= 0 sequential r1 | 0.0 | 0.0–0.1 | 263891 | 264235 | 7 | 0.0% | 0.000 |
| N= 256 S= 8 P= 0 permuted r0 | 0.0 | 0.0–0.0 | 134130 | 264235 | 4 | 0.0% | 0.000 |
| N= 256 S= 8 P= 0 permuted r1 | 0.0 | 0.0–0.1 | 265740 | 264235 | 5 | 0.0% | 0.000 |
| N= 256 S=64 P= 0 sequential r0 | 0.0 | 0.0–0.0 | 155387 | 264235 | 5 | 0.0% | 0.000 |
| N= 256 S=64 P= 0 sequential r1 | 0.1 | 0.0–0.1 | 281504 | 264235 | 11 | 0.0% | 0.000 |
| N= 256 S=64 P= 0 permuted r0 | 0.0 | 0.0–0.0 | 164203 | 264235 | 4 | 0.0% | 0.000 |
| N= 256 S=64 P= 0 permuted r1 | 0.1 | 0.0–0.1 | 352142 | 264235 | 4 | 0.0% | 0.000 |
| N=4096 S= 8 P= 0 sequential r0 | 0.0 | 0.0–0.1 | 273570 | 262315 | 4 | 0.0% | 0.000 |
| N=4096 S= 8 P= 0 sequential r1 | 0.0 | 0.0–0.1 | 275601 | 262315 | 6 | 0.0% | 0.000 |
| N=4096 S= 8 P= 0 permuted r0 | 0.0 | 0.0–0.0 | 269939 | 262315 | 4 | 0.0% | 0.000 |
| N=4096 S= 8 P= 0 permuted r1 | 0.0 | 0.0–0.1 | 270371 | 262315 | 10 | 0.0% | 0.000 |
| N=4096 S=64 P= 0 sequential r0 | 0.1 | 0.1–0.1 | 711998 | 262315 | 4 | 0.0% | 0.000 |
| N=4096 S=64 P= 0 sequential r1 | 0.1 | 0.1–0.1 | 606718 | 262315 | 10 | 0.0% | 0.000 |
| N=4096 S=64 P= 0 permuted r0 | 0.1 | 0.1–0.2 | 733217 | 262315 | 6 | 0.0% | 0.000 |
| N=4096 S=64 P= 0 permuted r1 | 0.1 | 0.1–0.1 | 573081 | 262315 | 4 | 0.0% | 0.000 |

**N=16 S=8 P=0: permuted vs sequential:** 1.00× (median of 2 replicas, 1.00–1.01×)

**N=16 S=64 P=0: permuted vs sequential:** 1.00× (median of 2 replicas, 1.00–1.00×)

**N=256 S=8 P=0: permuted vs sequential:** 0.99× (median of 2 replicas, 0.99–1.00×)

**N=256 S=64 P=0: permuted vs sequential:** 1.13× (median of 2 replicas, 1.06–1.21×)

**N=4096 S=8 P=0: permuted vs sequential:** 1.09× (median of 2 replicas, 0.98–1.19×)

**N=4096 S=64 P=0: permuted vs sequential:** 1.02× (median of 2 replicas, 0.89–1.14×)

**Working-set curve:**

| Variant | Order | N | S | P | Code bytes | Replicas | Cycles/jump | Min | Max | Spread | Replica-dependent | Jumps/cycle |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|---:|
| N= 16 S= 8 P= 0 sequential | sequential | 16 | 8 | 0 | 210 | 2 | 0.981 | 0.609 | 1.353 | 2.22 | yes | 1.019 |
| N= 16 S= 8 P= 0 permuted | permuted | 16 | 8 | 0 | 210 | 2 | 0.981 | 0.608 | 1.354 | 2.23 | yes | 1.020 |
| N= 16 S=64 P= 0 sequential | sequential | 16 | 64 | 0 | 1106 | 2 | 0.980 | 0.608 | 1.351 | 2.22 | yes | 1.021 |
| N= 16 S=64 P= 0 permuted | permuted | 16 | 64 | 0 | 1106 | 2 | 0.981 | 0.608 | 1.354 | 2.23 | yes | 1.019 |
| N= 256 S= 8 P= 0 sequential | sequential | 256 | 8 | 0 | 2130 | 2 | 0.759 | 0.512 | 1.007 | 1.97 | no | 1.317 |
| N= 256 S= 8 P= 0 permuted | permuted | 256 | 8 | 0 | 2130 | 2 | 0.763 | 0.512 | 1.014 | 1.98 | no | 1.311 |
| N= 256 S=64 P= 0 sequential | sequential | 256 | 64 | 0 | 16466 | 2 | 0.833 | 0.593 | 1.074 | 1.81 | no | 1.200 |
| N= 256 S=64 P= 0 permuted | permuted | 256 | 64 | 0 | 16466 | 2 | 0.985 | 0.626 | 1.343 | 2.14 | no | 1.015 |
| N=4096 S= 8 P= 0 sequential | sequential | 4096 | 8 | 0 | 32850 | 2 | 1.047 | 1.044 | 1.051 | 1.01 | no | 0.955 |
| N=4096 S= 8 P= 0 permuted | permuted | 4096 | 8 | 0 | 32850 | 2 | 1.031 | 1.030 | 1.031 | 1.00 | no | 0.970 |
| N=4096 S=64 P= 0 sequential | sequential | 4096 | 64 | 0 | 262226 | 2 | 2.515 | 2.314 | 2.716 | 1.17 | no | 0.398 |
| N=4096 S=64 P= 0 permuted | permuted | 4096 | 64 | 0 | 262226 | 2 | 2.492 | 2.186 | 2.797 | 1.28 | no | 0.401 |

_Construction: every site is one direct jump (x86 jmp rel32, 5 bytes, at every distance; A64 B), so both orders use the same encoding; each traversal adds a flag setup, a counter update and two closure branches. The permuted order comes from the seed; the export records its jump distances and 4 KiB page changes._

_A change in cycles per jump as N, S or the order grows may involve the branch target buffer, instruction cache or TLB, decoded-op cache or fetch bandwidth; this test does not tell them apart, and near-zero misses do not make target delivery free._

_These curves describe this construction on this machine; no transition is a capacity._

**Effective user-cycle rate during measurements:** 5.44 GHz

