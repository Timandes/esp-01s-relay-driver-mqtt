"""The build must stage the requested source/config, never a local secret config."""
import importlib.util
import tempfile
from unittest.mock import patch
import unittest
from pathlib import Path

class BuildStagingTest(unittest.TestCase):
    def test_explicit_config_and_sketch_name(self):
        spec = importlib.util.spec_from_file_location('build_firmware', Path(__file__).parents[1] / 'scripts/build_firmware.py')
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            src = root / 'source'
            src.mkdir()
            for name, value in [('wake-up.ino', 'main'), ('tacho.ino', 'tacho'), ('config.h', 'SECRET'), ('config.example.h', 'example'), ('mqtt_runtime.h', 'runtime')]:
                (src / name).write_text(value)
            config = root / 'test-config.h'
            config.write_text('SYNTHETIC')
            sketch = module.stage(src, config, root / 'out')
            self.assertEqual(sketch.name, 'wake-up')
            self.assertEqual((sketch / 'config.h').read_text(), 'SYNTHETIC')
            self.assertEqual((sketch / 'mqtt_runtime.h').read_text(), 'runtime')
            self.assertEqual((sketch / 'tacho.ino').read_text(), 'tacho')
            (sketch / 'stale.h').write_text('stale')
            module.stage(src, config, root / 'out')
            self.assertFalse((sketch / 'stale.h').exists())

class BuildOptionsTest(unittest.TestCase):
    def test_global_macro_and_explicit_library_are_independent_arguments(self):
        spec = importlib.util.spec_from_file_location('build_firmware', Path(__file__).parents[1] / 'scripts/build_firmware.py')
        module = importlib.util.module_from_spec(spec); spec.loader.exec_module(module)
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp); src=root/'src'; src.mkdir(); (src/'wake-up.ino').write_text('void setup(){}')
            cfg=root/'synthetic.h'; cfg.write_text('SYNTHETIC')
            with patch.object(module.subprocess,'run') as run:
                run.return_value.returncode=0
                module.build('arduino-cli',cfg,root/'out',src,build_properties=['compiler.cpp.extra_flags=-DWM_NODEBUG'],libraries=['/tmp/library with spaces'],verbose=True)
            args=run.call_args.args[0]
            self.assertIn('--verbose',args)
            self.assertEqual(args[args.index('--build-property')+1],'compiler.cpp.extra_flags=-DWM_NODEBUG')
            self.assertEqual(args[args.index('--library')+1],'/tmp/library with spaces')

if __name__ == '__main__':
    unittest.main()
