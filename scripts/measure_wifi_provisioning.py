#!/usr/bin/env python3
"""Clean-build WiFi provisioning and MQTT compatibility using synthetic credentials."""
import argparse
import contextlib
import io
import json
from pathlib import Path
import re
import subprocess
from build_firmware import ROOT, DEFAULT_FQBN, build, cli_command
from measure_firmware import export_baseline, read_report, source_manifest, synthetic_config

BASELINE = '0b204c0e272cd5e7046de7f9779f448e95685c53'
OPTIONAL = ['PWM_ENABLED', 'TACHO_ENABLED', 'HOME_ASSISTANT_MQTT_DISCOVER_ENABLED']


def measurement_summary(builds):
    if not all(key in builds and 'bin_bytes' in builds[key] for key in ('A', 'B', 'C')):
        raise ValueError('incomplete baseline/disabled/enabled measurements')
    return {left+'-'+right: builds[left]['bin_bytes']-builds[right]['bin_bytes']
            for left, right in [('B', 'A'), ('C', 'B'), ('C', 'A')]}


def configuration(template, provisioning, mdns, auth, optional=True):
    flags = list(OPTIONAL) if optional else []
    if provisioning:
        flags.append('WIFI_PROVISIONING_ENABLED')
    if mdns:
        flags.append('MQTT_MDNS_DISCOVERY_ENABLED')
    if auth:
        flags.append('MQTT_AUTH_ENABLED')
    return synthetic_config(template, flags).replace(
        'WIFI_CONFIG_AP_PASSWORD = ""', 'WIFI_CONFIG_AP_PASSWORD = "ExampleOnly123"')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli', default='arduino-cli')
    parser.add_argument('--fqbn', default=DEFAULT_FQBN)
    parser.add_argument('--output', type=Path, default=ROOT/'build/wifi-provisioning-final')
    parser.add_argument('--library', type=Path)
    args = parser.parse_args()
    out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=True)
    library = args.library or ROOT/'build/dependencies/WiFiManager-2.0.17'
    libraries = [library] if library.exists() else []
    if libraries and not re.search(r'^version=2\.0\.17\s*$',
                                  (library/'library.properties').read_text(), re.M):
        raise ValueError('WiFiManager must be exactly 2.0.17')
    baseline = out/'baseline-source'
    export_baseline(BASELINE, baseline)
    old = (baseline/'config.example.h').read_text()
    template = (ROOT/'config.example.h').read_text()
    cases = [('A', baseline, configuration(old, False, True, True))]
    for provision in (False, True):
        for mdns in (False, True):
            for auth in (False, True):
                name = ('on' if provision else 'off')+'-'+('mdns' if mdns else 'manual')+'-'+('auth' if auth else 'anonymous')
                if mdns and auth:
                    name = 'C' if provision else 'B'
                cases.append((name, ROOT, configuration(template, provision, mdns, auth)))
    cases += [('legacy-config', ROOT, configuration(old, False, False, False, False)),
              ('on-ha-pwm-tacho-off', ROOT, configuration(template, True, True, True, False))]
    report = {'complete': False, 'baseline_revision': BASELINE,
              'source_revision': subprocess.check_output(['git','rev-parse','HEAD'], cwd=ROOT, text=True).strip(),
              'source_sha256': source_manifest(), 'fqbn': args.fqbn,
              'cli_version': subprocess.check_output(cli_command(args.cli)+['version'], text=True).strip(),
              'wifimanager_version': '2.0.17', 'wm_nodebug': True,
              'scope': 'Synthetic configuration, clean builds, no upload or real credentials.', 'builds': {}}
    for name, source, config in cases:
        config_path = out/(name+'-config.h')
        config_path.write_text(config)
        directory = out/name
        print('Building '+name, flush=True)
        try:
            with contextlib.redirect_stdout(io.StringIO()):
                binary = build(args.cli, config_path, directory, source, args.fqbn,
                               build_properties=['compiler.cpp.extra_flags=-DWM_NODEBUG'],
                               libraries=libraries, verbose=True)
        except subprocess.CalledProcessError:
            print((directory/'compile.log').read_text()[-4000:], flush=True)
            raise
        log = (directory/'compile.log').read_text()
        if not re.search(r'esp8266:esp8266\s+3\.1\.2', log):
            raise ValueError('measurement requires ESP8266 Core 3.1.2')
        data = read_report(binary, log, (directory/'objects/ld_h/local.eagle.flash.ld.h').read_text())
        data['wm_nodebug_compile_verified'] = any('WiFiManager.cpp' in line and
                                                'xtensa-lx106-elf-g++' in line and
                                                '-DWM_NODEBUG' in line for line in log.splitlines())
        if (name == 'C' or name.startswith('on-')) and not data['wm_nodebug_compile_verified']:
            raise ValueError('WiFiManager compilation did not prove WM_NODEBUG')
        report['builds'][name] = data
        (out/'report.json').write_text(json.dumps(report, ensure_ascii=False, indent=2)+'\n')
        print(name+': '+str(data['bin_bytes'])+' bytes', flush=True)
    if source_manifest() != report['source_sha256']:
        raise RuntimeError('firmware changed during measurement; rerun clean builds')
    if len({value['filesystem_offset_bytes'] for value in report['builds'].values()}) != 1:
        raise ValueError('filesystem layout differs between cases')
    report['bin_deltas_bytes'] = measurement_summary(report['builds'])
    report['complete'] = True
    (out/'report.json').write_text(json.dumps(report, ensure_ascii=False, indent=2)+'\n')
    print(json.dumps(report['bin_deltas_bytes']), flush=True)


if __name__ == '__main__':
    main()
