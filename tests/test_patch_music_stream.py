# SPDX-License-Identifier: GPL-3.0-only
import importlib.util
from pathlib import Path
import unittest

spec = importlib.util.spec_from_file_location('music_stream', Path(__file__).parents[1] / 'tools/native/patch-music-stream.py')
MUSIC_STREAM = importlib.util.module_from_spec(spec)
spec.loader.exec_module(MUSIC_STREAM)


def source():
    return ''.join(anchor + '    // body\n' for anchor, _ in MUSIC_STREAM.EDITS)


class MusicStreamPatch(unittest.TestCase):
    def test_channels_start_only_after_a_full_check_pass(self):
        patched = MUSIC_STREAM.patch_music_stream(source())
        self.assertEqual(MUSIC_STREAM.patch_music_stream(patched), patched)
        self.assertEqual(patched.count('int okStartPass = 1;'), 1)
        self.assertLess(patched.index('okAllReady = false;\n        ctx->pc'), patched.index('label_131964:'))
        self.assertLess(patched.index('label_131a3c:'), patched.index('goto label_131918;'))
        self.assertLess(patched.index('label_131910:\n    okStartPass = 1;'), patched.index('label_131964:'))

    def test_missing_or_changed_loop_fails(self):
        text = source()
        for broken in ('', text.replace('label_131a3c:', 'label_131a40:'), text + 'label_131910:\n'):
            with self.subTest(text=broken[:40]), self.assertRaises(ValueError):
                MUSIC_STREAM.patch_music_stream(broken)
        patched = MUSIC_STREAM.patch_music_stream(text)
        with self.assertRaises(ValueError):
            MUSIC_STREAM.patch_music_stream(patched.replace('goto label_131918;', 'goto label_131a40;'))


if __name__ == '__main__':
    unittest.main()
