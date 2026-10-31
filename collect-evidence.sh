#!/usr/bin/env bash

set -e

# Automatically select an allowed CPU. Override this for a particular
# core, especially on a machine with different core types.
cpu=$(python3 -c 'import os; print(min(os.sched_getaffinity(0)))')
out="hardware-evidence-$(hostname)-$(date +%Y%m%d-%H%M%S)"
mkdir -p "$out"

for seed in 0xdeadbeefcafe1234 1 2; do
    base="$out/standard-seed-$seed"
    BRANCH_BENCH_MANIFEST="$base.code.json" \
        ./run.sh --hard --profile standard -n 6 \
        --cpu "$cpu" --seed "$seed" \
        -o "$base.md" --json "$base.jsonl" \
        >"$base.stdout.txt" 2>"$base.stderr.txt"

    cp ./branch_bench "$base.binary"
    python3 .github/scripts/check_export.py "$base.jsonl" \
        --report "$base.md" --code-manifest "$base.code.json" \
        --binary "$base.binary"

    base="$out/research-seed-$seed"
    BRANCH_BENCH_MANIFEST="$base.code.json" \
        ./run.sh -t 5 -t 6 --profile research -n 6 \
        --cpu "$cpu" --seed "$seed" \
        -o "$base.md" --json "$base.jsonl" \
        >"$base.stdout.txt" 2>"$base.stderr.txt"

    cp ./branch_bench "$base.binary"
    python3 .github/scripts/check_export.py "$base.jsonl" \
        --report "$base.md" --code-manifest "$base.code.json" \
        --binary "$base.binary"
done

tar -czf "$out.tar.gz" "$out"
