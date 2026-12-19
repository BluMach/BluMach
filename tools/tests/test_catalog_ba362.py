# SPDX-License-Identifier: GPL-2.0-or-later
"""Keep the BA362 commercial identities and physical options unambiguous."""
import itertools
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools'))
import catalog_builder


class Ba362CatalogTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.catalog, cls.locales = catalog_builder.assemble(ROOT / 'src/qt/catalog/source')
        cls.products = {p['id']: p for p in cls.catalog['products']}
        cls.platforms = {p['id']: p for p in cls.catalog['platforms']}

    def test_commercial_models_share_the_compatible_legacy_machine(self):
        for model, family in [('m300-28', 'olivetti-m'), ('pcs44', 'olivetti-pcs')]:
            p = self.products['olivetti-' + model]
            self.assertEqual(p['status'], 'experimental')
            self.assertEqual(p['blumach_emulation'], 'improved')
            self.assertEqual(p['family_id'], family)
            self.assertEqual(self.platforms[p['platform_id']]['emulator_machine_id'], 'pcs44c')
            self.assertEqual(p['firmware']['required_files'], ['machines/pcs44c/V032004G.25'])
        other = self.products['olivetti-pcs44-c']
        self.assertEqual(other['status'], 'research')
        self.assertNotIn('platform_id', other)
        self.assertNotIn('creation', other)

    def test_every_template_combination_keeps_documented_devices(self):
        for model in ['m300-28', 'pcs44']:
            p = self.products['olivetti-' + model]
            creation = p['creation']
            fields = {f['id']: f for f in creation['fields']}
            self.assertEqual(fields['memory']['default'], '4096')
            self.assertEqual({c['id'] for c in fields['memory']['choices']},
                             {'4096', '8192', '12288', '20480'})
            self.assertEqual(fields['storage']['default'], 'none')
            for memory, disk in itertools.product(fields['memory']['choices'], fields['storage']['choices']):
                settings = {(r['section'], k): v for r in creation['configuration'] for k, v in r['values'].items()}
                for choice in [memory, disk]:
                    settings.update({(s['section'], s['key']): s['value'] for s in choice.get('set', [])})
                with self.subTest(model=model, memory=memory['id'], disk=disk['id']):
                    self.assertEqual(settings['Machine', 'cpu_family'], 'i486sx')
                    self.assertEqual(settings['Machine', 'cpu_speed'], 25000000)
                    self.assertEqual(settings['Machine', 'cpu_multi'], 1)
                    self.assertEqual(settings['Video', 'gfxcard'], 'internal')
                    self.assertEqual(settings['Storage controllers', 'fdc'], 'internal')
                    self.assertEqual(settings['Storage controllers', 'hdc_1'], 'internal')
                    self.assertEqual(settings['Floppy and CD-ROM drives', 'fdd_01_type'], '35_2hd')
                    if disk['id'] == 'none':
                        self.assertNotIn(('Hard disks', 'hdd_01_fn'), settings)
                    else:
                        self.assertEqual(settings['Hard disks', 'hdd_01_parameters'], '17, 5, 977, 0, ide')
                        self.assertEqual(disk['generated_files'][0]['size'], 512 * 17 * 5 * 977)

    def test_native_registry_excludes_impossible_ram_and_vram(self):
        table = (ROOT / 'src/machine/machine_table.c').read_text(encoding='utf-8')
        record = table.split('.internal_name     = "pcs44c",', 1)[1].split('.aliases', 1)[0]
        self.assertRegex(record, r'\.min\s*=\s*4096\b')
        self.assertRegex(record, r'\.valid\s*=\s*olivetti_ba362_ram')
        self.assertRegex(table, r'olivetti_ba362_ram\[\]\s*=\s*\{\s*4096,\s*8192,\s*12288,\s*20480,\s*0\s*\}')
        video = (ROOT / 'src/video/vid_oak_oti.c').read_text(encoding='utf-8')
        init = video.split('case OTI_077_PCS44C:', 1)[1].split('break;', 1)[0]
        self.assertRegex(init, r'vram_size\s*=\s*512\s*;')
        device = video.split('const device_t oti077_pcs44c_device =', 1)[1].split('};', 1)[0]
        self.assertRegex(device, r'\.config\s*=\s*NULL')

    def test_all_locales_distinguish_ba2033_from_ba362(self):
        for locale, strings in self.locales.items():
            with self.subTest(locale=locale):
                self.assertIn('BA2033', strings['product.olivetti-pcs44-c.verified'])
                self.assertIn('BA362', strings['product.olivetti-pcs44-c.verified'])
                for model in ['m300-28', 'pcs44']:
                    prefix = 'product.olivetti-' + model + '.'
                    for suffix in ['warning', 'architecture', 'firmware', 'rom_layout', 'creation.note']:
                        self.assertTrue(strings[prefix + suffix])


if __name__ == '__main__':
    unittest.main()
