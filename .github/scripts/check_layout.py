#!/usr/bin/env python3
"""Independently decode Stage 4 development dumps with GNU binutils.

check_layout.py HARNESS [--output DIRECTORY] [--arch x86_64|aarch64]
               [--objdump TOOL]
The harness is a development executable, not a benchmark measurement run.
"""

import argparse
import copy
import hashlib
import json
import os
import platform
import re
import subprocess
import sys
import tempfile
from pathlib import Path

sys.dont_write_bytecode = True
import code_manifest


class InvalidLayout(ValueError):
    pass


def require(condition, message):
    if not condition:
        raise InvalidLayout(message)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def disassemble(path, arch, objdump):
    machine = "i386:x86-64" if arch == "x86_64" else "aarch64"
    command = [
        objdump,
        "-D",
        "-b",
        "binary",
        "-m",
        machine,
        "--insn-width=16",
        str(path),
    ]
    instructions = {}
    cursor = 0
    # Stream large sparse bodies instead of retaining millions of nop lines.
    with subprocess.Popen(
        command, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True
    ) as process:
        for line in process.stdout:
            fields = line.split("\t")
            if len(fields) < 3 or not re.fullmatch(r"\s*[0-9a-f]+:", fields[0]):
                continue
            address = int(fields[0].strip()[:-1], 16)
            encoded = fields[1].replace(" ", "").strip()
            require(
                bool(re.fullmatch("[0-9a-f]+", encoded)) and len(encoded) % 2 == 0,
                "decoder returned invalid instruction bytes",
            )
            length = len(encoded) // 2
            require(
                address == cursor, "decoder coverage gap or overlapping instructions"
            )
            cursor += length
            text = " ".join(fields[2:]).split("//")[0].strip().lower()
            pieces = text.split(None, 1)
            require(bool(pieces), "decoder returned no instruction")
            name, operands = pieces[0], pieces[1] if len(pieces) > 1 else ""
            if name != "nop":
                instructions[address] = (name, operands.replace(" ", ""), length)
        error = process.stderr.read()
        require(process.wait() == 0, "objdump failed: " + error.strip())
    require(cursor == path.stat().st_size, "decoder did not cover the entire buffer")
    return instructions


def target(instruction):
    value = instruction[1].split(",")[-1].split("<")[0]
    require(bool(re.fullmatch(r"(0x)?[0-9a-f]+", value)), "non-direct branch target")
    return int(value, 16)


def validate(path, meta, objdump):
    arch = meta["arch"]
    n, spacing, placement = meta["nodes"], meta["spacing"], meta["placement"]
    kind = meta["kind"]
    require(
        meta["schema"] == 2 and arch in ("x86_64", "aarch64"),
        "unsupported layout descriptor",
    )
    require(
        1 <= n <= 32768
        and 8 <= spacing <= 64
        and 0 <= placement < 64
        and kind in (0, 1, 2, 3),
        "invalid layout configuration",
    )
    arm = arch == "aarch64"
    require(not arm or (spacing % 4 == 0 and placement % 4 == 0), "AArch64 alignment")
    nodes = 64 + placement
    setup = nodes - (4 if arm else 2)
    tail = nodes + n * spacing
    exit_offset = tail + (16 if arm else 17)
    extent = exit_offset + (4 if arm else 1)
    data = path.read_bytes()
    require(len(data) == extent == meta["code_bytes"], "code footprint mismatch")
    require(
        (meta["nodes_offset"], meta["setup"], meta["tail"], meta["exit"])
        == (nodes, setup, tail, exit_offset),
        "declared offsets mismatch",
    )
    order = meta["order"]
    require(
        len(order) == n and sorted(order) == list(range(n)) and order[0] == 0,
        "order is not a permutation starting at zero",
    )
    require(kind < 2 or order == list(range(n)), "not-taken/fill order is not sequential")
    require(
        meta["alignment_policy"] == "explicit-bytes-no-assembler-padding",
        "alignment policy",
    )
    require(
        meta["entry_guard"] == ("bti-c" if arm else "endbr64"), "entry guard metadata"
    )
    require(meta["protection"] == "rw-to-rx", "executable protection metadata")
    require(
        meta["execution_status"]
        in ("ok", "unsupported-backend", "mapping-failed", "protection-failed"),
        "unexpected execution status",
    )
    require(
        (meta["runtime_entry"] is not None) == (meta["execution_status"] == "ok"),
        "runtime entry/status mismatch",
    )
    require(meta["abi"] == ("aapcs64" if arm else "sysv-amd64"), "ABI metadata")
    require(
        meta["abi_checked"] == (meta["execution_status"] == "ok")
        and meta["result"] == (7 if meta["execution_status"] == "ok" else None),
        "execution result/ABI status mismatch",
    )
    if meta["runtime_entry"] is not None:
        require(
            bool(re.fullmatch(r"0x[0-9a-f]+", meta["runtime_entry"]))
            and int(meta["runtime_entry"], 16) > 0,
            "invalid runtime address",
        )
        page = meta["page_size"]
        require(
            page > 0
            and int(meta["runtime_entry"], 16) % page == 0
            and meta["mapped_bytes"] == ((extent + page - 1) // page) * page,
            "mapping footprint/alignment",
        )
    else:
        require(meta["mapped_bytes"] == 0, "skipped layout has a mapping")
    length = 4 if arm else (5 if kind == 0 else 6)
    fill = kind == 3
    nop = bytes.fromhex("1f2003d5") if arm else b"\x90"
    header_end = 24 if arm else 27
    require(
        data[header_end:setup] == nop * ((setup - header_end) // len(nop)),
        "header padding changed",
    )
    for i in range(n):
        offset = nodes + i * spacing
        require(
            data[offset + length : offset + spacing]
            == nop * ((spacing - length) // len(nop)),
            "site padding changed",
        )
    ins = disassemble(path, arch, objdump)

    def instruction(at, name, operands=None, width=None):
        require(
            at in ins and ins[at][0] == name, f"instruction at {at:#x}: expected {name}"
        )
        require(
            operands is None or ins[at][1] == operands,
            f"instruction operands at {at:#x}",
        )
        require(width is None or ins[at][2] == width, f"instruction length at {at:#x}")

    def branch(at, name, destination, width):
        instruction(at, name, width=width)
        require(target(ins[at]) == destination, f"control target at {at:#x}")

    if not arm:
        instruction(0, "endbr64", "", 4)
        instruction(4, "xor", "%eax,%eax", 2)
        instruction(6, "test", "%rdi,%rdi", 3)
        branch(9, "jne", 20, 6)
        branch(15, "jmp", exit_offset, 5)
        instruction(20, "xor", "%edx,%edx", 2)
        branch(22, "jmp", setup, 5)
        instruction(setup, "test", "%edx,%edx", 2)
        instruction(tail, "inc", "%rax", 3)
        instruction(tail + 3, "dec", "%rdi", 3)
        branch(tail + 6, "je", exit_offset, 6)
        branch(tail + 12, "jmp", setup, 5)
        instruction(exit_offset, "ret", "", 1)
        static = {
            0,
            4,
            6,
            9,
            15,
            20,
            22,
            setup,
            tail,
            tail + 3,
            tail + 6,
            tail + 12,
            exit_offset,
        }
    else:
        instruction(0, "bti", "c", 4)
        instruction(4, "mov", "x1,x0", 4)
        instruction(8, "mov", "x0,#0x0", 4)
        instruction(12, "cbnz", width=4)
        require(
            ins[12][1].startswith("x1,") and target(ins[12]) == 20, "zero-trip guard"
        )
        branch(16, "b", exit_offset, 4)
        branch(20, "b", setup, 4)
        instruction(setup, "cmp", "xzr,xzr", 4)
        instruction(tail, "add", "x0,x0,#0x1", 4)
        instruction(tail + 4, "subs", "x1,x1,#0x1", 4)
        branch(tail + 8, "b.eq", exit_offset, 4)
        branch(tail + 12, "b", setup, 4)
        instruction(exit_offset, "ret", "", 4)
        static = {
            0,
            4,
            8,
            12,
            16,
            20,
            setup,
            tail,
            tail + 4,
            tail + 8,
            tail + 12,
            exit_offset,
        }
    sites = {nodes + i * spacing for i in range(n)}
    # An AArch64 fill site is a NOP, which the decoder listing omits like
    # padding; its bytes are checked directly.
    decoded_sites = set() if fill and arm else sites
    if fill:
        for at in sites:
            if arm:
                require(data[at : at + 4] == nop, "fill site is not a nop")
            else:
                require(
                    ins[at] == ("nopw", "0x0(%rax,%rax,1)", 6), "fill site is not a nop"
                )
        edges = {at: at + spacing for at in sites}
        edges[nodes + (n - 1) * spacing] = tail
    require(
        set(ins) == static | decoded_sites,
        "unexpected or missing instruction outside declared sites",
    )
    names = ("b", "b.eq", "b.ne") if arm else ("jmp", "je", "jne")
    if not fill:
        edges = {}
    for at in sites if not fill else ():
        require(
            ins[at][0] == names[kind] and ins[at][2] == length,
            "tested branch type/length",
        )
        destination = target(ins[at])
        require(
            destination in sites or destination == tail,
            "branch target is not a site or termination",
        )
        require(
            kind != 2 or destination == at + spacing,
            "not-taken target does not skip padding",
        )
        edges[at] = destination
    visited = []
    seen = set()
    at = nodes
    while at != tail:
        require(at not in seen, "cycle before termination")
        seen.add(at)
        visited.append((at - nodes) // spacing)
        at = edges[at]
    require(len(visited) == n, "graph misses sites before termination")
    require(visited == order, "decoded route differs from declared order")
    traversals = meta["traversals"]
    require(traversals == 7, "fixture traversal count")
    tested_sites = len(visited) * traversals
    tested = 0 if fill else tested_sites
    # Two entry transfers, a conditional per traversal, a back edge on every
    # nonfinal traversal, and one return. All were independently decoded above.
    generated = tested + 2 + traversals + (traversals - 1) + 1
    require(
        meta["tested_sites"] == tested_sites
        and meta["tested_branches"] == tested
        and meta["generated_branches"] == generated,
        "dynamic branch count mismatch",
    )
    return {
        "tested_sites": tested_sites,
        "tested_branches": tested,
        "generated_branches": generated,
        "executed_padding_per_traversal": n * (spacing - length) if kind >= 2 else 0,
        "skipped_padding_per_traversal": n * (spacing - length) if kind < 2 else 0,
        "code_bytes": extent,
        "static_tested_sites": n,
    }


def negative_fixtures(directory, objdump):
    descriptor = directory / "layout-000.json"
    original_meta = json.loads(descriptor.read_text())
    original = descriptor.with_suffix(".bin").read_bytes()
    temporary = directory / "negative.bin"
    arm = original_meta["arch"] == "aarch64"

    def rejected(label, message, mutate_data=None, mutate_meta=None):
        data = bytearray(original)
        meta = copy.deepcopy(original_meta)
        if mutate_data:
            mutate_data(data)
        if mutate_meta:
            mutate_meta(meta)
        temporary.write_bytes(data)
        try:
            validate(temporary, meta, objdump)
        except InvalidLayout as error:
            require(message in str(error), f"{label}: wrong rejection: {error}")
        else:
            raise InvalidLayout(label + ": bad fixture accepted")

    def retarget(data, target_value):
        offset = original_meta["nodes_offset"]
        if arm:
            instruction = 0x14000000 | (((target_value - offset) // 4) & 0x3FFFFFF)
            data[offset : offset + 4] = instruction.to_bytes(4, "little")
        else:
            data[offset + 1 : offset + 5] = (target_value - offset - 5).to_bytes(
                4, "little", signed=True
            )

    rejected("cycle", "cycle", lambda b: retarget(b, original_meta["nodes_offset"]))
    rejected(
        "early termination",
        "graph misses sites",
        lambda b: retarget(b, original_meta["tail"]),
    )
    rejected(
        "interior target",
        "not a site",
        lambda b: retarget(b, original_meta["nodes_offset"] + 4),
    )
    rejected("outside target", "not a site", lambda b: retarget(b, len(b) + 128))
    site = original_meta["nodes_offset"]
    opcode_byte = site + (3 if arm else 0)
    rejected(
        "call instead of tested jump",
        "tested branch type",
        lambda b: b.__setitem__(opcode_byte, 0x94 if arm else 0xE8),
    )

    def erase_site(data):
        width = 4 if arm else 5
        data[site : site + width] = (
            bytes.fromhex("1f2003d5") if arm else b"\x90" * width
        )

    rejected("lost tested branch", "unexpected or missing instruction", erase_site)
    rejected("spacing", "footprint", mutate_meta=lambda m: m.update(spacing=12))
    rejected("order", "permutation", mutate_meta=lambda m: m["order"].__setitem__(1, 0))
    rejected(
        "count",
        "dynamic branch count",
        mutate_meta=lambda m: m.update(generated_branches=1),
    )
    rejected(
        "padding",
        "padding",
        lambda b: b.__setitem__(original_meta["nodes_offset"] + 6, 0),
    )
    rejected("entry", "expected", lambda b: b.__setitem__(0, b[0] ^ 1))
    closure_byte = original_meta["tail"] + (12 if arm else 13)
    rejected(
        "closure",
        "control target",
        lambda b: b.__setitem__(closure_byte, b[closure_byte] ^ 4),
    )
    temporary.unlink()
    return 12 + fill_fixture(directory, objdump)


def fill_fixture(directory, objdump):
    """A fill layout whose first site became a not-taken branch."""
    descriptor = next(
        p
        for p in sorted(directory.glob("layout-*.json"))
        if json.loads(p.read_text())["kind"] == 3
    )
    meta = json.loads(descriptor.read_text())
    data = bytearray(descriptor.with_suffix(".bin").read_bytes())
    at, spacing = meta["nodes_offset"], meta["spacing"]
    if meta["arch"] == "aarch64":
        data[at : at + 4] = (0x54000001 | ((spacing // 4) << 5)).to_bytes(4, "little")
    else:
        data[at : at + 6] = b"\x0f\x85" + (spacing - 6).to_bytes(4, "little")
    temporary = directory / "negative.bin"
    temporary.write_bytes(data)
    try:
        validate(temporary, meta, objdump)
    except InvalidLayout as error:
        require("fill site" in str(error), f"fill branch: wrong rejection: {error}")
    else:
        raise InvalidLayout("fill branch: bad fixture accepted")
    finally:
        temporary.unlink()
    return 1


def run(args, directory):
    directory.mkdir(parents=True, exist_ok=True)
    require(not any(directory.iterdir()), "output directory must be empty")
    binary = Path(args.harness).resolve()
    before = binary.read_bytes()
    subprocess.run([str(binary), str(directory), args.arch], check=True, timeout=60)
    descriptors = sorted(directory.glob("layout-*.json"))
    require(len(descriptors) == 85, "expected exactly 85 layout fixtures")
    evidence = []
    executed = 0
    for path in descriptors:
        meta = json.loads(path.read_text())
        require(
            meta["arch"] == args.arch,
            "descriptor target differs from requested architecture",
        )
        raw = path.with_suffix(".bin")
        stats = validate(raw, meta, args.objdump)
        executed += meta["execution_status"] == "ok"
        evidence.append(
            dict(
                descriptor=path.name,
                descriptor_sha256=digest(path.read_bytes()),
                bytes=raw.name,
                bytes_sha256=digest(raw.read_bytes()),
                **stats,
            )
        )
    negatives = negative_fixtures(directory, args.objdump)
    require(
        not args.require_execution or executed == len(evidence),
        "native execution was required, but one or more layouts were skipped",
    )
    require(binary.read_bytes() == before, "harness changed during validation")
    manifest = code_manifest.build_manifest(binary)
    require(
        manifest["binary_sha256"] == digest(before),
        "harness changed while building manifest",
    )
    encoded = (json.dumps(manifest, indent=2, sort_keys=True) + "\n").encode()
    (directory / "harness.code.json").write_bytes(encoded)
    version = subprocess.check_output(
        [args.objdump, "--version"], text=True
    ).splitlines()[0]
    envelope = {
        "schema": 1,
        "purpose": "Stage 4 development code validation; no timed measurements",
        "binary_sha256": digest(before),
        "code_manifest_sha256": digest(encoded),
        "decoder": version,
        "arch": args.arch,
        "layouts": evidence,
    }
    (directory / "validated.json").write_text(json.dumps(envelope, indent=2) + "\n")
    print(
        f"ok   independently decoded {len(evidence)} layouts; {executed} native executions; "
        f"{negatives} negative fixtures rejected"
    )
    print(
        f"ok   generated bytes/descriptors bound to harness and ELF manifest: {directory}"
    )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("harness")
    parser.add_argument(
        "--arch", choices=["x86_64", "aarch64"], default=platform.machine()
    )
    parser.add_argument("--objdump", default=os.environ.get("OBJDUMP", "objdump"))
    parser.add_argument("--output", type=Path)
    parser.add_argument(
        "--require-execution",
        action="store_true",
        help="fail if any layout skips native execution (native CI acceptance)",
    )
    args = parser.parse_args()
    if args.output:
        run(args, args.output.resolve())
    else:
        with tempfile.TemporaryDirectory(prefix="branch-layout-") as directory:
            run(args, Path(directory))


if __name__ == "__main__":
    main()
