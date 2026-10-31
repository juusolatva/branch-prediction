# Stage 3: First Six-Test Release Implementation Plan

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

**Goal:** Replace Test 5 with the bounded pattern-learnability matrix and Test 6 with same-PC loop exits. Add run profiles. Pilot and freeze the standard profile on hardware, and ship benchmark revision 4 with migration notes and an example report and export.

**Architecture:** The new kernels are assembly kernels in `branch_bench.c`, in the style of `count_decisions`: one asm block holds the whole body.
- Test 5 has six fixed kernels, `pattern_sites_N`. Each one's N site branches come from one `.rept` body, each site at its own offset.
- Test 6 has two loop kernels, `loop_exit` and `loop_exit_body2`, with a runtime trip count.
- `--profile` picks each test's grid. Tests 5 and 6 stop using `--size`/`--reps`.
- The export goes to schema 2: per-variant `params`, a per-trial `exposure_before`, and `test` identity records. `check_export.py` rebuilds every new summary from those records.

**Tech Stack:** C99 + GNU extended asm (x86-64, AArch64), POSIX shell, Python 3 standard library, GitHub Actions.

**Spec:** `plan.md` §5 (Test 5, Test 6), §6 (profiles, compatibility), §7 Stage 3. AGENTS.md conventions apply throughout.

## Global Constraints

- `BENCH_REVISION 4`, `JSON_SCHEMA 2`. Tests 1–4 keep their kernels, inputs and output, apart from the revision line and the `Profile:` line.
- The default selection stays Tests 1–4 (`DEFAULT_TESTS 0xF`). `--hard` still means Tests 1–6, all of them stable.
- `--size`/`--reps` apply to Tests 1–4 only. Tests 5 and 6 take their parameters from `--profile` (plan §6: "do not silently reuse array length as a different diagnostic parameter"). Help, banner and README say so.
- No output names a predictor capacity, entry count, history length, loop-predictor limit or recovery latency.
- Budgets are checked before measuring. A point over budget becomes a skipped row with a reason; nothing is silently shrunk.
- Every kernel is `noinline`, has a `kernel_descs[]` row, and is in `check_jcc.sh` and `check_kernels.sh --counts`. No jump crosses a 32-byte boundary with `run.sh`'s flags.
- Seeds come from `test_seed(test, config, index)` only; rows draw bounded values with `rng_below()`.
- SonarQube rules (AGENTS.md §8) apply: explicit `(double)`, `PRIu64`/`%zu`, uppercase literal suffixes, every file-scope symbol `static`, cognitive complexity ≤ 25.
- Old Test 6 (correlation distance) results keep their identity. Schema-1 exports, revisions ≤ 3 and RESULTS.md's revision-1 entries are never relabelled.

## Review Focus

1. **`.set`/`.rept` under Clang's integrated assembler and the AArch64 cross toolchain.** A misassembled offset would silently make two sites read one stream. `check_kernels.sh` mode `sites` must catch that (Task 3 fixture).
2. **Exposure accounting across pairs and repeated trials.** `exposure_before` must count training and timed calls of the same kernel in run order, including calls made for other cells. The checker recomputes it (Task 5).
3. **The C backend (`-DBRANCH_BENCH_C_KERNELS`).** It has no N > 1 kernels, so those cells must be skipped rows with a reason, not missing rows or crashes. The export and `check_export.py` must accept that (Task 5).
4. **`-n 99` with the research profile.** It needs about 30 000 trial records, so the dynamic trial log must grow between tests and never while measuring (Task 1).
5. **The partial-counter shim runs.** The new Test 5 and Test 6 summary lines must appear with `misses` only and vanish with `branches,cycles`. CI's grep lines change with them (Tasks 4 and 5).

---

### Task 1: Profiles, growable logs, schema 2

**Files:**
- Modify: `branch_bench.c`: trial log, variant table, option parsing, banner and report header, JSON writer.
- Modify: `.github/scripts/check_export.py`, `.github/scripts/perf_test.c`, `.github/scripts/smoke_test.sh`.

**Interfaces:**
- Produces:
  - `typedef enum { PROFILE_QUICK, PROFILE_STANDARD, PROFILE_RESEARCH } Profile;` and `static Profile profile = PROFILE_STANDARD;`. `--profile quick|standard|research` sets it. Anything else gets the usual invalid-value error and exit 1.
  - `static void reserve_trials(int streams)` grows `trial_log` with `realloc` to hold `trial_log_len + streams * trial_count()` records. `main()` calls it after `begin_test()`, never inside a `MEASURE*`. A failed allocation calls `perror` and exits 1.
  - `MAX_TRIAL_RECORDS` is removed. `log_trial()` past the reserved capacity is still `log_full("trial log")`.
  - The variant table grows the same way (`MAX_VARIANTS` removed).
  - `static void log_param(int variant, const char *key, u64 value)`. Each variant holds up to `MAX_PARAMS 16` ordered key/value pairs. A repeated key with another value is an internal error, the same rule as `log_input`. The export writes them as `"params":{...}`, or `null` when there are none.
  - `TrialRecord` gains `int has_exposure; u64 exposure_before;`. Both stay zero unless Test 5 sets them, and the export writes them as `"exposure_before"` (or null).
  - A new record type `test`, written once per selected test after `meta`: `{"type":"test","test":N,"id":"<id>","revision":R,"title":"..."}`. A static `test_descs[NUM_TESTS]` table supplies the ids: `threshold-sum`, `bias-ordering`, `indirect-dispatch`, `branch-vs-branchless`, `pattern-matrix`, `loop-exits`. The revision is 1 for each.
  - Meta gains `"profile":"standard"`.
  - The banner always prints `  Profile:         standard`, and the report prints `_Profile: standard._` after the revision line.

- [ ] **Step 1: Failing tests.**
  - `perf_test.c`: `trial_log_grows()` calls `reserve_trials(40000)` with `trials = 1`, logs 40 000 trials and checks `trial_log_len`.
  - `perf_test.c`: in `variant_guards()`, `log_param` with a conflicting value must exit 1 (`exit_status()`). Logging the same key and value twice must not.
  - `smoke_test.sh`: `expect 0 --profile quick -t 1 --size 1K --reps 1`, `expect 0 --profile research -t 1 --size 1K --reps 1`, `expect 1 --profile fast`, `expect 1 --profile`. A grep checks that `Profile:         quick` is in the banner.
  - `check_export.py`: require `schema == 2`, a `test` record for every test that has trials (with `id` from a local `TEST_IDS` table), and `meta.profile` in `("quick","standard","research")`.
- [ ] **Step 2: Run them.** Build `perf_test` and run `smoke_test.sh ./branch_bench /tmp/s`. Expected: FAIL (unknown option `--profile`, undefined `reserve_trials`, schema 1).
- [ ] **Step 3: Implement the interfaces above.**
  - Bump `BENCH_REVISION` to 4 and `JSON_SCHEMA` to 2.
  - Every existing `run_testN` gets its `reserve_trials(...)` call in `main()`, from a `static int test_streams(int n)` that returns each test's measured variant streams. A paired variant counts once per pair.
  - Update the `--hard -n 99` comments, which no longer have a fixed limit.
- [ ] **Step 4: Run the tests.** Use the scratchpad `fullcheck.sh` steps: run.sh build, perf_test, smoke and smoke fake. Expected: all `ok`, and `check_export.py` passes on every export.
- [ ] **Step 5: Commit.** "Add --profile, growable trial and variant logs, export schema 2; revision 4"

### Task 2: Test 6, loop exits

**Files:**
- Modify: `branch_bench.c`. Remove `correlate_distance`, the `D6_*` constants and every Test 6 helper. Add the new Test 6 section.
- Modify: `.github/scripts/check_kernels.sh` (mode `loop-exit`, remove `loop-branch3`), `check_jcc.sh`, `jcc_fixture.S`, `check_export.py` (remove `correlation_lines`/`check_correlation`/`D6_MIN_SAMPLE`, add `check_loop_curve`), `perf_test.c`, `smoke_test.sh`, `.github/workflows/ci.yml`.
- Create: `.github/scripts/loop_unrolled_fixture.c`.

**Interfaces:**
- Consumes: `log_param`, `profile`, `test_descs` (Task 1).
- Produces:
  - `static u64 loop_exit(unsigned c, u64 loops)` and `static u64 loop_exit_body2(unsigned c, u64 loops)`, both `noinline`.
  - One asm block holds the whole body: the exits for `c == 0` or `loops == 0`, then the outer loop. The outer loop reloads `i = c`. The inner loop runs the body, then `dec i` / `jnz` (x86-64) or `subs` / `b.ne` (AArch64), then the outer `dec loops` / `jnz`.
  - `loop_exit`'s body is `inc acc`, so it returns `c × loops`. `loop_exit_body2`'s body is `add i, acc; inc acc`, so it returns `loops × (c(c+1)/2 + c)`. A C fallback under `!KERNEL_ASM` uses the same loops, with `__asm__ __volatile__("" : "+r"(acc))` in the body so the compiler cannot replace them with a closed form.
  - `kernel_descs[]` rows `loop_exit` and `loop_exit_body2`: unit `"iter"`, data_branches 0, indirect 0, inner_loop_branches 1, taken_when `NULL`, tests `"6"`.
  - Counts per profile, in `static const unsigned t6_counts_quick[]`, `t6_counts_standard[]`, and `research` (generated: 1..160, then 192, 256, 384, 512):
    - quick: `{1, 2, 4, 16, 64, 256}`, budget `1 << 18` inner iterations per row.
    - standard (provisional, frozen in Task 7): `{1, 2, 3, 4, 6, 8, 12, 16, 24, 32, 48, 64, 96, 128, 160, 192, 256, 384, 512}`, budget `1 << 24`.
    - research: the generated list, plus a `loop_exit_body2` control row at every standard count, budget `1 << 24`.
  - Per row: `loops = budget / C`, so the work is `C × loops` inner iterations.
    - Params: `C`, `loops`, `iters` (= C × loops), `body` (1 or 2).
    - Work: `{ loops, "loop" }`, so the table's misses column is misses per completed loop.
    - Labels: `C=   1`, …, and `C=  16 body 2` for the controls.
    - Every row's result is checked against the reference above with `check_result()`.
  - No pairs and no effective-cost line, because the rows do different work.
  - `emit_loop_curve(FILE *report, const ReportRow *rows, int n)` prints the section "Loop-exit curve" to the console and the report: one line or table row per count, `C | Iterations | Loops | Cycles/iter | Misses/loop`, taken from each row's representative trial. A cell shows "–" when its counter is missing.
  - Then the construction note, verbatim (console with `  → `, report as an italic paragraph): `Construction: one inner loop branch (dec/jnz; subs/b.ne on AArch64) serves every count, taken C−1 times and not taken once per loop; misses per loop include the outer loop branch and the call. Loop-count limits seen here describe this kernel on this machine, not a predictor's capacity.`
- Title and description:
  - `T6_TITLE "Test 6 — Loop Exits"`
  - `T6_DESC "One counted inner loop, same branch address for every trip count C; work is reported per completed loop and per inner iteration."`

- [ ] **Step 1: Failing tests.**
  - `perf_test.c` `loop_inputs()`: both kernels at `(0, 5)`, `(5, 0)`, `(1, 1)`, `(1, 7)`, `(160, 3)`, `(512, 2)` against the closed forms.
  - `check_kernels.sh` must print `ok Test 6 loop_exit` and `ok Test 6 loop_exit_body2`.
  - The fixture `loop_unrolled_fixture.c` is a `loop_exit` whose asm inner loop has two `dec`/`jnz` pairs. The check must report `FAIL Test 6 loop_exit: expected 1 conditional branch in the inner loop, found 2`.
  - `check_export.py` `check_loop_curve(records, variants, sections)`:
    - every Test 6 variant has the params `C`, `loops` and `iters == C*loops`, and `work == loops`;
    - each curve row's cycles/iter equals the median trial's cycles / `iters`, and misses/loop equals misses / `loops`, both at 3 decimals;
    - the curve has exactly one row per Test 6 variant.
  - `smoke_test.sh` corrupts one Misses/loop cell and must get its specific `FAIL` line (skipped without counters).
- [ ] **Step 2: Run them.** Expected FAILs: undefined kernels, `check_kernels` reporting the missing `loop_exit`, and the checker having no Test 6 params.
- [ ] **Step 3: Implement.**
  - `check_kernels.sh` mode `loop-exit` requires:
    - two nested backward conditional branches, and exactly one conditional branch in the innermost loop (its back-edge);
    - no memory access and no call in the innermost loop;
    - none of the branchless patterns and no SIMD.
  - `--counts` reports `inner_loop_branches` for this mode from the innermost loop, whether or not it reads memory.
  - `check_jcc.sh` and `jcc_fixture.S` replace `correlate_distance` with both new kernels.
  - In CI, the Clang strict step now requires `ok` lines for both loop kernels and no FAIL at all. Old Test 6 was the expected FAIL and is gone.
  - The fixtures loop gains `loop_unrolled`.
  - The sonarqube step greps `Construction: one inner loop branch` instead of `Correlation used`.
  - Smoke: remove the `t6` correlation corruption case and the Test 6 `--size` skip cases.
- [ ] **Step 4: Run the full local check.** Run the scratchpad `fullcheck.sh` with its Test 6 lines updated, including the arm64 qemu part and `ARCH=aarch64` kernel checks. Expected: `ALL-OK`, and `check_jcc.sh` lists nothing.
- [ ] **Step 5: Commit.** "Test 6: same-PC loop exits replace correlation distance"

### Task 3: Test 5 kernels: `pattern_sites_N`

**Files:**
- Modify: `branch_bench.c`. Add the kernels after `count_decisions`.
- Modify: `check_kernels.sh` (mode `sites N`), `check_jcc.sh`, `jcc_fixture.S`, `perf_test.c`, `ci.yml`.
- Create: `.github/scripts/sites_fixture.c`.

**Interfaces:**
- Produces:
  - `static u64 pattern_sites_N(const u8 *data, size_t blocks, unsigned passes)` for N ∈ `{1, 4, 16, 64, 256, 512}`, generated by `DEF_PATTERN_KERNEL(N)`.
  - Layout: block-major, `data[block * N + site]`, `blocks * N` bytes. It returns the number of nonzero bytes × passes.
  - One asm block: the `blocks == 0` / `passes == 0` exits, the pass loop, the block loop (pointer advanced by N per block), and the N sites from one `.rept N` body. Each site tests the byte at its own offset, `.set .Lbb_site, .Lbb_site + 1`, so offsets run 0..N−1.
    - x86-64: `cmpb $0, .Lbb_site(%[p])` / `je 3f` / `inc %[acc]` / `3:`.
    - AArch64: `ldrb %w[v], [%[p], #.Lbb_site]` / `cbz` / `add`.
  - If the integrated assembler rejects `.set` inside `.rept`, generate the offsets with a C preprocessor repetition macro instead. Record that as a ruling.
  - Under `!KERNEL_ASM`, only `pattern_sites_1` exists (as a C loop). `static int pattern_kernel_available(unsigned n)` returns `KERNEL_ASM || n == 1`.
  - `kernel_descs[]` rows (`#if KERNEL_ASM` for N > 1): unit `"branch"`, data_branches N, inner_loop_branches N + 1, `ASM_TAKEN_WHEN`, tests `"5"`. `count_decisions`'s tests field becomes `"2"`.
  - `check_kernels.sh` mode `sites N`:
    - N data branches;
    - the data loads' offsets are exactly {0, …, N−1}, each once (x86 objdump prints offset 0 as `(%reg)`);
    - the block pointer is advanced by N;
    - none of the branchless patterns and no SIMD.
  - Labels are `Test 5 pattern_sites_N`, plus the renamed `Test 2 count_decisions`.

- [ ] **Step 1: Failing tests.**
  - `perf_test.c` `pattern_kernels()`: for each available N, a buffer of `blocks * N` bytes with ones at known sites. Check `blocks = 0`, `passes = 0`, `blocks = 1` and `blocks = 3, passes = 2` against the counted ones × passes. Also check that a byte just past the buffer is never read: fill it with 1 and check the count.
  - `sites_fixture.c` is a `pattern_sites_4` whose offsets are 0, 1, 1, 3. The check must report `FAIL Test 5 pattern_sites_4: site offsets 0,1,1,3, expected 0..3 once each`.
  - CI's Clang step must require `ok` for all six `Test 5 pattern_sites_N` lines.
- [ ] **Step 2: Run them.** Expected: FAIL (undefined kernels).
- [ ] **Step 3: Implement as above.** Run `check_kernels.sh --counts` and confirm the `kernel_descs` counts match through `check_export.py --kernel-counts`.
- [ ] **Step 4: Run the full local check**, including the Clang x86 build, the AArch64 GCC and Clang cross builds under qemu, and `check_jcc.sh` with `run.sh`'s flags. Expected: `ALL-OK`, and the fixture FAILs with its message.
- [ ] **Step 5: Commit.** "Test 5 kernels: N = 1–512 static data sites, block-major, checked offsets"

### Task 4: Test 5 inputs, validators and references

**Files:**
- Modify: `branch_bench.c`. Add the Test 5 input section, replacing `measure_patterns`, `print_low_miss_periods`, `test5_size_ok`, `DB_MIN_SAMPLE` and the old labels. Keep `debruijn_prefer_one`, `debruijn_valid` and `fill_random_bits`.
- Modify: `perf_test.c`.

**Interfaces:**
- Consumes: the `pattern_sites_N` layout (Task 3).
- Produces:
  - `typedef struct { unsigned n, l; size_t blocks; int family; } T5Cell;`. Families: `T5_RANDOM_WORDS`, `T5_CONSTANT0`, `T5_ALTERNATING`, `T5_DEBRUIJN`, `T5_BALANCED_REF`. Each has an id string for params and the export: `random-words`, `constant-0`, `alternating`, `de-bruijn`, `balanced-ref`.
  - `static void t5_fill(const T5Cell *c, u8 *data, u8 *streams)` writes each site's L-bit stream into `streams[site * L + j]`:
    - random words: bit j of the word for site s, from `test_seed(5, (n << 20) | l, s)`, drawing 64 bits at a time;
    - de Bruijn: `debruijn_prefer_one(log2 L)`;
    - alternating: `0, 1`;
    - constant-0: all zero;
    - balanced reference: L/2 ones shuffled with `rng_below` from `test_seed(5, 0x7fffffff, 0)`.
    Then it tiles `data[b * N + s] = streams[s * L + b % L]`. `blocks % L == 0` is required, and anything else is an internal error.
  - `typedef struct { u64 ones; unsigned distinct; unsigned short_period; } T5Stats;`.
  - `static int t5_validate(const T5Cell *c, const u8 *data, T5Stats *st)` reconstructs every site's stream from `data` alone, without `streams`. It checks:
    - each site repeats with period L over all blocks;
    - de Bruijn streams pass `debruijn_valid`;
    - the balanced reference has exactly L/2 ones.
    It also counts `ones` (per pass, all sites), `distinct` (distinct streams among the N) and `short_period` (sites whose `fundamental_period()` < L). It returns 0 on any mismatch, which run_test5 turns into `sanity_failed` and an error line, as old Test 5 did.
  - The reference result is `st.ones × passes`, checked with `check_result()`.

- [ ] **Step 1: Failing tests** in `perf_test.c` `t5_inputs()`:
  - (N=4, L=8, blocks=256): the validator passes, and `ones` equals a direct count of `data`.
  - Flipping one byte of `data` makes the validator return 0.
  - N=512, L=8: `distinct ≤ 256`.
  - The de Bruijn cell L=32 has 16 ones per stream.
  - The balanced reference L=65536 has exactly 32768 ones.
  - The same seed gives the same `fnv1a64(data)` twice, and another base seed gives a different one.
  - `blocks % L != 0` exits 1 (`exit_status()`).
- [ ] **Step 2: Run them.** Expected: FAIL (undefined `t5_fill`).
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** `perf_test` (native, C backend, arm64 qemu). Expected: all pass.
- [ ] **Step 5: Commit.** "Test 5 inputs: per-site random words and controls, independent stream validator"

### Task 5: Test 5 measurement, exposure and matrix output

**Files:**
- Modify: `branch_bench.c` (`run_test5` and the measurement macros), `check_export.py`, `smoke_test.sh`, `ci.yml`, `fake_perf.c` if it needs anything.

**Interfaces:**
- Consumes: Tasks 1, 3 and 4.
- Produces:
  - `MEASURE_PREPARED(variant, pair, k, train_stmt, call)` generalises `MEASURE_TRAINED`, which becomes `MEASURE_PREPARED(..., for (r_..) anti_dce_sink(call), call)`. It also gives `MEASURE_X`/`MEASURE_PAIR_X` forms that take training statements. Tests 1–4 compile to the same code; compare their disassembly as AGENTS.md says.
  - `static void t5_train(unsigned n, const u8 *data, size_t blocks, unsigned l, unsigned periods)` runs exactly `periods` periods per site. With `periods × L = q × blocks + r` (r is a multiple of L), it makes the direct call `pattern_sites_N(data, blocks, q)`, then `pattern_sites_N(data, r, 1)` when r > 0 (the first r blocks hold r / L whole periods of every site). It dispatches with a `switch (n)` whose cases call each kernel directly. The measured call also dispatches through a `switch` in `measure_t5_cell()`, with one `MEASURE_*` expansion per case, so the timed kernel is called directly.
  - Exposure: `static u64 t5_site_execs[6]` counts each kernel's per-site executions, training and timed. Before each timed call, the trial's `exposure_before` is set to that kernel's count. In the export it is executions per site, not periods.
  - Grids are profile tables of `{ n_list, l_list, blocks }` groups, plus the controls group and the exposure list:

    | Profile | Groups (N × L, blocks) | Exposure periods | Min measured execs | Point budget |
    |---|---|---|---|---|
    | quick | {1,4,16,64}×{8,32}, 256; {256,512}×{16}, 96 | {8} | 1 << 16 | 1 << 24 |
    | standard (provisional) | {1,4,16,64}×{8,16,32,64,128,256}, 256; {256,512}×{16,32,48}, 96 | {64} | 1 << 22 | 1 << 27 |
    | research | {1,4,16,64}×{8,12,16,24,32,48,64,96,128,192,256}, 768; {256,512}×{16,32,48}, 96; {1}×{512,1024,4096,16384,65536}, 65536 | {8,64,512} | 1 << 22 | 1 << 28 |

    The controls group appears in every profile, at N = 1 with blocks = 65536: constant-0, alternating (L=2), de Bruijn L = 32…2048 (in quick: 32 and 2048 only), and the balanced reference L = 65536.
  - Measured passes per cell: `max(ceil(64 × L / blocks), ceil(min_execs / (N × blocks)))`. The 64 is `T5_MIN_MEASURE_PERIODS`.
    - A cell whose training plus measured executions exceed the point budget is a skipped row: label as usual, result `{0}`, and the params `skipped=1` and `reason` code `1` (budget). The console and the report list skipped cells with the reason "over the point budget".
    - Under the C backend, an N > 1 cell is skipped with reason code `2`, "needs the assembly kernels".
  - Params per variant: `N`, `L`, `blocks`, `passes`, `exposure` (periods), `family` (index), `ones`, `distinct`, `short_period`, `data_bytes` (`N × blocks`), `skipped`, `reason`. The input is logged with `log_input(v, data, blocks*N, 1, ones)`.
  - Work per row: `{ N × blocks × passes, "branch" }`, the data-branch executions.
  - The only pair is de Bruijn L=32 against the balanced reference, at the profile's last exposure. Both have exactly 50% ones and the same blocks and passes. It gets `emit_pair_ratio` "Reference vs de Bruijn 32" and `print_pair_cost`.
  - `emit_t5_matrix(FILE *report, ...)`, for each group and exposure, prints two N × L matrices to the console and as Markdown tables: "Misses per data branch" (3 decimals) and "Cycles per data branch" (2 decimals), from representative trials. A cell shows "–" when its counter is missing and "skip" when the cell was skipped.
  - Then the notes, verbatim:
    - `Training: <E> complete periods per site before every trial; cumulative exposure per kernel is in the export (exposure_before).`
    - `Footprint: <bytes> data bytes per cell in each group (<list>); cache residency is not measured.`
    - `Misses include the block and pass loop branches (1 per N data branches, plus pass exits).`
    - `These rates describe this kernel's learnability on this machine; no knee here is a table capacity or history length.`
  - `T5_TITLE "Test 5 — Pattern Learnability Matrix"`. The description says that N static sites each read their own repeating L-bit word, and names the profile.
  - `check_export.py`:
    - `check_t5_params`: `work == N*blocks*passes`; `blocks % L == 0`; `cond_true == ones`; `data_bytes` is equal within each group; measured periods (`passes*blocks/L`) ≥ 64 for every unskipped cell; the de Bruijn controls have `ones == blocks/2`.
    - `check_exposure`: replays the Test 5 trials and their training in `seq` order, using the same `t5_train` arithmetic, and requires every `exposure_before` to match.
    - `check_t5_matrix`: every matrix cell equals the median trial's misses (or cycles) / work, at the shown precision. Each table's cells cover exactly its group's variants.
  - `smoke_test.sh`:
    - a `--profile quick -t 5` export with its report through the checker;
    - a corrupted matrix cell that must get its specific FAIL line;
    - `--same-results`/`--different-results` for Test 5 with and without `--seed`.
  - In `ci.yml`, the sonarqube grep switches from `Periods at` to `Misses per data branch`, and the partial-counter expectations are updated: `misses` prints the Test 5 and 6 summaries, `branches,cycles` prints neither. Small CI runs use `--profile quick` for Tests 5–6.

- [ ] **Step 1: Failing tests.** Write the checker functions and smoke cases above. In `perf_test.c`, the C backend must give skipped N > 1 rows with reason 2 (run `t5_skip_reason` under `-DBRANCH_BENCH_C_KERNELS`). A unit test for `t5_train` must show that `periods=8, L=16, blocks=96` runs exactly 128 executions per site.
- [ ] **Step 2: Run them.** Expected: FAIL. The old Test 5 has no params.
- [ ] **Step 3: Implement.** Keep `run_test5` small: setup, a cell loop, emit. Split helpers for SonarQube's cognitive-complexity limit.
- [ ] **Step 4: Run the full local check**, plus: compare Tests 1–4's disassembly with `main` (only addresses and padding may differ); `-n 99 --hard --profile research` must finish under ASan; the coverage recipe must reach ≥ 80%. Expected: `ALL-OK`.
- [ ] **Step 5: Commit.** "Test 5: bounded pattern matrix with fixed exposure, footprint groups and controls"

### Task 6: Documentation, migration note, example output

**Files:**
- Modify: `README.md`, `AGENTS.md`, `RESULTS.md` (a note only, no data changes).
- Create: `examples/README.md`, `examples/i5-8350U-standard.md`, `examples/i5-8350U-standard.jsonl`.

- [ ] **Step 1:** Rewrite the Test 5 and Test 6 sections of README.md and AGENTS.md to match Tasks 2–5. Also cover `--profile`, `--size`/`--reps` applying to Tests 1–4 only, schema 2 (`params`, `exposure_before`, `test` records), and the removed checks and fixtures.
- [ ] **Step 2: Migration note** in README.md ("Revision 4"), linked from RESULTS.md's top note:
  - In revisions ≤ 3 (schema 1, or no export), Test 6 was Correlation Distance (`correlate_distance`), and Test 5 was the de Bruijn sweep over `--size`.
  - From revision 4, Test 6 is Loop Exits (`loop-exits`, kernels `loop_exit*`) and Test 5 is the pattern matrix (`pattern-matrix`).
  - Old results keep their old test identity and are not comparable.
  - Correlation experiments return only as experimental Test 10.
- [ ] **Step 3: Example output.**
  - Run `./run.sh --hard -n 6 --cpu 2 -o examples/i5-8350U-standard.md --json examples/i5-8350U-standard.jsonl` on AC power.
  - Check it with `check_export.py ... --report ...`.
  - `examples/README.md` gives the exact command, the commit and the machine, and says that the example demonstrates the format rather than being a reference result.
- [ ] **Step 4:** Run the doc review (doc-authoring-skills:review-docs, model `sonnet`) on the changed docs. Fix its findings.
- [ ] **Step 5: Commit.** "Docs: Tests 5–6, profiles, schema 2, revision 4 migration; example report and export"

### Task 7: Pilot, freeze, hardware acceptance (needs the user's hardware)

- [ ] **Step 1: Pilot on the i5-8350U** (local, AC power, `--cpu` pinned). Run `--profile research -t 5 -t 6 -n 6`, repeated with `--seed 1` and `--seed 2`, and save the exports to the scratchpad. Look for:
  - exposure dependence: where 8 → 64 → 512 periods still lowers misses;
  - the run time per profile;
  - seed sensitivity of the matrix cells;
  - Test 6 structure near transitions.
- [ ] **Step 2: Pilot on the Raspberry Pi 4** (the user runs it). The same three runs, built natively with `./run.sh`, and the user sends the exports. Also confirm which perf path ran, per the AGENTS.md TODO.
- [ ] **Step 3: Freeze the standard profile.**
  - Pick the exposure: the smallest of 64/512 after which neither machine's matrix cells move by more than 0.01 misses per branch, or 512 when one still moves.
  - Pick the Test 6 counts: keep the dense counts near the observed transitions on both machines, within 20 rows.
  - Pick the measurement lengths: the default `-n 1` run time for Tests 5+6 should stay under 30 s on the Pi.
  - Write the values into the profile tables, remove "provisional", and record the pilot evidence and the reasons in README's "Profile choices" note.
- [ ] **Step 4: Unresolved limitations.** README gets a short list:
  - placement replication is deferred to Stage 4's layout tools;
  - cache residency for large groups is not measured;
  - loop-branch contamination in Test 5 is not separated;
  - the Pi's perf path, if still unconfirmed;
  - only the machines that were actually validated.
- [ ] **Step 5: Gate check** against plan.md §7 Stage 3, line by line. Regenerate the Task 6 examples if any frozen value changed, then commit: "Freeze the standard profile from the i5-8350U and Raspberry Pi 4 pilots".

## After merge

The user tags the release (signed tag on `main` after CI passes, as in AGENTS.md's release section).
