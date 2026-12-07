#!/usr/bin/env python3
"""Prepare paired access for an existing trusted computer, with timed rollback.

Owner-only migration for the existing SSH adapter. New clients use normal
OAuth/PKCE pairing. Preparation does not restart or reconfigure the gateway.
Never print credentials; deliver them only through its private SSH staging.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import secrets
import shutil
import subprocess
import sys
import tempfile
import time

FILES = ('mcp_access.py', 'mcp_admin.py', 'mcp_authorization.py',
         'paired_gateway.py', 'relay_service.py', 'upgrade_access.py')


def atomic(path, value):
    data = value if isinstance(value, bytes) else json.dumps(value, indent=2).encode()
    fd, temporary = tempfile.mkstemp(dir=path.parent)
    try:
        with os.fdopen(fd, 'wb') as stream:
            stream.write(data);stream.flush();os.fsync(stream.fileno())
        os.replace(temporary, path)
    finally:
        if os.path.exists(temporary):
            os.unlink(temporary)


def paired_unit(text):
    lines = text.splitlines()
    starts = [i for i, line in enumerate(lines) if line.startswith('ExecStart=')]
    if len(starts) != 1 or 'relay_service.py' not in lines[starts[0]] or '--paired' in lines[starts[0]]:
        raise ValueError('Expected the existing unpaired relay supervisor unit')
    lines[starts[0]] += ' "--paired"'
    return '\n'.join(lines)+'\n'


def private_stage(path, state):
    path = Path(path)
    root = (state/'staging').resolve()
    if path.is_symlink() or not path.is_file() or root not in path.resolve().parents or path.stat().st_uid != os.getuid() or path.stat().st_mode & 0o077:
        raise ValueError('Use an allocated private SSH staging file')
    return path


def prepare(bundle, token_file, name, *, home=None):
    home = home or Path.home()
    if os.getuid() == 0:
        raise ValueError('Run as the existing Pi relay login user')
    program = home/'.local/lib/termic-relay'
    state = home/'.local/state/termic-relay'
    unit = home/'.config/systemd/user/termic-amiga-relay.service'
    record = state/'access-upgrade.json'
    if record.exists():
        raise ValueError('A migration receipt already exists. Inspect it; do not repeat preparation')
    private_stage(token_file, state)
    original = unit.read_text()
    changed = paired_unit(original)
    hashes = json.loads((bundle/'access-manifest.json').read_text())
    if set(hashes) != set(FILES):
        raise ValueError('Incomplete paired-access source bundle')
    for name_in_bundle in FILES:
        source = bundle/name_in_bundle
        if source.is_symlink() or hashlib.sha256(source.read_bytes()).hexdigest() != hashes[name_in_bundle]:
            raise ValueError('Paired-access source checksum mismatch')
        compile(source.read_bytes(), name_in_bundle, 'exec')
    backup = state/'backups'/('access-'+str(int(time.time())))
    backup.mkdir(parents=True, mode=0o700)
    shutil.copy2(unit, backup/'relay.service')
    for filename in FILES:
        target = program/filename
        if target.exists():
            shutil.copy2(target, backup/filename)
    # Receipt first: a partial preparation is never silently replayed.
    receipt = {'phase': 'preparing', 'backup': str(backup), 'program': str(program),
               'unit': str(unit), 'hashes': hashes, 'client_id': None}
    atomic(record, receipt)
    for filename in FILES:
        atomic(program/filename, (bundle/filename).read_bytes())
    sys.path.insert(0, str(program))
    from mcp_access import AccessStore, RESOURCE, digest
    store = AccessStore(state/'access')
    identity = 'termic-computer-'+secrets.token_hex(16)
    metadata = {'client_id': identity, 'client_name': name,
        'redirect_uris': ['http://127.0.0.1:55600/termic-pair'], 'token_endpoint_auth_method': 'none',
        'grant_types': ['authorization_code', 'refresh_token'], 'response_types': ['code'],
        'scope': 'amiga:read amiga:control'}
    store.register(identity, metadata)
    receipt['client_id'] = identity;atomic(record, receipt)
    ticket = store.request(identity, {'resource': RESOURCE, 'scopes': ['amiga:read', 'amiga:control'],
        'code_challenge': secrets.token_urlsafe(32), 'redirect_uri': metadata['redirect_uris'][0],
        'redirect_uri_provided_explicitly': True})
    pending = store.pairing(ticket)
    store.approve(digest(ticket), ['amiga:read', 'amiga:control'], accepted=True, display_code=pending['code'])
    token = store.exchange(store.pairing(ticket)['authorization_code'], identity)
    atomic(Path(token_file), {'resource': RESOURCE, 'client_id': identity, 'access_token': token['access_token'],
        'refresh_token': token['refresh_token'], 'expires_at': time.time()+token['expires_in']})
    atomic(backup/'paired.service', changed.encode())
    receipt['phase'] = 'prepared';atomic(record, receipt)
    return {'phase': receipt['phase'], 'receipt': str(record), 'backup': str(backup)}


def watch(record, confirm_file, nonce, *, wait=600):
    if len(nonce) != 32 or any(c not in '0123456789abcdef' for c in nonce):
        raise ValueError('Invalid confirmation nonce')
    receipt = json.loads(record.read_text())
    if receipt['phase'] != 'prepared':
        raise ValueError('Expected a prepared migration')
    state = record.parent
    private_stage(confirm_file, state)
    backup = Path(receipt['backup']);unit = Path(receipt['unit'])
    env = dict(os.environ, XDG_RUNTIME_DIR='/run/user/'+str(os.getuid()))
    def ctl(*args):
        subprocess.run(['systemctl', '--user', *args], env=env, check=True,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=45)
    time.sleep(15)  # Allow the initiating Amiga command and reservation to end.
    try:
        receipt['phase'] = 'activating';atomic(record, receipt)
        atomic(unit, (backup/'paired.service').read_bytes());ctl('daemon-reload');ctl('restart', 'termic-amiga-relay.service')
        deadline = time.monotonic()+wait
        while time.monotonic()<deadline:
            if confirm_file.stat().st_size <= 128 and confirm_file.read_text().strip() == nonce:
                receipt['phase'] = 'paired';atomic(record, receipt);return
            time.sleep(1)
        raise TimeoutError('Host did not confirm authenticated MCP access')
    except BaseException:
        atomic(unit, (backup/'relay.service').read_bytes());ctl('daemon-reload');ctl('restart', 'termic-amiga-relay.service')
        receipt['phase'] = 'rolled-back';atomic(record, receipt)
        raise


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--prepare', type=Path)
    parser.add_argument('--token-file', type=Path)
    parser.add_argument('--name', default='Termic computer adapter')
    parser.add_argument('--watch', type=Path)
    parser.add_argument('--confirm-file', type=Path)
    parser.add_argument('--nonce')
    args = parser.parse_args()
    if args.prepare and args.token_file and not args.watch:
        print(json.dumps(prepare(args.prepare, args.token_file, args.name)))
    elif args.watch and args.confirm_file and args.nonce and not args.prepare:
        watch(args.watch, args.confirm_file, args.nonce)
    else:
        parser.error('Choose preparation or timed activation')


if __name__ == '__main__':
    main()
