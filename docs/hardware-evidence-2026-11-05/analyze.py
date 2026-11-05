#!/usr/bin/env python3
"""Reproduce descriptive summaries from local revision-6 hardware-evidence archives.

Usage: python3 -I docs/hardware-evidence-2026-11-05/analyze.py ARCHIVE_DIR OUTPUT_DIR
Uses only the Python standard library. Reads every hardware-evidence-*.tar.gz in
ARCHIVE_DIR without extracting it or executing its binaries. Validate the source
exports/reports/manifests separately with check_export.py before interpretation.

Revision-6 archives are analyzed; an archive of another revision for the same
host (e.g. the 2026-11-01 revision-4 campaign) becomes that host's baseline:
Tests 1-6 rows are compared per kernel, with static kernel placement from the
archived code manifests and input identity from the input hashes.

Writes summary.json and test5.csv, test6.csv, test7.csv and test8.csv.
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
T7_KINDS = {0: "jump", 1: "taken", 2: "not-taken", 3: "fill"}
T8_ORDERS = {0: "sequential", 1: "permuted"}


def spread(values):
    values = list(values)
    return {"min": min(values), "median": med(values), "max": max(values)}


def load(archive):
    """One dict per export: meta, variants, trials and pairs by key, plus
    the static kernel placement from the run's code manifest."""
    runs = []
    with tarfile.open(archive) as bundle:
        members = [m for m in bundle.getmembers() if m.isfile()]
        exports = {
            m.name: [json.loads(line) for line in bundle.extractfile(m)]
            for m in members
            if m.name.endswith(".jsonl")
        }
        manifests = {
            m.name: json.load(bundle.extractfile(m))
            for m in members
            if m.name.endswith(".code.json")
        }
    for path, rows in sorted(exports.items()):
        manifest = manifests.get(path[: -len(".jsonl")] + ".code.json") or {}
        trials = collections.defaultdict(list)
        for t in rows:
            if t["type"] == "trial":
                trials[t["test"], t["variant"]].append(t)
        runs.append(
            {
                "path": path,
                "meta": rows[0],
                "variants": {
                    (v["test"], v["variant"]): v for v in rows if v["type"] == "variant"
                },
                "trials": trials,
                # The benchmark's representative: the lower-middle trial by time.
                "reps": {
                    k: sorted(v, key=lambda t: t["time_ms"])[(len(v) - 1) // 2]
                    for k, v in trials.items()
                },
                "pairs": [p for p in rows if p["type"] == "pair"],
                "placement": {
                    s["name"]: {"link_address": s["link_address"], "size": s["size"]}
                    for s in manifest.get("symbols", [])
                    if s.get("kernel")
                },
            }
        )
    return runs


def row_values(runs, profile, max_test=6):
    """Seed-median representative cycles and misses per work item of each
    Tests 1-6 row, keyed by test, kernel, label and parameters."""
    values = collections.defaultdict(list)
    for r in runs:
        if r["meta"]["profile"] != profile:
            continue
        for key, t in r["reps"].items():
            v = r["variants"][key]
            if key[0] > max_test:
                continue
            rk = (key[0], v["kernel"], v["label"].strip(), json.dumps(v["params"], sort_keys=True))
            values[rk].append(
                (t["counts"]["cycles"] / v["work"], t["counts"]["misses"] / v["work"])
            )
    return {
        k: (med(c for c, _ in vs), med(m for _, m in vs)) for k, vs in values.items()
    }


def compare(old, new):
    """Tests 1-6 rows of an earlier campaign against this one, per kernel.

    Input hashes of one shared seed are compared (inputs_seed is None when
    the campaigns share no seed). Rows pool every seed of a campaign, so
    seeded rows are compared like for like only when the seed sets match.
    Kernel moves come from the code manifests (link addresses, not runtime
    addresses)."""
    # Inputs follow the seed, so compare a standard run of a seed both
    # campaigns used (the smallest one); without one, report no comparison.
    standard = [
        {r["meta"]["seed"]: r for r in runs if r["meta"]["profile"] == "standard"}
        for runs in (old, new)
    ]
    shared = sorted(set(standard[0]) & set(standard[1]))
    hashes = [
        {
            (v["test"], v["label"].strip()): v["input_hash"]
            for v in by_seed[shared[0]]["variants"].values()
            if v["test"] <= 4
        }
        if shared
        else {}
        for by_seed in standard
    ]
    placement = {}
    po, pn = old[0]["placement"], new[0]["placement"]
    for name in sorted(set(po) & set(pn)):
        placement[name] = {
            "old_mod64": po[name]["link_address"] % 64,
            "new_mod64": pn[name]["link_address"] % 64,
            "old_mod4096": po[name]["link_address"] % 4096,
            "new_mod4096": pn[name]["link_address"] % 4096,
            "size_old": po[name]["size"],
            "size_new": pn[name]["size"],
        }
    kernels = {}
    for profile in ("standard", "research"):
        a, b = row_values(old, profile), row_values(new, profile)
        by_kernel = collections.defaultdict(list)
        for k in sorted(set(a) & set(b)):
            by_kernel[k[1]].append(
                {
                    "test": k[0],
                    "label": k[2],
                    "cycles_change": b[k][0] / a[k][0] - 1,
                    "misses_change": b[k][1] - a[k][1],
                }
            )
        for name, rows in sorted(by_kernel.items()):
            changes = [x["cycles_change"] for x in rows]
            worst = max(rows, key=lambda x: abs(x["cycles_change"]))
            kernels[f"{profile}/{name}"] = {
                "rows": len(rows),
                "cycles_change": spread(changes),
                "max_abs_misses_change": max(abs(x["misses_change"]) for x in rows),
                "largest": worst,
            }
    ratios = {}
    for runs, tag in ((old, "old"), (new, "new")):
        collected = collections.defaultdict(list)
        for r in runs:
            if r["meta"]["profile"] != "standard":
                continue
            for p in r["pairs"]:
                if p["test"] <= 4:
                    collected[f"test{p['test']}: {p['ratio_label']}"].append(p["slowdown"])
        for label, rs in collected.items():
            ratios.setdefault(label, {})[tag] = spread(rs)
    return {
        "old_revision": old[0]["meta"]["revision"],
        "old_commit": old[0]["meta"]["commit"],
        "old_compiler": old[0]["meta"]["compiler"],
        "new_compiler": new[0]["meta"]["compiler"],
        "old_os_kernel": old[0]["meta"]["kernel"],
        "new_os_kernel": new[0]["meta"]["kernel"],
        "inputs_seed": shared[0] if shared else None,
        "inputs_identical": sum(hashes[0][k] == hashes[1].get(k) for k in hashes[0]),
        "inputs_compared": len(hashes[0]),
        "line_offset_changed": sorted(
            k for k, v in placement.items() if v["old_mod64"] != v["new_mod64"]
        ),
        "placement": placement,
        "kernels": kernels,
        "standard_ratios": {k: v for k, v in sorted(ratios.items()) if len(v) == 2},
    }


def expected_branches(run, v):
    """Hot-loop branch totals; entry/exit and wrapper branches are excluded,
    except for generated layouts, whose totals include guard, routing,
    closure and return (but not layout_chain's indirect call)."""
    test, p, work = v["test"], v["params"] or {}, v["work"]
    if test in (1, 2) or (test == 4 and v["kernel"] == "sum_threshold"):
        return 2 * work + run["meta"]["reps"]
    if test == 3:
        return 3 * work
    if test == 5:
        return work + p["blocks"] * p["passes"] + p["passes"]
    if test == 6:
        return p["iters"] + p["loops"]
    if test in (7, 8) and not p.get("skipped"):
        return p["generated_branches"]
    return None


def health(runs):
    trials = [t for r in runs for ts in r["trials"].values() for t in ts]
    return {
        "status": dict(collections.Counter(t["perf_status"] for t in trials)),
        "min_running_fraction": min(t["running_ns"] / t["enabled_ns"] for t in trials),
        "results_ok": all(r["meta"]["results_ok"] for r in runs),
        "revisions": sorted({r["meta"]["revision"] for r in runs}),
        "profile_revisions": sorted({r["meta"]["profile_revision"] for r in runs}),
        "commits": sorted({r["meta"]["commit"] for r in runs}),
        "binary_hashes": sorted({r["meta"]["binary_sha256"] for r in runs}),
        "affinity": sorted({json.dumps(r["meta"]["affinity"]) for r in runs}),
        "counters": sorted(
            {
                f"{c['name']}:{c['semantics']}:{c['type']}:{c['config']}"
                for r in runs
                for c in r["meta"]["counters"]
                if c["open"]
            }
        ),
        "skipped_variants": sum(
            1
            for r in runs
            for v in r["variants"].values()
            if (v["params"] or {}).get("skipped")
        ),
    }


def timing_and_counts(runs):
    durations = collections.defaultdict(list)
    ranges = collections.defaultdict(list)
    errors = collections.defaultdict(list)
    for r in runs:
        profile = r["meta"]["profile"]
        for key, trials in r["trials"].items():
            v = r["variants"][key]
            name = f"{profile}/test{key[0]}"
            times = [x["time_ms"] for x in trials]
            durations[name].extend(times)
            ranges[name].append((max(times) - min(times)) / med(times))
            expected = expected_branches(r, v)
            if expected:
                errors[f"test{key[0]}"].extend(
                    (x["counts"]["branches"] - expected) / expected for x in trials
                )
    return (
        {k: spread(v) for k, v in sorted(durations.items())},
        {k: {"median": med(v), "max": max(v)} for k, v in sorted(ranges.items())},
        {k: spread(v) for k, v in sorted(errors.items())},
    )


def test5(runs):
    research = [r for r in runs if r["meta"]["profile"] == "research"]
    seeds = sorted(r["meta"]["seed"] for r in research)
    cells = collections.defaultdict(dict)
    sensitivity = collections.defaultdict(dict)
    controls = collections.defaultdict(list)
    first_last = []
    for r in research:
        for key, trials in r["trials"].items():
            v = r["variants"][key]
            if key[0] != 5:
                continue
            p, work = v["params"], v["work"]
            if p["family"] != 0:
                controls[v["label"]].append(r["reps"][key]["counts"]["misses"] / work)
                continue
            ck = (p["group"], p["N"], p["L"])
            cells[ck][r["meta"]["seed"], p["exposure"]] = (
                r["reps"][key]["counts"]["misses"] / work
            )
            sensitivity[ck][r["meta"]["seed"], p["exposure"]] = med(
                t["counts"]["misses"] / work for t in trials
            )
            first_last.append(
                (trials[-1]["counts"]["misses"] - trials[0]["counts"]["misses"]) / work
            )
    effects = []
    for ck, values in sorted(cells.items()):
        effect = {"group": ck[0], "N": ck[1], "L": ck[2]}
        for e in (8, 64, 512):
            vals = [values[s, e] for s in seeds]
            effect[str(e)] = dict(spread(vals), seed_range=max(vals) - min(vals))
        for a, b in ((8, 64), (64, 512), (8, 512)):
            effect[f"delta_{a}_{b}"] = spread(values[s, b] - values[s, a] for s in seeds)
        effects.append(effect)
    summary = {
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
        "median_misses_changed_64_512_over_001": sum(
            abs(med(v[s, 512] - v[s, 64] for s in seeds)) > 0.01
            for v in sensitivity.values()
        ),
        "first_last_trial_change_over_001": sum(abs(d) > 0.01 for d in first_last),
        "first_last_trial_groups": len(first_last),
    }
    return effects, summary, {k: spread(v) for k, v in controls.items()}


def test6(runs):
    loops = collections.defaultdict(list)
    for r in runs:
        if r["meta"]["profile"] != "research":
            continue
        for key, t in r["reps"].items():
            if key[0] != 6:
                continue
            p = r["variants"][key]["params"]
            loops[p["body"], p["C"]].append(
                (t["counts"]["misses"] / p["loops"], t["counts"]["cycles"] / p["iters"])
            )
    return [
        {
            "body": b,
            "C": c,
            "miss_min": min(m for m, _ in vals),
            "miss_median": med(m for m, _ in vals),
            "miss_max": max(m for m, _ in vals),
            "cycles_median": med(cy for _, cy in vals),
        }
        for (b, c), vals in sorted(loops.items())
    ]


def pair_ratios(runs, test):
    """Pair time ratios (b over a) by profile and ratio label, across runs."""
    ratios = collections.defaultdict(list)
    for r in runs:
        for p in r["pairs"]:
            if p["test"] == test:
                ratios[r["meta"]["profile"], p["ratio_label"]].append(p["slowdown"])
    return ratios


def layout_rows(runs, test):
    """Representative cycles and misses per executed site/jump of Tests 7-8.

    Test 7 has no seeded input: its three runs per profile are repeat
    observations. Test 8's permuted routes follow the seed."""
    ratios = pair_ratios(runs, test)
    rows = collections.defaultdict(list)
    for r in runs:
        profile = r["meta"]["profile"]
        for key, t in r["reps"].items():
            if key[0] != test:
                continue
            v = r["variants"][key]
            p = v["params"]
            if test == 7:
                rk = (profile, T7_KINDS[p["kind"]], p["N"], p["spacing"], p["placement"])
                extra = {"code_bytes": p["code_bytes"], "cross32_sites": p["cross32_sites"]}
            else:
                rk = (profile, T8_ORDERS[p["order"]], p["N"], p["spacing"], 0)
                extra = {"code_bytes": p["code_bytes"], "page_changes_4k": p["page_changes_4k"]}
            rows[rk].append(
                dict(
                    extra,
                    cycles=t["counts"]["cycles"] / v["work"],
                    misses=t["counts"]["misses"] / v["work"],
                )
            )
    out = []
    for (profile, kind, n, s, pl), vals in sorted(rows.items()):
        if test == 7:
            label = (
                f"N={n} S={s} P={pl}: taken vs jump"
                if kind in ("jump", "taken")
                else f"N={n} S={s} P={pl}: not-taken vs fill"
            )
        else:
            label = f"N={n} S={s} P=0: permuted vs sequential"
        rs = ratios[profile, label]
        out.append(
            {
                "profile": profile,
                "kind" if test == 7 else "order": kind,
                "N": n,
                "S": s,
                "P": pl,
                "code_bytes": vals[0]["code_bytes"],
                ("cross32_sites" if test == 7 else "page_changes_4k_median"): (
                    vals[0]["cross32_sites"]
                    if test == 7
                    else med(x["page_changes_4k"] for x in vals)
                ),
                "cycles_min": min(x["cycles"] for x in vals),
                "cycles_median": med(x["cycles"] for x in vals),
                "cycles_max": max(x["cycles"] for x in vals),
                "misses_median": med(x["misses"] for x in vals),
                "misses_max": max(x["misses"] for x in vals),
                "pair_ratio_min": min(rs),
                "pair_ratio_median": med(rs),
                "pair_ratio_max": max(rs),
            }
        )
    return out


def standard_ratios(runs):
    """Tests 1-4 pair ratios and effective costs across the standard runs."""
    out = collections.defaultdict(lambda: {"ratios": [], "costs": [], "status": []})
    for r in runs:
        if r["meta"]["profile"] != "standard":
            continue
        for p in r["pairs"]:
            if p["test"] > 6:
                continue
            o = out[f"test{p['test']}: {p['ratio_label']}"]
            o["ratios"].append(p["slowdown"])
            o["status"].append(p["cost_status"])
            if p["effective_cost"] is not None:
                o["costs"].append(p["effective_cost"])
    return {
        k: {
            "ratio": spread(v["ratios"]),
            "cost": spread(v["costs"]) if v["costs"] else None,
            "cost_status": sorted(set(v["status"])),
        }
        for k, v in sorted(out.items())
    }


def layout_stability(runs):
    """Rows of Tests 7-8 without seeded input (Test 8 sequential) whose
    representative cycles differ by more than 25% between runs of one profile,
    and how many of those are stable (< 10% trial range) within every run."""
    data = collections.defaultdict(list)
    for r in runs:
        for key, trials in r["trials"].items():
            v = r["variants"][key]
            if key[0] not in (6, 7, 8) or (key[0] == 8 and v["params"]["order"] == 1):
                continue
            cycles = sorted(t["counts"]["cycles"] for t in trials)
            data[r["meta"]["profile"], key[0], v["label"].strip()].append(
                {
                    "seed": r["meta"]["seed"],
                    "cycles": r["reps"][key]["counts"]["cycles"] / v["work"],
                    "trial_range": cycles[-1] / cycles[0] - 1,
                    "entry": (v["params"] or {}).get("entry"),
                }
            )
    out = {}
    for test in (6, 7, 8):
        keys = [k for k in data if k[1] == test]
        varied = [
            k
            for k in keys
            if max(x["cycles"] for x in data[k]) / min(x["cycles"] for x in data[k]) > 1.25
        ]
        persistent = [k for k in varied if all(x["trial_range"] < 0.10 for x in data[k])]
        out[f"test{test}"] = {
            "rows": len(keys),
            "cross_run_over_25pct": len(varied),
            "persistent_within_runs": len(persistent),
            "persistent": [
                {
                    "profile": k[0],
                    "label": k[2],
                    "max_over_min": max(x["cycles"] for x in data[k])
                    / min(x["cycles"] for x in data[k]),
                    "runs": data[k],
                }
                for k in sorted(
                    persistent,
                    key=lambda k: max(x["cycles"] for x in data[k])
                    / min(x["cycles"] for x in data[k]),
                    reverse=True,
                )
            ],
        }
    return out


out = {}
csv_rows = collections.defaultdict(list)
campaigns = collections.defaultdict(dict)
for archive in sorted(root.glob("hardware-evidence-*.tar.gz")):
    runs = load(archive)
    revisions = {r["meta"]["revision"] for r in runs}
    if len(revisions) != 1:
        raise SystemExit(f"{archive.name}: mixed revisions {sorted(revisions)}")
    campaigns[archive.name.split("-")[2]][revisions.pop()] = (archive, runs)
for host, by_revision in sorted(campaigns.items()):
    if 6 not in by_revision:
        continue
    archive, runs = by_revision[6]
    durations, time_ranges, branch_errors = timing_and_counts(runs)
    t5_cells, t5_summary, t5_controls = test5(runs)
    t6 = test6(runs)
    t7 = layout_rows(runs, 7)
    t8 = layout_rows(runs, 8)
    out[host] = {
        "archive": archive.name,
        "archive_sha256": hashlib.sha256(archive.read_bytes()).hexdigest(),
        "meta": runs[0]["meta"],
        "runs": len(runs),
        "trials": sum(sum(map(len, r["trials"].values())) for r in runs),
        "health": health(runs),
        "effective_user_cycle_ghz": spread(
            r["meta"]["effective_user_cycle_ghz"] for r in runs
        ),
        "durations_ms": durations,
        "time_range_fraction": time_ranges,
        "branch_relative_error": branch_errors,
        "standard_pairs": standard_ratios(runs),
        "t5_summary": t5_summary,
        "t5_controls": t5_controls,
        "t5_cells": t5_cells,
        "t6": t6,
        "t7": t7,
        "t8": t8,
        "layout_stability": layout_stability(runs),
        "baseline": {
            str(rev): dict(archive=a.name, **compare(old, runs))
            for rev, (a, old) in sorted(by_revision.items())
            if rev != 6
        },
    }
    for cell in t5_cells:
        for exposure in (8, 64, 512):
            v, d = cell[str(exposure)], cell["delta_64_512"]
            csv_rows["test5"].append(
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
                    "paired_delta_64_512_min": d["min"],
                    "paired_delta_64_512_median": d["median"],
                    "paired_delta_64_512_max": d["max"],
                }
            )
    csv_rows["test6"].extend(dict(host=host, **row) for row in t6)
    csv_rows["test7"].extend(dict(host=host, **row) for row in t7)
    csv_rows["test8"].extend(dict(host=host, **row) for row in t8)
if not out:
    raise SystemExit("No hardware-evidence archives found")
(destination / "summary.json").write_text(json.dumps(out, indent=2) + "\n")
for name, rows in csv_rows.items():
    with (destination / f"{name}.csv").open("w", newline="") as f:
        writer = csv.DictWriter(f, list(rows[0]), lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)
print(
    f"Analyzed {len(out)} machines, {sum(s['runs'] for s in out.values())} runs, "
    f"{sum(s['trials'] for s in out.values())} trials"
    f" ({sum(len(s['baseline']) for s in out.values())} baseline comparisons);"
    f" outputs in {destination}"
)
