#!/bin/sh
# Compares the code that two source trees build, for refactors that must not
# change what the benchmark measures.
#
# Usage: codegen_identity.sh [--require-identical] BASE [HEAD]
#   BASE, HEAD  git revisions; HEAD defaults to the working tree (untracked
#               files included).
#
# Both trees are built with run.sh's compiler flags and a fixed BUILD_COMMIT
# (so the commit string cannot make the binaries differ), then compared:
#   1. the SHA-256 of the two binaries;
#   2. the kernels' instructions, normalized by placement_ab.py kernels
#      (addresses, displacements and JCC padding masked): any difference is
#      printed as a diff and fails;
#   3. every kernel and leaf symbol's link address and 64-byte line offset
#      (code_manifest.py's symbols), listing each one that moved. On AArch64
#      the 16-byte phase is the line offset modulo 16.
#
# Exits 0 when the kernels' instructions are identical (the binaries may
# differ; with --require-identical they must be byte-identical), 1 on a
# difference, 2 on a usage or build error.
#
# CC selects the compiler (default gcc), EXTRA_CFLAGS adds flags to both
# builds (e.g. a cross sysroot), and OBJDUMP/NM select cross binutils.  The
# x86-64 JCC flags are added when "$CC -dumpmachine" names x86-64, as run.sh
# does from uname.  KEEP=DIR keeps the binaries in DIR.
set -eu

usage() {
    echo "usage: codegen_identity.sh [--require-identical] BASE [HEAD]" >&2
    exit 2
}

require_identical=0
if [ "${1:-}" = --require-identical ]; then
    require_identical=1
    shift
fi
[ $# -ge 1 ] && [ $# -le 2 ] || usage
base_rev=$1
head_rev=${2:-}

scripts=$(cd "$(dirname "$0")" && pwd)
repo=$(git -C "$scripts" rev-parse --show-toplevel)
cc=${CC:-gcc}

# run.sh's flags.  Fail rather than compare with stale ones.
flags="-std=c99 -O2 -fno-tree-vectorize -fno-if-conversion"
jcc_flags="-Wa,-mbranches-within-32B-boundaries,-malign-branch=jcc+fused+jmp+call+ret+indirect"
for f in "flags=\"$flags\"" "flags=\"\$flags $jcc_flags\""; do
    if ! grep -qF -- "$f" "$repo/run.sh"; then
        echo "codegen_identity.sh: run.sh no longer has $f; update this script" >&2
        exit 2
    fi
done
case $($cc -dumpmachine) in
    x86_64-* | amd64-*) flags="$flags $jcc_flags" ;;
esac
flags="$flags ${EXTRA_CFLAGS:-}"

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

# tree REVISION DIR: the sources of REVISION (or the working tree) in DIR.
tree() {
    mkdir -p "$2"
    if [ -n "$1" ]; then
        git -C "$repo" archive "$1" | tar -x -C "$2"
    else
        # Tracked files deleted from the working tree are listed too.
        git -C "$repo" ls-files -co --exclude-standard -z |
            tar -c -C "$repo" --null --ignore-failed-read -T - 2>/dev/null |
            tar -x -C "$2"
    fi
}

# build DIR OUT
build() {
    # shellcheck disable=SC2086  # $flags is meant to split into words
    if ! (cd "$1" && $cc $flags -DBUILD_FLAGS="\"run.sh flags\"" \
            -DBUILD_COMMIT="\"codegen-identity\"" -o "$2" branch_bench.c); then
        echo "codegen_identity.sh: build of $1 failed" >&2
        exit 2
    fi
}

tree "$base_rev" "$work/base"
tree "$head_rev" "$work/head"
build "$work/base" "$work/base.bin"
build "$work/head" "$work/head.bin"
if [ -n "${KEEP:-}" ]; then
    mkdir -p "$KEEP"
    cp "$work/base.bin" "$KEEP/base.bin"
    cp "$work/head.bin" "$KEEP/head.bin"
fi

head_name=${head_rev:-working tree}
base_sum=$(sha256sum "$work/base.bin" | cut -d' ' -f1)
head_sum=$(sha256sum "$work/head.bin" | cut -d' ' -f1)
echo "base ($base_rev): $base_sum"
echo "head ($head_name): $head_sum"
status=0
if [ "$base_sum" = "$head_sum" ]; then
    echo "ok   binaries are byte-identical"
    exit 0
fi
echo "note binaries differ"
[ $require_identical -eq 0 ] || status=1

python3 "$scripts/placement_ab.py" kernels "$work/base.bin" > "$work/base.kernels"
python3 "$scripts/placement_ab.py" kernels "$work/head.bin" > "$work/head.kernels"
if diff -u "$work/base.kernels" "$work/head.kernels" > "$work/kernels.diff"; then
    echo "ok   kernel instructions identical"
else
    echo "FAIL kernel instructions differ:"
    cat "$work/kernels.diff"
    status=1
fi

PYTHONPATH=$scripts python3 - "$work/base.bin" "$work/head.bin" <<'EOF'
import sys
import code_manifest

base, head = (
    {s['name']: s['link_address'] for s in code_manifest.build_manifest(b)['symbols']}
    for b in sys.argv[1:3])
moved = [(n, base[n], head[n]) for n in sorted(base) if n in head and base[n] != head[n]]
lines = [n for n, a, b in moved if a % 64 != b % 64]
missing = sorted(set(base) ^ set(head))
if missing:
    print('FAIL kernel symbols differ: ' + ', '.join(missing))
    sys.exit(1)
if not moved:
    print('ok   kernel addresses unchanged')
    sys.exit(0)
print(f'note {len(moved)} of {len(base)} kernel symbols moved, '
      f'{len(lines)} to a new 64-byte line offset:')
for name, a, b in moved:
    flag = '  line offset changed' if a % 64 != b % 64 else ''
    print(f'     {name:<20} {a:#x} (+{a % 64}) -> {b:#x} (+{b % 64}){flag}')
EOF
exit $status
