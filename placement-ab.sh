#!/usr/bin/env bash
# Same-session placement A/B for Tests 1-4: builds the benchmark with the
# kernels at different offsets within their 64-byte lines, leaving the source
# and the kernels' instructions unchanged, and alternates the builds in one
# pinned session. It tests whether a kernel's line offset alone changes the
# ratios and effective costs, as the 2026-11-05 evidence suggests.
#
# Each build is run.sh's, plus "-include" of a header holding one top-level
# ".skip P" at the start of .text, which shifts every function after it by
# P bytes, up to the next alignment that absorbs it (GCC 14-15 move code in
# 32-byte steps on x86-64 and AArch64, GCC 16 on x86-64 in 16-byte steps).
# ALIGN=N adds -falign-functions/-loops/-jumps/-labels=N to every build, pad 0
# included, so smaller pads survive (ALIGN=4 moves every kernel by exactly
# P bytes on AArch64); the builds are then no longer run.sh's. Without ALIGN,
# pad 0 is the ordinary run.sh build. Pads are tried in order and kept while their kernel line
# offsets are new; pad 64 is added as a control with pad 0's line offsets at
# other absolute addresses. Every build's normalized kernel disassembly must
# equal pad 0's, and every run must pass check_export.py and be pinned.
#
# GRANULE=4096 compares absolute addresses instead: the pads are multiples of
# 64, so every build keeps pad 0's line offsets (checked), and placements
# differ in their offsets within a 4 KiB page. The default pads then move the
# kernels by 0-4032 bytes, every placement is kept, and the control is pad
# 4096 (pad 0's page offsets one page later). A pad with an earlier pad's
# page offsets (e.g. 4224 after 128) is kept too, as another same-offset
# control. PADS may be separated by spaces, tabs or newlines.
#
# The result is placement-ab-<host>-<time>/ with analysis.md, and a .tar.gz
# with a .sha256 file; keep them local (.gitignore excludes them).
#
# Usage: ./placement-ab.sh
# Environment overrides:
#   BENCH_CPU=N       CPU to pin to (default: the lowest allowed CPU)
#   ROUNDS=N          rounds; each runs every build once (default: one
#                     full Williams design, n rounds for n builds, 2n if n is odd)
#   TRIALS=N          trials per comparison (default: 6)
#   TESTS="1 2 3 4"   tests to run (default: Tests 1-4)
#   PADS="0 4 ..."    candidate pads in bytes (default: 0 4 8 ... 60; with
#                     GRANULE=4096, 0 64 128 192 256 512 1024 2048 4032)
#   MAX_PLACEMENTS=N  distinct placements to keep, pad 0 included (default: 3;
#                     with GRANULE=4096, every pad)
#   CONTROL=0         leave out the control (pad 64, or 4096 with GRANULE=4096)
#   GRANULE=N         64 (line offsets, default) or 4096 (page offsets)
#   ALIGN=N           GCC code alignment for every build (power of two, 1-64;
#                     default: GCC's own, as in run.sh)
# Needs gcc, python3, git and binutils (objdump, nm, readelf).

set -euo pipefail
cd "$(dirname "$0")"

rounds=${ROUNDS:-}
trials=${TRIALS:-6}
tests=${TESTS:-"1 2 3 4"}
granule=${GRANULE:-64}
case $granule in
    64)   default_pads="$(seq -s ' ' 0 4 60)"; default_max=3 ;;
    4096) default_pads="0 64 128 192 256 512 1024 2048 4032"; default_max=1000 ;;
    *) echo "GRANULE must be 64 or 4096: '$granule'" >&2; exit 1 ;;
esac
# One space between pads, so newline-separated lists such as seq's work.
pads=$(printf '%s\n' "${PADS:-$default_pads}" | tr -s '[:space:]' ' ' | sed 's/^ //; s/ $//')
max_placements=${MAX_PLACEMENTS:-$default_max}
control=${CONTROL:-1}
align=${ALIGN:-}
arch=$(uname -m)
export PLACEMENT_GRANULE=$granule

case $align in
    ''|1|2|4|8|16|32|64) ;;
    *) echo "ALIGN must be a power of two from 1 to 64: '$align'" >&2; exit 1 ;;
esac
for n in ${rounds:-1} "$trials" "$max_placements" $pads; do
    case $n in ''|*[!0-9]*) echo "not a non-negative integer: '$n'" >&2; exit 1 ;; esac
done
[ "${rounds:-1}" -ge 1 ] || { echo "ROUNDS must be at least 1" >&2; exit 1; }
[ "${pads%% *}" = 0 ] || { echo "PADS must start with 0 (the ordinary build)" >&2; exit 1; }
if [ "$granule" = 4096 ]; then
    for n in $pads; do
        [ $((n % 64)) -eq 0 ] || { echo "with GRANULE=4096, PADS must be multiples of 64: '$n'" >&2; exit 1; }
    done
fi
test_args=()
for t in $tests; do
    case $t in [1-8]) test_args+=(-t "$t") ;; *) echo "unknown test: $t" >&2; exit 1 ;; esac
done
for tool in gcc python3 git objdump nm readelf; do
    command -v "$tool" >/dev/null || { echo "missing required tool: $tool" >&2; exit 1; }
done

cpu=${BENCH_CPU:-$(python3 -c 'import os; print(min(os.sched_getaffinity(0)))')}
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

out="placement-ab-$(hostname)-$(date +%Y%m%d-%H%M%S)"
mkdir -p "$out/build"
helper=.github/scripts/placement_ab.py
echo "$granule" >"$out/granule.txt"

{
    echo "## date";      date -Iseconds
    echo "## uname";     uname -a
    echo "## commit";    git describe --always --dirty 2>/dev/null || echo unknown
    echo "## settings";  echo "cpu=$cpu rounds=$rounds trials=$trials tests=$tests pads=$pads max_placements=$max_placements control=$control align=${align:-default} granule=$granule"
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

# Keep these flags in sync with run.sh.
flags="-std=c99 -O2 -fno-tree-vectorize -fno-if-conversion"
case $arch in
    x86_64 | amd64)
        flags="$flags -Wa,-mbranches-within-32B-boundaries,-malign-branch=jcc+fused+jmp+call+ret+indirect" ;;
esac
if [ -n "$align" ]; then
    flags="$flags -falign-functions=$align -falign-loops=$align -falign-jumps=$align -falign-labels=$align"
fi
commit=$(git describe --always --dirty 2>/dev/null) || commit=""

finish() {  # archive the output, whatever happened, and exit
    tar -czf "$out.tar.gz" "$out"
    sha256sum "$out.tar.gz" >"$out.tar.gz.sha256"
    cat "$out.tar.gz.sha256"
    if [ "$failed" -ne 0 ]; then
        echo "Some builds, runs or checks FAILED; the archive keeps their output." >&2
        exit 1
    fi
    echo "All runs and checks passed: $out.tar.gz"
    exit 0
}

build() {  # pad -> $out/build/pad-P, its manifest, offsets and normalized kernels
    local pad=$1 bin="$out/build/pad-$1" extra=()
    if [ "$pad" -ne 0 ]; then
        printf '__asm__(".text\\n\\t.skip %d\\n");\n' "$pad" >"$out/build/placement-pad-$pad.h"
        extra=(-include "$out/build/placement-pad-$pad.h")
    fi
    local recorded="$flags${extra:+ -include placement-pad-$pad.h}"
    # shellcheck disable=SC2086  # $flags is meant to split into words
    gcc $flags "${extra[@]}" -DBUILD_FLAGS="\"$recorded\"" -DBUILD_COMMIT="\"$commit\"" \
        -o "$bin" branch_bench.c \
    && python3 .github/scripts/code_manifest.py "$bin" --output "$bin.code.json" \
    && python3 "$helper" signature "$bin.code.json" >"$bin.signature" \
    && PLACEMENT_GRANULE=64 python3 "$helper" signature "$bin.code.json" >"$bin.lines" \
    && python3 "$helper" summary "$bin.code.json" >"$bin.summary" \
    && python3 "$helper" kernels "$bin" >"$bin.kernels.txt"
}

failed=0

kept=()
declare -A seen=()
for pad in $pads; do
    [ ${#kept[@]} -lt "$max_placements" ] || break
    if ! build "$pad" >"$out/build/pad-$pad.build.txt" 2>&1; then
        echo "FAILED: build of pad $pad (see $out/build/pad-$pad.build.txt)" >&2
        failed=1
        finish
    fi
    sig=$(cat "$out/build/pad-$pad.signature")
    if [ "$granule" = 4096 ] && ! cmp -s "$out/build/pad-0.lines" "$out/build/pad-$pad.lines"; then
        echo "FAILED: pad $pad changed line offsets, so it does not move only the absolute" \
             "address (see $out/build/pad-$pad.lines)" >&2
        failed=1
        finish
    fi
    if [ -n "${seen[$sig]:-}" ] && [ "$granule" = 4096 ] && [[ " ${kept[*]} " != *" $pad "* ]]; then
        # Absolute mode: a pad with an earlier pad's page offsets is a
        # same-offset control at another address, so keep it.
        kept+=("$pad")
        echo "pad $pad: same page offsets as pad ${seen[$sig]}, kept as a control"
        continue
    fi
    if [ -n "${seen[$sig]:-}" ]; then
        echo "pad $pad: same offsets as pad ${seen[$sig]}, skipped"
        rm -f "$out/build/pad-$pad" "$out/build/placement-pad-$pad.h"
        continue
    fi
    seen[$sig]=$pad
    kept+=("$pad")
    echo "pad $pad: $(cat "$out/build/pad-$pad.summary")"
done
# The control shares pad 0's offsets, so check before adding it.
if [ ${#seen[@]} -lt 2 ]; then
    echo "FAILED: the pads gave only one placement; try other PADS" \
         "or a larger MAX_PLACEMENTS" >&2
    failed=1
    finish
fi
if [ "$control" = 1 ] && [[ " ${kept[*]} " != *" $granule "* ]]; then
    if ! build "$granule" >"$out/build/pad-$granule.build.txt" 2>&1; then
        echo "FAILED: build of pad $granule (see $out/build/pad-$granule.build.txt)" >&2
        failed=1
        finish
    fi
    if [ "$granule" = 4096 ] && ! cmp -s "$out/build/pad-0.lines" "$out/build/pad-$granule.lines"; then
        echo "FAILED: the control pad $granule changed line offsets" >&2
        failed=1
        finish
    fi
    kept+=("$granule")
    echo "pad $granule (control): $(cat "$out/build/pad-$granule.summary")"
fi

for pad in "${kept[@]}"; do
    if ! cmp -s "$out/build/pad-0.kernels.txt" "$out/build/pad-$pad.kernels.txt"; then
        echo "FAILED: pad $pad changed the kernels' instructions (see $out/build)" >&2
        failed=1
    fi
    bin="$out/build/pad-$pad"
    case $arch in
        x86_64|aarch64)
            .github/scripts/check_kernels.sh "$bin" >"$bin.check_kernels.txt" 2>&1 \
                || { echo "FAILED: check_kernels.sh on pad $pad" >&2; failed=1; } ;;
    esac
    if [ "$arch" = x86_64 ]; then
        if ! .github/scripts/check_jcc.sh "$bin" >"$bin.check_jcc.txt" 2>&1 \
            || [ -s "$bin.check_jcc.txt" ]; then
            echo "FAILED: check_jcc.sh on pad $pad lists hits or failed" >&2; failed=1
        fi
    fi
done
[ "$failed" -eq 0 ] || { echo "Builds failed their checks; no runs started." >&2; finish; }

run() {  # round, pad
    local base="$out/round-$1-pad-$2" bin="$out/build/pad-$2"
    echo "$(date +%H:%M:%S) round $1 pad $2 ..."
    { echo "## before"; cat /proc/loadavg; } >"$base.load.txt"
    if ! python3 .github/scripts/code_manifest.py "$bin" --output "$base.code.json" -- \
        "${test_args[@]}" -n "$trials" --cpu "$cpu" -o "$base.md" --json "$base.jsonl" \
        >"$base.stdout.txt" 2>"$base.stderr.txt"; then
        echo "FAILED: $base (see $base.stderr.txt)" >&2
        failed=1
        return
    fi
    { echo "## after"; cat /proc/loadavg; } >>"$base.load.txt"
    if ! python3 .github/scripts/check_export.py "$base.jsonl" --report "$base.md" \
        --code-manifest "$base.code.json" --binary "$bin" >"$base.check.txt" 2>&1; then
        echo "FAILED: check_export.py on $base (see $base.check.txt)" >&2
        failed=1
    fi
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

# A Williams design: every build runs once in every position and directly
# after every other build equally often, so warm-up and drift cannot follow
# one placement. A full design is n rounds for n builds, 2n for odd n.
count=${#kept[@]}
rounds=${rounds:-$((count % 2 ? 2 * count : count))}
echo "rounds=$rounds builds=${kept[*]}" >>"$out/environment.txt"
mapfile -t schedule < <(python3 "$helper" order "$count" "$rounds")
for ((r = 1; r <= rounds; r++)); do
    read -r -a order <<<"${schedule[r - 1]}"
    for i in "${order[@]}"; do run "$r" "${kept[i]}"; done
done

if [ "$failed" -eq 0 ]; then
    if python3 "$helper" analyze "$out" >"$out/analysis.md" 2>"$out/analysis.stderr.txt"; then
        cat "$out/analysis.md"
    else
        echo "FAILED: analysis (see $out/analysis.stderr.txt)" >&2
        failed=1
    fi
fi
finish
