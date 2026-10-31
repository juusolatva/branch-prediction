# Stage 1 — Measurement Foundation Implementation Plan

**Historical implementation record (status reviewed 2026-10-31).** The stage
shipped in benchmark revision 4. The unchecked task boxes below preserve the
original planning record; they are not the current backlog. Follow README.md
and AGENTS.md for current behavior. The master plan's status and acceptance
gates distinguish delivered code from missing hardware evidence.

Later changes supersede representative-only checks, aggregate-only Test 5
statistics and the absence of actual code extents: all measured observations
are checked, per-site statistics are exported, and an optional final-binary
manifest records static placement and footprints. Schema 2/revision 4 remain
current; older Test 6 correlation instructions and prior schema/revision
values in these plans are historical. Tests 7–10 remain deferred.


> **Historical workflow instruction (inactive):** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Give branch-bench a measurement layer whose every reported number can be rebuilt from retained, typed per-trial records: deterministic per-test inputs, per-result counter metadata, trained and balanced paired measurements, signed paired summaries, CPU pinning, a versioned JSON Lines export, and codegen checks that name the data branch.

**Architecture:** Everything stays in `branch_bench.c`. A run-wide trial log (static arrays, no allocation) records every measured trial with its test, variant, pair and order. Console, Markdown and JSON summaries are all computed from that log by the same functions. A Python checker in `.github/scripts/` independently recomputes the summaries from the export and compares them with the Markdown report. Kernels are not touched in this stage.

**Tech Stack:** C99 + POSIX/Linux (`perf_event_open`, `sched_setaffinity` via `syscall`), GCC, POSIX sh + awk check scripts, Python 3 (standard library only) for the export checker, GitHub Actions.

**Spec:** `plan.md` at the repository root (baseline commit `0c07d1a`). This plan implements its §7 Stage 1, using §3, §4.2–§4.7 and §6 for detail. Stages 2–5 get their own plans.

## Global Constraints

- C99 + POSIX/Linux APIs, GCC reference build: `gcc -std=c99 -O2 -fno-tree-vectorize -fno-if-conversion` (+ `-Wall -Wextra -pedantic -Werror` for checks). Keep `#define _DEFAULT_SOURCE` first; do not add `_GNU_SOURCE` or `_POSIX_C_SOURCE` (use `syscall()` for affinity).
- Single self-contained `branch_bench.c`; every file-scope symbol `static`; no runtime dependencies. Python is allowed only in `.github/scripts/` checkers.
- Default test selection stays Tests 1–4 (`DEFAULT_TESTS`); `--hard` stays all six.
- This stage changes measurements, so it is **benchmark revision 2** (`BENCH_REVISION`). RESULTS.md entries are revision 1; never relabel or regenerate them.
- Default output format changes only where this plan says so: the revision line, the effective-cost label, the effective user-cycle-rate label, and gated Miss %. Everything else in a default run keeps its format.
- No allocation, I/O, RNG or metadata reads between `perf_start()` and `perf_stop()`; perf wraps the `now_ms()` window, never the reverse; kernels are called directly inside macros.
- Do not change any kernel (`sum_threshold`, `sum_branch`, `sum_branchless`, `count_decisions`, `dispatch_sequential`, `dispatch_random`, `correlate_distance`, `leaf_*`). Every task ends with the kernel-disassembly comparison below matching the baseline, and with `check_jcc.sh` listing nothing on a `run.sh` build.
- Format `u64` with `PRIu64`/`PRIx64`, `size_t` with `%zu`; uppercase `ULL`/`UL`; explicit `(double)` casts; functions under SonarQube cognitive complexity 25.
- Every new option gets valid and invalid forms in `smoke_test.sh`; every new `/proc`/sysfs read gets a `fake_perf.c` entry; README.md and AGENTS.md are updated in the same task as the behavior.

**Kernel-disassembly comparison** (the "kernel check" in each task's verification step):

```sh
./run.sh -t 3 --size 1K --reps 1 >/dev/null   # builds ./branch_bench with run.sh's flags
objdump -d --no-show-raw-insn branch_bench \
  | awk '/<(sum_threshold|sum_branch|sum_branchless|count_decisions|dispatch_sequential|dispatch_random|correlate_distance)(\.[^>]*)?>:/,/^$/' \
  | sed -E 's/^ *[0-9a-f]+:\t//; s/0x[0-9a-f]{5,}/ADDR/g; s/[0-9a-f]+ <([a-z_]+)[^>]*>/<\1>/' \
  | grep -vE '^(nop|xchg +%ax,%ax|data16|cs nop)' > /tmp/kernels.now
diff /tmp/kernels.base /tmp/kernels.now && .github/scripts/check_jcc.sh ./branch_bench
```

Expected: no diff output, no JCC hits, exit 0. `/tmp/kernels.base` is made once in Task 1 Step 0.

## Review Focus

1. **`-o` and `--json` naming the same file** (or two paths to one file): a user expects a clear error and exit 1, not two writers interleaving. Owned by Task 5 (`expect 1` smoke case plus a hard-link case).
2. **`--hard -n 99`**: the largest legal run must fit the trial log (37 variant-trial streams × 99 ≤ `MAX_TRIAL_RECORDS`) and exit 0. Owned by Task 3 (smoke case).
3. **CPU model, build flags or commit containing `"`, `\` or control characters**: the export must still be valid JSON. Owned by Task 5 (`json_string` unit test in `perf_test.c` plus a fake cpuinfo model with a quote).
4. **Every pair losing its counters** (multiplexing failure, partial event sets): the slowdown must still print, and the effective cost must be absent or inconclusive, never computed from invalid trials. Owned by Task 3 (`perf_test.c` all-invalid and partial-counter cases).
5. **`--cpu` naming an offline or nonexistent CPU**: the run continues, the banner, report and export say the pin failed, and nothing claims the run was pinned. Owned by Task 4 (smoke `--cpu 1023` case).

---

### Task 1: Benchmark revision, deterministic per-test seeds, unbiased draws

**Files:**
- Modify: `branch_bench.c` (constants block ~L62–88, settings ~L107–115, RNG ~L433–444, array utilities ~L713–730, `fill_random_bits`, every `run_testN`, `print_usage`, `apply_option`, `print_banner`, `write_report_header`)
- Test: `.github/scripts/perf_test.c`, `.github/scripts/smoke_test.sh`
- Docs: `README.md` ("Repeated measurements" or a new "Seeds and revisions" section), `AGENTS.md` (CLI Options, Code Architecture §4)

**Interfaces:**
- Produces:
  - `#define BENCH_REVISION 2`, `#define DEFAULT_SEED 0xdeadbeefcafe1234ULL`
  - `static u64 base_seed = DEFAULT_SEED;` `static int seed_given;`
  - `static u64 splitmix64(u64 x)`: the standard splitmix64 finalizer (add `0x9e3779b97f4a7c15ULL`, then the two xor-shift-multiply rounds).
  - `static u64 test_seed(int test, unsigned config, unsigned index)`: `s = splitmix64(base_seed ^ splitmix64((u64)test))`, then `s = splitmix64(s ^ config)`, then `s = splitmix64(s ^ index)`. It never returns 0 (return `DEFAULT_SEED` in place of 0).
  - `static void seed_test(int test)`: sets `rng_state = test_seed(test, 0, 0)`.
  - `static u64 rng_below(u64 bound)`: uniform in `[0, bound)` for `bound ≥ 1`, by rejection. Reject `r < (0 - bound) % bound`, then return `r % bound`.
  - `static int parse_seed(const char *s, u64 *out)`: `strtoull` base 0 (decimal or `0x` hex). Rejects an empty string, a leading `-` or space, trailing characters and `ERANGE`, printing `Invalid seed: %s (must be 0–18446744073709551615)` and returning 0.
  - Removed: `DB_RANDOM_SEED`, `D6_SEED_A`, `D6_SEED_B`. Callers use `test_seed(5,0,0)`, `test_seed(6,0,0)` and `test_seed(6,0,1)`.

- [ ] **Step 0: Save the kernel baseline** — build with `./run.sh -t 3 --size 1K --reps 1`, run the comparison pipeline into `/tmp/kernels.base` instead of `/tmp/kernels.now`, and keep it for every later task.

- [ ] **Step 1: Write failing tests in `perf_test.c`** — add `static void seeds(void)` and call it from `main()`:

```c
static void seeds(void)
{
    const u64 saved = base_seed;
    base_seed = 1;
    assert(test_seed(3, 0, 0) == test_seed(3, 0, 0));            /* deterministic */
    for (int a = 1; a <= NUM_TESTS; a++)
        for (int b = a + 1; b <= NUM_TESTS; b++)
            assert(test_seed(a, 0, 0) != test_seed(b, 0, 0));    /* per test */
    assert(test_seed(6, 0, 0) != test_seed(6, 0, 1));            /* per index */
    assert(test_seed(2, 0, 0) != test_seed(2, 1, 0));            /* per config */
    const u64 s1 = test_seed(3, 0, 0);
    base_seed = 2;
    assert(test_seed(3, 0, 0) != s1);                            /* base matters */
    base_seed = 0;
    for (int t = 1; t <= NUM_TESTS; t++) assert(test_seed(t, 0, 0) != 0);
    seed_test(4); rng64(); rng64();
    seed_test(4);
    assert(rng_state == test_seed(4, 0, 0));                     /* prior draws don't leak */
    for (int i = 0; i < 1000; i++) assert(rng_below(3) < 3);
    assert(rng_below(1) == 0);
    u8 a[257]; unsigned before[256] = {0}, after[256] = {0};
    for (int i = 0; i < 257; i++) before[a[i] = (u8)(i * 7)]++;
    shuffle_u8(a, 257);
    for (int i = 0; i < 257; i++) after[a[i]]++;
    assert(memcmp(before, after, sizeof before) == 0);           /* same multiset */
    u64 v;
    assert(parse_seed("0", &v) && v == 0);
    assert(parse_seed("0x10", &v) && v == 16);
    assert(parse_seed("18446744073709551615", &v) && v == UINT64_MAX);
    assert(!parse_seed("18446744073709551616", &v));
    assert(!parse_seed("-1", &v) && !parse_seed("", &v) && !parse_seed("5x", &v));
    base_seed = saved;
    puts("ok   per-test seeds, unbiased draws, seed parsing");
}
```

- [ ] **Step 2: Add smoke cases** to `smoke_test.sh`: `expect 0 -t 3 --seed 7 --size 4K --reps 1`, `expect 0 -t 3 --seed 0x1f --size 4K --reps 1`, `expect 1 --seed`, `expect 1 --seed -1`, `expect 1 --seed 18446744073709551616`, `expect 1 --seed 12abc`. Then a report check: `expect 0 -t 1 --size 4K --reps 1 -o "$dir/rev.md"` followed by `grep -q '^_Benchmark revision 2._$' "$dir/rev.md"`.

- [ ] **Step 3: Run to see them fail.** Run `gcc -std=c99 -O2 -fno-tree-vectorize -fno-if-conversion -Wall -Wextra -pedantic -Werror -o /tmp/perf_test .github/scripts/perf_test.c`. Expected: compile errors (`test_seed` and the other new functions are undeclared).

- [ ] **Step 4: Implement** the Interfaces above.
  - Call `seed_test(N)` as the first statement of each `run_testN`, before any allocation or fill.
  - `shuffle_u8` and the bounded draws in Tests 2 and 3 use `rng_below`. Test 2 becomes `rng_below(4) == 0`, Test 3 becomes `(u8)rng_below(NUM_FUNCS)`.
  - Add the `--seed <N>` option to `apply_option` and to `print_usage` (`      --seed <N>       base seed for all test inputs (default: 16045690984503054900)`; that is `DEFAULT_SEED` in decimal).
  - Banner: always print `  Revision:        %10d` after the Repetitions line. When `seed_given`, also print `  Seed:            %20" PRIu64`.
  - Report: always write `_Benchmark revision 2._\n\n` right after the date line. When `seed_given`, also write `_Seed: %" PRIu64 "._\n\n`.

- [ ] **Step 5: Verify.** Build and run `/tmp/perf_test`. Expected: every `ok` line, including `ok   per-test seeds, unbiased draws, seed parsing`, and exit 0. Then build `branch_bench` with the warning flags and run `.github/scripts/smoke_test.sh ./branch_bench`, then `clang --analyze -std=c99 -Xclang -analyzer-werror $PWD/branch_bench.c` from a scratch dir and the kernel check. Expected: every check passes and exits 0.

- [ ] **Step 6: Docs.** README: document `--seed`, the revision line, and that selecting or reordering tests no longer changes another test's input. AGENTS.md: add `--seed` to CLI Options, describe `seed_test()`/`test_seed()`/`rng_below()` in §4, and say that revision 2 data is not comparable with RESULTS.md's revision 1 entries.

- [ ] **Step 7: Commit** — `git commit -m "Derive each test's input from a base seed; bump to revision 2"`.

---

### Task 2: Per-result counter metadata, validity reasons and event semantics

**Files:**
- Modify: `branch_bench.c` (`FOR_EACH_COUNTER`/`CounterDesc`, `Result`, `perf_start`/`perf_stop`, `result_has`, `report_table`, `print_row`, non-perf stubs)
- Test: `.github/scripts/perf_test.c`
- Docs: `AGENTS.md` §6 (counters), README "Interpreting the results" (Miss % population)

**Interfaces:**
- Produces:
  - `enum { PERF_OK, PERF_NONE, PERF_START_FAILED, PERF_STOP_FAILED, PERF_READ_FAILED, PERF_TIMES_INVALID, PERF_NOT_SCHEDULED };` and `static const char *perf_status_name(int s)`, returning `"ok"`, `"none"`, `"start_failed"`, `"stop_failed"`, `"read_failed"`, `"times_invalid"` or `"not_scheduled"`.
  - `Result` drops `int counts_valid` and gains `int perf_status; u64 raw_counts[CTR_COUNT]; u64 enabled_ns, running_ns; unsigned open_mask, raw_mask;`. `counts[]` keeps the scaled estimate and `raw_counts[]` the unscaled read. `enabled_ns`/`running_ns` are this trial's deltas. The two masks are snapshots of `perf_open_mask`/`perf_raw_mask` taken by `perf_stop()`.
  - `enum { SEM_UNKNOWN, SEM_RETIRED, SEM_SPECULATIVE, SEM_CYCLES };` `static const char *semantics_name(int)` → `"unknown"`, `"retired"`, `"speculative"`, `"cycles"`.
  - `enum { ARCH_X86, ARCH_ARM, ARCH_OTHER };` `static int host_arch(void)` (compile-time: `__x86_64__`/`__i386__`, `__aarch64__`/`__arm__`).
  - `static int counter_semantics(int ctr, int is_raw, int arch)`:
    - `CTR_CYCLES` → `SEM_CYCLES`.
    - x86, generic event → `SEM_RETIRED` for both branches and misses.
    - ARM, generic event → branches `SEM_RETIRED`, misses `SEM_SPECULATIVE`. Linux maps them to `PC_WRITE_RETIRED` 0x0C and `BR_MIS_PRED` 0x10.
    - ARM, raw event → `SEM_SPECULATIVE` for 0x12 and 0x10.
    - Anything else → `SEM_UNKNOWN`.
  - `static int result_sem(const Result *r, int ctr)`: `counter_semantics(ctr, (r->raw_mask >> ctr) & 1u, host_arch())`.
  - `result_has(r, ctr)` becomes `r->perf_status == PERF_OK && ((r->open_mask >> ctr) & 1u)`.
  - `static int miss_rate_valid(const Result *r)`: both counters present, branches > 0, and `result_sem` equal for branches and misses and not `SEM_UNKNOWN`.

- [ ] **Step 1: Write failing tests in `perf_test.c`.**
  - In `failed_measurements()`, keep the nine scenarios and add an expected status per scenario: `{START_FAILED, READ_FAILED, READ_FAILED, NOT_SCHEDULED, READ_FAILED, START_FAILED, START_FAILED, STOP_FAILED, TIMES_INVALID}`. Replace `assert(!r.counts_valid)` with `assert(r.perf_status == expected[scenario])`. Pre-set `r.perf_status = PERF_OK` so a reused result must be overwritten. The recovery case asserts `zero.perf_status == PERF_OK`.
  - Add `static void counter_metadata(void)`:
    - Multiplexed trial: samples `(0,0,0)` then `(200,100,50)`. Assert `raw_counts[c] == 50`, `counts[c] == 100`, `enabled_ns == 200`, `running_ns == 100` and `open_mask == perf_open_mask`.
    - With `perf_leader = -1`: assert `perf_stop` sets `PERF_NONE`.
    - Semantics table:
      - `counter_semantics(CTR_BRANCHES,0,ARCH_X86) == counter_semantics(CTR_MISSES,0,ARCH_X86) == SEM_RETIRED`
      - `counter_semantics(CTR_BRANCHES,0,ARCH_ARM) == SEM_RETIRED`
      - `counter_semantics(CTR_MISSES,0,ARCH_ARM) == SEM_SPECULATIVE`
      - `counter_semantics(CTR_BRANCHES,1,ARCH_ARM) == SEM_SPECULATIVE`
      - `counter_semantics(CTR_MISSES,0,ARCH_OTHER) == SEM_UNKNOWN`
    - Gating on this host (x86 in CI): a valid result with branches 100 and misses 10 has `miss_rate_valid() == 1`. The same result with `raw_mask = 1u << CTR_MISSES` (mixed generic/raw) has `miss_rate_valid() == 0` on ARM builds. Guard that assert with `if (host_arch() == ARCH_ARM)`, so the arm64 CI job exercises it.
  - Replace every `counts_valid = 1` in `perf_test.c` with `perf_status = PERF_OK` plus `open_mask = perf_open_mask`.

- [ ] **Step 2: Run to see them fail.** Expected: compile errors on `perf_status`.

- [ ] **Step 3: Implement.**
  - `perf_start()` stores its failure reason in a static `perf_start_status`, which `perf_stop()` copies into the Result when the start failed.
  - `perf_stop()` sets exactly one status on every path, and fills `raw_counts`, `enabled_ns`, `running_ns` and the masks.
  - `report_table()` and `print_row()` print Miss % only when `miss_rate_valid()` is true. Otherwise the table shows `–` and the console prints only `(%.3f/%s)`.
  - Non-perf stubs: `perf_stop` sets `r->perf_status = PERF_NONE`.
  - Before writing the ARM mapping comment, confirm it in `armv8_pmuv3_perf_map` in `drivers/perf/arm_pmuv3.c` at a pinned Linux tag (e.g. v6.12) and cite the tag in the comment. If the mapping differs, stop and report instead of guessing.

- [ ] **Step 4: Verify.** Run `/tmp/perf_test` (expected: new `ok   per-result counter metadata and semantics` plus all old lines), `smoke_test.sh` with and without `LD_PRELOAD` of `fake_perf.so`, the `-U__linux__ -c` build, and the kernel check. Expected: all pass. The default report on x86 with the fake shim still has Miss % values.

- [ ] **Step 5: Docs.** AGENTS.md §6: `perf_status` replaces `counts_valid`, the per-result masks, and the semantics table with its Linux tag. README: Miss % appears only when branches and misses count the same population; on ARM generic events it shows `–`.

- [ ] **Step 6: Commit** — `git commit -m "Record per-trial counter status, raw counts and event semantics"`.

---

### Task 3: Trial log, training runs, balanced pairs and paired summaries

**Files:**
- Modify: `branch_bench.c` (`MEASURE_ONCE`/`MEASURE`, `median_trial`, `print_miss_cost` → `print_pair_cost`, `emit_ratio`, `emit_pair_summary`, all six `run_testN`, `measure_patterns`, `print_test5_summary`, `D6Point`, `measure_distances`, `correlation_used_pct`, `print_test6_summary`, `print_banner`, `write_report_header`, `main`)
- Test: `.github/scripts/perf_test.c`, `.github/scripts/smoke_test.sh`, `.github/workflows/ci.yml` (sonarqube grep for the cost label)
- Docs: README ("Repeated measurements", "Interpreting the results"), AGENTS.md §6–§7, RESULTS.md (one intro line)

**Interfaces:**
- Consumes: `Result.perf_status`, `result_has()` (Task 2).
- Produces:
  - `#define MAX_TRIAL_RECORDS 4096`, `#define MAX_PAIRS 64`, `#define TRAIN_RUNS 1`, `#define COST_MIN_MISSES_PER_PAIR 1000.0`
  - `typedef struct { int test, variant, pair, seq, trial; const char *call; Result r; } TrialRecord;` `pair` is -1 when unpaired. `seq` is the run-wide measurement order. `call` is the stringized kernel call (`#call`).
  - `static TrialRecord trial_log[MAX_TRIAL_RECORDS]; static int trial_log_len;`
  - `typedef struct { int test, a, b; const char *ratio_label; int cost_shown; } PairInfo;` `static PairInfo pair_info[MAX_PAIRS]; static int pair_count;`
  - `static int current_test;` `static void begin_test(int n)`. `main()` calls it before each `run_testN`.
  - `static void log_trial(int variant, int pair, int trial, const char *call, const Result *r)`. When the log is full it prints `Internal error: trial log full` and exits 1.
  - `static int new_pair(int a, int b)`: returns the pair id. Overflow is handled the same way as a full log.
  - `static Result representative(int test, int variant)`: the median-by-time trial over all of that variant's records, including records from several pairs, plus `time_min_ms`/`time_max_ms`. It reuses `median_trial()` on a local copy.
  - `static int pair_a_first(int k)`: `(k & 1) == 0`, so trials run AB, BA, AB, …
  - Macros (the kernel stays a direct call):
    - `MEASURE(res, variant, call)`: for each trial k, run `TRAIN_RUNS` untimed calls through `anti_dce_sink(call)`, then `MEASURE_ONCE`, then `log_trial(variant, -1, k, #call, …)`. Finally `res = representative(current_test, variant)`.
    - `MEASURE_PAIR(ra, va, call_a, rb, vb, call_b, pair_out)`: `pair_out = new_pair(va, vb)`. For each k, measure both variants in `pair_a_first(k)` order, each through the same train-then-measure-then-log sequence. Finally `ra`/`rb` come from `representative()`.
    - The old warm-up-only-when-trials>1 is removed: every measured trial has exactly one training run.
  - `typedef struct { int pairs, valid; double ms_a, ms_b; double delta[CTR_COUNT]; unsigned open_mask; } PairStats;`
    - `pairs` counts complete pairs, and `ms_a`/`ms_b` sum time over all of them.
    - `valid` counts pairs whose two trials are both `PERF_OK`.
    - `delta[c]` is the signed Σ(b − a) over valid pairs for counters open on both trials, and `open_mask` is the AND of those trials' masks.
  - `static PairStats pair_stats(int pair)`.
  - `static int pair_cost(const PairStats *s, double *cost)`:
    - Returns -1 (unavailable) when cycles or misses are not in `open_mask`, or `valid == 0`.
    - Returns 0 (inconclusive) when `delta[CTR_MISSES] < COST_MIN_MISSES_PER_PAIR * valid`.
    - Otherwise returns 1 with `*cost = delta[CTR_CYCLES] / delta[CTR_MISSES]`. The cost stays signed: a negative cycle delta is published, not dropped.
  - `static void print_pair_cost(FILE *report, int pair)`: replaces `print_miss_cost` and sets `pair_info[pair].cost_shown` when it prints a value. Exact text:
    - resolved: console `  → Effective extra cycles per additional miss: %.1f cycles`, Markdown `**Effective extra cycles per additional miss:** %.1f cycles`. Both append ` (%d of %d pairs)` when `valid < pairs`.
    - inconclusive: console `  → Effective extra cycles per additional miss: inconclusive (Δcycles %+.0f, Δmisses %+.0f over %d valid pair(s))`, Markdown the same text after `**Effective extra cycles per additional miss:** `.
    - unavailable: nothing.
  - `static void emit_pair_ratio(FILE *report, const char *console_prefix, const char *md_label, int pair, const char *suffix)`: the ratio is `ms_b / ms_a`, and it records `md_label` in `pair_info[pair].ratio_label`. It uses `emit_ratio()` for the text, so the output format stays the same.
  - `emit_pair_summary(report, title, desc, rows, w, pair)`: gains a `pair` argument and uses `emit_pair_ratio(…"Slowdown"…)` plus `print_pair_cost`.
  - Variant ids are the row index in that test's `rows[]`. Pairs:
    - Tests 1–3: (0, 1).
    - Test 4: (0 sorted+branch, 2 random+branch) feeds "Branch penalty on random data" and the cost. (1, 3) feeds "Branchless is consistent".
    - Test 5: pair (0, 7) for "Random vs period 32" and the cost, and pair (6, 7) for "Random vs period 2048". Variants 1–5 are unpaired. The pattern and random data use separate buffers.
    - Test 6: pair (2i, 2i+1) per distance, with separate `b_corr` and `b_ref` buffers.
  - New signatures:
    - `static int measure_patterns(u8 *buf, u8 *rand_buf, size_t len, ReportRow rows[DB_ORDERS + 1], int pairs[2])`
    - `static void print_test5_summary(FILE *report, const ReportRow *rows, const Work *w, size_t len, const int pairs[2])`
    - `D6Point` gains `int pair`.
    - `static void measure_distances(const u8 *a, u8 *b_corr, u8 *b_ref, size_t len, u64 total, ReportRow rows[2 * D6_DISTS], D6Point pts[D6_DISTS])`
    - `static double correlation_used_pct(const PairStats *s, u64 blocks_run)`: uses `delta[CTR_MISSES] / valid`, with the display clamp kept for Test 6, which Stage 3 replaces.

- [ ] **Step 1: Write failing tests in `perf_test.c`.**
  - `static void pair_schedule(void)`, with `perf_leader = -1`: a `static int calls[16]` recorder and two `noinline` stubs, `stub_a(int)` and `stub_b(int)`, that append 'A'/'B' and return a value. With `trials = 2`, `MEASURE_PAIR(ra, 0, stub_a(0), rb, 1, stub_b(0), p)` must record exactly `"AABBBBAA"`: train A, measure A, train B, measure B, then B, B, A, A. The log gains 4 records with `pair == p`, the order is AB then BA, and `call` is `"stub_a(0)"` / `"stub_b(0)"`.
  - `static void paired_cost(void)`: fill the log by hand through `log_trial` for one pair with 3 trials per variant. Cycles a/b are (100,400), (100,50) and (100,700); misses a/b are (0,1000), (0,1000) and (0,1000). Assert `valid == 3`, `delta[CTR_CYCLES] == 850`, `delta[CTR_MISSES] == 3000`, and `print_pair_cost` writes `**Effective extra cycles per additional miss:** 0.3 cycles`, which keeps the negative pair-2 difference.
    - Then mark one trial `PERF_READ_FAILED` and assert the suffix ` (2 of 3 pairs)`.
    - Then make every trial valid again, set every miss delta to 10 and assert the `inconclusive (Δcycles +850, Δmisses +30 over 3 valid pair(s))` text.
    - Then mark all trials failed. Assert nothing is printed and that `emit_pair_ratio` still prints a slowdown, from times 1 ms vs 2 ms → `2.00×`.
    - Finally clear `CTR_CYCLES` from every `open_mask` and assert nothing is printed (unavailable).
  - Adapt `invalid_reporting`, `test5_summary`, `test6_summary` and `measured_data` to build their rows through `log_trial`/`new_pair` and the new signatures. Reset `trial_log_len = pair_count = 0` at the start of each, by assigning the statics directly (no helper, so `-Wunused-function` stays quiet). Update the expected strings from `**Cost per miss:**` to `**Effective extra cycles per additional miss:**`.

- [ ] **Step 2: Add smoke cases.**
  - `expect 0 --hard -n 99 --size 4K --reps 1` (Review Focus 2).
  - After the `$small -n 3 -o report.md` run, `grep -q '^_Median of 3 trials per variant; each trial follows one untimed training run' "$dir/report.md"`.
  - In ci.yml's sonarqube step, replace `grep -q '^\*\*Cost per miss:\*\*'` with `grep -q '^\*\*Effective extra cycles per additional miss:\*\* -\{0,1\}[0-9]'`.

- [ ] **Step 3: Run to see them fail.** Expected: compile errors on `MEASURE_PAIR`, `log_trial` and the other new names.

- [ ] **Step 4: Implement** the Interfaces above.
  - Banner, when `trials > 1`: `  Trials:          %10d per variant (median shown; each after 1 untimed training run, AB/BA order)`.
  - Report, when `trials > 1`: `_Median of %d trials per variant; each trial follows one untimed training run, and paired variants alternate AB/BA. Range is the fastest–slowest trial._`.
  - With `-n 1` neither line appears, so the default format stays the same.
  - Remove `print_miss_cost`.

- [ ] **Step 5: Verify.** Run `/tmp/perf_test` (new `ok   balanced AB/BA schedule with training runs` and `ok   paired effective cost: signed, partial, inconclusive, unavailable`), then both smoke runs (plain and `fake_perf.so`), the sonarqube grep lines locally against `$dir/report.md` from the shim run, the kernel check, and `clang --analyze`. Expected: all pass. Also time a default `./run.sh` before and after this task. Expected: the runtime roughly doubles (one training run per measured trial), and the numbers in the report header and tables keep their format.

- [ ] **Step 6: Docs.**
  - README:
    - Training protocol: one untimed run before every measured trial, which applies to `-n 1` as well.
    - AB/BA order.
    - Slowdown definition: the ratio of summed paired times.
    - Effective extra cycles per additional miss: Σ paired Δcycles ÷ Σ paired Δmisses, signed, with the 1000 misses per valid pair gate. It is workload-dependent and not a pipeline recovery latency.
    - Training does not reset predictor state.
  - AGENTS.md: §6 gets the new `MEASURE(res, variant, call)`/`MEASURE_PAIR` contract and the trial log. §7 gets `emit_pair_summary(..., pair)`, `emit_pair_ratio` and `print_pair_cost`, and the rule that variant id = row index. Update the cost wording everywhere it appears.
  - RESULTS.md: one line under `# NEW RESULTS`, `_Entries below are benchmark revision 1 (no training runs, unpaired cost per miss)._`.

- [ ] **Step 7: Commit** — `git commit -m "Keep every trial; train and pair variants; derive summaries from pairs"`.

---

### Task 4: CPU affinity and the effective user-cycle rate label

**Files:**
- Modify: `branch_bench.c` (settings, a new "Environment" section before the report section, `apply_option`, `print_usage`, `print_banner`, `write_report_header`, `print_clock_summary`, `main`)
- Test: `.github/scripts/smoke_test.sh`, `.github/workflows/ci.yml` (sonarqube clock grep)
- Docs: README ("Repeated measurements"), AGENTS.md (CLI Options; the average-clock paragraphs)

**Interfaces:**
- Produces:
  - `#define MAX_CPU 1023`. `static int cpu_requested = -1;`
  - `enum { AFF_NOT_REQUESTED, AFF_PINNED, AFF_FAILED, AFF_UNSUPPORTED };` `static int affinity_status; static int affinity_errno;`
  - `static void apply_affinity(void)`: `main()` calls it right after `parse_args`, before `perf_init()`.
    - Linux: build a `unsigned long mask[(MAX_CPU + 1) / (8 * sizeof(unsigned long))]` and call `syscall(__NR_sched_setaffinity, 0, sizeof mask, mask)`. Read the mask back with `__NR_sched_getaffinity` and require that exactly the requested bit is set.
    - On failure, set `AFF_FAILED` with `errno` (`EINVAL` if the read-back differs). Without `__linux__`, set `AFF_UNSUPPORTED`.
  - `static const char *affinity_error(void)` → `strerror(affinity_errno)`.
  - Exact text, printed only when `--cpu` was given:
    - Banner:
      - `  CPU affinity:    pinned to CPU %d`
      - `  CPU affinity:    FAILED to pin to CPU %d (%s)`
      - `  CPU affinity:    not supported on this system (CPU %d requested)`
    - Report:
      - `_Pinned to CPU %d._`
      - `_CPU affinity request for CPU %d failed: %s._`
      - `_CPU affinity not supported on this system (CPU %d requested)._`
    - A failure also prints `Warning: could not pin to CPU %d (%s); running unpinned.` on stderr. The exit status is unaffected.
  - Clock label:
    - console `Effective user-cycle rate during measurements: %.2f GHz` (plus the existing ` (max %.2f GHz)`)
    - Markdown `**Effective user-cycle rate during measurements:** %.2f GHz`

- [ ] **Step 1: Add smoke cases.**
  - `expect 0 -t 3 --cpu 0 --size 4K --reps 1 -o "$dir/cpu0.md"`, then `grep -q '^_Pinned to CPU 0._$' "$dir/cpu0.md"`.
  - `expect 0 -t 3 --cpu 1023 --size 4K --reps 1 -o "$dir/cpu1023.md"`, then `grep -q '^_CPU affinity request for CPU 1023 failed: ' "$dir/cpu1023.md"` and `grep -q 'running unpinned' "$dir/stderr"`. CI runners have far fewer than 1024 CPUs (Review Focus 5).
  - `expect 1 --cpu 1024`, `expect 1 --cpu`, `expect 1 --cpu x`.
  - `if grep -q 'CPU affinity' "$dir/report.md"; then echo "FAIL default report mentions affinity"; fail=1; fi`.
  - In ci.yml's sonarqube step: `grep -q '^\*\*Effective user-cycle rate during measurements:\*\*' "$dir/report.md"` replaces the average-clock grep.

- [ ] **Step 2: Run to see them fail.** Run `./branch_bench -t 3 --cpu 0 --size 4K --reps 1`. Expected: exit 1, `Unknown argument: --cpu`.

- [ ] **Step 3: Implement** the Interfaces. Usage text: `      --cpu <N>        pin the benchmark to CPU N (0–1023) before measuring`.

- [ ] **Step 4: Verify.** Run smoke (plain and shim), `gcc … -U__linux__ -c -o /dev/null branch_bench.c`, MSan-free `clang` build with `-Werror`, `/tmp/perf_test`, and the kernel check. Expected: all pass. Also run `taskset -cp $$` before and `./branch_bench -t 3 --cpu 1 --size 4K --reps 1` on a machine with at least 2 CPUs. Expected: the banner shows `pinned to CPU 1`.

- [ ] **Step 5: Docs.** README: `--cpu`, the effective user-cycle-rate definition and caveats (kernel time and preemption lower it; it is not the instantaneous core clock). AGENTS.md: the CLI option, and rename the average-clock wording in the `-o`, `--hard` and CI sections.

- [ ] **Step 6: Commit** — `git commit -m "Add --cpu pinning and name the cycle rate for what it measures"`.

---

### Task 5: Versioned JSON Lines export and its independent checker

**Files:**
- Modify: `branch_bench.c` (new "JSON export" section after the report section, `emit_rows`, `cpuinfo_model_value`/`get_cpu_model` generalisation, kernel descriptor table after the kernels, `apply_option`, `print_usage`, `main`)
- Create: `.github/scripts/check_export.py`
- Modify: `.github/scripts/fake_perf.c`, `.github/scripts/smoke_test.sh`, `.github/scripts/perf_test.c`, `.github/workflows/ci.yml`
- Docs: README (new "Machine-readable export" section with the schema below), AGENTS.md (CLI Options, Testing and Validation, CI)

**Interfaces:**
- Consumes: the trial log, `pair_info`, `pair_stats()`, `pair_cost()`, `representative()` (Task 3), the per-result metadata and `counter_semantics()` (Task 2), `base_seed`/`test_seed()` (Task 1), the affinity state (Task 4).
- Produces:
  - Option `--json <file>`: written after all tests, created 0600 like `-o`. A write or close failure prints `Error writing JSON export to %s` and the program exits 1.
  - `static int same_file(const char *a, const char *b)`: returns 1 when the paths are equal strings, or when both `stat()` and share `st_dev`/`st_ino`. `main()` rejects `-o` = `--json` with `Report and JSON export must be different files` and exit 1, before opening either.
  - `typedef struct { int test, variant; const char *label; Work work; } VariantInfo;` `#define MAX_VARIANTS 64`. `static void log_variant(int variant, const char *label, const Work *w)`: `emit_rows()` calls it for every row and skips a `(test, variant)` that is already registered.
  - `typedef struct { const char *id; int revision; const char *backend; void (*entry)(void); const char *unit; int data_branches, indirect_calls, inner_loop_branches; const char *tests; } KernelDesc;` `static const KernelDesc kernel_descs[]`. Rows: `(id, rev, backend, unit, data, indirect, inner, tests)`, where `-1` prints `null`.
    - `sum_threshold, 1, "c", "elem", 1, 0, 2, "1"`
    - `sum_branch, 1, "c", "elem", 1, 0, 2, "4"`
    - `sum_branchless, 1, "c", "elem", 0, 0, 1, "4"`
    - `count_decisions, 1, "c", "elem", 1, 0, 2, "2,5"`
    - `dispatch_sequential, 1, "c", "call", 0, 1, 2, "3"`
    - `dispatch_random, 1, "c", "call", 0, 1, 2, "3"`
    - `correlate_distance, 1, "c", "block", 3, 0, -1, "6"`
  - `static void json_string(FILE *f, const char *s)`: writes a quoted string, escaping `"`, `\` and bytes < 0x20 (as `\u00XX`, or `\n`/`\t`). Other bytes pass through unchanged.
  - `static int write_export(const char *path)`: returns 0 on success, 1 on failure.
  - Metadata helpers. Their files are read only at export time:
    - `static int cpuinfo_value(const char *key, char *buf, size_t n)`: first `key` line, for `microcode`.
    - `static int cpuinfo_has_flag(const char *flag)`: returns -1 when there is no `flags` line, else 0/1.
    - `static int sysfs_line(const char *path, char *buf, size_t n)`.
    - The metadata CPU is the pinned CPU if pinned, else 0. Its files are `/sys/devices/system/cpu/cpu%d/cpufreq/scaling_governor` and `/sys/devices/system/cpu/cpu%d/topology/thread_siblings_list`.
    - `uname()` supplies `kernel` (`sysname + " " + release`) and `arch` (`machine`).
  - **Schema 1** (exact copy, one JSON object per line, in this order; u64 values print as bare integers with `PRIu64`; doubles print with `%.17g`; absent values are `null`):

| `type` | Fields |
|---|---|
| `meta` (1st line) | `schema`:1, `revision`:2, `cpu`, `microcode`, `arch`, `kernel`, `compiler`, `build_flags`, `commit`, `alignment_policy` (`"jcc-32B"` if `BUILD_FLAGS` contains `mbranches-within-32B-boundaries`, else `"undeclared"`), `seed`, `test_seeds` (object `"N": seed` for each selected test), `size`, `reps`, `trials`, `training_runs`:1, `schedule`:`"AB/BA"`, `tests` (array), `affinity` {`requested` (int or null), `status` (`"not_requested"`, `"pinned"`, `"failed"` or `"unsupported"`), `error` (string or null)}, `metadata_cpu`, `hypervisor` (bool or null), `smt_siblings`, `governor`, `max_ghz`, `effective_user_cycle_ghz`, `counters` (array per `CTR_*` in opening order: {`name` (console label), `open` (bool), `type` (`"hardware"`, `"raw"` or null), `config` (int or null), `semantics`, `exclude_kernel`:true, `exclude_hv`:true}) |
| `kernel` | `id`, `revision`, `backend`, `entry` (`"0x…"` via `(uintptr_t)`), `unit`, `data_branches`, `indirect_calls`, `inner_loop_branches`, `tests` (string) |
| `variant` | `test`, `variant`, `label` (spaces collapsed as in Markdown), `kernel` (`call` text up to `(`), `work`, `unit` |
| `trial` | `test`, `variant`, `pair` (int or null), `seq`, `trial`, `train_runs`, `time_ms`, `result`, `perf_status`, `enabled_ns`, `running_ns`, `counts` {name: int or null}, `raw_counts` {name: int or null} |
| `pair` | `test`, `pair`, `a`, `b`, `pairs`, `valid`, `time_ms_a`, `time_ms_b`, `slowdown`, `delta` {name: number or null}, `effective_cost` (number or null), `cost_status` (`"resolved"`, `"inconclusive"` or `"unavailable"`), `ratio_label` (string or null), `cost_shown` (bool) |

  - In a `trial` record, a counter that is not open or not `PERF_OK` is `null` in both `counts` and `raw_counts`.
  - `check_export.py` CLI: `check_export.py EXPORT [--report REPORT.md] [--kernel-counts FILE] [--same-results OTHER --test N] [--different-results OTHER --test N]`. It prints `ok   <check>` lines and exits 0, or prints `FAIL <reason>` and exits 1. Checks:
    1. The first line is `meta`, with `schema == 1` and `revision == 2`. Every line parses as JSON, and each trial's `(test, variant)` has a `variant` record whose `kernel` has a `kernel` record.
    2. Each `pair` record is recomputed from its trials (the same AB/BA pairing by `trial` index, the same validity rule and the same 1000-misses gate): `pairs`, `valid`, `time_ms_a/b`, `delta`, `slowdown`, `effective_cost` and `cost_status`, to a relative tolerance of 1e-12.
    3. With `--report`, inside each `### Test N ` section, every variant's table row (matched by label) has Time (ms) == `f"{median:.1f}"` of its trials (lower-middle by time). With several trials, its Range also equals `f"{min:.1f}–{max:.1f}"`. Every pair with a `ratio_label` has `**{label}:** {slowdown:.2f}×` in that section, and every pair with `cost_shown` has `**Effective extra cycles per additional miss:** {cost:.1f} cycles`.
    4. With `--kernel-counts`, each line `id data_branches indirect_calls inner_loop_branches` (Task 6's output) matches that kernel's record. A `null` field is skipped.
    5. With `--same-results` / `--different-results`, Test N's trial `result` values (ordered by variant, then trial) are equal to, or respectively differ from, those in OTHER.

- [ ] **Step 1: Write failing tests.**
  - `perf_test.c`, `static void json_escaping(void)`: write `json_string(f, "a\"b\\c\n\x01é")` to a `tmpfile()` and assert the output is exactly `"a\"b\\c\n\u0001é"`. Also assert `same_file("x", "x") == 1`.
  - `smoke_test.sh`, after the existing runs:
    - `expect 0 $small -n 3 -o "$dir/report.md" --json "$dir/run.jsonl"`, then `python3 "$(dirname "$0")/check_export.py" "$dir/run.jsonl" --report "$dir/report.md"` (a failing exit sets `fail=1`).
    - The same for `--hard $small -o "$dir/hard.md" --json "$dir/hard.jsonl"`.
    - `expect 0 -t 3 --size 4K --reps 1 --json "$dir/a.jsonl"` and `expect 0 -t 1 -t 3 --size 4K --reps 1 --json "$dir/b.jsonl"`, then `check_export.py "$dir/a.jsonl" --same-results "$dir/b.jsonl" --test 3`.
    - `expect 0 -t 3 --seed 7 --size 4K --reps 1 --json "$dir/c.jsonl"`, then `check_export.py "$dir/a.jsonl" --different-results "$dir/c.jsonl" --test 3`.
    - Review Focus 1: `expect 1 -t 3 --size 1K --reps 1 -o "$dir/same.out" --json "$dir/same.out"`, plus `: > "$dir/x.md"; ln -f "$dir/x.md" "$dir/y.json"` and `expect 1 -t 3 --size 1K --reps 1 -o "$dir/x.md" --json "$dir/y.json"`.
    - `expect 1 --json`, `expect 1 --json "$dir/no/such/dir/x.jsonl"`, and when `/dev/full` exists, `expect 1 -t 3 --size 1 --reps 1 --json /dev/full` with a `grep -q 'Error writing JSON export'` on stderr.
  - `fake_perf.c`:
    - cpuinfo gains `microcode\t: 0xf4\n` and `flags\t\t: fpu hypervisor\n`, and its model becomes `Fake "Quoted" CPU 1234 @ 2.40GHz` (Review Focus 3; the report heading now carries the quotes).
    - `fopen()` serves `…/cpu%ld/cpufreq/scaling_governor` → `performance\n` and `/sys/devices/system/cpu/cpu%ld/topology/thread_siblings_list` → `0,4\n`.
  - ci.yml's sonarqube step: after the shim smoke run, `grep -q '"governor":"performance"' "$dir/run.jsonl"` and `grep -q '"hypervisor":true' "$dir/run.jsonl"`, so the step fails if the shim was not loaded.

- [ ] **Step 2: Run to see them fail.** Expected: perf_test fails to compile on `json_string`, and smoke shows `FAIL (exit 1, want 0) … --json …`.

- [ ] **Step 3: Implement** `branch_bench.c` per the Interfaces and the schema, then `check_export.py` (standard library only, `#!/usr/bin/env python3`, run as `python3 -I` is fine). `--json` usage text: `      --json <file>    write every trial and summary as JSON Lines (schema 1)`. Keep `write_export` split into one small function per record type, for the complexity limit.

- [ ] **Step 4: Verify.** Run `/tmp/perf_test` (expected: `ok   JSON string escaping and same-file detection`), then smoke plain and with `LD_PRELOAD=$PWD/fake_perf.so`. Expected: every `check_export.py` call prints its `ok` lines. Then reproduce CI's coverage locally (AGENTS.md "To reproduce CI's coverage locally"). Expected: gcovr ≥ 80% line coverage. Then run the ci.yml greps locally, `clang --analyze` and the kernel check. Expected: all pass.

- [ ] **Step 5: Docs.** README: the "Machine-readable export" section with the schema table and an example invocation. AGENTS.md: the `--json` option, `check_export.py` under Testing and Validation, the rule "a new summary line must be reproducible by check_export.py", and the new fake_perf files.

- [ ] **Step 6: Commit** — `git commit -m "Add schema-1 JSON Lines export and an independent export checker"`.

---

### Task 6: Data-branch-aware kernel checks, negative fixtures and descriptor validation

**Files:**
- Modify: `.github/scripts/check_kernels.sh`, `.github/workflows/ci.yml` (gcc, gcc-latest and clang jobs), `.github/workflows/release.yml` (only if its check_kernels step greps messages)
- Create: `.github/scripts/loop_guard_fixture.c`, `.github/scripts/unrolled_fixture.c`, `.github/scripts/merged_leaves_fixture.c`, `.github/scripts/jcc_fixture.S`
- Modify: `.github/scripts/branchless_fixture.c` (header comment only: the new expected message)
- Docs: AGENTS.md (Testing and Validation, CI → gcc and clang job descriptions)

**Interfaces:**
- Consumes: the `kernel` export records and `check_export.py --kernel-counts` (Task 5).
- Produces:
  - **Data branch** (exact rule, implemented in awk as `data_branches <fn regex>`, which prints the count):
    - It is a forward conditional branch that starts and lands inside a loop (the existing `has_loop_branch` range rule).
    - Its condition must come from loaded data:
      - **x86-64:** the nearest preceding instruction in the same function that is `cmp*` or `test*` either has a memory operand (contains `(`), or reads a register whose family was last written inside the same loop range by a load (`mov*`/`movz*`/`movs*` with a memory source).
      - **aarch64:** a `cbz/cbnz/tbz/tbnz` register operand, or a `b.cond` whose nearest preceding `cmp/cmn/tst/ands/subs` reads a register, where that register's family was last written inside the loop by `ldr*`.
    - Register families: x86 `%al/%ax/%eax/%rax → a`, `%r8b/%r8w/%r8d/%r8 → r8`, and likewise for every GPR; aarch64 `wN/xN → N`.
  - New check modes:
    - `data-branch N`: exactly N data branches, plus the branchless blacklist and the SIMD check. Message `FAIL <label>: expected N data branch(es), found M`.
    - `no-data-branch`: zero data branches; cmov/setcc/sbb allowed; SIMD still rejected. Message `FAIL <label>: data-dependent branch found (M)`.
    - `indirect-call N`: exactly N indirect calls. Message `FAIL <label>: expected N indirect call(s), found M`.
  - Every check also requires that exactly one function body matches its regex. `sum_threshold|sum_branch` counts as one group, because GCC folds the two. Message `FAIL <label>: M bodies (clone or duplicate)`.
  - `leaves` check: `nm` lists `leaf_0`…`leaf_31`. Message on failure: `FAIL Test 3 leaves: M distinct addresses for 32 leaves`.
  - Checks run:
    - `sum_threshold|sum_branch` → data-branch 1
    - `count_decisions` → data-branch 1
    - `sum_branchless` → no-data-branch
    - each `dispatch_*` → indirect-call 1
    - `correlate_distance` → unchanged `loop-branch3`
    - leaves
  - `check_kernels.sh --counts <binary>`: prints `id data_branches indirect_calls inner_loop_branches`, one line per kernel in the descriptor table except `correlate_distance`, and always exits 0 when every kernel is found. `inner_loop_branches` counts the `j*`/`call`/`ret` instructions (aarch64: `b*`/`cb*`/`tb*`/`bl*`/`ret`) between the innermost back-edge's target and the back-edge. The folded `sum_threshold`/`sum_branch` body is printed under both ids.
  - Fixtures. Each is built with `$BENCH_FLAGS $WARN_FLAGS` and is rejected with its message:
    - `loop_guard_fixture.c`: `sum_threshold` with a shift-mask branchless sum plus `if (i == 1000) acc ^= 1;` inside the inner loop. That guard is an in-loop forward branch on the counter, so the old rule accepts it. Expected: `FAIL Test 1/4 …: expected 1 data branch(es), found 0`.
    - `unrolled_fixture.c`: the real `sum_threshold` body with `#pragma GCC unroll 2` on the inner loop. Expected: `FAIL Test 1/4 …: expected 1 data branch(es), found [2-9]`.
    - `merged_leaves_fixture.c`: 32 non-static leaves where `leaf_31` is `__attribute__((alias("leaf_30")))`. Expected: `FAIL Test 3 leaves: 31 distinct addresses for 32 leaves`.
    - `jcc_fixture.S` (x86-64 only, built without `$JCC_FLAGS`): defines the six `check_jcc.sh` kernels plus `main` as `ret` stubs. `sum_threshold` starts with `.p2align 5`, then 30 bytes of `nop` and a 2-byte `jne` back to its start, so the jump ends on a 32-byte boundary. Expected: `check_jcc.sh` prints exactly one line matching `^<sum_threshold> `.

- [ ] **Step 1: Write the fixtures and CI steps first.**
  - In ci.yml's gcc job, next to the existing branchless-fixture step, add one step per fixture: build it, run the checker into a file with `|| true`, then `grep -q` the expected message.
  - Update the existing branchless-fixture grep to `expected 1 data branch(es), found 0`.
  - Add a step `Kernel descriptors match the binary`: `.github/scripts/check_kernels.sh --counts ./branch_bench > counts.txt && ./branch_bench -t 1 --size 1K --reps 1 --json k.jsonl && python3 .github/scripts/check_export.py k.jsonl --kernel-counts counts.txt`. Add the same three commands to the gcc-latest container script, but only if `python3` exists in that image (check with `docker run … python3 --version`). If it does not, add the step to the gcc job only and note that in AGENTS.md.
  - Clang job: keep the expected-failure step, and update its greps to `^FAIL Test 1/4 .*data branch`, `^FAIL Test 2/5 .*data branch` and `^FAIL Test 6`.

- [ ] **Step 2: Run the fixtures locally to see them fail.** Build each fixture and run `check_kernels.sh` on it. Expected with the current script: `loop_guard_fixture` and `unrolled_fixture` print `ok   Test 1/4 …` (the old rule accepts them), the leaves fixture has no leaves check, and `--counts` is an unknown argument.

- [ ] **Step 3: Implement** the Interfaces in `check_kernels.sh`. Keep `has_loop_branch` for `loop-branch3`. Update the header comment to define a data branch.

- [ ] **Step 4: Verify.**
  - `.github/scripts/check_kernels.sh ./branch_bench` on a `run.sh` build: all `ok`, exit 0.
  - Every fixture prints its expected FAIL line, and `check_jcc.sh` on the JCC fixture prints one `<sum_threshold>` line.
  - The descriptor step passes.
  - A Clang build (`clang $CLANG_FLAGS -o bb_clang branch_bench.c`) makes `check_kernels.sh` exit 1 with the Test 1/4, 2/5 and 6 FAIL lines.
  - Push the branch and confirm the arm64 gcc job passes, because the aarch64 rule is only exercised there. If it fails, fix the aarch64 rule against that job's `objdump` output, which the step prints.

- [ ] **Step 5: Docs.** AGENTS.md Testing and Validation: the data-branch definition, `--counts`, the descriptor check and the four new fixtures, with what each proves. Replace the "a pass is still necessary, not sufficient: the branch inside the loop need not be the one on the data" caveat with the remaining limit: a load-fed compare can still be a non-data condition, so read the inner loop after codegen changes. CI section: the new steps.

- [ ] **Step 6: Commit** — `git commit -m "Require the data branch itself; add fixtures for guards, unrolling, merged leaves and JCC"`.

---

## Stage 1 gate (after Task 6)

The gate (spec §7, Stage 1) is met when all of these hold:
- All CI jobs pass on the pushed branch.
- `perf_test` shows no derived metric from an invalid trial (Task 2–3 tests).
- `check_export.py --report` passes on default, `-n 3` and `--hard` runs (Task 5).
- The pair schedule and seeds are deterministic (Tasks 1, 3, 5).
- The banner and report print `Revision: 2` / `_Benchmark revision 2._`.

Stage 1 makes no hardware claims, and RESULTS.md gets no new data.
