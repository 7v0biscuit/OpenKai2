# SPDX-License-Identifier: GPL-3.0-only
import importlib.util
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / 'tools/native/game-translation.py'
SPEC = importlib.util.spec_from_file_location('budokai3_translation', SCRIPT)
TRANSLATION = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(TRANSLATION)

BASE = 0x00160000


def elf(words):
    payload = b''.join(struct.pack('<I', word) for word in words)
    header = bytearray(0x34)
    header[:4] = b'\x7fELF'
    struct.pack_into('<I', header, 0x1C, 0x34)
    struct.pack_into('<H', header, 0x2C, 1)
    program = struct.pack('<7I', 1, 0x54, BASE, BASE, len(payload), len(payload), 5) + b'\0' * 4
    return bytes(header) + program + payload


CONFIG = '''[general]
input = "SLUS_209.98"
stubs = [
  "sceSdTransToIOP@0x00117CC0",
  "sceSdRemote@0x00117D68",
  "sceMpegCreate@0x00106F48",
]
entry_points = [
  "0x00100008",
]

[mmio]
'''


class Budokai3TranslationTest(unittest.TestCase):
    def test_extra_stub_is_not_translated(self):
        image = TRANSLATION.Image(elf([0x03E00008, 0, 0x27BDFFF0, 0, 0x03E00008, 0]))
        stub = BASE + 8
        text, _ = TRANSLATION.configure(CONFIG, image, extra_stubs=(('sceCdDiskReady', stub),))
        self.assertIn(f'"sceCdDiskReady@0x{stub:08X}"', text)
        self.assertNotIn(f'  "0x{stub:08X}",', text)

    def test_pointer_table_leaf_and_translated_sdk(self):
        leaf = BASE + 0x10
        image = TRANSLATION.Image(elf([
            0x03E00008, 0, 0x0805BFD0, 0,
            0x03E00008, 0x0000102D, 0, 0,
            leaf, 0, 0, 0,
        ]))
        text, count = TRANSLATION.configure(CONFIG, image)
        self.assertNotIn('sceSdTransToIOP@', text)
        self.assertNotIn('sceMpegCreate@', text)
        self.assertIn('sceSdRemote@0x00117D68', text)
        self.assertIn(f'"0x{leaf:08X}"', text)
        self.assertIn('"0x00117CC0"', text)
        self.assertIn('"0x00100008"', text)
        self.assertIn('[mmio]', text)
        self.assertGreaterEqual(count, len(TRANSLATION.TRANSLATED_SDK_ENTRIES) + 1)

    def test_tail_jump_target(self):
        target = 0x00107BA0
        jump = 0x08000000 | (target >> 2)
        words = [0] * 0x200
        image = TRANSLATION.Image(elf(words))
        image.segments.append((0x00107B90, len(image.data), 0x20))
        image.data += struct.pack('<8I', 0x03E00008, 0x27BD0010, 0x03E00008, 0x24020001, 0x24C30013, 0, 0, 0)
        image.segments.append((0x00180000, len(image.data), 8))
        image.data += struct.pack('<2I', jump, 0)
        self.assertIn(target, TRANSLATION.function_starts(image, set()))

    def test_padded_thunk_after_return(self):
        thunk = BASE + 0x20
        image = TRANSLATION.Image(elf([
            0x27BDFFE0, 0, 0x03E00008, 0x27BD0020,
            0, 0, 0, 0,
            0x08099C24, 0x8C840030, 0, 0,
            thunk, 0, 0, 0,
        ]))
        self.assertIn(thunk, TRANSLATION.function_starts(image, set()))

    def test_rejects_other_executables(self):
        with tempfile.TemporaryDirectory() as folder:
            config = Path(folder) / 'native.toml'
            config.write_text(CONFIG)
            binary = Path(folder) / 'SLUS_209.98'
            binary.write_bytes(elf([0x03E00008, 0]))
            result = subprocess.run([sys.executable, SCRIPT, '--config', config, '--elf', binary],
                                    capture_output=True, text=True)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn('Budokai 3 USA executable', result.stderr)
            self.assertEqual(config.read_text(), CONFIG)


if __name__ == '__main__':
    unittest.main()
