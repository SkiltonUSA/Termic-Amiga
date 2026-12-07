#!/usr/bin/env python3
"""Restrict A314's internal TCP control port to the Pi's loopback interface.

Preview is unprivileged. Install/apply/status/uninstall need local sudo.
Only this program's named nftables table and service are changed. The A314
daemon, existing firewall tables, SSH and Tailscale are never restarted.
"""
import argparse
import json
import os
from pathlib import Path
import platform
import subprocess
import sys

TABLE = 'termic_a314_guard'
MARKER = 'Termic A314 loopback guard v1'
NFT = '/usr/sbin/nft'
PROGRAM = Path('/usr/local/lib/termic-relay/a314_guard.py')
UNIT = Path('/etc/systemd/system/termic-a314-guard.service')


def rules(existing=False):
    prefix = f'delete table inet {TABLE}\n' if existing else ''
    return prefix + f'''table inet {TABLE} {{
    comment "{MARKER}"
    chain input {{
        type filter hook input priority -10; policy accept;
        iifname != "lo" tcp dport 7110 counter reject with tcp reset
    }}
}}
'''


def unit_text():
    # Keep the firewall rule during shutdown; explicit uninstall removes it.
    return f'''[Unit]
Description={MARKER}
Before=a314d.service
After=local-fs.target

[Service]
Type=oneshot
RemainAfterExit=yes
ExecStart=/usr/bin/python3 {PROGRAM} apply
ExecReload=/usr/bin/python3 {PROGRAM} apply
TimeoutStartSec=30
UMask=0077

[Install]
WantedBy=multi-user.target
'''


def require_root():
    if platform.system() != 'Linux' or os.geteuid() != 0:
        raise RuntimeError('Run this action locally on the Pi with sudo; do not send a password to the agent')


def run(args, *, source=None):
    result = subprocess.run(args, input=source, text=True, capture_output=True, timeout=30)
    if result.returncode:
        raise RuntimeError('Command failed: '+args[0]+': '+result.stderr.strip())
    return result.stdout


def owned_table():
    tables = json.loads(run([NFT, '-j', 'list', 'tables']))['nftables']
    exists = any(item.get('table', {}).get('family') == 'inet' and
                 item.get('table', {}).get('name') == TABLE for item in tables)
    if not exists:
        return False
    contents = json.loads(run([NFT, '-j', 'list', 'table', 'inet', TABLE]))['nftables']
    table = next((item['table'] for item in contents if 'table' in item), {})
    if table.get('comment') != MARKER:
        raise RuntimeError('An unrelated table uses this name; it has been preserved')
    return True


def apply():
    require_root()
    source = rules(owned_table())
    run([NFT, '--check', '--file', '-'], source=source)
    # nft applies the complete batch atomically; no transient unfiltered gap.
    run([NFT, '--file', '-'], source=source)
    return {'applied': True, 'table': TABLE, 'blocked_remote_tcp_port': 7110}


def write_new(path, data):
    fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW, 0o644)
    with os.fdopen(fd, 'wb') as output:
        output.write(data)
        output.flush()
        os.fsync(output.fileno())


def install():
    require_root()
    if any(path.exists() or path.is_symlink() for path in (PROGRAM, UNIT)):
        raise RuntimeError('Existing installation preserved; inspect it before upgrading')
    source = rules(owned_table())
    run([NFT, '--check', '--file', '-'], source=source)
    PROGRAM.parent.mkdir(parents=True, exist_ok=True, mode=0o755)
    for parent in (PROGRAM.parent, UNIT.parent):
        if parent.is_symlink() or parent.stat().st_uid != 0 or parent.stat().st_mode & 0o022:
            raise RuntimeError('Installation directory must be root-owned and not group/world writable')
    write_new(PROGRAM, Path(__file__).read_bytes())
    write_new(UNIT, unit_text().encode('utf-8'))
    run(['systemctl', 'daemon-reload'])
    run(['systemctl', 'enable', '--now', UNIT.name])
    if not owned_table():
        raise RuntimeError('Service did not install the firewall table; inspect its status')
    return {'installed': True, 'program': str(PROGRAM), 'unit': str(UNIT),
            'a314_restarted': False, 'verify_remote_access_next': True}


def uninstall():
    require_root()
    if UNIT.is_symlink() or PROGRAM.is_symlink() or UNIT.read_text() != unit_text():
        raise RuntimeError('Installation was changed; inspect before removing it')
    if PROGRAM.read_bytes() != Path(__file__).read_bytes():
        raise RuntimeError('Run uninstall using the installed helper')
    exists = owned_table()  # Refuse a conflicting table before any mutation.
    run(['systemctl', 'disable', '--now', UNIT.name])
    if exists:
        run([NFT, 'delete', 'table', 'inet', TABLE])
    UNIT.unlink()
    PROGRAM.unlink()
    run(['systemctl', 'daemon-reload'])
    return {'removed': True, 'a314_restarted': False}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=('preview', 'install', 'apply', 'status', 'uninstall'))
    args = parser.parse_args()
    if args.action == 'preview':
        print(rules(), end='')
        return 0
    try:
        if args.action == 'status':
            require_root()
            result = {'installed_table': owned_table()}
        else:
            result = {'install': install, 'apply': apply, 'uninstall': uninstall}[args.action]()
        print(json.dumps(result))
        return 0
    except (OSError, ValueError, RuntimeError, subprocess.TimeoutExpired) as error:
        print(str(error), file=sys.stderr)
        return 1


if __name__ == '__main__':
    raise SystemExit(main())
