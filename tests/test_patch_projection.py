# SPDX-License-Identifier: GPL-3.0-only
import importlib.util
from pathlib import Path
import unittest

spec = importlib.util.spec_from_file_location('projection', Path(__file__).parents[1] / 'tools/native/patch-projection.py')
PROJECTION = importlib.util.module_from_spec(spec)
spec.loader.exec_module(PROJECTION)


class ProjectionPatch(unittest.TestCase):
    def test_camera_load_and_idempotent_generation(self):
        original = '#include "ps2_runtime.h"\n' + PROJECTION.ORIGINAL + '    // next instruction\n'
        patched = PROJECTION.patch_projection(original)
        self.assertEqual(PROJECTION.patch_projection(patched), patched)
        self.assertIn(PROJECTION.ORIGINAL + PROJECTION.CORRECTION, patched)
        self.assertEqual(patched.count('FPU_MUL_S'), 1)
        self.assertIn('aspect == 1u', patched)
        self.assertIn('note_widescreen_scene()', patched)
        self.assertTrue(patched.endswith('    // next instruction\n'))

    def test_earlier_budokai2_correction_is_upgraded(self):
        earlier = '#include "graphics_settings.h"\n#include "ps2_runtime.h"\n' + PROJECTION.ORIGINAL + PROJECTION.EARLIER_CORRECTION + '    // next instruction\n'
        patched = PROJECTION.patch_projection(earlier)
        self.assertIn(PROJECTION.ORIGINAL + PROJECTION.CORRECTION, patched)
        self.assertEqual(patched.count('note_widescreen_scene()'), 1)
        self.assertEqual(patched.count('#include "graphics_settings.h"'), 1)
        self.assertEqual(PROJECTION.patch_projection(patched), patched)

    def test_unknown_changed_duplicate_and_partial_inputs_fail(self):
        for text in ('', PROJECTION.ORIGINAL.replace('16));', '20));'),
                     PROJECTION.ORIGINAL * 2, PROJECTION.ORIGINAL + PROJECTION.MARKER,
                     PROJECTION.ORIGINAL + PROJECTION.CORRECTION.replace('0.75f', '0.5f')):
            with self.subTest(text=text), self.assertRaises(ValueError):
                PROJECTION.patch_projection(text)

    def test_budokai1_camera_load_marks_the_widescreen_scene(self):
        original = '#include "ps2_runtime.h"\n' + PROJECTION.BUDOKAI1_ORIGINAL + '    // next instruction\n'
        patched = PROJECTION.patch_projection(original, 'budokai1')
        self.assertEqual(PROJECTION.patch_projection(patched, 'budokai1'), patched)
        self.assertIn(PROJECTION.BUDOKAI1_ORIGINAL + PROJECTION.BUDOKAI1_CORRECTION, patched)
        self.assertIn('ctx->f[27] = FPU_MUL_S(ctx->f[27], 0.75f);', patched)
        self.assertIn('note_widescreen_scene()', patched)
        with self.assertRaises(ValueError):
            PROJECTION.patch_projection('#include "ps2_runtime.h"\n' + PROJECTION.ORIGINAL, 'budokai1')

    def test_budokai3_camera_load_matches_the_budokai2_correction(self):
        original = '#include "ps2_runtime.h"\n' + PROJECTION.BUDOKAI3_ORIGINAL + '    // next instruction\n'
        patched = PROJECTION.patch_projection(original, 'budokai3')
        self.assertEqual(PROJECTION.patch_projection(patched, 'budokai3'), patched)
        self.assertIn(PROJECTION.BUDOKAI3_ORIGINAL + PROJECTION.BUDOKAI3_CORRECTION, patched)
        self.assertIn('ctx->f[21] = FPU_MUL_S(ctx->f[21], 0.75f);', patched)
        self.assertIn('note_widescreen_scene()', patched)
        with self.assertRaises(ValueError):
            PROJECTION.patch_projection('#include "ps2_runtime.h"\n' + PROJECTION.ORIGINAL, 'budokai3')
