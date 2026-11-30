#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Configure a Budokai USA executable for native translation."""
import argparse
import bisect
import re
import struct
from pathlib import Path

PROFILES = {
    'c9e0dc83c434edd6021d88ab38f1b5d2c3cdc2f34e4f438c658e34259699d1b1': (
        'Budokai 3', 'SLUS_209.98', 0x00470200, (
            ('sceSdTransToIOP', 0x00117CC0),
            ('sceMpegCreate', 0x00106F48), ('sceMpegReset', 0x00107C88),
            ('sceMpegClearRefBuff', 0x00107F18), ('sceMpegAddCallback', 0x00107D60),
            ('sceIpuSync', 0x00109AF8),
        ), (), False),
    'd1bb8ab8063ae97ec05fa2fe52f173b8d944805e500094ed1082b8176dc4bd9b': (
        'Budokai', 'SLUS_205.91', 0x0035DE80, (
            ('sceSdTransToIOP', 0x0010BD50),
        ), (
            ('sceCdDiskReady', 0x0010D030),
        ), True),
}
CODE_START = 0x00100000
_, _, CODE_END, TRANSLATED_SDK_ENTRIES, _, _ = PROFILES['c9e0dc83c434edd6021d88ab38f1b5d2c3cdc2f34e4f438c658e34259699d1b1']
RETURN = 0x03E00008


class Image:
    def __init__(self, data):
        if data[:4] != b'\x7fELF':
            raise ValueError('Expected a Budokai ELF executable')
        offset = struct.unpack_from('<I', data, 0x1C)[0]
        count = struct.unpack_from('<H', data, 0x2C)[0]
        self.data = data
        self.segments = []
        for index in range(count):
            kind, file_offset, address, _, size, _, _ = struct.unpack_from('<7I', data, offset + index * 32)
            if kind == 1:
                self.segments.append((address, file_offset, size))

    def word(self, address):
        for base, offset, size in self.segments:
            if base <= address and address + 4 <= base + size:
                return struct.unpack_from('<I', self.data, offset + address - base)[0]
        return None

    def words(self):
        for base, offset, size in self.segments:
            for at in range(0, size - 3, 4):
                yield struct.unpack_from('<I', self.data, offset + at)[0]


def ends_flow(value):
    return value is not None and (value == RETURN or value >> 26 == 0x02 or value >> 16 == 0x1000)


def function_starts(image, known, code_end=CODE_END, crossing_targets=False):
    def candidate(address):
        if address in known or address % 4 or not CODE_START <= address < code_end:
            return False
        first = image.word(address)
        if first is None:
            return False
        if first >> 16 == 0x27BD and first & 0x8000:
            return True
        back = address - 4
        while image.word(back) == 0 and address - back < 32:
            back -= 4
        return ends_flow(image.word(back)) or ends_flow(image.word(back - 4))

    found = {value for value in image.words() if candidate(value)}
    high = {}
    for address in range(CODE_START, code_end, 4):
        instruction = image.word(address)
        if instruction is None:
            continue
        op = instruction >> 26
        if op in (0x02, 0x03):
            target = (address & 0xF0000000) | ((instruction & 0x03FFFFFF) << 2)
            if candidate(target):
                found.add(target)
        if op == 0x0F:
            high[(instruction >> 16) & 31] = (instruction & 0xFFFF) << 16
        elif op in (0x09, 0x0D) and (instruction >> 21) & 31 in high:
            low = instruction & 0xFFFF
            if op == 0x09 and low & 0x8000:
                low -= 0x10000
            value = (high[(instruction >> 21) & 31] + low) & 0xFFFFFFFF
            if candidate(value):
                found.add(value)
        if op in (0x02, 0x03) or (op == 0 and instruction & 0x3F in (8, 9)):
            high.clear()
    if not crossing_targets:
        return found
    starts = sorted(found | known)
    extra = set()
    for address in range(CODE_START, code_end, 4):
        target = local_branch_target(address, image.word(address))
        if target is None or not CODE_START <= target < code_end:
            continue
        low, high_end = min(address, target), max(address, target)
        index = bisect.bisect_right(starts, low)
        if index < len(starts) and starts[index] <= high_end and target not in known:
            extra.add(target)
    return found | extra


def local_branch_target(address, instruction):
    if instruction is None:
        return None
    op = instruction >> 26
    rt = (instruction >> 16) & 31
    rs = (instruction >> 21) & 31
    branch = op in (0x04, 0x05, 0x06, 0x07, 0x14, 0x15, 0x16, 0x17) or \
        (op == 0x01 and rt in (0x00, 0x01, 0x02, 0x03, 0x10, 0x11, 0x12, 0x13)) or \
        (op == 0x11 and rs == 0x08) or (op == 0x12 and rs == 0x08)
    if not branch:
        return None
    offset = instruction & 0xFFFF
    if offset & 0x8000:
        offset -= 0x10000
    return (address + 4 + offset * 4) & 0xFFFFFFFF


def configure(text, image, sdk_entries=TRANSLATED_SDK_ENTRIES, code_end=CODE_END, extra_stubs=(), crossing_targets=False):
    section = re.search(r'(?ms)^\[general\]\s*\n(.*?)(?=^\[|\Z)', text)
    if not section:
        raise ValueError('Translation configuration has no [general] section')
    body = section.group(1)
    stubs = re.search(r'(?ms)^stubs\s*=\s*\[(.*?)\]', body)
    if stubs:
        values = stubs.group(1)
        for name, address in sdk_entries:
            values = re.sub(rf'"{re.escape(name)}(?:@0x0*{address:x})?"[ \t]*,?', '', values, flags=re.IGNORECASE)
        for name, address in extra_stubs:
            if f'@0x{address:08X}"'.lower() not in values.lower():
                values = values.rstrip() + f'\n  "{name}@0x{address:08X}",\n'
        body = body[:stubs.start(1)] + values + body[stubs.end(1):]
        text = text[:section.start(1)] + body + text[section.end(1):]
        section = re.search(r'(?ms)^\[general\]\s*\n(.*?)(?=^\[|\Z)', text)
        body = section.group(1)
    known = {int(value, 16) for value in re.findall(r'@0x([0-9A-Fa-f]+)"', text)}
    existing = re.search(r'(?ms)^entry_points\s*=\s*\[(.*?)\]', body)
    if existing:
        known |= {int(value, 16) for value in re.findall(r'0x([0-9A-Fa-f]+)', existing.group(1))}
    entries = sorted(function_starts(image, known, code_end, crossing_targets) | {address for _, address in sdk_entries})
    values = ''.join(f'\n  "0x{address:08X}",' for address in entries if address not in known
                     or address in {a for _, a in sdk_entries})
    if existing:
        body = body[:existing.start(1)] + existing.group(1).rstrip() + values + '\n' + body[existing.end(1):]
    else:
        body += '\nentry_points = [' + values + '\n]\n\n'
    return text[:section.start(1)] + body + text[section.end(1):], len(entries)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--config', required=True, type=Path)
    parser.add_argument('--elf', required=True, type=Path)
    args = parser.parse_args()
    import hashlib
    data = args.elf.read_bytes()
    profile = PROFILES.get(hashlib.sha256(data).hexdigest())
    if not profile:
        raise SystemExit('Expected the Budokai USA executable SLUS_205.91 or the Budokai 3 USA executable SLUS_209.98')
    game, _, code_end, sdk_entries, extra_stubs, crossing_targets = profile
    text, count = configure(args.config.read_text(), Image(data), sdk_entries, code_end, extra_stubs, crossing_targets)
    args.config.write_text(text)
    print(f'Configured {count} {game} entry points and {len(sdk_entries)} translated SDK routines.')


if __name__ == '__main__':
    main()
