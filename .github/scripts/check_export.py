#!/usr/bin/env python3
"""Checks a branch_bench --json export (schema 2) against its own trials.

Rebuilds every pair summary from the trial records, independently of the
C code, and compares it with the pair records, and checks each trial's
scaled counts against its raw counts and scheduling times.  With --report,
also checks that the Markdown report shows the same medians, ranges,
counter columns, Miss %, misses per item, ratios, effective-cost lines
(resolved and inconclusive), Tests 1 and 4's condition-count line and
Test 5's matrices, Test 6's loop-exit curve and the curve tables of Tests
7 and 8.
Every selected test must have a test record with its id, every Test 6 row
its loop parameters and every Test 5 row its cell parameters, one
footprint per N in a group, and exposure records that match a replay of
its training.  Every Test 7 and 8 layout is emitted again here,
independently of the C emitter (Test 8's routes rebuilt from the seed),
and must match its recorded hash or input, size, boundary counts or route
statistics, and branch totals.  Revision 4 exports (Tests 1-6), revision 5
exports (also Test 7), revision 6 exports (also Test 8), revision 7
exports (fixed kernel loop alignment, same records) and revision 8 exports
(Tests 7-8 replicated: every layout mapped R times, one row per geometry
and replica) are accepted.  For revision 8 it also checks that a
geometry's replicas share their bytes and page offsets at distinct
addresses, that mappings were made replica-major and pairs measured
replica by replica in alternating direction, and the ratio lines and
curve tables' replica summaries (median, range, spread and the
replica-dependence flag from the meta thresholds).

Input records: every measured row of Tests 1-5 and 8 must have one.  Both rows of
a pair must have equal work and, where recorded, equal item and
condition-true counts; a pair that compares two kernels must see the same
input hash, and a pair that compares two orders of one kernel different
ones (except Test 3's single-target pair and inputs below 1024 items).  Test 2 must have all 17 rows
with their fixed labels and exact bias.  These counts are what the C code recorded, so they
catch a broken export or wiring, not a wrong buffer; the C code checks the
buffers themselves.  The run must not have flagged a result mismatch
(meta results_ok).

Every check must have something to compare: an empty export or report
fails.  Standard library only.  The schema, revision and the constants
in export_check/common.py must change together with branch_bench.c
(JSON_SCHEMA, BENCH_REVISION, COST_MIN_MISSES_PER_PAIR, T2_LABELS), and the
profile grids in export_check/grids.py with its profiles.

Usage: check_export.py EXPORT [--report REPORT.md] [--kernel-counts FILE]
                       [--code-manifest MANIFEST --binary BINARY]
                       [--same-results OTHER --test N]
                       [--different-results OTHER --test N]

Prints "ok   <check>" lines and exits 0, or "FAIL <reason>" and exits 1.

The checks live in the export_check package next to this file (its
__init__ lists the modules); this file is the command line and keeps the
package's public names importable as check_export.<name>.
"""

import os
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

from export_check import *  # noqa: E402,F401,F403  (check_export.<name> for the tests)
from export_check import main  # noqa: E402

if __name__ == "__main__":
    sys.exit(main())
