import importlib.util
import json
from pathlib import Path
import sys
import tempfile
import unittest

class UploadConfigurationTest(unittest.TestCase):
    def test_build_and_upload_share_isolated_cli_configuration(self):
        scripts = Path(__file__).parents[1] / 'scripts'
        sys.path.insert(0, str(scripts))
        spec = importlib.util.spec_from_file_location('upload_firmware', scripts/'upload_firmware.py')
        uploader = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(uploader)
        from build_firmware import build
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            cli = root/'toolchain/bin/arduino-cli'
            cli.parent.mkdir(parents=True)
            config = root/'toolchain/arduino-cli.yaml'
            config.write_text('directories: {}')
            calls = root/'calls.jsonl'
            cli.write_text('#!/usr/bin/env python3\n' +
                'import sys,json\nfrom pathlib import Path\n' +
                f'with Path({str(calls)!r}).open("a") as log: log.write(json.dumps(sys.argv[1:])+"\\n")\n' +
                'if "compile" in sys.argv:\n' +
                ' out=Path(sys.argv[sys.argv.index("--output-dir")+1]);out.mkdir(parents=True,exist_ok=True)\n' +
                ' (out/"wake-up.ino.bin").write_bytes(b"test")\n')
            cli.chmod(0o755)
            source = root/'source'
            source.mkdir()
            (source/'wake-up.ino').write_text('void setup(){}\nvoid loop(){}')
            selected_config = root/'config.h'
            selected_config.write_text('// test')
            output = root/'output'
            build(cli,selected_config,output,source)
            uploader.upload(cli,'TEST-PORT',output)
            compile_args,upload_args = map(json.loads,calls.read_text().splitlines())
            for args in (compile_args,upload_args):
                self.assertEqual(args[:2],['--config-file',str(config)])
            self.assertEqual(upload_args[2:5],['upload','--port','TEST-PORT'])
            self.assertEqual(upload_args[-1],str(output/'sketch/wake-up'))
            self.assertIn(str(output/'firmware'),upload_args)

if __name__ == '__main__':
    unittest.main()
