## Intel(R) Core(TM) i5-8350U CPU @ 3.60 GHz

_2026-11-05_

_Benchmark revision 6._

_Profile: standard._

_Kernels: asm-x86_64 for the branch kernels of Tests 1, 2 and 4–6; the other kernels are C._

| Array size | Repetitions | Perf counters | Compiler |
|---:|---:|---|---|
| 4194304 elements | 64/trial | available (hardware counts) | GCC 16.2.1 20261029 (Red Hat 16.2.1-3) |

_Build flags: `-std=c99 -O2 -fno-tree-vectorize -fno-if-conversion -Wa,-mbranches-within-32B-boundaries,-malign-branch=jcc+fused+jmp+call+ret+indirect`_

_Commit: `0cdbef7`_

_Median over 6 trials per comparison or unpaired row; rows in two comparisons pool both sets of trials (Test 2 shuffled and Test 4 branch rows). Each trial follows one untimed training run (Test 5: exact complete-period exposure); paired variants alternate AB/BA. Range is the fastest–slowest trial._

_Only test(s) 8 were run._

_Pinned to CPU 3._

### Test 8 — Taken-Branch Working Set

N generated direct jumps at spacing S in sequential or seeded permuted order (one visit per site per traversal); work is jump executions.

| Variant | Time (ms) | Range (ms) | Cycles | Branches | Misses | Miss % | Misses/jump |
|---|---:|---:|---:|---:|---:|---:|---:|
| N= 16 S= 8 P= 0 sequential | 12.1 | 11.6–12.9 | 38840306 | 18874425 | 13 | 0.0% | 0.000 |
| N= 16 S= 8 P= 0 permuted | 12.2 | 12.0–13.3 | 40945270 | 18874424 | 13 | 0.0% | 0.000 |
| N= 16 S=16 P= 0 sequential | 9.1 | 8.9–11.9 | 29193703 | 18874424 | 13 | 0.0% | 0.000 |
| N= 16 S=16 P= 0 permuted | 10.5 | 10.0–11.0 | 35096567 | 18874424 | 12 | 0.0% | 0.000 |
| N= 16 S=64 P= 0 sequential | 5.7 | 5.4–6.2 | 20040964 | 18874417 | 11 | 0.0% | 0.000 |
| N= 16 S=64 P= 0 permuted | 5.7 | 5.5–6.2 | 19734035 | 18874416 | 10 | 0.0% | 0.000 |
| N= 64 S= 8 P= 0 sequential | 11.4 | 11.2–11.9 | 37864461 | 17301559 | 13 | 0.0% | 0.000 |
| N= 64 S= 8 P= 0 permuted | 11.5 | 11.5–14.3 | 38763967 | 17301559 | 11 | 0.0% | 0.000 |
| N= 64 S=16 P= 0 sequential | 8.5 | 8.3–9.1 | 29262196 | 17301559 | 13 | 0.0% | 0.000 |
| N= 64 S=16 P= 0 permuted | 10.3 | 9.9–10.3 | 33953756 | 17301557 | 10 | 0.0% | 0.000 |
| N= 64 S=64 P= 0 sequential | 5.5 | 5.3–6.5 | 18428026 | 17301559 | 13 | 0.0% | 0.000 |
| N= 64 S=64 P= 0 permuted | 6.0 | 5.3–6.1 | 19996847 | 17301553 | 11 | 0.0% | 0.000 |
| N= 256 S= 8 P= 0 sequential | 11.4 | 11.1–12.2 | 37740163 | 16908345 | 14 | 0.0% | 0.000 |
| N= 256 S= 8 P= 0 permuted | 11.5 | 11.2–12.1 | 38613868 | 16908343 | 13 | 0.0% | 0.000 |
| N= 256 S=16 P= 0 sequential | 8.6 | 8.2–10.6 | 28102714 | 16908339 | 10 | 0.0% | 0.000 |
| N= 256 S=16 P= 0 permuted | 10.2 | 10.1–10.8 | 34455323 | 16908345 | 12 | 0.0% | 0.000 |
| N= 256 S=64 P= 0 sequential | 10.4 | 10.2–11.3 | 34299370 | 16908347 | 12 | 0.0% | 0.000 |
| N= 256 S=64 P= 0 permuted | 10.2 | 10.0–10.7 | 34554839 | 16908341 | 11 | 0.0% | 0.000 |
| N=1024 S= 8 P= 0 sequential | 11.2 | 10.2–11.6 | 34202649 | 16810039 | 13 | 0.0% | 0.000 |
| N=1024 S= 8 P= 0 permuted | 11.3 | 11.1–11.9 | 36193458 | 16810039 | 12 | 0.0% | 0.000 |
| N=1024 S=16 P= 0 sequential | 10.0 | 9.9–10.5 | 33842507 | 16810039 | 13 | 0.0% | 0.000 |
| N=1024 S=16 P= 0 permuted | 11.1 | 11.0–11.6 | 34788855 | 16810039 | 12 | 0.0% | 0.000 |
| N=1024 S=64 P= 0 sequential | 21.9 | 20.0–22.7 | 69329823 | 16810049 | 12 | 0.0% | 0.000 |
| N=1024 S=64 P= 0 permuted | 21.3 | 20.5–24.6 | 69769926 | 16810048 | 10 | 0.0% | 0.000 |
| N=2048 S= 8 P= 0 sequential | 10.8 | 10.2–11.2 | 34170218 | 16793654 | 12 | 0.0% | 0.000 |
| N=2048 S= 8 P= 0 permuted | 11.0 | 10.3–12.1 | 35969731 | 16793656 | 12 | 0.0% | 0.000 |
| N=2048 S=16 P= 0 sequential | 10.8 | 10.1–12.2 | 35011029 | 16793655 | 13 | 0.0% | 0.000 |
| N=2048 S=16 P= 0 permuted | 10.8 | 10.5–12.0 | 35561117 | 16793654 | 11 | 0.0% | 0.000 |
| N=2048 S=64 P= 0 sequential | 22.9 | 21.6–27.2 | 73894211 | 16793668 | 13 | 0.0% | 0.000 |
| N=2048 S=64 P= 0 permuted | 96.1 | 91.8–104.7 | 313222290 | 16793751 | 13 | 0.0% | 0.000 |
| N=4096 S= 8 P= 0 sequential | 13.1 | 12.8–13.3 | 41894440 | 16785466 | 12 | 0.0% | 0.000 |
| N=4096 S= 8 P= 0 permuted | 30.1 | 29.9–33.3 | 99588787 | 16785486 | 11 | 0.0% | 0.000 |
| N=4096 S=16 P= 0 sequential | 11.4 | 11.0–12.9 | 36731371 | 16785462 | 12 | 0.0% | 0.000 |
| N=4096 S=16 P= 0 permuted | 70.7 | 70.0–72.5 | 234973294 | 16785524 | 13 | 0.0% | 0.000 |
| N=4096 S=64 P= 0 sequential | 53.9 | 50.1–67.3 | 170672758 | 16785506 | 15 | 0.0% | 0.000 |
| N=4096 S=64 P= 0 permuted | 183.5 | 177.0–198.0 | 594877899 | 16785647 | 13 | 0.0% | 0.000 |
| N=8192 S= 8 P= 0 sequential | 46.7 | 46.0–49.0 | 153030199 | 16781403 | 14 | 0.0% | 0.000 |
| N=8192 S= 8 P= 0 permuted | 74.9 | 74.2–80.6 | 247137722 | 16781435 | 11 | 0.0% | 0.000 |
| N=8192 S=16 P= 0 sequential | 46.6 | 45.6–51.2 | 155238137 | 16781407 | 15 | 0.0% | 0.000 |
| N=8192 S=16 P= 0 permuted | 103.5 | 101.7–105.4 | 333652114 | 16781463 | 15 | 0.0% | 0.000 |
| N=8192 S=64 P= 0 sequential | 56.9 | 52.5–66.7 | 177793795 | 16781414 | 11 | 0.0% | 0.000 |
| N=8192 S=64 P= 0 permuted | 224.6 | 222.4–333.5 | 709017167 | 16781599 | 14 | 0.0% | 0.000 |
| N=16384 S= 8 P= 0 sequential | 51.0 | 48.6–57.8 | 156985684 | 16779363 | 12 | 0.0% | 0.000 |
| N=16384 S= 8 P= 0 permuted | 113.2 | 100.0–120.3 | 318256295 | 16779426 | 15 | 0.0% | 0.000 |
| N=16384 S=16 P= 0 sequential | 51.5 | 48.8–76.8 | 157983146 | 16779360 | 12 | 0.0% | 0.000 |
| N=16384 S=16 P= 0 permuted | 165.8 | 156.9–183.9 | 486821391 | 16779480 | 14 | 0.0% | 0.000 |
| N=16384 S=64 P= 0 sequential | 65.2 | 62.6–95.7 | 190558001 | 16779374 | 14 | 0.0% | 0.000 |
| N=16384 S=64 P= 0 permuted | 340.8 | 327.0–366.7 | 1019941997 | 16779663 | 14 | 0.0% | 0.000 |
| N=32768 S= 8 P= 0 sequential | 48.5 | 45.4–52.2 | 155619601 | 16778335 | 13 | 0.0% | 0.000 |
| N=32768 S= 8 P= 0 permuted | 140.1 | 127.1–156.5 | 448936028 | 16778435 | 15 | 0.0% | 0.000 |
| N=32768 S=16 P= 0 sequential | 48.7 | 44.7–52.8 | 159191228 | 16778333 | 15 | 0.0% | 0.000 |
| N=32768 S=16 P= 0 permuted | 197.4 | 194.1–216.6 | 666844192 | 16778499 | 14 | 0.0% | 0.000 |
| N=32768 S=64 P= 0 sequential | 59.1 | 54.8–85.2 | 195107268 | 16778345 | 12 | 0.0% | 0.000 |
| N=32768 S=64 P= 0 permuted | 334.4 | 326.7–352.7 | 1114711096 | 16778640 | 14 | 0.0% | 0.000 |

**N=16 S=8 P=0: permuted vs sequential:** 1.02×

**N=16 S=16 P=0: permuted vs sequential:** 1.10×

**N=16 S=64 P=0: permuted vs sequential:** 0.99×

**N=64 S=8 P=0: permuted vs sequential:** 1.06×

**N=64 S=16 P=0: permuted vs sequential:** 1.18×

**N=64 S=64 P=0: permuted vs sequential:** 1.03×

**N=256 S=8 P=0: permuted vs sequential:** 1.00×

**N=256 S=16 P=0: permuted vs sequential:** 1.13×

**N=256 S=64 P=0: permuted vs sequential:** 0.96×

**N=1024 S=8 P=0: permuted vs sequential:** 1.04×

**N=1024 S=16 P=0: permuted vs sequential:** 1.10×

**N=1024 S=64 P=0: permuted vs sequential:** 1.00×

**N=2048 S=8 P=0: permuted vs sequential:** 1.03×

**N=2048 S=16 P=0: permuted vs sequential:** 1.01×

**N=2048 S=64 P=0: permuted vs sequential:** 4.14×

**N=4096 S=8 P=0: permuted vs sequential:** 2.36×

**N=4096 S=16 P=0: permuted vs sequential:** 6.08×

**N=4096 S=64 P=0: permuted vs sequential:** 3.26×

**N=8192 S=8 P=0: permuted vs sequential:** 1.61×

**N=8192 S=16 P=0: permuted vs sequential:** 2.18×

**N=8192 S=64 P=0: permuted vs sequential:** 4.53×

**N=16384 S=8 P=0: permuted vs sequential:** 2.10×

**N=16384 S=16 P=0: permuted vs sequential:** 2.92×

**N=16384 S=64 P=0: permuted vs sequential:** 4.82×

**N=32768 S=8 P=0: permuted vs sequential:** 2.92×

**N=32768 S=16 P=0: permuted vs sequential:** 4.11×

**N=32768 S=64 P=0: permuted vs sequential:** 5.37×

**Working-set curve:**

| Variant | Order | N | S | P | Code bytes | Cycles/jump | Jumps/cycle |
|---|---|---:|---:|---:|---:|---:|---:|
| N= 16 S= 8 P= 0 sequential | sequential | 16 | 8 | 0 | 210 | 2.315 | 0.432 |
| N= 16 S= 8 P= 0 permuted | permuted | 16 | 8 | 0 | 210 | 2.441 | 0.410 |
| N= 16 S=16 P= 0 sequential | sequential | 16 | 16 | 0 | 338 | 1.740 | 0.575 |
| N= 16 S=16 P= 0 permuted | permuted | 16 | 16 | 0 | 338 | 2.092 | 0.478 |
| N= 16 S=64 P= 0 sequential | sequential | 16 | 64 | 0 | 1106 | 1.195 | 0.837 |
| N= 16 S=64 P= 0 permuted | permuted | 16 | 64 | 0 | 1106 | 1.176 | 0.850 |
| N= 64 S= 8 P= 0 sequential | sequential | 64 | 8 | 0 | 594 | 2.257 | 0.443 |
| N= 64 S= 8 P= 0 permuted | permuted | 64 | 8 | 0 | 594 | 2.311 | 0.433 |
| N= 64 S=16 P= 0 sequential | sequential | 64 | 16 | 0 | 1106 | 1.744 | 0.573 |
| N= 64 S=16 P= 0 permuted | permuted | 64 | 16 | 0 | 1106 | 2.024 | 0.494 |
| N= 64 S=64 P= 0 sequential | sequential | 64 | 64 | 0 | 4178 | 1.098 | 0.910 |
| N= 64 S=64 P= 0 permuted | permuted | 64 | 64 | 0 | 4178 | 1.192 | 0.839 |
| N= 256 S= 8 P= 0 sequential | sequential | 256 | 8 | 0 | 2130 | 2.249 | 0.445 |
| N= 256 S= 8 P= 0 permuted | permuted | 256 | 8 | 0 | 2130 | 2.302 | 0.434 |
| N= 256 S=16 P= 0 sequential | sequential | 256 | 16 | 0 | 4178 | 1.675 | 0.597 |
| N= 256 S=16 P= 0 permuted | permuted | 256 | 16 | 0 | 4178 | 2.054 | 0.487 |
| N= 256 S=64 P= 0 sequential | sequential | 256 | 64 | 0 | 16466 | 2.044 | 0.489 |
| N= 256 S=64 P= 0 permuted | permuted | 256 | 64 | 0 | 16466 | 2.060 | 0.486 |
| N=1024 S= 8 P= 0 sequential | sequential | 1024 | 8 | 0 | 8274 | 2.039 | 0.491 |
| N=1024 S= 8 P= 0 permuted | permuted | 1024 | 8 | 0 | 8274 | 2.157 | 0.464 |
| N=1024 S=16 P= 0 sequential | sequential | 1024 | 16 | 0 | 16466 | 2.017 | 0.496 |
| N=1024 S=16 P= 0 permuted | permuted | 1024 | 16 | 0 | 16466 | 2.074 | 0.482 |
| N=1024 S=64 P= 0 sequential | sequential | 1024 | 64 | 0 | 65618 | 4.132 | 0.242 |
| N=1024 S=64 P= 0 permuted | permuted | 1024 | 64 | 0 | 65618 | 4.159 | 0.240 |
| N=2048 S= 8 P= 0 sequential | sequential | 2048 | 8 | 0 | 16466 | 2.037 | 0.491 |
| N=2048 S= 8 P= 0 permuted | permuted | 2048 | 8 | 0 | 16466 | 2.144 | 0.466 |
| N=2048 S=16 P= 0 sequential | sequential | 2048 | 16 | 0 | 32850 | 2.087 | 0.479 |
| N=2048 S=16 P= 0 permuted | permuted | 2048 | 16 | 0 | 32850 | 2.120 | 0.472 |
| N=2048 S=64 P= 0 sequential | sequential | 2048 | 64 | 0 | 131154 | 4.404 | 0.227 |
| N=2048 S=64 P= 0 permuted | permuted | 2048 | 64 | 0 | 131154 | 18.670 | 0.054 |
| N=4096 S= 8 P= 0 sequential | sequential | 4096 | 8 | 0 | 32850 | 2.497 | 0.400 |
| N=4096 S= 8 P= 0 permuted | permuted | 4096 | 8 | 0 | 32850 | 5.936 | 0.168 |
| N=4096 S=16 P= 0 sequential | sequential | 4096 | 16 | 0 | 65618 | 2.189 | 0.457 |
| N=4096 S=16 P= 0 permuted | permuted | 4096 | 16 | 0 | 65618 | 14.005 | 0.071 |
| N=4096 S=64 P= 0 sequential | sequential | 4096 | 64 | 0 | 262226 | 10.173 | 0.098 |
| N=4096 S=64 P= 0 permuted | permuted | 4096 | 64 | 0 | 262226 | 35.457 | 0.028 |
| N=8192 S= 8 P= 0 sequential | sequential | 8192 | 8 | 0 | 65618 | 9.121 | 0.110 |
| N=8192 S= 8 P= 0 permuted | permuted | 8192 | 8 | 0 | 65618 | 14.731 | 0.068 |
| N=8192 S=16 P= 0 sequential | sequential | 8192 | 16 | 0 | 131154 | 9.253 | 0.108 |
| N=8192 S=16 P= 0 permuted | permuted | 8192 | 16 | 0 | 131154 | 19.887 | 0.050 |
| N=8192 S=64 P= 0 sequential | sequential | 8192 | 64 | 0 | 524370 | 10.597 | 0.094 |
| N=8192 S=64 P= 0 permuted | permuted | 8192 | 64 | 0 | 524370 | 42.261 | 0.024 |
| N=16384 S= 8 P= 0 sequential | sequential | 16384 | 8 | 0 | 131154 | 9.357 | 0.107 |
| N=16384 S= 8 P= 0 permuted | permuted | 16384 | 8 | 0 | 131154 | 18.970 | 0.053 |
| N=16384 S=16 P= 0 sequential | sequential | 16384 | 16 | 0 | 262226 | 9.417 | 0.106 |
| N=16384 S=16 P= 0 permuted | permuted | 16384 | 16 | 0 | 262226 | 29.017 | 0.034 |
| N=16384 S=64 P= 0 sequential | sequential | 16384 | 64 | 0 | 1048658 | 11.358 | 0.088 |
| N=16384 S=64 P= 0 permuted | permuted | 16384 | 64 | 0 | 1048658 | 60.793 | 0.016 |
| N=32768 S= 8 P= 0 sequential | sequential | 32768 | 8 | 0 | 262226 | 9.276 | 0.108 |
| N=32768 S= 8 P= 0 permuted | permuted | 32768 | 8 | 0 | 262226 | 26.759 | 0.037 |
| N=32768 S=16 P= 0 sequential | sequential | 32768 | 16 | 0 | 524370 | 9.489 | 0.105 |
| N=32768 S=16 P= 0 permuted | permuted | 32768 | 16 | 0 | 524370 | 39.747 | 0.025 |
| N=32768 S=64 P= 0 sequential | sequential | 32768 | 64 | 0 | 2097234 | 11.629 | 0.086 |
| N=32768 S=64 P= 0 permuted | permuted | 32768 | 64 | 0 | 2097234 | 66.442 | 0.015 |

_Construction: every site is one direct jump (x86 jmp rel32, 5 bytes, at every distance; A64 B), so both orders use the same encoding; each traversal adds a flag setup, a counter update and two closure branches. The permuted order comes from the seed; the export records its jump distances and 4 KiB page changes._

_A change in cycles per jump as N, S or the order grows may involve the branch target buffer, instruction cache or TLB, decoded-op cache or fetch bandwidth; this test does not tell them apart, and near-zero misses do not make target delivery free._

_These curves describe this construction on this machine; no transition is a capacity._

**Effective user-cycle rate during measurements:** 3.12 GHz

