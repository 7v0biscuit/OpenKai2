import importlib.util
from pathlib import Path
import struct
import sys
import tempfile
import unittest

SPEC = importlib.util.spec_from_file_location(
    'iop_native_modules', Path(__file__).resolve().parents[1] / 'tools/native/iop-native-modules.py')
MODULES = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULES)

TEXT = [0x27BDFFE0, 0x3C020000, 0x24420010, 0x0C000040, 0x00000000, 0x03E00008, 0xDEADBEEF]
RELOCATIONS = [(4, 5), (8, 6), (12, 4), (24, 2)]


def section(name, kind, flags, addr, offset, size, info=0, entsize=0):
    return struct.pack('<IIIIIIIIII', name, kind, flags, addr, offset, size, 0, info, 4, entsize)


def module(elf_type=0xFF80):
    text = b''.join(struct.pack('<I', word) for word in TEXT)
    relocations = b''.join(struct.pack('<II', offset, kind) for offset, kind in RELOCATIONS)
    text_offset = 52
    rel_offset = text_offset + len(text)
    sections_offset = rel_offset + len(relocations)
    sections = (section(0, 0, 0, 0, 0, 0)
                + section(0, MODULES.SHT_PROGBITS, 0x6, 0, text_offset, len(text))
                + section(0, MODULES.SHT_REL, 0, 0, rel_offset, len(relocations), info=1, entsize=8))
    header = (b'\x7fELF\x01\x01\x01' + bytes(9)
              + struct.pack('<HHIIIIIHHHHHH', elf_type, 8, 1, 0, 0, sections_offset, 0, 52, 32, 0, 40, 3, 0))
    return header + text + relocations + sections


def disc(files):
    image = bytearray(2048 * 32)
    image[16 * 2048:16 * 2048 + 6] = b'\x01CD001'
    root_sector, modules_sector, data_sector = 20, 21, 22

    def record(name, sector, size, directory):
        encoded = name.encode('ascii')
        length = 33 + len(encoded) + (1 - len(encoded) % 2)
        entry = bytearray(length)
        entry[0] = length
        struct.pack_into('<I', entry, 2, sector)
        struct.pack_into('<I', entry, 10, size)
        entry[25] = 2 if directory else 0
        entry[32] = len(encoded)
        entry[33:33 + len(encoded)] = encoded
        return bytes(entry)

    root = record('\x00', root_sector, 2048, True) + record('MODULES', modules_sector, 2048, True)
    image[16 * 2048 + 156:16 * 2048 + 156 + 34] = record('\x00', root_sector, 2048, True)[:34]
    image[root_sector * 2048:root_sector * 2048 + len(root)] = root
    listing = b''
    for index, (name, data) in enumerate(files):
        sector = data_sector + index * 2
        image[sector * 2048:sector * 2048 + len(data)] = data
        listing += record(name + ';1', sector, len(data), False)
    image[modules_sector * 2048:modules_sector * 2048 + len(listing)] = listing
    return bytes(image)


class IopNativeModuleTests(unittest.TestCase):
    def test_relocated_fields_are_left_to_the_runtime_word(self):
        patterns = MODULES.module_patterns(module())
        self.assertIn((0, 0x27BDFFE0), patterns)
        self.assertIn((0xFFFF, 0x3C020000), patterns)
        self.assertIn((0xFFFF, 0x24420000), patterns)
        self.assertIn((0x03FFFFFF, 0x0C000000), patterns)
        self.assertIn((0, 0x03E00008), patterns)
        self.assertNotIn((0, 0xDEADBEEF), patterns)
        self.assertEqual(len(patterns), 6)

    def test_non_mips_and_damaged_images_add_nothing(self):
        image = bytearray(module())
        image[18] = 3
        self.assertEqual(MODULES.module_patterns(bytes(image)), set())
        self.assertEqual(MODULES.module_patterns(module()[:40]), set())

    def test_disc_modules_are_found_and_tables_written(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            iso = root / 'game.iso'
            iso.write_bytes(disc([('SOUND.IRX', module()), ('README.TXT', b'text')]))
            found = MODULES.disc_modules(iso)
            self.assertEqual([name for name, _ in found], ['SOUND.IRX'])
            output = root / 'out'
            argv = sys.argv
            sys.argv = ['iop-native-modules.py', '--disc', str(iso), '--output', str(output)]
            try:
                MODULES.main()
            finally:
                sys.argv = argv
            tables = (output / 'iop_native_tables.cpp').read_text()
            self.assertIn('kIopNativeModuleCount = 1u', tables)
            self.assertIn('{0x0000ffffu,kTable1,2u}', tables)
            handlers = ''.join((output / f'iop_native_{shard:02d}.cpp').read_text()
                               for shard in range(MODULES.SHARDS))
            self.assertEqual(handlers.count('core.executeWord'), 6)
            self.assertIn('(word&0x03ffffffu)|0x0c000000u', handlers)

    def test_no_disc_writes_empty_tables(self):
        with tempfile.TemporaryDirectory() as temporary:
            output = Path(temporary)
            argv = sys.argv
            sys.argv = ['iop-native-modules.py', '--output', str(output)]
            try:
                MODULES.main()
            finally:
                sys.argv = argv
            tables = (output / 'iop_native_tables.cpp').read_text()
            self.assertIn('kIopNativeModuleCount = 0u', tables)
            self.assertIn('{0u,nullptr}', tables)


if __name__ == '__main__':
    unittest.main()
