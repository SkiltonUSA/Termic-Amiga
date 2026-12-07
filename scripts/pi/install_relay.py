#!/usr/bin/env python3
"""Install a verified Pi relay bundle without starting it or changing networking."""
import argparse
import hashlib
import ipaddress
import json
import os
from pathlib import Path, PurePosixPath
import platform
import shutil
import subprocess
import sys


def quote(value):
    value = str(value)
    if any(c in value for c in '\r\n\0'):
        raise ValueError('Invalid unit path')
    return '"' + value.replace('\\', '\\\\').replace('"', '\\"').replace('%', '%%').replace('$', '$$') + '"'


PAIRING_FILES = ('mcp_access.py', 'mcp_admin.py', 'mcp_authorization.py',
                 'paired_gateway.py', 'upgrade_access.py')


def unit(python, program, state, amiga):
    return ('[Unit]\nDescription=Termic Amiga relay over A314\nStartLimitIntervalSec=300\nStartLimitBurst=3\n'
            '[Service]\nType=simple\nUMask=0077\n'
            'ExecStart=' + ' '.join(quote(x) for x in (python, program/'relay_service.py',
                '--program', program, '--state', state, '--amiga', amiga, '--paired')) + '\n'
            'StandardOutput=append:' + str(state/'service.log').replace('%', '%%') + '\n'
            'StandardError=append:' + str(state/'service.log').replace('%', '%%') + '\n'
            'Restart=on-failure\nRestartSec=10\nKillMode=mixed\nTimeoutStopSec=40\n'
            '[Install]\nWantedBy=default.target\n')


def verified_files(bundle, manifest):
    files = manifest.get('files', {})
    if not isinstance(files, dict) or not files:
        raise ValueError('Missing bundle file manifest')
    for name, checksum in files.items():
        relative = PurePosixPath(name)
        if relative.is_absolute() or '..' in relative.parts or '\\' in name:
            raise ValueError('Invalid bundle path')
        path = bundle.joinpath(*relative.parts)
        if not path.is_file() or any(p.is_symlink() for p in (path, *path.parents) if p != bundle.parent):
            raise ValueError('Missing file or symlink in bundle')
        if hashlib.sha256(path.read_bytes()).hexdigest() != checksum:
            raise ValueError('Bundle checksum mismatch: ' + name)
    return files


def paired_bundle(files):
    missing = [name for name in PAIRING_FILES if 'program/'+name not in files]
    if missing:
        raise ValueError('Paired-access bundle is incomplete: '+', '.join(missing))


def install(bundle, bootstrap_python, amiga):
    if platform.system() != 'Linux' or os.getuid() == 0:
        raise ValueError('Run as the normal Pi Linux user')
    address = ipaddress.IPv4Address(amiga)
    if address.is_loopback or address.is_multicast or address.is_unspecified:
        raise ValueError('Use the Amiga A314 address')
    bundle = bundle.resolve()
    manifest = json.loads((bundle/'manifest.json').read_text())
    if manifest['machine'] != platform.machine():
        raise ValueError('Bundle architecture differs from this Pi')
    files = verified_files(bundle, manifest)
    paired_bundle(files)
    home = Path.home()
    program = home/'.local/lib/termic-relay'
    state = home/'.local/state/termic-relay'
    venv = home/'.local/share/termic-relay/venv'
    target = home/'.config/systemd/user/termic-amiga-relay.service'
    active = subprocess.run(['systemctl','--user','is-active','termic-amiga-relay'],
                            capture_output=True, text=True)
    if active.stdout.strip() in ('active', 'activating', 'deactivating'):
        raise ValueError('Stop the managed relay before updating its runtime')
    if any(path.exists() or path.is_symlink() for path in (program, venv, target)):
        raise ValueError('Existing relay installation preserved; use an explicit upgrade procedure')
    program.mkdir(parents=True, mode=0o700)
    state.mkdir(parents=True, exist_ok=True, mode=0o700)
    for name in files:
        if name.startswith('program/'):
            destination = program/name.removeprefix('program/')
            destination.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(bundle/name, destination)
    (program/'relay_stage.py').chmod(0o755)
    subprocess.run([sys.executable,'-m','venv','--without-pip',str(venv)], check=True, timeout=120)
    with (state/'install.log').open('w') as log:
        subprocess.run([str(bootstrap_python),'-m','pip','--python',str(venv/'bin/python'),
            'install','--no-index','--require-hashes','--no-compile','--find-links',str(bundle/'wheels'),
            '-r',str(bundle/'requirements.txt')],stdout=log,stderr=subprocess.STDOUT,check=True,timeout=600)
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(unit(venv/'bin/python', program, state, str(address)))
    subprocess.run(['systemctl','--user','daemon-reload'],check=True,timeout=30)
    (state/'installed-manifest.json').write_text(json.dumps(manifest,indent=2))
    return {'program':str(program),'python':str(venv/'bin/python'),'state':str(state),
            'unit':str(target),'started':False,'enabled':False}


if __name__ == '__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--bundle',required=True,type=Path)
    parser.add_argument('--bootstrap-python',required=True,type=Path)
    parser.add_argument('--amiga',required=True)
    parser.add_argument('--receipt',required=True,type=Path)
    args=parser.parse_args()
    result=install(args.bundle,args.bootstrap_python,args.amiga)
    args.receipt.write_text(json.dumps(result,indent=2))
    print(json.dumps(result))
