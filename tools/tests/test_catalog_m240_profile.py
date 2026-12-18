# SPDX-License-Identifier: GPL-2.0-or-later
"""Keep the experimental sheet attached to the tested BIOS 2.12 XT path."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools'))
import catalog_builder


class M240ProfileTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.catalog, cls.locales = catalog_builder.assemble(ROOT / 'src/qt/catalog/source')
        cls.product = next(p for p in cls.catalog['products'] if p['id'] == 'olivetti-m240')

    def test_creation_uses_xt_path_and_external_ogc(self):
        p = self.product
        self.assertEqual(p['status'], 'experimental')
        self.assertEqual(p['creation']['status'], 'experimental')
        self.assertEqual(p['blumach_emulation'], 'improved')
        platform = next(x for x in self.catalog['platforms'] if x['id'] == p['platform_id'])
        self.assertEqual(platform['emulator_machine_id'], 'm240')
        config = {r['section']: r['values'] for r in p['creation']['configuration']}
        self.assertEqual(config['Machine'], dict(cpu_family='8086', cpu_speed=10000000,
                         cpu_multi=1, cpu_use_dynarec=0, fpu_type='none', mem_size=640))
        self.assertEqual(config['Video']['gfxcard'], 'ogc')
        self.assertEqual(config['Input devices']['keyboard_type'], 'internal')
        self.assertEqual(config['Storage controllers'], dict(fdc='internal', hdc_1='internal'))
        self.assertEqual(config['Floppy and CD-ROM drives'],
                         dict(fdd_01_type='525_2dd', fdd_02_type='none'))
        self.assertNotIn('Hard disks', config)  # Do not silently create user media.

    def test_required_firmware_and_localized_boundary(self):
        self.assertEqual(self.product['firmware']['required_files'][:2], [
            'machines/m240/olivetti_m240_pchm_2.12_low.bin',
            'machines/m240/olivetti_m240_pchl_2.12_high.bin'])
        for locale, strings in self.locales.items():
            with self.subTest(locale=locale):
                for suffix in ('warning', 'technical.verified', 'technical.limitations',
                               'creation.cpu', 'creation.memory', 'creation.firmware',
                               'creation.floppy', 'creation.note'):
                    self.assertTrue(strings['product.olivetti-m240.' + suffix])
                self.assertIn('olivetti_m240', strings['product.olivetti-m240.creation.note'])


if __name__ == '__main__':
    unittest.main()
