"""A branch that ends a translated function runs its delay slot."""
import importlib.util
import struct
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('patch_delay_slots', ROOT / 'tools/native/patch-delay-slots.py')
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)

BRANCH = '''void sub_A(uint8_t* rdram, R5900Context* ctx, PS2Runtime *runtime) {
    // 0x10fff8: 0x44831000  mtc1        $v1, $f2
    ctx->pc = 0x10fff8u;
    { uint32_t bits = GPR_U32(ctx, 3); std::memcpy(&ctx->f[2], &bits, sizeof(bits)); }
    // 0x11000c: 0x10000015  b           . + 4 + (0x15 << 2)
    ctx->pc = 0x11000Cu;
    {
        const bool branch_taken_0x11000c = (GPR_U64(ctx, 0) == GPR_U64(ctx, 0));
        if (branch_taken_0x11000c) {
            ctx->pc = 0x110064u;
            return;
        }
    }
    ctx->pc = 0x110014u;
}
'''

CALL = '''void sub_B(uint8_t* rdram, R5900Context* ctx, PS2Runtime *runtime) {
    // 0x101920: 0xc0433d2  jal         func_10CF48
    ctx->pc = 0x101920u;
    SET_GPR_U32(ctx, 31, 0x101928u);
    ctx->pc = 0x10CF48u;
    if (!runtime->dispatchGuestBranch(rdram, ctx, 0x10CF48u, 0x101920u, 0x101928u, PS2Runtime::GuestBranchKind::DirectCall, "JAL")) {
        return;
    }
    ctx->pc = 0x101928u;
}
'''

NEXT = '''void sub_C(uint8_t* rdram, R5900Context* ctx, PS2Runtime *runtime) {
    ctx->pc = 0x110010u;

    // 0x110010: 0x46001006  mov.s       $f0, $f2
    ctx->pc = 0x110010u;
    ctx->f[0] = FPU_MOV_S(ctx->f[2]);
label_110014:
    // 0x110014: 0x0  nop
    ctx->pc = 0x110014u;
}
'''

CALLED = '''void sub_D(uint8_t* rdram, R5900Context* ctx, PS2Runtime *runtime) {
    // 0x101924: 0x2664cd88  addiu       $a0, $s3, -0x3278
    ctx->pc = 0x101924u;
    SET_GPR_S32(ctx, 4, (int32_t)ADD32(GPR_U32(ctx, 19), 4294954376));
    // 0x101928: 0xc040800  jal         func_102000
    ctx->pc = 0x101928u;
}
'''


class Words:
    def __init__(self, words):
        self.words = words

    def word(self, address):
        return self.words.get(address, 0)


def sources():
    return {Path('entry_10fe90_0x110010.cpp'): BRANCH, Path('sub_C_0x110010.cpp'): NEXT,
            Path('sub_B_0x1018d8.cpp'): CALL, Path('sub_D_0x101924.cpp'): CALLED}


PROGRAM = Words({0x110010: 0x46001006, 0x101924: 0x2664cd88})


class PatchDelaySlots(unittest.TestCase):
    def test_a_branch_runs_the_slot_that_starts_the_next_function(self):
        held = sources()
        updated, slot = module.patched(Path('entry_10fe90_0x110010.cpp'), BRANCH, held, PROGRAM)
        self.assertEqual(slot, 0x110010)
        condition = updated.index('const bool branch_taken_0x11000c')
        placed = updated.index('ctx->f[0] = FPU_MOV_S(ctx->f[2]);')
        self.assertLess(condition, placed)
        self.assertLess(placed, updated.index('if (branch_taken_0x11000c)'))
        self.assertIn('// 0x110010: 0x46001006  mov.s       $f0, $f2 (Delay Slot)', updated)
        self.assertNotIn('nop', updated)
        self.assertEqual(module.patched(Path('x.cpp'), updated, held, PROGRAM), (updated, None))

    def test_a_call_sets_its_argument_before_it_calls(self):
        updated, slot = module.patched(Path('sub_B_0x1018d8.cpp'), CALL, sources(), PROGRAM)
        self.assertEqual(slot, 0x101924)
        link = updated.index('SET_GPR_U32(ctx, 31, 0x101928u);')
        argument = updated.index('SET_GPR_S32(ctx, 4,')
        self.assertLess(link, argument)
        self.assertLess(argument, updated.index('dispatchGuestBranch'))

    def test_an_empty_slot_is_left_alone(self):
        empty = Words({})
        self.assertEqual(module.patched(Path('a.cpp'), BRANCH, sources(), empty), (BRANCH, None))

    def test_a_slot_that_holds_a_branch_is_data_and_left_alone(self):
        held = sources()
        held[Path('sub_C_0x110010.cpp')] = NEXT.replace(
            '// 0x110010: 0x46001006  mov.s       $f0, $f2', '// 0x110010: 0x10101010  beq         $zero, $s0, . + 4')
        program = Words({0x110010: 0x10101010})
        self.assertEqual(module.patched(Path('a.cpp'), BRANCH, held, program), (BRANCH, None))

    def test_a_translation_that_differs_from_the_program_is_refused(self):
        with self.assertRaises(ValueError):
            module.patched(Path('a.cpp'), BRANCH, sources(), Words({0x110010: 0x46001007}))

    def test_a_slot_with_no_translation_is_refused(self):
        held = sources()
        del held[Path('sub_C_0x110010.cpp')]
        with self.assertRaises(ValueError):
            module.patched(Path('a.cpp'), BRANCH, held, PROGRAM)

    def test_the_program_is_read_from_the_recompiler_configuration(self):
        with tempfile.TemporaryDirectory() as folder:
            folder = Path(folder)
            header = bytearray(52)
            header[:4] = b'\x7fELF'
            struct.pack_into('<I', header, 0x1c, 52)
            struct.pack_into('<H', header, 0x2c, 1)
            segment = struct.pack('<8I', 1, 84, 0x110000, 0x110000, 32, 32, 5, 4)
            code = bytearray(32)
            struct.pack_into('<I', code, 0x10, 0x46001006)
            (folder / 'game.elf').write_bytes(bytes(header) + segment + bytes(code))
            (folder / 'native.toml').write_text(f'input = "{(folder / "game.elf").as_posix()}"\n')
            (folder / 'output').mkdir()
            program = module.Program(folder / 'output')
            self.assertEqual(program.word(0x110010), 0x46001006)
            self.assertEqual(program.word(0x110000), 0)
            self.assertIsNone(program.word(0x110020))


if __name__ == '__main__':
    unittest.main()
