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
END = 0x40000000


def upload(pairs, address=0, command=PROGRAMS.MPG):
    code = b''.join(struct.pack('<II', lower, upper) for lower, upper in pairs)
    return struct.pack('<I', (command << 24) | (len(pairs) << 16) | address) + code


def placed(payload):
    return bytes(12) + payload + bytes(8)


class VuNativeProgramTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tables = PROGRAMS.table_entries()

    def compiled(self, pairs, address=0):
        program = PROGRAMS.blocks.Program(lambda word: PROGRAMS.decode_upper(self.tables, word),
                                          lambda word: PROGRAMS.decode_lower(self.tables, word), address,
                                          b''.join(struct.pack('<II', *pair) for pair in pairs), 'vu')
        return program, program.compile() if program.entries else ''

    def test_operations_are_decoded(self):
        self.assertEqual(PROGRAMS.decode_upper(self.tables, 0x01EF1080), 'MI_ADDx')
        self.assertEqual(PROGRAMS.decode_lower(self.tables, LOWER_MOVE), 'MI_MOVE')

    def test_division_result_is_used_only_after_it_is_ready(self):
        divide, wait, add_q = 0x81864BBC, 0x800003BF, 0x01E04AA0
        end = [(LOWER_MOVE, UPPER_NOP | END), (LOWER_MOVE, UPPER_NOP)]
        _, early = self.compiled([(divide, UPPER_NOP), (LOWER_MOVE, add_q), *end])
        _, waited = self.compiled([(divide, UPPER_NOP), (wait, UPPER_NOP), (LOWER_MOVE, add_q), *end])
        self.assertLess(early.index('vuFill1(q)'), early.index('q=qn;', early.index('qn=vuDiv')))
        self.assertGreater(waited.index('vuFill1(q)'), waited.index('q=qn;', waited.index('qn=vuDiv')))
        self.assertIn('cy-=11;', waited)

    def test_programs_resume_after_an_end_bit(self):
        pairs = [(LOWER_MOVE, UPPER_NOP | END), (LOWER_MOVE, UPPER_NOP)] * 2
        program, text = self.compiled(pairs, address=8)
        self.assertEqual(program.entries, [8, 10])
        self.assertIn('run.pc=0xau;goto finished;', text)

    def test_returns_follow_a_copied_link_register(self):
        copy_link, back = 0x80007870 | 4 << 6, 0x48002000
        nop = (LOWER_MOVE, UPPER_NOP)
        program, text = self.compiled([(0x420F0003, UPPER_NOP), nop, (LOWER_MOVE, UPPER_NOP | END), nop,
                                       (copy_link, UPPER_NOP), (back, UPPER_NOP), nop])
        self.assertEqual(program.returns, [(4, 2)])
        self.assertIn('case 0x2u: goto', text)

    def test_unsupported_operations_are_left_to_the_recompiler(self):
        unknown = self.tables['_UPPER_OPCODE'].index('unknown')
        program, _ = self.compiled([(LOWER_MOVE, unknown)] * 4)
        self.assertEqual(program.entries, [])

    def test_consecutive_uploads_form_one_program(self):
        pairs = [(LOWER_MOVE, UPPER_NOP)] * 5
        data = placed(upload(pairs) + bytes(4) + upload(pairs, address=5) + bytes(4) + upload(pairs, address=64))
        found = PROGRAMS.microprograms(data)
        self.assertEqual([(address, len(code) // 8) for address, code in found], [(0, 10), (64, 5)])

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

    def test_disc_programs_are_compiled(self):
        program = placed(upload([(LOWER_MOVE, UPPER_NOP)] * 2 +
                                [(0x3F800000, UPPER_NOP | END | 0x80000000), (LOWER_MOVE, UPPER_NOP)]))
        with tempfile.TemporaryDirectory() as folder:
            image = Path(folder) / 'game.iso'
            image.write_bytes(disc([('DATA.BIN', program), ('MOVIE.SFD', program)]))
            out = Path(folder) / 'out'
            self.assertIn('1 found, 1 compiled', self.run_generator('--disc', str(image), '--output', str(out)))
            sources = ''.join((out / f'vu1_programs_{i}.cpp').read_text() for i in range(PROGRAMS.SHARDS))
            self.assertIn('void vu1(Vu1Run &run)', sources)
            self.assertIn('0x3f800000u', sources)
            self.assertIn('vu1_entries,1u,vu1}', (out / 'vu1_programs_table.inc').read_text())
            self.assertIn('unchanged', self.run_generator('--disc', str(image), '--output', str(out)))

    def test_builds_without_a_disc_hold_only_the_check_program(self):
        with tempfile.TemporaryDirectory() as folder:
            self.assertIn('0 compiled', self.run_generator('--output', folder))
            table = (Path(folder) / 'vu1_programs_table.inc').read_text()
            self.assertEqual(table.count('_entries,'), 1)
            self.assertEqual((Path(folder) / 'vu1_programs_code.inc').read_text().count('{'), 1)


if __name__ == '__main__':
    unittest.main()
