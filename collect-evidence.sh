#!/usr/bin/env bash
# Collects one machine's hardware evidence: for each seed, all eight tests
# with the standard profile and Tests 5-8 with the research profile, six
# trials, pinned to one CPU. Every run keeps its report, export, code
# manifest, binary copy, stdout/stderr and check_export.py output; the
# kernel and JCC checks run on the binaries, and the environment is recorded.
# The result is hardware-evidence-<host>-<time>/ and a .tar.gz of it with a
# .sha256 file; keep them local (.gitignore excludes them).
#
# Usage: ./collect-evidence.sh
# Environment overrides:
#   BENCH_CPU=N     CPU to pin to (default: the lowest allowed CPU). Choose
#                   a performance core on hybrid machines.
#   SEEDS="a b c"   seeds (default: 0xdeadbeefcafe1234 1 2)
#   TRIALS=N        trials per comparison (default: 6)
#   PROFILES="standard research"   profiles to run (default: both)
# Needs gcc, python3, git and binutils (objdump, nm, readelf).

set -euo pipefail
cd "$(dirname "$0")"

seeds=${SEEDS:-"0xdeadbeefcafe1234 1 2"}
trials=${TRIALS:-6}
profiles=${PROFILES:-"standard research"}
arch=$(uname -m)

for profile in $profiles; do
    case $profile in
        standard|research) ;;
        *) echo "unknown profile: $profile (use standard and/or research)" >&2; exit 1 ;;
    esac
done
for tool in gcc python3 git objdump nm readelf; do
    command -v "$tool" >/dev/null || { echo "missing required tool: $tool" >&2; exit 1; }
done

cpu=${BENCH_CPU:-$(python3 -c 'import os; print(min(os.sched_getaffinity(0)))')}
# branch_bench continues unpinned when it cannot pin, so reject a CPU outside
# this process's affinity mask (offline or disallowed) before any run.
if ! python3 -c 'import os, sys
c = sys.argv[1]
sys.exit(0 if c.isdigit() and int(c) in os.sched_getaffinity(0) else 1)' "$cpu"; then
    echo "BENCH_CPU=$cpu is not in the allowed CPU set:" \
         "$(python3 -c 'import os; print(sorted(os.sched_getaffinity(0)))')" >&2
    exit 1
fi

paranoid=$(cat /proc/sys/kernel/perf_event_paranoid 2>/dev/null || echo unknown)
if [ "$paranoid" = unknown ] || [ "$paranoid" -gt 2 ]; then
    echo "warning: perf_event_paranoid is $paranoid; counters need <= 2" \
         "(sudo sysctl kernel.perf_event_paranoid=2). Continuing with wall time only." >&2
fi
if [ -n "$(git status --porcelain --untracked-files=no 2>/dev/null)" ]; then
    echo "warning: the working tree has uncommitted changes; the binaries will" \
         "record a -dirty commit." >&2
fi

out="hardware-evidence-$(hostname)-$(date +%Y%m%d-%H%M%S)"
mkdir -p "$out"

# Environment details the exports do not record.
{
    echo "## date";      date -Iseconds
    echo "## uname";     uname -a
    echo "## commit";    git describe --always --dirty 2>/dev/null || echo unknown
    echo "## settings";  echo "cpu=$cpu seeds=$seeds trials=$trials profiles=$profiles"
    echo "## perf_event_paranoid"; echo "$paranoid"
    echo "## gcc";       gcc --version | head -1
    echo "## lscpu";     lscpu 2>/dev/null || echo unavailable
    echo "## smt";       cat /sys/devices/system/cpu/smt/active 2>/dev/null || echo unavailable
    echo "## governors"; cat /sys/devices/system/cpu/cpu*/cpufreq/scaling_governor 2>/dev/null | sort | uniq -c || true
    echo "## boost";     cat /sys/devices/system/cpu/cpufreq/boost 2>/dev/null || echo unavailable
    echo "## power supply"
    for ps in /sys/class/power_supply/*; do
        [ -e "$ps" ] || continue
        echo "$(basename "$ps"): type=$(cat "$ps/type" 2>/dev/null) online=$(cat "$ps/online" 2>/dev/null) status=$(cat "$ps/status" 2>/dev/null)"
    done
    echo "## virtualization"; systemd-detect-virt 2>/dev/null || echo "none or unknown"
} >"$out/environment.txt" 2>&1

failed=0

run() {  # name, benchmark arguments...
    local base="$out/$1"; shift
    echo "$(date +%H:%M:%S) $(basename "$base") ..."
    { echo "## before"; cat /proc/loadavg; } >"$base.load.txt"
    if ! BRANCH_BENCH_MANIFEST="$base.code.json" \
        ./run.sh "$@" -n "$trials" --cpu "$cpu" \
        -o "$base.md" --json "$base.jsonl" \
        >"$base.stdout.txt" 2>"$base.stderr.txt"; then
        echo "FAILED: $base (see $base.stderr.txt)" >&2
        failed=1
        return
    fi
    { echo "## after"; cat /proc/loadavg; } >>"$base.load.txt"
    cp ./branch_bench "$base.binary"
    if python3 .github/scripts/check_export.py "$base.jsonl" \
        --report "$base.md" --code-manifest "$base.code.json" \
        --binary "$base.binary" >"$base.check.txt" 2>&1; then
        echo "  checks passed"
    else
        echo "FAILED: check_export.py on $base (see $base.check.txt)" >&2
        failed=1
    fi
    # check_export.py does not check affinity; the run must have been pinned.
    if ! python3 -c 'import json, sys
with open(sys.argv[1]) as f:
    a = json.loads(f.readline()).get("affinity") or {}
ok = a.get("status") == "pinned" and a.get("requested") == int(sys.argv[2])
print("affinity:", a)
sys.exit(0 if ok else 1)' "$base.jsonl" "$cpu" >>"$base.check.txt" 2>&1; then
        echo "FAILED: $base did not run pinned to CPU $cpu (see $base.check.txt)" >&2
        failed=1
    fi
}

for seed in $seeds; do
    for profile in $profiles; do
        case $profile in
            standard) run "standard-seed-$seed" --hard --profile standard --seed "$seed" ;;
            research) run "research-seed-$seed" -t 5 -t 6 -t 7 -t 8 --profile research --seed "$seed" ;;
        esac
    done
done

# Static checks on every distinct binary (run.sh rebuilds before each run).
# Failed runs copy no binary; with none at all, the archive is still written.
shopt -s nullglob
binaries=("$out"/*.binary)
shopt -u nullglob
if [ ${#binaries[@]} -eq 0 ]; then
    echo "FAILED: no run produced a binary" >&2
    failed=1
    distinct=()
else
    sha256sum "${binaries[@]}" >"$out/binaries.sha256"
    mapfile -t distinct < <(sort -u -k1,1 "$out/binaries.sha256" | awk '{print $2}')
fi
for bin in "${distinct[@]}"; do
    name=$(basename "$bin" .binary)
    case $arch in
        x86_64|aarch64)
            if .github/scripts/check_kernels.sh "$bin" >"$out/$name.check_kernels.txt" 2>&1; then
                echo "check_kernels.sh passed ($name)"
            else
                echo "FAILED: check_kernels.sh on $name" >&2; failed=1
            fi ;;
        *) echo "check_kernels.sh skipped: $arch is not supported" ;;
    esac
    if [ "$arch" = x86_64 ]; then
        if .github/scripts/check_jcc.sh "$bin" >"$out/$name.check_jcc.txt" 2>&1 \
            && [ ! -s "$out/$name.check_jcc.txt" ]; then
            echo "check_jcc.sh passed ($name)"
        else
            echo "FAILED: check_jcc.sh on $name lists hits or failed" >&2; failed=1
        fi
    fi
done

tar -czf "$out.tar.gz" "$out"
sha256sum "$out.tar.gz" >"$out.tar.gz.sha256"
cat "$out.tar.gz.sha256"
if [ "$failed" -ne 0 ]; then
    echo "Some runs or checks FAILED; the archive keeps their output." >&2
    exit 1
fi
echo "All runs and checks passed: $out.tar.gz"
