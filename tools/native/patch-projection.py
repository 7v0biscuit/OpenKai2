#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Apply the aspect correction to the translated USA camera routine."""
import argparse
from pathlib import Path

MARKER = '// OpenKai2: horizontal projection correction at original 0x001317f0.'
ORIGINAL = ('    // 0x1317f0: 0xc6150010  lwc1        $f21, 0x10($s0)\n'
            '    ctx->pc = 0x1317f0u;\n'
            '    { uint32_t bits = READ32(ADD32(GPR_U32(ctx, 16), 16)); float f; std::memcpy(&f, &bits, sizeof(f)); ctx->f[21] = f; }\n')
CORRECTION = ('    '+MARKER+'\n'
              '    if (openkai2::graphics_settings().aspect == 1u) {\n'
              '        ctx->f[21] = FPU_MUL_S(ctx->f[21], 0.75f);\n'
              '        openkai2::note_widescreen_scene();\n'
              '    }\n')
EARLIER_CORRECTION = ('    '+MARKER+'\n'
                      '    if (openkai2::graphics_settings().aspect == 1u)\n'
                      '        ctx->f[21] = FPU_MUL_S(ctx->f[21], 0.75f);\n')

BUDOKAI1_MARKER = '// OpenKai2: horizontal projection correction at original 0x0013d6d8.'
BUDOKAI1_ORIGINAL = ('    // 0x13d6d8: 0xc49b0010  lwc1        $f27, 0x10($a0)\n'
                     '    ctx->pc = 0x13d6d8u;\n'
                     '    { uint32_t bits = READ32(ADD32(GPR_U32(ctx, 4), 16)); float f; std::memcpy(&f, &bits, sizeof(f)); ctx->f[27] = f; }\n')
BUDOKAI1_CORRECTION = ('    '+BUDOKAI1_MARKER+'\n'
                       '    if (openkai2::graphics_settings().aspect == 1u) {\n'
                       '        ctx->f[27] = FPU_MUL_S(ctx->f[27], 0.75f);\n'
                       '        openkai2::note_widescreen_scene();\n'
                       '    }\n')

BUDOKAI3_MARKER = '// OpenKai2: horizontal projection correction at original 0x00131f50.'
BUDOKAI3_ORIGINAL = ('    // 0x131f50: 0xc6150010  lwc1        $f21, 0x10($s0)\n'
                     '    ctx->pc = 0x131f50u;\n'
                     '    { uint32_t bits = READ32(ADD32(GPR_U32(ctx, 16), 16)); float f; std::memcpy(&f, &bits, sizeof(f)); ctx->f[21] = f; }\n')
BUDOKAI3_CORRECTION = ('    '+BUDOKAI3_MARKER+'\n'
                       '    if (openkai2::graphics_settings().aspect == 1u) {\n'
                       '        ctx->f[21] = FPU_MUL_S(ctx->f[21], 0.75f);\n'
                       '        openkai2::note_widescreen_scene();\n'
                       '    }\n')

GAMES = {
    'budokai2': ('sub_001317A0_0x1317a0.cpp', MARKER, ORIGINAL, CORRECTION, '0x001317f0'),
    'budokai1': ('sub_0013D6A0_0x13d6a0.cpp', BUDOKAI1_MARKER, BUDOKAI1_ORIGINAL, BUDOKAI1_CORRECTION, '0x0013d6d8'),
    'budokai3': ('sub_00131F00_0x131f00.cpp', BUDOKAI3_MARKER, BUDOKAI3_ORIGINAL, BUDOKAI3_CORRECTION, '0x00131f50'),
}


def patch_projection(text, game='budokai2'):
    _, marker, original, correction, address = GAMES[game]
    if text.count(original) != 1:
        raise ValueError(f'Camera load at {address} is missing or ambiguous')
    if game == 'budokai2' and text.count(marker) == 1 and original + EARLIER_CORRECTION in text:
        return text.replace(original + EARLIER_CORRECTION, original + correction)
    if marker in text:
        if text.count(marker) != 1 or original + correction not in text:
            raise ValueError('Camera correction differs from the expected sequence')
        return text
    return '#include "graphics_settings.h"\n' + text.replace(original, original + correction)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--directory', required=True, type=Path)
    parser.add_argument('--game', choices=sorted(GAMES), default='budokai2')
    args = parser.parse_args()
    path = args.directory / GAMES[args.game][0]
    original = path.read_text()
    corrected = patch_projection(original, args.game)
    if original != corrected:
        path.write_text(corrected)
    print('Verified optional 16:9 horizontal camera correction.')


if __name__ == '__main__':
    main()
