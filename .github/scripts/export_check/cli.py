"""check_export.py's command line: the checks in order, and the result."""
import argparse

from .common import Failure, check, load, ok
from .layouts import check_layout_replication, check_t7_params, check_t8_params
from .pairs import check_bias, check_pair_inputs, check_pairs, check_trials
from .provenance import check_code_manifest, check_kernel_counts, results
from .report import check_report
from .structure import check_structure
from .test5 import check_exposure, check_site_stats, check_t5_params
from .test6 import check_loop_params

DESCRIPTION = "Checks a branch_bench --json export (schema 2) against its own trials."


def parse_args(argv=None):
    ap = argparse.ArgumentParser(description=DESCRIPTION)
    ap.add_argument("export")
    ap.add_argument("--report")
    ap.add_argument("--kernel-counts")
    ap.add_argument("--code-manifest")
    ap.add_argument("--binary")
    ap.add_argument("--same-results")
    ap.add_argument("--different-results")
    ap.add_argument("--test", type=int)
    return ap.parse_args(argv)


def check_export(records):
    """Every check of the export on its own; returns its variants."""
    variants = check_structure(records)
    check_trials(records)
    check_pairs(records)
    check_pair_inputs(records, variants)
    check_bias(variants)
    check_loop_params(variants)
    check_t7_params(records, variants)
    check_t8_params(records, variants)
    check_layout_replication(records, variants, 7)
    check_layout_replication(records, variants, 8)
    check_t5_params(variants)
    check_site_stats(records, variants)
    check_exposure(records, variants)
    return variants


def compare_results(args, records, other, same):
    """--same-results / --different-results: one test's trial results and
    input hashes equal (or differ from) another export's."""
    check(args.test is not None, "--same-results/--different-results need --test")
    mine, theirs = results(records, args.test), results(load(other), args.test)
    check(mine[0], f"no Test {args.test} trials in {args.export}")
    check(theirs[0], f"no Test {args.test} trials in {other}")
    check((mine == theirs) == same,
          f"Test {args.test} results {'differ' if same else 'are equal'}: {mine} vs {theirs}")
    ok(f"Test {args.test} results {'equal' if same else 'differ'}")


def run(args):
    check(bool(args.code_manifest) == bool(args.binary), '--code-manifest and --binary are required together')
    records = load(args.export)
    variants = check_export(records)
    if args.report:
        check_report(records, variants, args.report)
    if args.code_manifest:
        check_code_manifest(records, args.code_manifest, args.binary)
    if args.kernel_counts:
        check_kernel_counts(records, args.kernel_counts)
    for other, same in ((args.same_results, True), (args.different_results, False)):
        if other:
            compare_results(args, records, other, same)


def main(argv=None):
    try:
        run(parse_args(argv))
    except Failure as e:
        print(f"FAIL {e}")
        return 1
    return 0
