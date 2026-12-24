#!/usr/bin/env python3
"""Independently decode Stage 4 development dumps with GNU binutils.

check_layout.py HARNESS [--output DIRECTORY] [--arch x86_64|aarch64]
               [--objdump TOOL]
The harness is a development executable, not a benchmark measurement run.
"""

import argparse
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


def decoded_line(line):
    """The address, bytes and text of an objdump instruction line, else None."""
    fields = line.split("\t")
    if len(fields) < 3 or not re.fullmatch(r"\s*[0-9a-f]+:", fields[0]):
        return None
    encoded = fields[1].replace(" ", "").strip()
    require(
        bool(re.fullmatch("[0-9a-f]+", encoded)) and len(encoded) % 2 == 0,
        "decoder returned invalid instruction bytes",
    )
    text = " ".join(fields[2:]).split("//")[0].strip().lower()
    return int(fields[0].strip()[:-1], 16), len(encoded) // 2, text


def decode(lines):
    """Every instruction but the nops, as address -> (name, operands, length),
    and the end of the last one; the lines must leave no gap."""
    instructions = {}
    cursor = 0
    for address, length, text in filter(None, map(decoded_line, lines)):
        require(address == cursor, "decoder coverage gap or overlapping instructions")
        cursor += length
        require(bool(text), "decoder returned no instruction")
        name, _, operands = text.replace("\t", " ").partition(" ")
        if name != "nop":
            instructions[address] = (name, operands.replace(" ", ""), length)
    return instructions, cursor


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
    # Stream large sparse bodies instead of retaining millions of nop lines.
    with subprocess.Popen(
        command, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True
    ) as process:
        instructions, end = decode(process.stdout)
        error = process.stderr.read()
        require(process.wait() == 0, "objdump failed: " + error.strip())
    require(end == path.stat().st_size, "decoder did not cover the entire buffer")
    return instructions


def target(instruction):
    value = instruction[1].split(",")[-1].split("<")[0]
    require(bool(re.fullmatch(r"(0x)?[0-9a-f]+", value)), "non-direct branch target")
    return int(value, 16)


class Geometry:
    """Where a descriptor's layout must have its parts, and what its sites
    are, derived from the configuration alone."""

    def __init__(self, meta):
        self.arm = meta["arch"] == "aarch64"
        self.n, self.spacing, self.kind = meta["nodes"], meta["spacing"], meta["kind"]
        self.fill = self.kind == 3
        self.nodes = 64 + meta["placement"]
        self.setup = self.nodes - (4 if self.arm else 2)
        self.tail = self.nodes + self.n * self.spacing
        self.exit = self.tail + (16 if self.arm else 17)
        self.extent = self.exit + (4 if self.arm else 1)
        self.header_end = 24 if self.arm else 27
        self.length = 4 if self.arm else (5 if self.kind == 0 else 6)
        self.nop = bytes.fromhex("1f2003d5") if self.arm else b"\x90"
        self.sites = range(self.nodes, self.tail, self.spacing)

    def is_padding(self, data, first, end):
        return data[first:end] == self.nop * ((end - first) // len(self.nop))


def check_configuration(meta):
    n, spacing, placement = meta["nodes"], meta["spacing"], meta["placement"]
    require(
        meta["schema"] == 2 and meta["arch"] in ("x86_64", "aarch64"),
        "unsupported layout descriptor",
    )
    require(
        1 <= n <= 32768
        and 8 <= spacing <= 64
        and 0 <= placement < 64
        and meta["kind"] in (0, 1, 2, 3),
        "invalid layout configuration",
    )
    aligned = spacing % 4 == 0 and placement % 4 == 0
    require(meta["arch"] == "x86_64" or aligned, "AArch64 alignment")


def check_footprint(meta, g, data):
    require(len(data) == g.extent == meta["code_bytes"], "code footprint mismatch")
    require(
        (meta["nodes_offset"], meta["setup"], meta["tail"], meta["exit"])
        == (g.nodes, g.setup, g.tail, g.exit),
        "declared offsets mismatch",
    )


def check_order(order, g):
    sequential = list(range(g.n))
    require(
        len(order) == g.n and sorted(order) == sequential and order[0] == 0,
        "order is not a permutation starting at zero",
    )
    require(
        g.kind < 2 or order == sequential, "not-taken/fill order is not sequential"
    )


def check_policy(meta, g):
    require(
        meta["alignment_policy"] == "explicit-bytes-no-assembler-padding",
        "alignment policy",
    )
    require(
        meta["entry_guard"] == ("bti-c" if g.arm else "endbr64"), "entry guard metadata"
    )
    require(meta["protection"] == "rw-to-rx", "executable protection metadata")


def check_execution(meta, g):
    """The execution status and everything that must follow from it."""
    ran = meta["execution_status"] == "ok"
    require(
        meta["execution_status"]
        in ("ok", "unsupported-backend", "mapping-failed", "protection-failed"),
        "unexpected execution status",
    )
    require(
        (meta["runtime_entry"] is not None) == ran, "runtime entry/status mismatch"
    )
    require(meta["abi"] == ("aapcs64" if g.arm else "sysv-amd64"), "ABI metadata")
    require(
        meta["abi_checked"] == ran and meta["result"] == (7 if ran else None),
        "execution result/ABI status mismatch",
    )
    if ran:
        check_mapping(meta, g)
    else:
        require(meta["mapped_bytes"] == 0, "skipped layout has a mapping")


def check_mapping(meta, g):
    require(
        bool(re.fullmatch(r"0x[0-9a-f]+", meta["runtime_entry"]))
        and int(meta["runtime_entry"], 16) > 0,
        "invalid runtime address",
    )
    page = meta["page_size"]
    require(
        page > 0
        and int(meta["runtime_entry"], 16) % page == 0
        and meta["mapped_bytes"] == ((g.extent + page - 1) // page) * page,
        "mapping footprint/alignment",
    )


def check_padding(data, g):
    require(g.is_padding(data, g.header_end, g.setup), "header padding changed")
    for at in g.sites:
        require(
            g.is_padding(data, at + g.length, at + g.spacing), "site padding changed"
        )


def expected_ends(g):
    """The instructions outside the sites, as (address, name, operands or a
    branch's target, length); None leaves the operands to the caller."""
    if g.arm:
        return (
            (0, "bti", "c", 4),
            (4, "mov", "x1,x0", 4),
            (8, "mov", "x0,#0x0", 4),
            (12, "cbnz", None, 4),
            (16, "b", g.exit, 4),
            (20, "b", g.setup, 4),
            (g.setup, "cmp", "xzr,xzr", 4),
            (g.tail, "add", "x0,x0,#0x1", 4),
            (g.tail + 4, "subs", "x1,x1,#0x1", 4),
            (g.tail + 8, "b.eq", g.exit, 4),
            (g.tail + 12, "b", g.setup, 4),
            (g.exit, "ret", "", 4),
        )
    return (
        (0, "endbr64", "", 4),
        (4, "xor", "%eax,%eax", 2),
        (6, "test", "%rdi,%rdi", 3),
        (9, "jne", 20, 6),
        (15, "jmp", g.exit, 5),
        (20, "xor", "%edx,%edx", 2),
        (22, "jmp", g.setup, 5),
        (g.setup, "test", "%edx,%edx", 2),
        (g.tail, "inc", "%rax", 3),
        (g.tail + 3, "dec", "%rdi", 3),
        (g.tail + 6, "je", g.exit, 6),
        (g.tail + 12, "jmp", g.setup, 5),
        (g.exit, "ret", "", 1),
    )


def check_instruction(ins, expected):
    """Checks one of expected_ends()'s instructions."""
    at, name, operands, width = expected
    require(
        at in ins and ins[at][0] == name, f"instruction at {at:#x}: expected {name}"
    )
    if isinstance(operands, str):
        require(ins[at][1] == operands, f"instruction operands at {at:#x}")
    require(ins[at][2] == width, f"instruction length at {at:#x}")
    if isinstance(operands, int):
        require(target(ins[at]) == operands, f"control target at {at:#x}")


def check_ends(ins, g):
    """Checks every instruction outside the sites; returns their addresses."""
    expected = expected_ends(g)
    for instruction in expected:
        check_instruction(ins, instruction)
    if g.arm:
        require(
            ins[12][1].startswith("x1,") and target(ins[12]) == 20, "zero-trip guard"
        )
    return {instruction[0] for instruction in expected}


def fill_edges(data, ins, g):
    """Each fill site's successor. An AArch64 fill site is a NOP, which the
    decoder listing omits like padding; its bytes are checked directly."""
    for at in g.sites:
        if g.arm:
            is_nop = data[at : at + 4] == g.nop
        else:
            is_nop = ins.get(at) == ("nopw", "0x0(%rax,%rax,1)", 6)
        require(is_nop, "fill site is not a nop")
    return {at: at + g.spacing for at in g.sites}


def branch_edges(ins, g):
    """Each tested branch's target."""
    names = ("b", "b.eq", "b.ne") if g.arm else ("jmp", "je", "jne")
    edges = {}
    for at in g.sites:
        require(
            ins[at][0] == names[g.kind] and ins[at][2] == g.length,
            "tested branch type/length",
        )
        destination = target(ins[at])
        require(
            destination in g.sites or destination == g.tail,
            "branch target is not a site or termination",
        )
        require(
            g.kind != 2 or destination == at + g.spacing,
            "not-taken target does not skip padding",
        )
        edges[at] = destination
    return edges


def check_sites(data, ins, static, g):
    """Checks that nothing but the declared parts was decoded, and every
    site; returns where each site leads."""
    edges = fill_edges(data, ins, g) if g.fill else None
    decoded_sites = set() if g.fill and g.arm else set(g.sites)
    require(
        set(ins) == static | decoded_sites,
        "unexpected or missing instruction outside declared sites",
    )
    return edges if g.fill else branch_edges(ins, g)


def follow_route(edges, g):
    """The site numbers visited from the first site to the closure."""
    visited = []
    seen = set()
    at = g.nodes
    while at != g.tail:
        require(at not in seen, "cycle before termination")
        seen.add(at)
        visited.append((at - g.nodes) // g.spacing)
        at = edges[at]
    require(len(visited) == g.n, "graph misses sites before termination")
    return visited


def check_counts(meta, g):
    """The dynamic totals the descriptor must declare."""
    traversals = meta["traversals"]
    require(traversals == 7, "fixture traversal count")
    tested_sites = g.n * traversals
    tested = 0 if g.fill else tested_sites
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
    }


def validate(path, meta, objdump):
    check_configuration(meta)
    g = Geometry(meta)
    data = path.read_bytes()
    check_footprint(meta, g, data)
    check_order(meta["order"], g)
    check_policy(meta, g)
    check_execution(meta, g)
    check_padding(data, g)
    ins = disassemble(path, meta["arch"], objdump)
    static = check_ends(ins, g)
    edges = check_sites(data, ins, static, g)
    visited = follow_route(edges, g)
    require(visited == meta["order"], "decoded route differs from declared order")
    counts = check_counts(meta, g)
    padding = g.n * (g.spacing - g.length)
    return {
        **counts,
        "executed_padding_per_traversal": padding if g.kind >= 2 else 0,
        "skipped_padding_per_traversal": padding if g.kind < 2 else 0,
        "code_bytes": g.extent,
        "static_tested_sites": g.n,
    }


def expect_rejection(path, case, objdump):
    """Writes a corrupted layout, which validate() must reject with the
    case's message. A case is (label, message, data, meta)."""
    label, message, data, meta = case
    path.write_bytes(data)
    try:
        validate(path, meta, objdump)
    except InvalidLayout as error:
        require(message in str(error), f"{label}: wrong rejection: {error}")
    else:
        raise InvalidLayout(label + ": bad fixture accepted")
    finally:
        path.unlink()


def retargeted(data, at, destination, arm):
    """The layout with the jump at `at` leading to `destination`."""
    if arm:
        code = 0x14000000 | (((destination - at) // 4) & 0x3FFFFFF)
        return replaced(data, at, code.to_bytes(4, "little"))
    displacement = destination - at - 5
    return replaced(data, at + 1, displacement.to_bytes(4, "little", signed=True))


def replaced(data, at, new):
    return data[:at] + new + data[at + len(new) :]


def corrupted_code(data, meta):
    """(label, message, data) of a jump layout with one part changed."""
    arm = meta["arch"] == "aarch64"
    site, tail = meta["nodes_offset"], meta["tail"]
    closure = tail + (12 if arm else 13)
    call = (site + 3, b"\x94") if arm else (site, b"\xe8")
    nops = bytes.fromhex("1f2003d5") if arm else b"\x90" * 5
    return (
        ("cycle", "cycle", retargeted(data, site, site, arm)),
        ("early termination", "graph misses sites", retargeted(data, site, tail, arm)),
        ("interior target", "not a site", retargeted(data, site, site + 4, arm)),
        (
            "outside target",
            "not a site",
            retargeted(data, site, len(data) + 128, arm),
        ),
        (
            "call instead of tested jump",
            "tested branch type",
            replaced(data, *call),
        ),
        (
            "lost tested branch",
            "unexpected or missing instruction",
            replaced(data, site, nops),
        ),
        ("padding", "padding", replaced(data, site + 6, b"\0")),
        ("entry", "expected", replaced(data, 0, bytes([data[0] ^ 1]))),
        (
            "closure",
            "control target",
            replaced(data, closure, bytes([data[closure] ^ 4])),
        ),
    )


def corrupted_metadata(meta):
    """(label, message, descriptor) with one declared property changed."""
    order = [meta["order"][0], 0, *meta["order"][2:]]
    return (
        ("spacing", "footprint", {**meta, "spacing": 12}),
        ("order", "permutation", {**meta, "order": order}),
        ("count", "dynamic branch count", {**meta, "generated_branches": 1}),
    )


def branch_in_fill(directory):
    """A fill layout whose first site became a not-taken branch."""
    descriptor = next(
        p
        for p in sorted(directory.glob("layout-*.json"))
        if json.loads(p.read_text())["kind"] == 3
    )
    meta = json.loads(descriptor.read_text())
    data = descriptor.with_suffix(".bin").read_bytes()
    at, spacing = meta["nodes_offset"], meta["spacing"]
    if meta["arch"] == "aarch64":
        branch = (0x54000001 | ((spacing // 4) << 5)).to_bytes(4, "little")
    else:
        branch = b"\x0f\x85" + (spacing - 6).to_bytes(4, "little")
    return "fill branch", "fill site", replaced(data, at, branch), meta


def negative_fixtures(directory, objdump):
    """Checks that every corrupted layout is rejected for its own reason;
    returns how many there are."""
    descriptor = directory / "layout-000.json"
    meta = json.loads(descriptor.read_text())
    data = descriptor.with_suffix(".bin").read_bytes()
    cases = [(*case, meta) for case in corrupted_code(data, meta)]
    cases += [
        (label, message, data, changed)
        for label, message, changed in corrupted_metadata(meta)
    ]
    cases.append(branch_in_fill(directory))
    for case in cases:
        expect_rejection(directory / "negative.bin", case, objdump)
    return len(cases)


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
