#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Run the delay slot of a branch that ends a translated function.

When a function is split right after a branch, the instruction in that
branch's delay slot starts the next function. The recompiler then emits the
branch with an empty delay slot, so the slot's instruction never runs on that
path. This copies the slot's translation from the function that holds it into
the branch, at the point where the recompiler places a delay slot.
"""
import argparse
from pathlib import Path
import re
import struct

ANNOTATION = re.compile(r'^    // 0x([0-9a-f]+): 0x([0-9a-f]+)\s+(\S+)(.*)$', re.M)
BRANCHES = {'b', 'beq', 'bne', 'blez', 'bgtz', 'bltz', 'bgez', 'bltzal', 'bgezal',
            'bc1t', 'bc1f', 'j', 'jal', 'jr', 'jalr'}
LIKELY = {'beql', 'bnel', 'blezl', 'bgtzl', 'bltzl', 'bgezl', 'bltzall', 'bgezall', 'bc1tl', 'bc1fl'}
PROGRAM_COUNTER = re.compile(r'^    ctx->pc = 0x[0-9a-fA-F]+u;$')


class Program:
    def __init__(self, directory):
        config = (directory.parent / 'native.toml').read_text()
        found = re.search(r'^input\s*=\s*"([^"]+)"', config, re.M)
        if not found:
            raise SystemExit(f'No input program is named in {directory.parent / "native.toml"}')
        self.image = Path(found[1]).read_bytes()
        if self.image[:4] != b'\x7fELF':
            raise SystemExit(f'{found[1]} is not an ELF program')
        table, count = struct.unpack_from('<I', self.image, 0x1c)[0], struct.unpack_from('<H', self.image, 0x2c)[0]
        self.segments = []
        for index in range(count):
            kind, offset, address, _, size = struct.unpack_from('<5I', self.image, table + index * 32)
            if kind == 1:
                self.segments.append((address, offset, size))

    def word(self, address):
        for start, offset, size in self.segments:
            if start <= address and address + 4 <= start + size:
                return struct.unpack_from('<I', self.image, offset + address - start)[0]
        return None


def translation(sources, address):
    marker = re.compile(rf'^    // 0x{address:x}: 0x([0-9a-f]+)\s+(\S+)(.*)$', re.M)
    suffix = f'_0x{address:x}.cpp'
    ordered = [path for path in sources if path.name.endswith(suffix)]
    ordered += [path for path in sources if not path.name.endswith(suffix)]
    for path in ordered:
        source = sources[path]
        for mark in marker.finditer(source):
            if '(Delay Slot)' in mark[3]:
                continue
            body = []
            for line in source[mark.end() + 1:].split('\n', 64):
                if line.startswith('    // 0x') or line.startswith('label_') or line.startswith('}'):
                    break
                if line.strip() and not PROGRAM_COUNTER.match(line):
                    body.append(line)
            return mark[0].strip(), mark[2], int(mark[1], 16), body
    return None


def insertion_point(source, branch, mnemonic, start):
    window = source[start:start + 1600]
    if mnemonic in ('jal', 'jalr'):
        pattern = re.compile(r'^    SET_GPR_U32\(ctx, 31, 0x[0-9a-fA-F]+u\);\n', re.M)
        indent = '    '
    elif mnemonic in ('jr', 'j'):
        pattern = re.compile(r'^        const uint32_t jumpTarget = [^\n]*;\n', re.M)
        indent = '        '
    else:
        pattern = re.compile(rf'^        const bool branch_taken_0x{branch:x} = [^\n]*;\n', re.M)
        indent = '        '
    found = pattern.search(window)
    if not found:
        raise ValueError(f'Cannot place the delay slot of the branch at 0x{branch:x}')
    return start + found.end(), indent


def patched(path, source, sources, program):
    marks = list(ANNOTATION.finditer(source))
    if not marks:
        return source, None
    last = marks[-1]
    branch, mnemonic = int(last[1], 16), last[3]
    if mnemonic not in BRANCHES and mnemonic not in LIKELY:
        return source, None
    slot = branch + 4
    if f'// 0x{slot:x}:' in source[last.end():]:
        return source, None
    if not program.word(slot):
        return source, None
    held = translation(sources, slot)
    if held is None:
        raise ValueError(f'{path.name}: no translation holds the delay slot at 0x{slot:x}')
    annotation, slot_mnemonic, word, body = held
    if word != program.word(slot):
        raise ValueError(f'{path.name}: the translation of 0x{slot:x} does not match the program')
    if slot_mnemonic in BRANCHES or slot_mnemonic in LIKELY:
        return source, None
    if mnemonic in LIKELY:
        raise ValueError(f'{path.name}: the likely branch at 0x{branch:x} needs its delay slot placed')
    for line in body:
        if 'return' in line or 'goto ' in line or 'dispatchGuestBranch' in line:
            raise ValueError(f'{path.name}: the delay slot at 0x{slot:x} transfers control')
    at, indent = insertion_point(source, branch, mnemonic, last.end())
    block = [f'ctx->pc = 0x{slot:X}u;', 'ctx->in_delay_slot = true;', f'ctx->branch_pc = 0x{branch:X}u;',
             f'{annotation} (Delay Slot)'] + [line[4:] if line.startswith('    ') else line for line in body]
    block.append('ctx->in_delay_slot = false;')
    text = ''.join(f'{indent}{line}\n' for line in block)
    return source[:at] + text + source[at:], slot


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--directory', type=Path, required=True)
    args = parser.parse_args()
    paths = sorted(args.directory.glob('*.cpp'))
    program = Program(args.directory)
    sources = {path: path.read_text() for path in paths}
    placed = []
    for path, source in sources.items():
        updated, slot = patched(path, source, sources, program)
        if updated != source:
            path.write_text(updated)
        if slot is not None:
            placed.append(slot)
    print(f'Placed {len(placed)} delay slots that start the next translated function: '
          + (', '.join(f'0x{slot:x}' for slot in placed) or 'none'))


if __name__ == '__main__':
    main()
