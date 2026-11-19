# Example output

`i5-8350U-standard.md` and `i5-8350U-standard.jsonl` are one run of all
six tests with the standard profile, kept to show the report and export
formats of benchmark revision 4 (schema 2). `i5-8350U-test7-standard.md`
and `i5-8350U-test7-standard.jsonl` are the revision 5 Test 7 pilot, and
`i5-8350U-test8-standard.{md,jsonl}` the revision 6 Test 8 pilot (both
standard profile). `ryzen-9600x-layouts-quick.{md,jsonl}` shows revision
8's replicated Tests 7 and 8 (quick profile, two replicas per layout,
`-n 5`, so the replica-dependence flag is set). They demonstrate the
formats; they are not reference results, and RESULTS.md stays the place
for results.

- Machine: Intel Core i5-8350U laptop on AC power, Fedora 44; the
  revision 8 example on a Ryzen 5 9600X under WSL2 (GCC 15.2.0).
- Commands:
  `./run.sh --hard -n 6 --cpu 2 -o examples/i5-8350U-standard.md --json examples/i5-8350U-standard.jsonl`
  (revision 4) and
  `BRANCH_BENCH_MANIFEST=run.code.json ./run.sh -t 7 -n 6 --cpu 3 -o t7.md --json t7.jsonl`
  (revision 5, GCC 16.2.1, `powersave` governor, load average about 1.6;
  the binary and manifest stay local), and the same with `-t 8` (revision 6,
  commit `0cdbef7`, load average about 2.1), and
  `BRANCH_BENCH_MANIFEST=r8.code.json ./run.sh -t 7 -t 8 --profile quick -n 5 --cpu 2 -o examples/ryzen-9600x-layouts-quick.md --json examples/ryzen-9600x-layouts-quick.jsonl`
  (revision 8, commit `8e8b701`, load average about 0.1).
- Commit: shown in the report's header (`Commit:`) and the export's
  `meta` record.

Check that each pair of files agrees:

```sh
python3 .github/scripts/check_export.py examples/i5-8350U-standard.jsonl \
    --report examples/i5-8350U-standard.md
python3 .github/scripts/check_export.py examples/i5-8350U-test7-standard.jsonl \
    --report examples/i5-8350U-test7-standard.md
python3 .github/scripts/check_export.py examples/i5-8350U-test8-standard.jsonl \
    --report examples/i5-8350U-test8-standard.md
python3 .github/scripts/check_export.py examples/ryzen-9600x-layouts-quick.jsonl \
    --report examples/ryzen-9600x-layouts-quick.md
```
