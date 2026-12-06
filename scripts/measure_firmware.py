#!/usr/bin/env python3
"""Clean-build the MQTT feature matrix with synthetic configuration and report exact image sizes."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess

from build_firmware import ROOT, DEFAULT_FQBN, build, cli_command

# Baseline is the original firmware plus only the PWM-disabled version-print fix.
BASELINE_REV = '44c7f59af551953677c0661128575a6b0cbd94f0'


def read_report(binary, log, layout):
    result = {'bin_bytes': binary.stat().st_size,
              'sha256': hashlib.sha256(binary.read_bytes()).hexdigest()}
    for field, label in [('ram_bytes', 'Variables and constants in RAM'),
                         ('iram_bytes', 'Instruction RAM'), ('flash_code_bytes', 'Code in flash')]:
        match = re.search(re.escape(label) + r'[^\n]*used (\d+) / (\d+) bytes', log)
        if not match:
            raise ValueError('missing successful compiler size report: ' + label)
        result[field] = int(match[1])
        result[field.replace('_bytes', '_report_capacity_bytes')] = int(match[2])
    fs_start = re.search(r'_FS_start\s*=\s*(0x[0-9a-fA-F]+)', layout)
    irom = re.search(r'irom0_0_seg\s*:\s*org\s*=\s*0x[0-9a-fA-F]+,\s*len\s*=\s*(0x[0-9a-fA-F]+)', layout)
    if not fs_start or not irom:
        raise ValueError('missing linker flash layout')
    result['filesystem_offset_bytes'] = int(fs_start[1], 16) - 0x40200000
    result['irom_capacity_bytes'] = int(irom[1], 16)
    result['remaining_before_fs_bytes'] = result['filesystem_offset_bytes'] - result['bin_bytes']
    result['remaining_irom_bytes'] = result['irom_capacity_bytes'] - result['flash_code_bytes']
    if result['remaining_before_fs_bytes'] < 0 or result['remaining_irom_bytes'] < 0:
        raise ValueError('firmware exceeds selected flash layout')
    return result


def export_baseline(revision, output):
    output.mkdir(parents=True, exist_ok=True)
    files = subprocess.check_output(['git', 'ls-tree', '--name-only', revision], cwd=ROOT, text=True).splitlines()
    for name in files:
        if Path(name).suffix in ('.ino', '.h', '.cpp') and name != 'config.h':
            (output / name).write_bytes(subprocess.check_output(['git', 'show', revision + ':' + name], cwd=ROOT))


def synthetic_config(template, definitions):
    values = {'WIFI_SSID': 'mqtt-test-network', 'WIFI_PASSWD': 'test-network-password',
              'MQTT_HOST': '192.0.2.10', 'MQTT_USERNAME': 'test-device', 'MQTT_PASSWORD': 'test-password'}
    for key, value in values.items():
        template = re.sub(r'(const char \*' + key + r'\s*=\s*)"[^"]*"', r'\g<1>"' + value + '"', template)
    for definition in definitions:
        template = template.replace('//#define ' + definition, '#define ' + definition)
    return template


def source_manifest():
    return {path.name: hashlib.sha256(path.read_bytes()).hexdigest()
            for path in sorted(ROOT.iterdir())
            if path.is_file() and path.suffix in ('.ino', '.h', '.cpp') and path.name != 'config.h'}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli', default='arduino-cli')
    parser.add_argument('--fqbn', default=DEFAULT_FQBN)
    parser.add_argument('--baseline-rev', default=BASELINE_REV)
    parser.add_argument('--output', type=Path, default=ROOT / 'build/measurement')
    args = parser.parse_args()
    import shutil
    cli = Path(shutil.which(args.cli) or args.cli).resolve()
    out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=True)
    baseline = out / 'baseline-source'
    baseline_rev = subprocess.check_output(['git', 'rev-parse', args.baseline_rev], cwd=ROOT, text=True).strip()
    export_baseline(baseline_rev, baseline)
    template = (ROOT / 'config.example.h').read_text()
    matrix = [('A', baseline, []), ('B', ROOT, []),
              ('C', ROOT, ['MQTT_MDNS_DISCOVERY_ENABLED']),
              ('D', ROOT, ['MQTT_MDNS_DISCOVERY_ENABLED', 'MQTT_AUTH_ENABLED']),
              ('manual-auth', ROOT, ['MQTT_AUTH_ENABLED']),
              ('all-features', ROOT, ['MQTT_MDNS_DISCOVERY_ENABLED', 'MQTT_AUTH_ENABLED',
                                      'PWM_ENABLED', 'TACHO_ENABLED', 'HOME_ASSISTANT_MQTT_DISCOVER_ENABLED']),
              ('legacy-config', ROOT, [])]
    report = {'baseline_revision': baseline_rev,
              'source_revision': subprocess.check_output(['git','rev-parse','HEAD'],cwd=ROOT,text=True).strip(),
              'fqbn': args.fqbn,
              'source_sha256': source_manifest(),
              'cli_version': subprocess.check_output(cli_command(cli) + ['version'], text=True).strip(),
              'installed_cores': json.loads(subprocess.check_output(cli_command(cli) + ['core','list','--format','json'], text=True)),
              'installed_libraries': json.loads(subprocess.check_output(cli_command(cli) + ['lib','list','--format','json'], text=True)),
              'builds': {}}
    for name, source, definitions in matrix:
        config = out / (name + '-config.h')
        config_template = (baseline / 'config.example.h').read_text() if name == 'legacy-config' else template
        config.write_text(synthetic_config(config_template, definitions))
        directory = out / name
        binary = build(cli, config, directory, source, args.fqbn)
        report['builds'][name] = read_report(binary, (directory/'compile.log').read_text(),
                                            (directory/'objects/ld_h/local.eagle.flash.ld.h').read_text())
        (out/'report.json').write_text(json.dumps(report, ensure_ascii=False, indent=2)+'\n')
        print(name, report['builds'][name]['bin_bytes'], flush=True)
    if source_manifest() != report['source_sha256']:
        raise RuntimeError('firmware source changed during measurement; rerun clean builds')
    sizes = {key:value['bin_bytes'] for key,value in report['builds'].items()}
    report['bin_deltas_bytes'] = {f'{a}-{b}': sizes[a]-sizes[b] for a,b in [('B','A'),('C','B'),('D','C'),('D','A')]}
    (out/'report.json').write_text(json.dumps(report, ensure_ascii=False, indent=2)+'\n')
    print(json.dumps({'sizes':sizes, 'deltas':report['bin_deltas_bytes']},indent=2))

if __name__ == '__main__':
    main()
