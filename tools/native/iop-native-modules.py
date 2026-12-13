#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Translate the IOP modules on a game disc into native handlers for the IOP core."""
import argparse
from pathlib import Path
import struct

SECTOR = 2048
SHARDS = 16
SHF_EXECINSTR = 0x4
SHT_PROGBITS = 1
SHT_REL = 9
IOP_RELOCATABLE = (0xFF80, 0xFF81)
RELOCATION_MASKS = {1: 0xFFFF, 4: 0x03FFFFFF, 5: 0xFFFF, 6: 0xFFFF}
TABLE_MASKS = (0, 0xFFFF, 0x03FFFFFF)


def read_extent(handle, sector, size):
    handle.seek(sector * SECTOR)
    return handle.read(size)


def directory_entries(handle, sector, size):
    data = read_extent(handle, sector, size)
    offset = 0
    while offset < len(data):
        length = data[offset]
        if length == 0:
            offset = (offset // SECTOR + 1) * SECTOR
            continue
        record = data[offset:offset + length]
        extent = struct.unpack_from('<I', record, 2)[0]
        extent_size = struct.unpack_from('<I', record, 10)[0]
        flags = record[25]
        name_length = record[32]
        name = record[33:33 + name_length].decode('ascii', 'replace').split(';')[0]
        if name not in ('\x00', '\x01'):
            yield name.upper(), extent, extent_size, bool(flags & 2)
        offset += length


def disc_modules(path):
    with open(path, 'rb') as handle:
        descriptor = read_extent(handle, 16, SECTOR)
        if descriptor[1:6] != b'CD001':
            raise SystemExit(f'Not an ISO 9660 disc image: {path}')
        root = descriptor[156:156 + 34]
        root_sector = struct.unpack_from('<I', root, 2)[0]
        root_size = struct.unpack_from('<I', root, 10)[0]
        modules = []
        pending = [(root_sector, root_size)]
        seen = set()
        while pending:
            sector, size = pending.pop()
            if sector in seen:
                continue
            seen.add(sector)
            for name, extent, extent_size, directory in directory_entries(handle, sector, size):
                if directory:
                    pending.append((extent, extent_size))
                elif name.endswith('.IRX'):
                    modules.append((name, read_extent(handle, extent, extent_size)))
        return modules


def module_patterns(image):
    if len(image) < 52 or image[:4] != b'\x7fELF' or image[4] != 1 or image[5] != 1:
        return set()
    elf_type, machine = struct.unpack_from('<HH', image, 16)
    if machine != 8:
        return set()
    shoff = struct.unpack_from('<I', image, 32)[0]
    shentsize, shnum = struct.unpack_from('<HH', image, 46)
    if shentsize < 40 or shoff + shentsize * shnum > len(image):
        return set()
    sections = []
    for index in range(shnum):
        values = struct.unpack_from('<IIIIIIIIII', image, shoff + index * shentsize)
        sections.append(dict(zip(('name', 'type', 'flags', 'addr', 'offset', 'size',
                                  'link', 'info', 'align', 'entsize'), values)))
    masks = {}
    relocatable = elf_type in IOP_RELOCATABLE
    for section in sections:
        if section['type'] != SHT_REL or section['offset'] + section['size'] > len(image):
            continue
        target = sections[section['info']] if section['info'] < len(sections) else None
        for entry in range(section['offset'], section['offset'] + section['size'] - 7, 8):
            offset, info = struct.unpack_from('<II', image, entry)
            place = offset if relocatable or target is None else target['addr'] + offset
            masks[place] = masks.get(place, 0) | RELOCATION_MASKS.get(info & 0xFF, 0xFFFFFFFF)
    patterns = set()
    for section in sections:
        if (section['type'] != SHT_PROGBITS or not section['flags'] & SHF_EXECINSTR
                or section['offset'] + section['size'] > len(image)):
            continue
        for position in range(0, section['size'] & ~3, 4):
            word = struct.unpack_from('<I', image, section['offset'] + position)[0]
            mask = masks.get(section['addr'] + position, 0)
            if mask not in TABLE_MASKS:
                continue
            patterns.add((mask, word & ~mask & 0xFFFFFFFF))
    return patterns


def handler_body(mask, fixed):
    if mask == 0:
        return f'return core.executeWord(cpu,0x{fixed:08x}u);'
    return f'return core.executeWord(cpu,(word&0x{mask:08x}u)|0x{fixed:08x}u);'


def write_if_changed(path, text):
    if not path.exists() or path.read_text() != text:
        path.write_text(text)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--disc', type=Path, action='append', default=[])
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    patterns = set()
    names = []
    for disc in args.disc:
        for name, image in disc_modules(disc):
            found = module_patterns(image)
            if found:
                names.append(name)
                patterns |= found
    ordered = sorted(patterns, key=lambda item: (item[0], item[1]))
    args.output.mkdir(parents=True, exist_ok=True)
    header = '#include "emulator/core/iop_cpu_exec.h"\n#include "emulator/core/iop_native_modules.h"\n\nnamespace ps2x::iop::detail\n{\n'
    for shard in range(SHARDS):
        lines = [header]
        for index in range(shard, len(ordered), SHARDS):
            mask, fixed = ordered[index]
            unused = '' if mask else '[[maybe_unused]] '
            lines.append(f'    bool iopNative{index}(IopCpuCore &core,IopCpuState &cpu,{unused}uint32_t word)\n'
                         f'    {{\n        {handler_body(mask, fixed)}\n    }}\n')
        lines.append('}\n')
        write_if_changed(args.output / f'iop_native_{shard:02d}.cpp', ''.join(lines))
    lines = ['#include "emulator/core/iop_native_modules.h"\n\nnamespace ps2x::iop::detail\n{\n']
    for index in range(len(ordered)):
        lines.append(f'    bool iopNative{index}(IopCpuCore &,IopCpuState &,uint32_t);\n')
    for table, table_mask in enumerate(TABLE_MASKS):
        entries = [(fixed, index) for index, (mask, fixed) in enumerate(ordered) if mask == table_mask]
        lines.append(f'    static const IopNativePattern kTable{table}[] = {{\n')
        lines.extend(f'        {{0x{fixed:08x}u,&iopNative{index}}},\n' for fixed, index in entries)
        if not entries:
            lines.append('        {0u,nullptr},\n')
        lines.append('    };\n')
    lines.append('    const IopNativeTable kIopNativeTables[] = {\n')
    for table, table_mask in enumerate(TABLE_MASKS):
        count = sum(1 for mask, _ in ordered if mask == table_mask)
        lines.append(f'        {{0x{table_mask:08x}u,kTable{table},{count}u}},\n')
    lines.append('    };\n')
    lines.append(f'    const uint32_t kIopNativeTableCount = {len(TABLE_MASKS)}u;\n')
    lines.append(f'    const uint32_t kIopNativeModuleCount = {len(names)}u;\n}}\n')
    write_if_changed(args.output / 'iop_native_tables.cpp', ''.join(lines))
    print(f'IOP native modules: {len(names)} modules, {len(ordered)} handlers')


if __name__ == '__main__':
    main()
