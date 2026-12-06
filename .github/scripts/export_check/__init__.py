"""branch_bench export checks; check_export.py is the command line.

Modules, in the order the checks run: structure (metadata, unique records,
grids, comparisons, trial streams), pairs (trials, rebuilt pair summaries,
inputs, Test 2's bias), test6 (loop parameters), layouts (Tests 7 and 8
re-emitted, Test 8's routes, revision 8's replication), test5 (cell
parameters, site statistics, exposure), report (the Markdown report, with
tables, curves and test5's matrices) and provenance (kernel counts, code
manifest, results across exports).  common and grids hold what they share.
"""
from .cli import check_export, main
from .common import Failure, load
from .curves import check_t7_curve, check_t8_curve, layout_ratio_lines
from .layouts import (Layout, check_layout_replication, check_t7_params, check_t8_params, t7_emit,
                      t8_route)
from .pairs import check_bias, check_pair_inputs, check_pairs, check_trials, rebuild_pair
from .provenance import check_code_manifest, check_kernel_counts, results
from .report import check_report
from .structure import check_structure
from .test5 import (check_exposure, check_site_stats, check_t5_matrix, check_t5_params,
                    reconstructed_stats)
from .test6 import check_loop_curve, check_loop_params

__all__ = [
    "Failure", "load", "main", "check_export", "check_structure", "check_trials", "check_pairs",
    "rebuild_pair", "check_pair_inputs", "check_bias", "check_loop_params", "check_loop_curve",
    "check_t7_params", "check_t8_params", "check_layout_replication", "check_t7_curve",
    "check_t8_curve", "layout_ratio_lines", "Layout", "t7_emit", "t8_route", "check_t5_params",
    "check_site_stats", "check_exposure", "check_t5_matrix", "reconstructed_stats",
    "check_report", "check_kernel_counts", "check_code_manifest", "results",
]
