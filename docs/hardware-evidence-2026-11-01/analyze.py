#!/usr/bin/env python3
"""Reproduce descriptive summaries from local hardware-evidence archives.

Usage: python3 docs/hardware-evidence-2026-11-01/analyze.py ARCHIVE_DIR OUTPUT_DIR
Uses only the Python standard library. Archives
are read without extraction or executing their binaries. Validate the source
exports/reports/manifests separately with check_export.py before interpretation.
"""

import collections
import csv
import hashlib
import json
import statistics
import sys
import tarfile
from pathlib import Path

if len(sys.argv) != 3:
    raise SystemExit(__doc__)
root = Path(sys.argv[1])
destination = Path(sys.argv[2])
destination.mkdir(parents=True, exist_ok=True)
med = statistics.median
out = {}
for archive in sorted(root.glob("hardware-evidence-*.tar.gz")):
    host = archive.name.split("-")[2]
    runs = []
    with tarfile.open(archive) as bundle:
        exports = {
            member.name: [json.loads(line) for line in bundle.extractfile(member)]
            for member in bundle.getmembers()
            if member.isfile() and member.name.endswith(".jsonl")
        }
    for path, rows in sorted(exports.items()):
        m = rows[0]
        vs = {(v["test"], v["variant"]): v for v in rows if v["type"] == "variant"}
        ts = collections.defaultdict(list)
        for t in rows:
            if t["type"] == "trial":
                ts[t["test"], t["variant"]].append(t)
        reps = {
            k: sorted(v, key=lambda t: t["time_ms"])[(len(v) - 1) // 2]
            for k, v in ts.items()
        }
        runs.append(
            {
                "path": path,
                "meta": m,
                "variants": vs,
                "trials": ts,
                "reps": reps,
                "rows": rows,
            }
        )
    stats = {
        "archive": archive.name,
        "archive_sha256": hashlib.sha256(archive.read_bytes()).hexdigest(),
        "meta": runs[0]["meta"],
        "runs": len(runs),
        "trials": sum(sum(map(len, r["trials"].values())) for r in runs),
    }
    stats["health"] = {
        "status": dict(
            collections.Counter(
                t["perf_status"]
                for r in runs
                for ts in r["trials"].values()
                for t in ts
            )
        ),
        "min_running_fraction": min(
            t["running_ns"] / t["enabled_ns"]
            for r in runs
            for ts in r["trials"].values()
            for t in ts
        ),
        "results_ok": all(r["meta"]["results_ok"] for r in runs),
        "commits": sorted({r["meta"]["commit"] for r in runs}),
        "binary_hashes": sorted({r["meta"]["binary_sha256"] for r in runs}),
    }
    research = [r for r in runs if r["meta"]["profile"] == "research"]
    cells = collections.defaultdict(dict)
    exposures = collections.defaultdict(list)
    loops = collections.defaultdict(list)
    errors = collections.defaultdict(list)
    controls = collections.defaultdict(list)
    durations = collections.defaultdict(list)
    spread = collections.defaultdict(list)
    for r in runs:
        for key, v in r["variants"].items():
            if key not in r["reps"]:
                continue
            t = r["reps"][key]
            p = v["params"] or {}
            work = v["work"]
            test = key[0]
            trials = r["trials"][key]
            durations[r["meta"]["profile"]].extend(x["time_ms"] for x in trials)
            spread[r["meta"]["profile"]].append(
                (max(x["time_ms"] for x in trials) - min(x["time_ms"] for x in trials))
                / med(x["time_ms"] for x in trials)
            )
            # Hot loop counts, excluding entry/exit and measurement wrapper branches.
            expected = None
            if test in (1, 2) or (test == 4 and v["kernel"] == "sum_threshold"):
                expected = 2 * work + r["meta"]["reps"]
            elif test == 3:
                expected = 3 * work
            elif test == 5:
                expected = work + p["blocks"] * p["passes"] + p["passes"]
            elif test == 6:
                expected = p["iters"] + p["loops"]
            if expected:
                errors[str(test)].extend(
                    (x["counts"]["branches"] - expected) / expected for x in trials
                )
            if r["meta"]["profile"] == "research" and test == 5:
                if p["family"] == 0:
                    ck = (p["group"], p["N"], p["L"])
                    cells[ck][r["meta"]["seed"], p["exposure"]] = (
                        t["counts"]["misses"] / work
                    )
                    exposures[p["exposure"]].append(t["counts"]["misses"] / work)
                else:
                    controls[v["label"]].append(t["counts"]["misses"] / work)
            if r["meta"]["profile"] == "research" and test == 6:
                loops[p["body"], p["C"]].append(
                    {
                        "misses": t["counts"]["misses"] / p["loops"],
                        "cycles": t["counts"]["cycles"] / p["iters"],
                        "ms": t["time_ms"],
                    }
                )
    stats["durations_ms"] = {
        k: {"min": min(v), "median": med(v), "max": max(v)}
        for k, v in durations.items()
    }
    stats["time_range_fraction"] = {
        k: {"median": med(v), "max": max(v)} for k, v in spread.items()
    }
    stats["branch_relative_error"] = {
        k: {"min": min(v), "median": med(v), "max": max(v)} for k, v in errors.items()
    }
    seeds = sorted(r["meta"]["seed"] for r in research)
    effects = []
    sensitivity = collections.defaultdict(dict)
    first_last = []
    for r in research:
        for key, trials in r["trials"].items():
            v = r["variants"][key]
            p = v["params"] or {}
            if key[0] != 5 or p["family"] != 0:
                continue
            ck = (p["group"], p["N"], p["L"])
            sensitivity[ck][r["meta"]["seed"], p["exposure"]] = med(
                t["counts"]["misses"] / v["work"] for t in trials
            )
            first_last.append(
                (trials[-1]["counts"]["misses"] - trials[0]["counts"]["misses"])
                / v["work"]
            )
    for ck, values in sorted(cells.items()):
        effect = {"group": ck[0], "N": ck[1], "L": ck[2]}
        for e in (8, 64, 512):
            vals = [values[s, e] for s in seeds]
            effect[str(e)] = {
                "median": med(vals),
                "min": min(vals),
                "max": max(vals),
                "seed_range": max(vals) - min(vals),
            }
        for a, b in ((8, 64), (64, 512), (8, 512)):
            ds = [values[s, b] - values[s, a] for s in seeds]
            effect[f"delta_{a}_{b}"] = {
                "median": med(ds),
                "min": min(ds),
                "max": max(ds),
            }
        effects.append(effect)
    stats["t5_cells"] = effects
    stats["t5_summary"] = {
        "cells": len(effects),
        "changed_64_512_over_001": sum(
            abs(e["delta_64_512"]["median"]) > 0.01 for e in effects
        ),
        "decreased_all_seeds_64_512_over_001": sum(
            e["delta_64_512"]["max"] < -0.01 for e in effects
        ),
        "increased_all_seeds_64_512_over_001": sum(
            e["delta_64_512"]["min"] > 0.01 for e in effects
        ),
        "seed_range_512_median": med(e["512"]["seed_range"] for e in effects),
        "seed_range_512_max": max(e["512"]["seed_range"] for e in effects),
        "largest_changes": sorted(
            effects, key=lambda e: abs(e["delta_64_512"]["median"]), reverse=True
        )[:5],
    }
    stats["t5_summary"]["median_misses_changed_64_512_over_001"] = sum(
        abs(med(v[s, 512] - v[s, 64] for s in seeds)) > 0.01
        for v in sensitivity.values()
    )
    stats["t5_summary"]["first_last_trial_change_over_001"] = sum(
        abs(d) > 0.01 for d in first_last
    )
    stats["t5_summary"]["first_last_trial_groups"] = len(first_last)
    stats["t5_summary"]["first_last_trial_delta_min"] = min(first_last)
    stats["t5_summary"]["first_last_trial_delta_max"] = max(first_last)
    stats["t5_controls"] = {
        k: {"min": min(v), "median": med(v), "max": max(v)} for k, v in controls.items()
    }
    stats["t6"] = [
        {
            "body": b,
            "C": c,
            "miss_min": min(v["misses"] for v in vals),
            "miss_median": med(v["misses"] for v in vals),
            "miss_max": max(v["misses"] for v in vals),
            "cycles_median": med(v["cycles"] for v in vals),
        }
        for (b, c), vals in sorted(loops.items())
    ]
    stats["standard_pairs"] = [
        dict(seed=r["meta"]["seed"], **p)
        for r in runs
        if r["meta"]["profile"] == "standard"
        for p in r["rows"]
        if p["type"] == "pair" and p.get("cost_shown")
    ]
    out[host] = stats
if not out:
    raise SystemExit("No hardware-evidence archives found")
(destination / "summary.json").write_text(json.dumps(out, indent=2) + "\n")
with (destination / "test5.csv").open("w", newline="") as f:
    fields = [
        "host",
        "group",
        "N",
        "L",
        "exposure",
        "miss_min",
        "miss_median",
        "miss_max",
        "seed_range",
        "paired_delta_64_512_min",
        "paired_delta_64_512_median",
        "paired_delta_64_512_max",
    ]
    writer = csv.DictWriter(f, fields, lineterminator="\n")
    writer.writeheader()
    for host, stats in out.items():
        for cell in stats["t5_cells"]:
            for exposure in (8, 64, 512):
                v = cell[str(exposure)]
                delta = cell["delta_64_512"]
                writer.writerow(
                    {
                        "host": host,
                        "group": cell["group"],
                        "N": cell["N"],
                        "L": cell["L"],
                        "exposure": exposure,
                        "miss_min": v["min"],
                        "miss_median": v["median"],
                        "miss_max": v["max"],
                        "seed_range": v["seed_range"],
                        "paired_delta_64_512_min": delta["min"],
                        "paired_delta_64_512_median": delta["median"],
                        "paired_delta_64_512_max": delta["max"],
                    }
                )
with (destination / "test6.csv").open("w", newline="") as f:
    writer = csv.DictWriter(
        f,
        ["host", "body", "C", "miss_min", "miss_median", "miss_max", "cycles_median"],
        lineterminator="\n",
    )
    writer.writeheader()
    for host, stats in out.items():
        writer.writerows(dict(host=host, **row) for row in stats["t6"])
print(
    f"Analyzed {len(out)} machines, {sum(s['runs'] for s in out.values())} runs, "
    f"{sum(s['trials'] for s in out.values())} trials; outputs in {destination}"
)
