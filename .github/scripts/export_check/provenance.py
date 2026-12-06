"""The export against the binary: declared kernel counts, the code manifest,
and one test's results compared across two exports."""
import json
import sys

from .common import Failure, by_type, check, ok

KERNEL_COUNT_FIELDS = ("data_branches", "indirect_calls", "inner_loop_branches")


def check_kernel_line(kernels, path, line):
    """One line of check_kernels.sh --counts: a known kernel whose declared
    counts equal the measured ones; returns its id, or None for a blank line."""
    words = line.split()
    if not words:
        return None
    check(len(words) == 4, f"{path}: bad line {line.strip()!r}")
    check(words[0] in kernels, f"{path}: no kernel record for {words[0]}")
    for field, measured in zip(KERNEL_COUNT_FIELDS, words[1:]):
        declared = kernels[words[0]][field]
        check(declared is None or declared == int(measured),
              f"kernel {words[0]}: declared {field} {declared}, binary has {measured}")
    return words[0]


def check_kernel_counts(records, path):
    kernels = {k["id"]: k for k in by_type(records, "kernel")}
    with open(path, encoding="utf-8") as f:
        measured = [check_kernel_line(kernels, path, line) for line in f]
    measured = [name for name in measured if name is not None]
    check(measured, f"{path}: no kernel counts")
    for k in kernels.values():
        declared = any(k[field] is not None for field in KERNEL_COUNT_FIELDS)
        check(not declared or k["id"] in measured,
              f"kernel {k['id']}: declared counts but {path} has none")
    ok(f"{len(measured)} kernel descriptors match the binary")


def check_code_manifest(records, path, binary):
    # Imported only for this optional ELF check, keeping ordinary exports
    # usable on POSIX hosts without binutils.
    sys.dont_write_bytecode = True
    from code_manifest import build_manifest, sha256
    from pathlib import Path
    import subprocess
    import struct
    try:
        encoded = Path(path).read_bytes()
        manifest = json.loads(encoded)
        check(records[0].get('code_manifest_sha256') == sha256(encoded),
              'code manifest hash differs from run metadata')
        check(records[0].get('binary_sha256') == manifest.get('binary_sha256'),
              'binary hash differs from run metadata')
        check(manifest == build_manifest(binary), 'code manifest differs from final binary')
    except (OSError, ValueError, struct.error, subprocess.CalledProcessError) as error:
        raise Failure(f'code manifest: {error}') from error
    ok('code manifest matches the run and final binary, including symbol extents and hashes')


def results(records, test):
    """A test's trial results and its variants' input hashes."""
    trials = [t for t in by_type(records, "trial") if t["test"] == test]
    hashes = {v["variant"]: v.get("input_hash") for v in by_type(records, "variant")
              if v["test"] == test}
    return ([(t["variant"], t["result"]) for t in sorted(trials, key=lambda t: (t["variant"], t["seq"]))],
            hashes)
