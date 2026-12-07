#!/usr/bin/env python3
"""Install the Termic A314 worker as the current Pi user's systemd service."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

SERVICE = 'termic-pi.service'


def quote(value):
    value = str(value)
    if any(ord(c) < 32 for c in value):
        raise ValueError('Control characters in installation path')
    return '"' + value.replace('\\', '\\\\').replace('"', '\\"').replace('%', '%%').replace('$', '$$') + '"'


def unit(python, worker, shared, state):
    return '''[Unit]
Description=Termic Pi worker over A314
After=default.target

[Service]
Type=simple
Environment=PATH=%%h/.local/bin:/usr/local/bin:/usr/bin:/bin
ExecStart=%s %s --shared %s --state %s
Restart=on-failure
RestartSec=5
TimeoutStopSec=30
KillMode=control-group
UMask=0077
NoNewPrivileges=true

[Install]
WantedBy=default.target
''' % tuple(quote(v) for v in (python, worker, shared, state))


def write(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    fd, tmp = tempfile.mkstemp(dir=str(path.parent))
    try:
        with os.fdopen(fd, 'wb') as stream:
            stream.write(data)
            stream.flush()
            os.fsync(stream.fileno())
        os.replace(tmp, str(path))
    finally:
        if os.path.exists(tmp):
            os.unlink(tmp)


def install(shared, enable_boot=False):
    if os.getuid() == 0:
        raise ValueError('Run as the Pi login user, not root')
    shared = Path(shared).resolve(strict=True)
    home = Path.home()
    code = home / '.local/lib/termic-pi/worker.py'
    state = home / '.local/state/termic-pi'
    if shared == state or shared in state.parents or state in shared.parents:
        raise ValueError('Worker state must be outside the A314 share')
    ready = shared / 'jobs/ready.json'
    if ready.exists() and json.loads(ready.read_text()).get('job'):
        raise ValueError('A Pi job is active; finish it before updating the service')
    env = dict(os.environ, XDG_RUNTIME_DIR='/run/user/' + str(os.getuid()))
    def ctl(*args):
        return subprocess.run(['systemctl', '--user', *args], env=env, check=True,
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=40)
    # A314 launches need not have a login session. Linger starts and preserves
    # the user manager without making the worker a root service.
    if enable_boot:
        subprocess.run(['sudo', '-n', 'loginctl', 'enable-linger', str(os.getuid())], check=True, timeout=15)
        subprocess.run(['sudo', '-n', 'systemctl', 'start', 'user@%d.service' % os.getuid()], check=True, timeout=30)
    ctl('show-environment')
    source = Path(__file__).with_name('worker.py').read_bytes()
    compile(source, 'worker.py', 'exec')
    if code.exists():
        write(code.with_suffix('.py.bak'), code.read_bytes())
    service = home / '.config/systemd/user' / SERVICE
    if service.exists():
        write(service.with_suffix('.service.bak'), service.read_bytes())
    write(code, source)
    write(service, unit(sys.executable, code, shared, state).encode())
    ctl('daemon-reload')
    ctl('enable', SERVICE)
    ctl('restart', SERVICE)
    ctl('is-active', SERVICE)
    linger = subprocess.run(['loginctl', 'show-user', str(os.getuid()), '-p', 'Linger', '--value'],
                            env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=15)
    boot_enabled = linger.returncode == 0 and linger.stdout.strip() == b'yes'
    return {'service': SERVICE, 'shared': str(shared), 'state': str(state), 'boot_enabled': boot_enabled}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--shared', required=True, type=Path)
    parser.add_argument('--enable-boot', action='store_true', help='Enable user services at boot via sudo loginctl')
    parser.add_argument('--receipt', type=Path, help='Write a non-secret JSON installation receipt')
    args = parser.parse_args()
    try:
        result = dict(status='completed', **install(args.shared, args.enable_boot))
    except Exception as error:
        result = {'status': 'failed', 'error': str(error)}
        if isinstance(error, subprocess.CalledProcessError) and error.stdout:
            result['detail'] = error.stdout.decode('utf8', 'replace')[-4096:]
    if args.receipt:
        write(args.receipt, json.dumps(result, indent=2).encode())
    print(json.dumps(result, indent=2))
    return 0 if result['status'] == 'completed' else 1


if __name__ == '__main__':
    sys.exit(main())
