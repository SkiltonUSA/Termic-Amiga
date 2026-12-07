#!/usr/bin/env python3
"""Prepare a private SSH identity and host startup definition; never start it.

Install the emitted restricted public-key line on the Pi using an existing
trusted connection. Activate startup only after stopping the old backend.
"""
import argparse
import ipaddress
import os
from pathlib import Path, PurePosixPath
import plistlib
import re
import shlex
import shutil
import subprocess
import sys
import xml.etree.ElementTree as ET

from pi_transport import ssh_config

LABEL = 'com.skiltonusa.termic.pi-relay'
TASK = 'Termic Amiga Pi Relay'


def authorized_key(public, client_ip, program, stage):
    address = ipaddress.IPv4Address(client_ip)
    if address not in ipaddress.ip_network('100.64.0.0/10'):
        raise ValueError('Use this host\'s Tailscale IPv4 address')
    fields = public.split()
    if len(fields) < 2 or fields[0] != 'ssh-ed25519' or not re.fullmatch(r'[A-Za-z0-9+/=]+', fields[1]):
        raise ValueError('Expected an Ed25519 public key')
    for path in (program, stage):
        if not PurePosixPath(path).is_absolute() or any(c in str(path) for c in '\r\n\0'):
            raise ValueError('Use absolute Pi paths')
    command = shlex.join([str(PurePosixPath(program)/'relay_stage.py'), '--root', str(stage)])
    command = command.replace('\\', '\\\\').replace('"', '\\"')
    return (f'from="{address}",restrict,port-forwarding,permitopen="127.0.0.1:55110",'
            f'permitlisten="127.0.0.1:55110",command="{command}" {fields[0]} {fields[1]} termic-pi-relay\n')


def mac_startup(command, state):
    return plistlib.dumps({'Label': LABEL, 'ProgramArguments': list(map(str, command)),
        'RunAtLoad': True, 'KeepAlive': True, 'ThrottleInterval': 10,
        'StandardOutPath': str(state/'adapter.log'), 'StandardErrorPath': str(state/'adapter.log'),
        'WorkingDirectory': str(state), 'Umask': 0o077})


def windows_startup(command, user):
    # InteractiveToken uses the signed-in user's account, without a stored password.
    namespace = 'http://schemas.microsoft.com/windows/2004/02/mit/task'
    ET.register_namespace('', namespace)
    def add(parent, tag, text=None, **attributes):
        node = ET.SubElement(parent, '{'+namespace+'}'+tag, attributes)
        node.text = text
        return node
    root = ET.Element('{'+namespace+'}Task', {'version': '1.2'})
    trigger = add(add(root, 'Triggers'), 'LogonTrigger')
    add(trigger, 'Enabled', 'true'); add(trigger, 'UserId', user)
    principal = add(add(root, 'Principals'), 'Principal', id='Author')
    add(principal, 'UserId', user); add(principal, 'LogonType', 'InteractiveToken')
    add(principal, 'RunLevel', 'LeastPrivilege')
    settings = add(root, 'Settings')
    for tag, value in (('MultipleInstancesPolicy','IgnoreNew'),
            ('DisallowStartIfOnBatteries','false'),('StopIfGoingOnBatteries','false'),
            ('StartWhenAvailable','true'),('ExecutionTimeLimit','PT0S')):
        add(settings, tag, value)
    restart = add(settings, 'RestartOnFailure')
    add(restart, 'Interval', 'PT1M'); add(restart, 'Count', '10')
    action = add(add(root, 'Actions', Context='Author'), 'Exec')
    add(action, 'Command', str(command[0]))
    add(action, 'Arguments', subprocess.list2cmdline(list(map(str, command[1:]))))
    return ET.tostring(root, encoding='utf-16', xml_declaration=True)


def prepare(state, host, user, known_hosts, client_ip, pi_home, command, platform=None, login=None):
    platform = platform or sys.platform
    if platform not in ('darwin', 'win32'):
        raise ValueError('Host startup supports macOS and Windows')
    state = Path(state).absolute()
    if state.exists() or state.is_symlink():
        raise ValueError('Existing host setup preserved; choose a new directory or inspect it first')
    if not Path(known_hosts).is_file() or not Path(known_hosts).read_text().strip():
        raise ValueError('Supply independently verified Pi known_hosts')
    # Validate everything before creating keys or files.
    config = ssh_config(host, user, state/'identity', state/'known_hosts')
    remote_program = PurePosixPath(pi_home)/'.local/lib/termic-relay'
    remote_stage = PurePosixPath(pi_home)/'.local/state/termic-relay/staging'/str(ipaddress.IPv4Address(client_ip))
    authorized_key('ssh-ed25519 AAAA', client_ip, remote_program, remote_stage)
    state.mkdir(parents=True, mode=0o700)
    subprocess.run(['ssh-keygen', '-q', '-t', 'ed25519', '-N', '', '-C', 'termic-pi-relay',
                    '-f', str(state/'identity')], check=True, timeout=30)
    shutil.copyfile(known_hosts, state/'known_hosts')
    (state/'ssh.conf').write_text(config)
    (state/'authorized-key.txt').write_text(authorized_key(
        (state/'identity.pub').read_text(), client_ip, remote_program, remote_stage))
    args = [*command, '--ssh-config', str(state/'ssh.conf'), '--log', str(state/'adapter.log')]
    if platform == 'darwin':
        target = state/(LABEL+'.plist'); data = mac_startup(args, state)
    else:
        login = login or os.environ.get('USERDOMAIN', '.')+'\\'+os.environ['USERNAME']
        target = state/'startup.xml'; data = windows_startup(args, login)
    target.write_bytes(data)
    if os.name != 'nt':
        for path in state.iterdir():
            path.chmod(0o600)
    return target


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('host', 'user', 'client-ip', 'pi-home'):
        parser.add_argument('--'+name, required=True)
    for name in ('state', 'known-hosts'):
        parser.add_argument('--'+name, required=True, type=Path)
    parser.add_argument('command', nargs=argparse.REMAINDER,
        help='After --, absolute executable and adapter arguments (source or bundled worker)')
    args = parser.parse_args()
    command = args.command[1:] if args.command[:1] == ['--'] else args.command
    if not command or not Path(command[0]).is_absolute():
        parser.error('Supply an absolute adapter executable after --')
    print(prepare(args.state, args.host, args.user, args.known_hosts, args.client_ip, args.pi_home, command))
