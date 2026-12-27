#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Translate the VU1 microprograms on a game disc into native handlers for the vector core."""
import argparse
import importlib.util
import os
from pathlib import Path
import re
import struct
import sys
import zlib

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import vu_block_compiler as blocks  # noqa: E402
VUOPS = HERE.parents[1] / 'third_party' / 'pcsx2-vu' / 'upstream' / 'pcsx2' / 'VUops.cpp'
MEDIA = ('.SFD', '.ADX', '.PSS', '.STR', '.VAG', '.IRX', '.PCM', '.WAV')
MPG = 0x4A
VU1_INSTRUCTIONS = 2048
UPPER_RESERVED = 0x06000000
FORMAT = 4
UPLOAD_GAP = 16
SHARDS = 4
CHECK_PROGRAM = b''.join(struct.pack('<II', lower, upper) for lower, upper in (
    (0x10040006, 0x01E31068), (0x10050040, 0x000002FF), (0x81E82B7C, 0x01E7099B), (0x80042772 | 0x780, 0x01E64248),
    (0x81864BBC, 0x01C849FF), (0x2403FFFF, 0x01E04AA0), (0x420F0005, 0x000002FF), (0x8000033C, 0x000002FF),
    (0x520027F9, 0x000002FF), (0x81E5537D, 0x01EA4B2C), (0x800003BF, 0x400002FF), (0x8000033C, 0x000002FF),
    (0x81ED5B3D, 0x01E052DC), (0x48007800, 0x000002FF), (0x03E05804, 0x01EA4BAB)))


def load_iso_reader():
    spec = importlib.util.spec_from_file_location('iop_native_modules', HERE / 'iop-native-modules.py')
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def disc_files(path, iso):
    with open(path, 'rb') as handle:
        descriptor = iso.read_extent(handle, 16, iso.SECTOR)
        if descriptor[1:6] != b'CD001':
            raise SystemExit(f'Not an ISO 9660 disc image: {path}')
        root = descriptor[156:156 + 34]
        pending = [(struct.unpack_from('<I', root, 2)[0], struct.unpack_from('<I', root, 10)[0])]
        seen = set()
        while pending:
            sector, size = pending.pop()
            if sector in seen:
                continue
            seen.add(sector)
            for name, extent, extent_size, directory in iso.directory_entries(handle, sector, size):
                if directory:
                    pending.append((extent, extent_size))
                elif not name.endswith(MEDIA):
                    yield name, iso.read_extent(handle, extent, extent_size)


def uploads(data):
    found = []
    for command in (MPG, MPG | 0x80):
        marker = bytes([command])
        index = data.find(marker, 7)
        while index >= 0:
            offset = index - 3
            if offset % 8 == 4:
                word = struct.unpack_from('<I', data, offset)[0]
                count = (word >> 16) & 0xFF or 256
                address = word & 0xFFFF
                end = offset + 4 + count * 8
                if count >= 4 and address + count <= VU1_INSTRUCTIONS and end <= len(data):
                    code = data[offset + 4:end]
                    if all(struct.unpack_from('<I', code, i * 8 + 4)[0] & UPPER_RESERVED == 0
                           for i in range(count)):
                        found.append((offset, address, code))
            index = data.find(marker, index + 1)
    return sorted(found)


def microprograms(data):
    """Return (address, code) for each program, joining uploads that continue one another."""
    programs = []
    for offset, address, code in uploads(data):
        end = offset + 4 + len(code)
        if programs:
            first, joined, previous_end = programs[-1]
            if first + len(joined) // 8 == address and 0 <= offset - previous_end <= UPLOAD_GAP:
                programs[-1] = (first, joined + code, end)
                continue
        programs.append((address, code, end))
    return [(address, code) for address, code, _ in programs]


def table_entries():
    text = VUOPS.read_text()
    macro = text[text.index('#define _vuTablesMess'):text.index('#define _vuTablesPre')]
    tables = {}
    for name, body in re.findall(r'FNTYPE PREFIX##(\w+)\[\d+\] = \{(.*?)\};', macro, re.S):
        body = re.sub(r'/\*.*?\*/', '', body).replace('\\', '')
        tables[name] = [entry.strip().replace('PREFIX##', '') for entry in body.split(',') if entry.strip()]
    expected = {'_LOWER_OPCODE': 128, '_UPPER_OPCODE': 64, 'LowerOP_OPCODE': 64}
    for name, size in expected.items():
        if len(tables.get(name, ())) != size:
            raise SystemExit(f'Unexpected VU opcode table {name} in {VUOPS}')
    return tables


def decode_upper(tables, code):
    entry = tables['_UPPER_OPCODE'][code & 0x3F]
    if entry.startswith('_UPPER_FD_'):
        entry = tables[entry + '_TABLE'][(code >> 6) & 0x1F]
    return entry


def decode_lower(tables, code):
    entry = tables['_LOWER_OPCODE'][code >> 25]
    if entry == 'LowerOP':
        entry = tables['LowerOP_OPCODE'][code & 0x3F]
    if entry.startswith('LowerOP_T3_'):
        entry = tables[entry + '_OPCODE'][(code >> 6) & 0x1F]
    return entry


def program_hash(code):
    value, mask = 0xCBF29CE484222325, (1 << 64) - 1
    for (word,) in struct.iter_unpack('<Q', code):
        value = ((value ^ word) * 0x9E3779B97F4A7C15) & mask
        value ^= value >> 32
    return value


def generate(programs, tables):
    """Return the program table, the source shards, the original words for tests, and the game program count."""
    shards = [[] for _ in range(SHARDS)]
    declarations, rows, words = [], [], []
    for address, code in [(0, CHECK_PROGRAM), *sorted(programs)]:
        symbol = f'vu{len(rows)}'
        program = blocks.Program(lambda word: decode_upper(tables, word), lambda word: decode_lower(tables, word),
                                 address, code, symbol)
        if not program.entries:
            continue
        try:
            text = program.compile()
        except blocks.Unsupported:
            continue
        smallest = min(shards, key=lambda shard: sum(map(len, shard)))
        smallest.append(text)
        entries = ','.join(f'{pc}u' for pc in program.entries)
        declarations.append(f'void {symbol}(Vu1Run &);\nstatic const uint16_t {symbol}_entries[] = {{{entries}}};\n')
        first = struct.unpack_from('<Q', code)[0]
        rows.append(f'    {{{address}u,{len(code) // 8}u,0x{first:016x}ull,0x{program_hash(code):016x}ull,'
                    f'{symbol}_entries,{len(program.entries)}u,{symbol}}},\n')
        words.append('    {' + ','.join(f'0x{word:x}ull' for (word,) in struct.iter_unpack('<Q', code)) + '},\n')
    table = ''.join(declarations) + 'static const Vu1Program programs[] = {\n' + ''.join(rows) + '};\n'
    return table, ['#include "vector/vu1_program_ops.h"\n' + ''.join(shard) for shard in shards], ''.join(words), len(rows) - 1


def disc_stamp(discs):
    parts = [f'format={FORMAT}', f'tables={VUOPS.stat().st_size}']
    parts += [str(zlib.crc32(Path(name).read_bytes())) for name in (__file__, blocks.__file__)]
    for disc in discs:
        info = os.stat(disc)
        parts.append(f'{disc}:{info.st_size}:{int(info.st_mtime)}')
    return '\n'.join(parts) + '\n'


def write_if_changed(path, text):
    if not path.exists() or path.read_text() != text:
        path.write_text(text)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--disc', type=Path, action='append', default=[])
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    stamp_path = args.output / 'vu1_programs_stamp.txt'
    stamp = disc_stamp(args.disc)
    target = args.output / 'vu1_programs_table.inc'
    if target.exists() and stamp_path.exists() and stamp_path.read_text() == stamp:
        print('VU1 native programs: unchanged')
        return
    iso = load_iso_reader()
    programs = {program for disc in args.disc for _, data in disc_files(disc, iso) for program in microprograms(data)}
    table, shards, words, count = generate(programs, table_entries())
    write_if_changed(target, table)
    write_if_changed(args.output / 'vu1_programs_code.inc', words)
    for index, shard in enumerate(shards):
        write_if_changed(args.output / f'vu1_programs_{index}.cpp', shard)
    stamp_path.write_text(stamp)
    print(f'VU1 native programs: {len(programs)} found, {count} compiled')


if __name__ == '__main__':
    main()
