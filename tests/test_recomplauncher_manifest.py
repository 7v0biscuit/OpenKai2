# SPDX-License-Identifier: GPL-3.0-only
import json
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]
MANIFEST = json.loads((ROOT / 'recomplauncher.json').read_text(encoding='utf-8'))


def strings(value):
    if isinstance(value, str):
        yield value
    elif isinstance(value, dict):
        for item in value.values():
            yield from strings(item)
    elif isinstance(value, list):
        for item in value:
            yield from strings(item)


class RecompLauncherManifest(unittest.TestCase):
    def test_starts_the_shipped_launcher(self):
        self.assertEqual(MANIFEST['format'], 1)
        self.assertEqual(MANIFEST['start']['program'], ['OpenKai2.exe'])
        inputs = {item['id'] for item in MANIFEST['inputs']}
        for argument in MANIFEST['start']['args']:
            self.assertRegex(argument, r'^--budokai[123]-iso=\{input:[a-z0-9]+\}$')
            self.assertIn(re.search(r'\{input:([a-z0-9]+)\}', argument).group(1), inputs)

    def test_disc_serials_match_the_runners(self):
        executables = {
            'game': 'SLUS_207.79',
            'budokai1': re.search(r'executableName = "([^"]+)"', (ROOT / 'src/budokai1_main.cpp').read_text()).group(1),
            'budokai3': re.search(r'executableName = "([^"]+)"', (ROOT / 'src/budokai3_main.cpp').read_text()).group(1),
        }
        for item in MANIFEST['inputs']:
            serial = executables[item['id']].replace('_', '-').replace('.', '')
            self.assertEqual(item['check']['ids'], [serial])

    def test_games_use_names_the_launcher_accepts(self):
        source = (ROOT / 'src/launcher/settings.cpp').read_text()
        names = re.search(r'names\{([^}]*)\}', source[source.index('gameplay_named'):]).group(1)
        accepted = re.findall(r'"([a-z0-9]+)"', names)
        inputs = {item['id'] for item in MANIFEST['inputs']}
        for game in MANIFEST['games']:
            self.assertEqual(game['args'], ['--game=' + game['id']])
            self.assertIn(game['id'], accepted)
            self.assertTrue(set(game['inputs']) <= inputs)
        self.assertEqual(sorted(game['id'] for game in MANIFEST['games']), sorted(accepted))

    def test_writes_stay_in_the_data_folder(self):
        places = [*MANIFEST['saves'], *strings(MANIFEST['folders'])]
        for place in places:
            self.assertTrue(place.startswith('{data}/'), place)
            self.assertNotIn('..', place)
        for action in MANIFEST['actions']:
            self.assertIn(action['open'], MANIFEST['folders'])


if __name__ == '__main__':
    unittest.main()
