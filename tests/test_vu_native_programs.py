import contextlib
import importlib.util
import io
from pathlib import Path
import struct
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location('vu_native_programs', ROOT / 'tools/native/vu-native-programs.py')
PROGRAMS = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(PROGRAMS)
sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_iop_native_modules import disc

UPPER_NOP = 0x000002FF
LOWER_MOVE = 0x8000033C


def upload(pairs, address=0, command=PROGRAMS.MPG):
    code = b''.join(struct.pack('<II', lower, upper) for lower, upper in pairs)
    return struct.pack('<I', (command << 24) | (len(pairs) << 16) | address) + code


def placed(payload):
    return bytes(12) + payload + bytes(8)


class VuNativeProgramTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tables = PROGRAMS.table_entries()

    def test_pairs_decode_to_interpreter_functions(self):
        self.assertEqual(PROGRAMS.handler(self.tables, LOWER_MOVE, UPPER_NOP),
                         'vu1Pair<0x8000033cu,0x000002ffu,VU1MI_NOP,VU1regsMI_NOP,VU1MI_MOVE,VU1regsMI_MOVE>')
        self.assertEqual(PROGRAMS.decode_upper(self.tables, 0x01EF1080), 'MI_ADDx')

    def test_immediate_pairs_keep_only_the_upper_operation(self):
        self.assertEqual(PROGRAMS.handler(self.tables, 0x3F800000, UPPER_NOP | 0x80000000),
                         'vu1Pair<0x3f800000u,0x800002ffu,VU1MI_NOP,VU1regsMI_NOP>')

    def test_unknown_operations_are_left_to_the_interpreter(self):
        unknown = self.tables['_UPPER_OPCODE'].index('unknown')
        self.assertIsNone(PROGRAMS.handler(self.tables, LOWER_MOVE, unknown))

    def test_uploads_are_found_at_vifcode_alignment(self):
        pairs = [(LOWER_MOVE, UPPER_NOP)] * 4
        self.assertEqual(len(PROGRAMS.microprograms(placed(upload(pairs)))), 1)
        self.assertEqual(len(PROGRAMS.microprograms(placed(upload(pairs, command=PROGRAMS.MPG | 0x80)))), 1)
        self.assertEqual(PROGRAMS.microprograms(bytes(8) + upload(pairs) + bytes(8)), [])

    def test_implausible_uploads_are_rejected(self):
        pairs = [(LOWER_MOVE, UPPER_NOP)] * 4
        self.assertEqual(PROGRAMS.microprograms(placed(upload(pairs[:3]))), [])
        self.assertEqual(PROGRAMS.microprograms(placed(upload(pairs, address=2046))), [])
        reserved = [(LOWER_MOVE, UPPER_NOP | PROGRAMS.UPPER_RESERVED)] + pairs[1:]
        self.assertEqual(PROGRAMS.microprograms(placed(upload(reserved))), [])
        self.assertEqual(PROGRAMS.microprograms(placed(upload(pairs))[:-16]), [])

    def run_generator(self, *arguments):
        with contextlib.redirect_stdout(io.StringIO()) as output:
            argv = sys.argv
            sys.argv = ['vu-native-programs.py', *arguments]
            try:
                PROGRAMS.main()
            finally:
                sys.argv = argv
        return output.getvalue()

    def test_disc_programs_become_handler_tables(self):
        program = placed(upload([(LOWER_MOVE, UPPER_NOP)] * 3 + [(0x3F800000, UPPER_NOP | 0x80000000)]))
        with tempfile.TemporaryDirectory() as folder:
            image = Path(folder) / 'game.iso'
            image.write_bytes(disc([('DATA.BIN', program), ('MOVIE.SFD', program)]))
            out = Path(folder) / 'out'
            self.assertIn('1 uploads, 2 handlers', self.run_generator('--disc', str(image), '--output', str(out)))
            self.assertEqual((out / 'vu1_native_count.inc').read_text(), '2u\n')
            table = (out / 'vu1_native_pairs.inc').read_text()
            self.assertIn('{0x000002ff8000033cull,&vu1Pair<', table)
            self.assertIn('{0x800002ff3f800000ull,&vu1Pair<', table)
            self.assertIn('unchanged', self.run_generator('--disc', str(image), '--output', str(out)))

    def test_builds_without_a_disc_have_an_empty_table(self):
        with tempfile.TemporaryDirectory() as folder:
            out = Path(folder)
            self.assertIn('0 handlers', self.run_generator('--output', str(out)))
            self.assertEqual((out / 'vu1_native_count.inc').read_text(), '0u\n')
            self.assertEqual((out / 'vu1_native_pairs.inc').read_text(), '    {0ull,nullptr},\n')


if __name__ == '__main__':
    unittest.main()
