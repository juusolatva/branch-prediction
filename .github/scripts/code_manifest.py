#!/usr/bin/env python3
"""Record final ELF kernel sizes, placement and hashes; optionally run it.

Usage: code_manifest.py BINARY --output MANIFEST [-- BENCHMARK_ARGS...]
NM and OBJDUMP select cross tools. Link addresses are ELF virtual addresses,
not runtime PCs: PIE/ASLR adds a load bias. This manifest records one layout,
not replicated placements or a code-generation validation certificate.
"""
import argparse
import collections
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import sys

KERNELS = ('sum_threshold', 'sum_branchless', 'count_decisions', 'dispatch_indexed',
           'pattern_sites_1', 'loop_exit', 'loop_exit_body2')
LEAVES = tuple(f'leaf_{i}' for i in range(64))
# The pattern kernels of the assembly build; the C build has only the first.
PATTERNS = tuple(f'pattern_sites_{n}' for n in (1, 4, 16, 64, 256, 512))


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def elf_segments(data):
    if data[:6] != b'\x7fELF\x02\x01':
        raise ValueError('manifest requires a little-endian ELF64 binary')
    header = struct.unpack_from('<16sHHIQQQIHHHHHH', data)
    _, kind, machine, _, _, phoff, _, _, _, phsize, phnum, *_ = header
    segments = []
    for i in range(phnum):
        ptype, flags, offset, vaddr, _, filesz, _, _ = struct.unpack_from('<IIQQQQQQ', data, phoff+i*phsize)
        if ptype == 1 and flags & 1:  # executable PT_LOAD
            if offset + filesz > len(data):
                raise ValueError('ELF segment extends beyond binary')
            segments.append((offset, vaddr, filesz))
    return kind, machine, segments


def tool_output(variable, default, *arguments):
    """The output of a binutils tool, which the environment can replace."""
    return subprocess.check_output([os.environ.get(variable, default), *arguments], text=True)


def is_kernel(base):
    return base in KERNELS + PATTERNS or re.fullmatch(r'leaf_\d+', base) is not None


def file_offset(name, address, size, segments):
    """Where the symbol's bytes are in the file."""
    matching = [(offset + address - vaddr) for offset, vaddr, extent in segments
                if vaddr <= address and address + size <= vaddr + extent]
    if len(matching) != 1:
        raise ValueError(f'{name}: symbol is outside an executable file-backed segment')
    return matching[0]


def symbol_instructions(name, binary):
    """The symbol's disassembly without the lines that name the binary's
    path, so its hash is independent of that path."""
    disassembly = tool_output('OBJDUMP', 'objdump', '-d', '-w', '--disassemble='+name, str(binary))
    instructions = '\n'.join(line.strip() for line in disassembly.splitlines()
                             if re.match(r'^\s*[0-9a-f]+:\s', line))
    if not instructions:
        raise ValueError(f'{name}: no disassembly')
    return instructions


def symbol_record(fields, binary, data, segments):
    """The manifest entry of one kernel symbol, from its nm fields."""
    name, symbol_type, address, size = fields
    if symbol_type.lower() != 't':
        raise ValueError(f'{name}: expected a text symbol')
    address, size = int(address, 16), int(size, 16)
    if not size:
        raise ValueError(f'{name}: missing symbol extent')
    offset = file_offset(name, address, size, segments)
    instructions = symbol_instructions(name, binary)
    return dict(name=name, kernel=name.split('.')[0], link_address=address, file_offset=offset,
                size=size, offset_mod_32=address % 32, offset_mod_64=address % 64,
                bytes_sha256=sha256(data[offset:offset+size]),
                disassembly_sha256=sha256(instructions.encode()))


def kernel_symbols(binary, data, segments):
    nm = tool_output('NM', 'nm', '-S', '--defined-only', '--format=posix', str(binary))
    rows = [line.split() for line in nm.splitlines()]
    return [symbol_record(fields, binary, data, segments) for fields in rows
            if len(fields) == 4 and is_kernel(fields[0].split('.')[0])]


def check_bodies(symbols):
    """Every kernel and leaf has exactly one body."""
    bodies = collections.Counter(s['kernel'] for s in symbols)
    for name in KERNELS + LEAVES:
        if bodies[name] != 1:
            raise ValueError(f'{name}: expected exactly one symbol body')


def check_symbols(symbols):
    """The symbols are those of a whole assembly or C build, unmerged."""
    check_bodies(symbols)
    patterns = {s['kernel'] for s in symbols} & set(PATTERNS)
    if patterns not in ({PATTERNS[0]}, set(PATTERNS)):
        raise ValueError('incomplete set of pattern kernels')
    if len({s['link_address'] for s in symbols if s['kernel'] in LEAVES}) != len(LEAVES):
        raise ValueError('leaf targets have merged addresses')


def build_manifest(binary):
    binary = Path(binary).resolve()
    data = binary.read_bytes()
    kind, machine, segments = elf_segments(data)
    symbols = kernel_symbols(binary, data, segments)
    check_symbols(symbols)
    return dict(schema=1, binary_sha256=sha256(data), binary_size=len(data), elf_type=kind,
                elf_machine=machine, address_kind='ELF link virtual address; runtime load bias unknown',
                symbols=sorted(symbols, key=lambda s: s['link_address']))


def same_file(a, b):
    if a == b:
        return True
    return a.exists() and b.exists() and os.path.samefile(a, b)


def check_outputs(binary, output, run_args):
    """The manifest must overwrite neither the binary nor a file the
    benchmark writes."""
    if same_file(binary, output):
        raise ValueError('manifest output aliases the binary')
    for option, value in zip(run_args, run_args[1:]):
        if option in ('-o', '--output', '--json') and same_file(Path(value).resolve(), output):
            raise ValueError('benchmark output aliases the manifest')


def write_manifest(manifest, output):
    """Writes the manifest, owner-only when new; returns its hash."""
    encoded = (json.dumps(manifest, indent=2, sort_keys=True)+'\n').encode()
    fd = os.open(output, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
    with os.fdopen(fd, 'wb') as f:
        f.write(encoded)
    return sha256(encoded)


def create(binary, output, run_args):
    """Writes the manifest and, unless run_args is None, runs the binary
    bound to it; returns the exit status."""
    check_outputs(binary, output, run_args or [])
    manifest = build_manifest(binary)
    digest = write_manifest(manifest, output)
    if run_args is None:
        return 0
    env = dict(os.environ, BRANCH_BENCH_BINARY_SHA256=manifest['binary_sha256'],
               BRANCH_BENCH_MANIFEST_SHA256=digest)
    return subprocess.run([str(binary), *run_args], env=env).returncode


def split_arguments(arguments):
    """This script's arguments, and the benchmark's after "--" or None."""
    if '--' not in arguments:
        return arguments, None
    separator = arguments.index('--')
    return arguments[:separator], arguments[separator+1:]


def main():
    arguments, run_args = split_arguments(sys.argv[1:])
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary')
    parser.add_argument('--output', required=True)
    args = parser.parse_args(arguments)
    try:
        return create(Path(args.binary).resolve(), Path(args.output).resolve(), run_args)
    except (OSError, ValueError, struct.error, subprocess.CalledProcessError) as error:
        print(f'Error creating code manifest: {error}', file=sys.stderr)
        return 1


if __name__ == '__main__':
    sys.exit(main())
