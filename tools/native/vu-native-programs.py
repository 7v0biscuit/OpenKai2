#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Translate the VU1 microprograms on a game disc into native handlers for the vector core."""
import argparse
import importlib.util
import os
from pathlib import Path
import re
import struct

HERE = Path(__file__).resolve().parent
VUOPS = HERE.parents[1] / 'third_party' / 'pcsx2-vu' / 'upstream' / 'pcsx2' / 'VUops.cpp'
MEDIA = ('.SFD', '.ADX', '.PSS', '.STR', '.VAG', '.IRX', '.PCM', '.WAV')
MPG = 0x4A
VU1_INSTRUCTIONS = 2048
UPPER_RESERVED = 0x06000000
FORMAT = 3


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


def microprograms(data):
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
                        found.append(code)
            index = data.find(marker, index + 1)
    return found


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


def handler(tables, lower, upper):
    upper_op = decode_upper(tables, upper)
    if upper_op == 'unknown':
        return None
    if upper & 0x80000000:
        return f'vu1Pair<0x{lower:08x}u,0x{upper:08x}u,VU1{upper_op},VU1regs{upper_op}>'
    lower_op = decode_lower(tables, lower)
    if lower_op == 'unknown':
        return None
    return (f'vu1Pair<0x{lower:08x}u,0x{upper:08x}u,VU1{upper_op},VU1regs{upper_op},'
            f'VU1{lower_op},VU1regs{lower_op}>')


def disc_stamp(discs):
    parts = [f'format={FORMAT}', f'tables={VUOPS.stat().st_size}']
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
    stamp_path = args.output / 'vu1_native_stamp.txt'
    stamp = disc_stamp(args.disc)
    target = args.output / 'vu1_native_pairs.inc'
    if target.exists() and stamp_path.exists() and stamp_path.read_text() == stamp:
        print('VU1 native programs: unchanged')
        return
    iso = load_iso_reader()
    tables = table_entries()
    pairs = set()
    programs = 0
    for disc in args.disc:
        for _, data in disc_files(disc, iso):
            for code in microprograms(data):
                programs += 1
                for i in range(len(code) // 8):
                    pairs.add(struct.unpack_from('<Q', code, i * 8)[0])
    lines = []
    for pair in sorted(pairs):
        name = handler(tables, pair & 0xFFFFFFFF, pair >> 32)
        if name:
            lines.append(f'    {{0x{pair:016x}ull,&{name}}},\n')
    text = ''.join(lines) if lines else '    {0ull,nullptr},\n'
    write_if_changed(target, text)
    write_if_changed(args.output / 'vu1_native_count.inc', f'{len(lines)}u\n')
    stamp_path.write_text(stamp)
    print(f'VU1 native programs: {programs} uploads, {len(lines)} handlers')


if __name__ == '__main__':
    main()
