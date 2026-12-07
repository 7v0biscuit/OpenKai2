#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Restart Budokai 1 stereo music streams only once every channel has drained."""
import argparse
from pathlib import Path

FILENAME = 'sub_001318D0_0x1318d0.cpp'
MARKER = '    int okStartPass = 1;\n'
EDITS = (
    ('void sub_001318D0_0x1318d0(uint8_t* rdram, R5900Context* ctx, PS2Runtime *runtime) {\n',
     MARKER + '    bool okAllReady = false;\n'),
    ('label_131910:\n',
     '    okStartPass = 1;\n'
     '    okAllReady = true;\n'),
    ('    SET_GPR_U64(ctx, 7, (uint64_t)GPR_U64(ctx, 29) + (uint64_t)GPR_U64(ctx, 0));\n'
     'label_131964:\n',
     None),
    ('label_131a3c:\n',
     '    if (okStartPass == 1) {\n'
     '        okStartPass = 2;\n'
     '        if (okAllReady) {\n'
     '            SET_GPR_U64(ctx, 21, 0);\n'
     '            SET_GPR_S32(ctx, 18, (int32_t)ADD32(GPR_U32(ctx, 17), 16));\n'
     '            ctx->pc = 0x131918u;\n'
     '            goto label_131918;\n'
     '        }\n'
     '    }\n'),
)
CHECK = ('    if (okStartPass == 1) {\n'
         '        if (GPR_U32(ctx, 2) != GPR_U32(ctx, 3))\n'
         '            okAllReady = false;\n'
         '        ctx->pc = 0x131A2Cu;\n'
         '        goto label_131a2c;\n'
         '    }\n')


def replacement(anchor, insertion):
    if insertion is None:
        head, label = anchor.rsplit('label_', 1)
        return head + CHECK + 'label_' + label
    return anchor + insertion


def patch_music_stream(text):
    replacements = [replacement(anchor, insertion) for anchor, insertion in EDITS]
    if MARKER in text:
        if text.count(MARKER) != 1 or any(text.count(r) != 1 for r in replacements):
            raise ValueError('Music stream start differs from the expected sequence')
        return text
    for (anchor, _), patched in zip(EDITS, replacements):
        if text.count(anchor) != 1:
            raise ValueError('Music stream start loop at 0x001318d0 is missing or ambiguous')
        text = text.replace(anchor, patched)
    return text


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--directory', required=True, type=Path)
    args = parser.parse_args()
    path = args.directory / FILENAME
    original = path.read_text()
    patched = patch_music_stream(original)
    if patched != original:
        path.write_text(patched)
    print('Verified stereo music streams restart only once every channel has drained.')


if __name__ == '__main__':
    main()
