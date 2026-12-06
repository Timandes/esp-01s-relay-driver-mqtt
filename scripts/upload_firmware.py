#!/usr/bin/env python3
"""Upload a staged sketch using the same CLI configuration as its build."""
import argparse
from pathlib import Path
import subprocess
from build_firmware import DEFAULT_FQBN, cli_command


def upload(cli, port, output, fqbn=DEFAULT_FQBN):
    output = Path(output).resolve()
    binary = output / 'firmware/wake-up.ino.bin'
    if not binary.is_file():
        raise FileNotFoundError('build the firmware first: ' + str(binary))
    command = cli_command(cli) + ['upload', '--port', port, '--fqbn', fqbn,
                                 '--input-dir', str(output/'firmware'), str(output/'sketch/wake-up')]
    subprocess.run(command, check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli', default='arduino-cli')
    parser.add_argument('--port', required=True)
    parser.add_argument('--output', type=Path, default=Path('build'))
    parser.add_argument('--fqbn', default=DEFAULT_FQBN)
    args = parser.parse_args()
    upload(args.cli,args.port,args.output,args.fqbn)


if __name__ == '__main__':
    main()
