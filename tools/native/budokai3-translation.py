#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Configure the Budokai 3 USA executable for native translation."""
import argparse
import re
import struct
from pathlib import Path

ELF_SHA256 = 'c9e0dc83c434edd6021d88ab38f1b5d2c3cdc2f34e4f438c658e34259699d1b1'
CODE_START, CODE_END = 0x00100000, 0x00470200
TRANSLATED_SDK_ENTRIES = (
    ('sceSdTransToIOP', 0x00117CC0),
    ('sceMpegCreate', 0x00106F48), ('sceMpegReset', 0x00107C88),
    ('sceMpegClearRefBuff', 0x00107F18), ('sceMpegAddCallback', 0x00107D60),
    ('sceIpuSync', 0x00109AF8),
)
RETURN = 0x03E00008


class Image:
    def __init__(self, data):
        if data[:4] != b'\x7fELF':
            raise ValueError('Expected the Budokai 3 ELF executable')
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


def function_starts(image, known):
    def candidate(address):
        if address in known or address % 4 or not CODE_START <= address < CODE_END:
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
    for address in range(CODE_START, CODE_END, 4):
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
    return found


def configure(text, image):
    section = re.search(r'(?ms)^\[general\]\s*\n(.*?)(?=^\[|\Z)', text)
    if not section:
        raise ValueError('Translation configuration has no [general] section')
    body = section.group(1)
    stubs = re.search(r'(?ms)^stubs\s*=\s*\[(.*?)\]', body)
    if stubs:
        values = stubs.group(1)
        for name, address in TRANSLATED_SDK_ENTRIES:
            values = re.sub(rf'"{re.escape(name)}(?:@0x0*{address:x})?"[ \t]*,?', '', values, flags=re.IGNORECASE)
        body = body[:stubs.start(1)] + values + body[stubs.end(1):]
    known = {int(value, 16) for value in re.findall(r'@0x([0-9A-Fa-f]+)"', text)}
    existing = re.search(r'(?ms)^entry_points\s*=\s*\[(.*?)\]', body)
    if existing:
        known |= {int(value, 16) for value in re.findall(r'0x([0-9A-Fa-f]+)', existing.group(1))}
    entries = sorted(function_starts(image, known) | {address for _, address in TRANSLATED_SDK_ENTRIES})
    values = ''.join(f'\n  "0x{address:08X}",' for address in entries if address not in known
                     or address in {a for _, a in TRANSLATED_SDK_ENTRIES})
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
    if hashlib.sha256(data).hexdigest() != ELF_SHA256:
        raise SystemExit('Expected the Budokai 3 USA executable SLUS_209.98')
    text, count = configure(args.config.read_text(), Image(data))
    args.config.write_text(text)
    print(f'Configured {count} Budokai 3 entry points and {len(TRANSLATED_SDK_ENTRIES)} translated SDK routines.')


if __name__ == '__main__':
    main()
