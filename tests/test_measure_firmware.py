import importlib.util
import sys
import tempfile
import unittest
from pathlib import Path

class FirmwareReportTest(unittest.TestCase):
    def test_binary_size_hash_and_compiler_sections(self):
        sys.path.insert(0, str(Path(__file__).parents[1] / 'scripts'))
        spec = importlib.util.spec_from_file_location('measure_firmware', Path(__file__).parents[1] / 'scripts/measure_firmware.py')
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / 'wake-up.ino.bin'
            binary.write_bytes(b'abc')
            log = '''. Variables and constants in RAM (global, static), used 30128 / 80192 bytes (37%)
. Instruction RAM (IRAM_ATTR, ICACHE_RAM_ATTR), used 60699 / 65536 bytes (92%)
. Code in flash (default, ICACHE_FLASH_ATTR), used 275528 / 1048576 bytes (26%)'''
            layout = 'irom0_0_seg : org = 0x40201010, len = 0xe9ff0\nPROVIDE ( _FS_start = 0x402EB000 );'
            report = module.read_report(binary, log, layout)
            self.assertEqual(report['bin_bytes'], 3)
            self.assertEqual(report['sha256'], 'ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad')
            self.assertEqual(report['ram_bytes'], 30128)
            self.assertEqual(report['iram_bytes'], 60699)
            self.assertEqual(report['flash_code_bytes'], 275528)
            self.assertEqual(report['remaining_before_fs_bytes'], 962557)
            self.assertEqual(report['remaining_irom_bytes'], 682920)
            with self.assertRaises(ValueError):
                module.read_report(binary, 'compile failed', layout)

if __name__ == '__main__':
    unittest.main()
