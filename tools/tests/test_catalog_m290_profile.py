# SPDX-License-Identifier: GPL-2.0-or-later
"""Keep the UC081/UC090 creation profile separate from TOPCAT M290 variants."""
import itertools
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools'))
import catalog_builder


class M290ProfileTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        catalog, cls.locales = catalog_builder.assemble(ROOT / 'src/qt/catalog/source')
        cls.products = {p['id']: p for p in catalog['products']}
        cls.platforms = {p['id']: p for p in catalog['platforms']}

    def test_identity_and_attributable_firmware_are_explicit(self):
        p = self.products['olivetti-m290']
        self.assertEqual(p['status'], 'experimental')
        self.assertEqual(p['blumach_emulation'], 'improved')
        self.assertEqual(self.platforms[p['platform_id']]['emulator_machine_id'], 'm290')
        self.assertEqual(p['firmware']['required_files'],
                         ['machines/m290/m290_pdpb_1.17.bin', 'video/pvga1a/BIOS.BIN'])
        self.assertNotEqual(p['platform_id'], self.products['olivetti-m290sp']['platform_id'])

    def test_every_creation_choice_keeps_12mhz_and_the_selected_revision(self):
        creation = self.products['olivetti-m290']['creation']
        fields = {f['id']: f for f in creation['fields']}
        self.assertEqual({c['id'] for c in fields['memory']['choices']}, {'1024', '2048'})
        self.assertEqual(fields['memory']['default'], '1024')
        self.assertEqual(fields['storage']['default'], 'none')
        # The original Customer Test/System Setup disk is 5.25-inch 1.2 MB media.
        self.assertEqual(fields['floppy']['default'], '525')
        drives = {'525': '525_2hd', '35': '35_2hd'}
        self.assertEqual({c['id'] for c in fields['floppy']['choices']}, set(drives))
        for memory, disk, floppy in itertools.product(fields['memory']['choices'], fields['storage']['choices'],
                                                      fields['floppy']['choices']):
            settings = {(r['section'], k): v for r in creation['configuration'] for k, v in r['values'].items()}
            for choice in [memory, disk, floppy]:
                settings.update({(s['section'], s['key']): s['value'] for s in choice.get('set', [])})
            self.assertEqual(settings['Machine', 'cpu_family'], '286')
            self.assertEqual(settings['Machine', 'cpu_speed'], 12000000)
            self.assertEqual(settings['Machine', 'cpu_multi'], 1)
            self.assertEqual(settings['Machine', 'bios'], 'v117')
            self.assertEqual(settings['Olivetti M290', 'bios'], 'v117')
            self.assertEqual(settings['Video', 'gfxcard'], 'pvga1a')
            self.assertEqual(settings['Paradise PVGA1A #1', 'memory'], 256)
            self.assertEqual(settings['Floppy and CD-ROM drives', 'fdd_01_type'], drives[floppy['id']])
            if disk['id'] != 'none':
                self.assertEqual(settings['Storage controllers', 'hdc_1'], 'st506_at')
                self.assertEqual(settings['Hard disks', 'hdd_01_parameters'], '17, 4, 612, 0, mfm')
                self.assertEqual(disk['generated_files'][0]['size'], 612 * 4 * 17 * 512)

    def test_native_registry_keeps_legacy_rom_but_excludes_failed_populations(self):
        table = (ROOT / 'src/machine/machine_table.c').read_text(encoding='utf-8')
        record = table.split('.internal_name     = "m290",', 1)[1].split('.aliases', 1)[0]
        self.assertRegex(record, r'\.min_bus\s*=\s*12000000')
        self.assertRegex(record, r'\.max_bus\s*=\s*12000000')
        self.assertRegex(record, r'\.valid\s*=\s*olivetti_m290_ram')
        self.assertRegex(record, r'\.device\s*=\s*&olivetti_m290_device')
        self.assertRegex(table, r'olivetti_m290_ram\[\]\s*=\s*\{\s*1024,\s*2048,\s*0\s*\}')
        source = (ROOT / 'src/machine/m_at_286.c').read_text(encoding='utf-8')
        config = source.split('olivetti_m290_config[]', 1)[1].split('const device_t olivetti_m290_device', 1)[0]
        self.assertIn('.default_string = "v125"', config)
        for name in ['m290_pdpb_1.17.bin', 'm290_pep3_1.25.bin']:
            self.assertIn(name, config)

    def test_all_languages_explain_the_experimental_boundary(self):
        for locale, strings in self.locales.items():
            with self.subTest(locale=locale):
                prefix = 'product.olivetti-m290.'
                self.assertIn('512', strings[prefix + 'technical.limitations'])
                self.assertIn('MEM25-292', strings[prefix + 'technical.limitations'])
                self.assertIn('1.17', strings[prefix + 'creation.firmware'])
                self.assertIn('12 MHz', strings[prefix + 'creation.cpu'])


if __name__ == '__main__':
    unittest.main()
