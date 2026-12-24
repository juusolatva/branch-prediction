/*
 * branch_bench.c — CPU Branch Prediction Efficiency Benchmark
 *
 * Tests that contrast predictable vs unpredictable branching to measure the
 * real CPU cost of branch misprediction.  Tests 1-4 run by default; tests
 * 5-8 probe pattern learning, loop exits, generated-branch throughput and
 * taken-branch working sets,
 * selected with -t or --hard:
 *
 *  Test 1 — Threshold Sum       sorted vs shuffled array              (classic direct-branch demo)
 *  Test 2 — Bias and Ordering  5 biases × periodic/clustered/shuffled (bias vs sequence structure)
 *  Test 3 — Indirect Dispatch   cyclic vs shuffled, 1–64 targets       (indirect branch predictor)
 *  Test 4 — Branch vs Branchless sorted/shuffled × branch/arithmetic (branchless per order)
 *  Test 5 — Pattern Learnability N sites × L-bit streams, controls   (pattern learning, opt-in)
 *  Test 6 — Loop Exits           counted inner loops, same branch    (loop exits, opt-in)
 *  Test 7 — Branch Throughput    generated sites × type/spacing/place (front-end throughput, opt-in)
 *  Test 8 — Taken Working Set    jump chains × size/spacing/order     (front-end working set, opt-in)
 *
 * On Linux, hardware counters are read via perf_event_open(2) when the kernel
 * allows it (in a VM only if the hypervisor exposes a virtual PMU, which
 * many cloud VPSes don't).  Falls back to wall-clock timing
 * automatically, which is meaningful everywhere including containers and VMs.
 *
 * Build (or use run.sh, which adds the x86-64 flags and build provenance):
 *   gcc -std=c99 -O2 -fno-tree-vectorize -fno-if-conversion -o branch_bench branch_bench.c
 * On x86-64 add, to keep kernel jumps off 32-byte boundaries (JCC erratum):
 *   -Wa,-mbranches-within-32B-boundaries,-malign-branch=jcc+fused+jmp+call+ret+indirect
 *
 * Note: -fno-tree-vectorize prevents SIMD rewriting that would bypass branches.
 *       -fno-if-conversion keeps if-else as actual branch instructions (not CMOV)
 *       in the C fallback of Tests 1, 2, 4 and 5 on architectures without
 *       the asm kernels.
 *       Test 4's branchless variant uses arithmetic masks — unaffected by these flags.
 *       clang rejects -fno-if-conversion and has no equivalent; it builds with
 *       -fno-vectorize -fno-slp-vectorize instead.  The asm kernels keep their
 *       data branches and Test 6's counted loops independently of these flags.
 *       Validate every compiler/backend with the code-generation checks.
 *
 * Run:
 *   ./branch_bench
 */

/* Expose POSIX (clock_gettime, localtime_r, fdopen) and syscall() under -std=c99. */
#define _DEFAULT_SOURCE

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <inttypes.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <sys/stat.h>
#include <sys/utsname.h>

/* The benchmark is one translation unit: the parts below are included in a
 * fixed order.  The order is part of the build: it decides where the
 * kernels land in .text, and kernel placement can change timings (see
 * AGENTS.md), so reordering or splitting parts moves the kernels. */
#include "src/config.c"
#include "src/alloc.c"
#include "src/perf.c"
#include "src/measure.c"
#include "src/rng.c"
#include "src/report.c"
#include "src/inputs.c"
#include "src/test1.c"
#include "src/test2_kernel.c"
#include "src/test5_kernels.c"
#include "src/test2.c"
#include "src/test3.c"
#include "src/test4.c"
#include "src/test5_input.c"
#include "src/test5.c"
#include "src/test6.c"
#include "src/layout_emit.c"
#include "src/layout_rows.c"
#include "src/test7.c"
#include "src/test8.c"
#include "src/registry.c"
#include "src/export.c"
#include "src/cli.c"
#include "src/main.c"
