## Intel(R) Core(TM) i5-8350U CPU @ 3.60 GHz

_2026-11-05_

_Benchmark revision 5._

_Profile: standard._

_Kernels: asm-x86_64 for the branch kernels of Tests 1, 2 and 4–6; the other kernels are C._

| Array size | Repetitions | Perf counters | Compiler |
|---:|---:|---|---|
| 4194304 elements | 64/trial | available (hardware counts) | GCC 16.2.1 20261029 (Red Hat 16.2.1-3) |

_Build flags: `-std=c99 -O2 -fno-tree-vectorize -fno-if-conversion -Wa,-mbranches-within-32B-boundaries,-malign-branch=jcc+fused+jmp+call+ret+indirect`_

_Commit: `bfd7495`_

_Median over 6 trials per comparison or unpaired row; rows in two comparisons pool both sets of trials (Test 2 shuffled and Test 4 branch rows). Each trial follows one untimed training run (Test 5: exact complete-period exposure); paired variants alternate AB/BA. Range is the fastest–slowest trial._

_Only test(s) 7 were run._

_Pinned to CPU 3._

### Test 7 — Branch Throughput

N generated sites of one kind (jump, conditional taken, conditional not taken, nop fill) at spacing S and placement P; work is site executions.

| Variant | Time (ms) | Range (ms) | Cycles | Branches | Misses | Miss % | Misses/site |
|---|---:|---:|---:|---:|---:|---:|---:|
| N= 64 S= 8 P= 0 jump | 15.9 | 13.9–20.1 | 42255199 | 17301674 | 27 | 0.0% | 0.000 |
| N= 64 S= 8 P= 0 taken | 18.7 | 12.2–19.1 | 42376041 | 17301566 | 163 | 0.0% | 0.000 |
| N= 64 S= 8 P= 0 not-taken | 9.5 | 4.3–10.4 | 21149552 | 17301557 | 47 | 0.0% | 0.000 |
| N= 64 S= 8 P= 0 fill | 8.4 | 5.3–10.6 | 18795240 | 524340 | 15 | 0.0% | 0.000 |
| N= 64 S=16 P= 0 jump | 11.2 | 11.0–15.7 | 36059218 | 17301558 | 12 | 0.0% | 0.000 |
| N= 64 S=16 P= 0 taken | 11.6 | 11.4–15.4 | 36486935 | 17301559 | 25 | 0.0% | 0.000 |
| N= 64 S=16 P= 0 not-taken | 36.2 | 25.7–45.1 | 67254303 | 17301584 | 263 | 0.0% | 0.000 |
| N= 64 S=16 P= 0 fill | 25.6 | 23.9–47.8 | 81373950 | 524357 | 12 | 0.0% | 0.000 |
| N= 64 S=32 P= 0 jump | 7.7 | 7.3–17.5 | 17335680 | 17301555 | 8 | 0.0% | 0.000 |
| N= 64 S=32 P= 0 taken | 7.7 | 7.5–13.2 | 18195758 | 17301557 | 12 | 0.0% | 0.000 |
| N= 64 S=32 P= 0 not-taken | 50.9 | 50.7–53.6 | 119879707 | 17301600 | 41 | 0.0% | 0.000 |
| N= 64 S=32 P= 0 fill | 50.8 | 50.5–51.4 | 119361104 | 524385 | 16 | 0.0% | 0.000 |
| N= 64 S=64 P= 0 jump | 7.6 | 7.5–9.7 | 18011475 | 17301555 | 10 | 0.0% | 0.000 |
| N= 64 S=64 P= 0 taken | 7.5 | 7.4–7.7 | 17822100 | 17301555 | 10 | 0.0% | 0.000 |
| N= 64 S=64 P= 0 not-taken | 110.2 | 107.7–128.9 | 260507278 | 17301661 | 101 | 0.0% | 0.000 |
| N= 64 S=64 P= 0 fill | 109.8 | 108.3–115.3 | 256971579 | 524442 | 19 | 0.0% | 0.000 |
| N= 64 S= 8 P=28 jump | 16.8 | 16.7–17.7 | 39577927 | 17301565 | 13 | 0.0% | 0.000 |
| N= 64 S= 8 P=28 taken | 16.8 | 16.6–17.6 | 39833333 | 17301564 | 29 | 0.0% | 0.000 |
| N= 64 S= 8 P=28 not-taken | 7.4 | 7.3–8.5 | 17394936 | 17301554 | 13 | 0.0% | 0.000 |
| N= 64 S= 8 P=28 fill | 5.5 | 5.4–6.7 | 13111763 | 524336 | 14 | 0.0% | 0.000 |
| N= 64 S=16 P=28 jump | 13.7 | 13.5–14.2 | 32488838 | 17301562 | 11 | 0.0% | 0.000 |
| N= 64 S=16 P=28 taken | 13.6 | 13.5–14.1 | 32432759 | 17301560 | 13 | 0.0% | 0.000 |
| N= 64 S=16 P=28 not-taken | 21.7 | 21.6–22.8 | 51115159 | 17301573 | 27 | 0.0% | 0.000 |
| N= 64 S=16 P=28 fill | 22.0 | 21.7–22.7 | 52023751 | 524354 | 12 | 0.0% | 0.000 |
| N= 64 S=32 P=28 jump | 14.8 | 14.5–15.3 | 34910467 | 17301563 | 12 | 0.0% | 0.000 |
| N= 64 S=32 P=28 taken | 15.0 | 14.4–15.5 | 35384189 | 17301563 | 25 | 0.0% | 0.000 |
| N= 64 S=32 P=28 not-taken | 51.8 | 50.8–53.7 | 122673700 | 17301602 | 79 | 0.0% | 0.000 |
| N= 64 S=32 P=28 fill | 49.6 | 49.1–50.7 | 116521387 | 524390 | 13 | 0.0% | 0.000 |
| N= 64 S=64 P=28 jump | 14.7 | 14.4–17.6 | 34644266 | 17301562 | 12 | 0.0% | 0.000 |
| N= 64 S=64 P=28 taken | 14.8 | 14.4–16.0 | 35084347 | 17301562 | 28 | 0.0% | 0.000 |
| N= 64 S=64 P=28 not-taken | 109.2 | 108.6–110.5 | 258608967 | 17301658 | 88 | 0.0% | 0.000 |
| N= 64 S=64 P=28 fill | 108.3 | 107.2–110.3 | 254944856 | 524443 | 18 | 0.0% | 0.000 |
| N=1024 S= 8 P= 0 jump | 14.2 | 14.1–14.5 | 33740684 | 16810042 | 12 | 0.0% | 0.000 |
| N=1024 S= 8 P= 0 taken | 14.2 | 14.2–14.4 | 33747461 | 16810042 | 39 | 0.0% | 0.000 |
| N=1024 S= 8 P= 0 not-taken | 6.7 | 6.6–7.4 | 16011313 | 16810034 | 71 | 0.0% | 0.000 |
| N=1024 S= 8 P= 0 fill | 6.9 | 6.8–7.6 | 15999807 | 32819 | 14 | 0.0% | 0.000 |
| N=1024 S=16 P= 0 jump | 14.3 | 14.2–15.2 | 33709111 | 16810042 | 12 | 0.0% | 0.000 |
| N=1024 S=16 P= 0 taken | 14.5 | 14.3–15.3 | 33837033 | 16810046 | 55 | 0.0% | 0.000 |
| N=1024 S=16 P= 0 not-taken | 22.9 | 22.2–24.5 | 53688252 | 16810051 | 381 | 0.0% | 0.000 |
| N=1024 S=16 P= 0 fill | 23.6 | 21.7–25.1 | 53446350 | 32835 | 15 | 0.0% | 0.000 |
| N=1024 S=32 P= 0 jump | 14.4 | 14.2–14.9 | 34272970 | 16810042 | 11 | 0.0% | 0.000 |
| N=1024 S=32 P= 0 taken | 14.4 | 14.4–15.0 | 34169244 | 16810041 | 84 | 0.0% | 0.000 |
| N=1024 S=32 P= 0 not-taken | 50.6 | 50.3–51.1 | 119814030 | 16810079 | 187 | 0.0% | 0.000 |
| N=1024 S=32 P= 0 fill | 50.8 | 50.2–52.3 | 119892713 | 32866 | 13 | 0.0% | 0.000 |
| N=1024 S=64 P= 0 jump | 28.6 | 28.2–29.0 | 67653596 | 16810055 | 15 | 0.0% | 0.000 |
| N=1024 S=64 P= 0 taken | 28.7 | 28.6–29.3 | 67875566 | 16810056 | 156 | 0.0% | 0.000 |
| N=1024 S=64 P= 0 not-taken | 108.2 | 103.3–110.1 | 256560400 | 16810138 | 227 | 0.0% | 0.000 |
| N=1024 S=64 P= 0 fill | 108.5 | 108.1–111.5 | 257048053 | 32920 | 13 | 0.0% | 0.000 |
| N=1024 S= 8 P=28 jump | 15.5 | 15.1–16.0 | 35931856 | 16810043 | 11 | 0.0% | 0.000 |
| N=1024 S= 8 P=28 taken | 15.1 | 10.5–16.5 | 35815695 | 16810044 | 49 | 0.0% | 0.000 |
| N=1024 S= 8 P=28 not-taken | 7.1 | 7.0–7.2 | 16882328 | 16810035 | 50 | 0.0% | 0.000 |
| N=1024 S= 8 P=28 fill | 6.7 | 6.7–6.9 | 16066509 | 32818 | 11 | 0.0% | 0.000 |
| N=1024 S=16 P=28 jump | 16.0 | 15.9–16.4 | 37926433 | 16810043 | 11 | 0.0% | 0.000 |
| N=1024 S=16 P=28 taken | 16.0 | 11.7–16.4 | 37912900 | 16810043 | 53 | 0.0% | 0.000 |
| N=1024 S=16 P=28 not-taken | 21.8 | 21.4–25.2 | 51113834 | 16810052 | 175 | 0.0% | 0.000 |
| N=1024 S=16 P=28 fill | 21.5 | 21.4–25.2 | 50906974 | 32833 | 14 | 0.0% | 0.000 |
| N=1024 S=32 P=28 jump | 17.9 | 14.9–18.0 | 42225008 | 16810046 | 12 | 0.0% | 0.000 |
| N=1024 S=32 P=28 taken | 17.9 | 17.9–18.1 | 42608138 | 16810045 | 77 | 0.0% | 0.000 |
| N=1024 S=32 P=28 not-taken | 50.4 | 47.1–51.6 | 118975817 | 16810078 | 152 | 0.0% | 0.000 |
| N=1024 S=32 P=28 fill | 49.2 | 48.8–58.3 | 116754446 | 32861 | 17 | 0.1% | 0.000 |
| N=1024 S=64 P=28 jump | 29.1 | 28.9–31.3 | 68929296 | 16810057 | 15 | 0.0% | 0.000 |
| N=1024 S=64 P=28 taken | 28.6 | 28.4–32.6 | 67862358 | 16810056 | 87 | 0.0% | 0.000 |
| N=1024 S=64 P=28 not-taken | 108.2 | 105.7–112.2 | 256406821 | 16810141 | 214 | 0.0% | 0.000 |
| N=1024 S=64 P=28 fill | 108.0 | 106.5–108.8 | 254757715 | 32927 | 16 | 0.0% | 0.000 |

**N=64 S=8 P=0: taken vs jump:** 0.98×

**N=64 S=8 P=0: not-taken vs fill:** 0.95×

**N=64 S=16 P=0: taken vs jump:** 1.00×

**N=64 S=16 P=0: not-taken vs fill:** 1.13×

**N=64 S=32 P=0: taken vs jump:** 0.73×

**N=64 S=32 P=0: not-taken vs fill:** 1.02×

**N=64 S=64 P=0: taken vs jump:** 0.94×

**N=64 S=64 P=0: not-taken vs fill:** 1.02×

**N=64 S=8 P=28: taken vs jump:** 1.00×

**N=64 S=8 P=28: not-taken vs fill:** 1.33×

**N=64 S=16 P=28: taken vs jump:** 1.00×

**N=64 S=16 P=28: not-taken vs fill:** 0.99×

**N=64 S=32 P=28: taken vs jump:** 1.02×

**N=64 S=32 P=28: not-taken vs fill:** 1.04×

**N=64 S=64 P=28: taken vs jump:** 0.98×

**N=64 S=64 P=28: not-taken vs fill:** 1.01×

**N=1024 S=8 P=0: taken vs jump:** 1.00×

**N=1024 S=8 P=0: not-taken vs fill:** 0.99×

**N=1024 S=16 P=0: taken vs jump:** 1.00×

**N=1024 S=16 P=0: not-taken vs fill:** 0.99×

**N=1024 S=32 P=0: taken vs jump:** 1.01×

**N=1024 S=32 P=0: not-taken vs fill:** 0.99×

**N=1024 S=64 P=0: taken vs jump:** 1.01×

**N=1024 S=64 P=0: not-taken vs fill:** 0.99×

**N=1024 S=8 P=28: taken vs jump:** 0.95×

**N=1024 S=8 P=28: not-taken vs fill:** 1.05×

**N=1024 S=16 P=28: taken vs jump:** 0.95×

**N=1024 S=16 P=28: not-taken vs fill:** 1.00×

**N=1024 S=32 P=28: taken vs jump:** 1.03×

**N=1024 S=32 P=28: not-taken vs fill:** 0.99×

**N=1024 S=64 P=28: taken vs jump:** 0.99×

**N=1024 S=64 P=28: not-taken vs fill:** 1.01×

**Throughput by layout:**

| Variant | Kind | N | S | P | Code bytes | Cycles/site | Sites/cycle |
|---|---|---:|---:|---:|---:|---:|---:|
| N= 64 S= 8 P= 0 jump | jump | 64 | 8 | 0 | 594 | 2.519 | 0.397 |
| N= 64 S= 8 P= 0 taken | taken | 64 | 8 | 0 | 594 | 2.526 | 0.396 |
| N= 64 S= 8 P= 0 not-taken | not-taken | 64 | 8 | 0 | 594 | 1.261 | 0.793 |
| N= 64 S= 8 P= 0 fill | fill | 64 | 8 | 0 | 594 | 1.120 | 0.893 |
| N= 64 S=16 P= 0 jump | jump | 64 | 16 | 0 | 1106 | 2.149 | 0.465 |
| N= 64 S=16 P= 0 taken | taken | 64 | 16 | 0 | 1106 | 2.175 | 0.460 |
| N= 64 S=16 P= 0 not-taken | not-taken | 64 | 16 | 0 | 1106 | 4.009 | 0.249 |
| N= 64 S=16 P= 0 fill | fill | 64 | 16 | 0 | 1106 | 4.850 | 0.206 |
| N= 64 S=32 P= 0 jump | jump | 64 | 32 | 0 | 2130 | 1.033 | 0.968 |
| N= 64 S=32 P= 0 taken | taken | 64 | 32 | 0 | 2130 | 1.085 | 0.922 |
| N= 64 S=32 P= 0 not-taken | not-taken | 64 | 32 | 0 | 2130 | 7.145 | 0.140 |
| N= 64 S=32 P= 0 fill | fill | 64 | 32 | 0 | 2130 | 7.114 | 0.141 |
| N= 64 S=64 P= 0 jump | jump | 64 | 64 | 0 | 4178 | 1.074 | 0.931 |
| N= 64 S=64 P= 0 taken | taken | 64 | 64 | 0 | 4178 | 1.062 | 0.941 |
| N= 64 S=64 P= 0 not-taken | not-taken | 64 | 64 | 0 | 4178 | 15.527 | 0.064 |
| N= 64 S=64 P= 0 fill | fill | 64 | 64 | 0 | 4178 | 15.317 | 0.065 |
| N= 64 S= 8 P=28 jump | jump | 64 | 8 | 28 | 622 | 2.359 | 0.424 |
| N= 64 S= 8 P=28 taken | taken | 64 | 8 | 28 | 622 | 2.374 | 0.421 |
| N= 64 S= 8 P=28 not-taken | not-taken | 64 | 8 | 28 | 622 | 1.037 | 0.964 |
| N= 64 S= 8 P=28 fill | fill | 64 | 8 | 28 | 622 | 0.782 | 1.280 |
| N= 64 S=16 P=28 jump | jump | 64 | 16 | 28 | 1134 | 1.936 | 0.516 |
| N= 64 S=16 P=28 taken | taken | 64 | 16 | 28 | 1134 | 1.933 | 0.517 |
| N= 64 S=16 P=28 not-taken | not-taken | 64 | 16 | 28 | 1134 | 3.047 | 0.328 |
| N= 64 S=16 P=28 fill | fill | 64 | 16 | 28 | 1134 | 3.101 | 0.322 |
| N= 64 S=32 P=28 jump | jump | 64 | 32 | 28 | 2158 | 2.081 | 0.481 |
| N= 64 S=32 P=28 taken | taken | 64 | 32 | 28 | 2158 | 2.109 | 0.474 |
| N= 64 S=32 P=28 not-taken | not-taken | 64 | 32 | 28 | 2158 | 7.312 | 0.137 |
| N= 64 S=32 P=28 fill | fill | 64 | 32 | 28 | 2158 | 6.945 | 0.144 |
| N= 64 S=64 P=28 jump | jump | 64 | 64 | 28 | 4206 | 2.065 | 0.484 |
| N= 64 S=64 P=28 taken | taken | 64 | 64 | 28 | 4206 | 2.091 | 0.478 |
| N= 64 S=64 P=28 not-taken | not-taken | 64 | 64 | 28 | 4206 | 15.414 | 0.065 |
| N= 64 S=64 P=28 fill | fill | 64 | 64 | 28 | 4206 | 15.196 | 0.066 |
| N=1024 S= 8 P= 0 jump | jump | 1024 | 8 | 0 | 8274 | 2.011 | 0.497 |
| N=1024 S= 8 P= 0 taken | taken | 1024 | 8 | 0 | 8274 | 2.012 | 0.497 |
| N=1024 S= 8 P= 0 not-taken | not-taken | 1024 | 8 | 0 | 8274 | 0.954 | 1.048 |
| N=1024 S= 8 P= 0 fill | fill | 1024 | 8 | 0 | 8274 | 0.954 | 1.049 |
| N=1024 S=16 P= 0 jump | jump | 1024 | 16 | 0 | 16466 | 2.009 | 0.498 |
| N=1024 S=16 P= 0 taken | taken | 1024 | 16 | 0 | 16466 | 2.017 | 0.496 |
| N=1024 S=16 P= 0 not-taken | not-taken | 1024 | 16 | 0 | 16466 | 3.200 | 0.312 |
| N=1024 S=16 P= 0 fill | fill | 1024 | 16 | 0 | 16466 | 3.186 | 0.314 |
| N=1024 S=32 P= 0 jump | jump | 1024 | 32 | 0 | 32850 | 2.043 | 0.490 |
| N=1024 S=32 P= 0 taken | taken | 1024 | 32 | 0 | 32850 | 2.037 | 0.491 |
| N=1024 S=32 P= 0 not-taken | not-taken | 1024 | 32 | 0 | 32850 | 7.141 | 0.140 |
| N=1024 S=32 P= 0 fill | fill | 1024 | 32 | 0 | 32850 | 7.146 | 0.140 |
| N=1024 S=64 P= 0 jump | jump | 1024 | 64 | 0 | 65618 | 4.032 | 0.248 |
| N=1024 S=64 P= 0 taken | taken | 1024 | 64 | 0 | 65618 | 4.046 | 0.247 |
| N=1024 S=64 P= 0 not-taken | not-taken | 1024 | 64 | 0 | 65618 | 15.292 | 0.065 |
| N=1024 S=64 P= 0 fill | fill | 1024 | 64 | 0 | 65618 | 15.321 | 0.065 |
| N=1024 S= 8 P=28 jump | jump | 1024 | 8 | 28 | 8302 | 2.142 | 0.467 |
| N=1024 S= 8 P=28 taken | taken | 1024 | 8 | 28 | 8302 | 2.135 | 0.468 |
| N=1024 S= 8 P=28 not-taken | not-taken | 1024 | 8 | 28 | 8302 | 1.006 | 0.994 |
| N=1024 S= 8 P=28 fill | fill | 1024 | 8 | 28 | 8302 | 0.958 | 1.044 |
| N=1024 S=16 P=28 jump | jump | 1024 | 16 | 28 | 16494 | 2.261 | 0.442 |
| N=1024 S=16 P=28 taken | taken | 1024 | 16 | 28 | 16494 | 2.260 | 0.443 |
| N=1024 S=16 P=28 not-taken | not-taken | 1024 | 16 | 28 | 16494 | 3.047 | 0.328 |
| N=1024 S=16 P=28 fill | fill | 1024 | 16 | 28 | 16494 | 3.034 | 0.330 |
| N=1024 S=32 P=28 jump | jump | 1024 | 32 | 28 | 32878 | 2.517 | 0.397 |
| N=1024 S=32 P=28 taken | taken | 1024 | 32 | 28 | 32878 | 2.540 | 0.394 |
| N=1024 S=32 P=28 not-taken | not-taken | 1024 | 32 | 28 | 32878 | 7.092 | 0.141 |
| N=1024 S=32 P=28 fill | fill | 1024 | 32 | 28 | 32878 | 6.959 | 0.144 |
| N=1024 S=64 P=28 jump | jump | 1024 | 64 | 28 | 65646 | 4.109 | 0.243 |
| N=1024 S=64 P=28 taken | taken | 1024 | 64 | 28 | 65646 | 4.045 | 0.247 |
| N=1024 S=64 P=28 not-taken | not-taken | 1024 | 64 | 28 | 65646 | 15.283 | 0.065 |
| N=1024 S=64 P=28 fill | fill | 1024 | 64 | 28 | 65646 | 15.185 | 0.066 |

_Construction: flags are set once per traversal, just before site 0 (test edx,edx; cmp xzr,xzr on AArch64); each traversal ends with a counter update and two closure branches. Taken kinds skip their padding, not-taken and fill execute it as nops; on x86 jump sites are 5 bytes, the others 6._

_Placement: generated code has no assembler padding; the export counts the site instructions that cross or end on 32-byte boundaries (the x86 JCC-erratum condition) or cross 64-byte lines._

_These rates describe this construction on this machine: few misses do not rule out fetch or target-delivery limits, sites per cycle is not a port count, and code bytes label bodies that may exceed an instruction or decoded-op cache._

**Effective user-cycle rate during measurements:** 2.35 GHz

