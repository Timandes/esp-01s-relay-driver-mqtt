#!/usr/bin/env python3
"""Build an isolated Arduino sketch using an explicitly selected configuration."""
import argparse
from pathlib import Path
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
DEFAULT_FQBN = 'esp8266:esp8266:generic:eesz=1M64'


def stage(source, config, output):
    source, config, output = map(lambda p: Path(p).resolve(), (source, config, output))
    sketch = output / 'sketch' / 'wake-up'
    if source == sketch or source.is_relative_to(sketch):
        raise ValueError('output sketch must not contain the source')
    if sketch.exists():
        shutil.rmtree(sketch)
    sketch.mkdir(parents=True)
    for pattern in ('*.ino', '*.h', '*.cpp'):
        for path in source.glob(pattern):
            if path.name not in ('config.h', 'config.example.h'):
                shutil.copy2(path, sketch / path.name)
    shutil.copy2(config, sketch / 'config.h')
    return sketch


def cli_command(cli):
    cli = Path(shutil.which(str(cli)) or cli).resolve()
    command = [str(cli)]
    isolated_config = cli.parent.parent / 'arduino-cli.yaml'
    if isolated_config.exists():
        command += ['--config-file', str(isolated_config)]
    return command


def build(cli, config, output, source=ROOT, fqbn=DEFAULT_FQBN, build_properties=(), libraries=(), verbose=False):
    output = Path(output).resolve()
    sketch = stage(source, config, output)
    command = cli_command(cli)
    command += ['compile', '--clean', '--fqbn', fqbn, '--build-path', str(output / 'objects'),
                '--output-dir', str(output / 'firmware'), str(sketch)]
    if verbose:
        command += ['--verbose']
    for value in build_properties:
        command += ['--build-property', value]
    for value in libraries:
        command += ['--library', str(value)]
    with (output / 'compile.log').open('w') as log:
        result = subprocess.run(command, stdout=log, stderr=subprocess.STDOUT)
    print((output / 'compile.log').read_text()[-6500:])
    if result.returncode:
        raise subprocess.CalledProcessError(result.returncode, command)
    return output / 'firmware' / 'wake-up.ino.bin'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli', default='arduino-cli')
    parser.add_argument('--config', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--source', type=Path, default=ROOT)
    parser.add_argument('--fqbn', default=DEFAULT_FQBN)
    parser.add_argument('--build-property', action='append', default=[])
    parser.add_argument('--library', action='append', default=[])
    parser.add_argument('--verbose', action='store_true')
    args = parser.parse_args()
    print(build(args.cli, args.config, args.output, args.source, args.fqbn, args.build_property, args.library, args.verbose))


if __name__ == '__main__':
    main()
