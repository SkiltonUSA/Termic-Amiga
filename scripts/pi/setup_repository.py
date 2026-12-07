#!/usr/bin/env python3
"""Prepare the public Termic-Amiga source checkout on the Pi without credentials.

Existing checkouts are inspected, never reset or switched. No push, commit,
authentication transfer, or global Git configuration change is performed.
"""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

URL = 'https://github.com/SkiltonUSA/Termic-Amiga.git'


def command(args):
    env = dict(os.environ, GIT_TERMINAL_PROMPT='0', GIT_PAGER='cat')
    result = subprocess.run(args, env=env, stdin=subprocess.DEVNULL,
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=900)
    if result.returncode:
        raise RuntimeError(result.stderr.decode('utf8', 'replace')[-4096:])
    return result.stdout.decode('utf8', 'replace').strip()


def setup(destination):
    destination = Path(destination).expanduser()
    if destination.is_symlink():
        raise ValueError('Repository destination is a symbolic link')
    destination = destination.resolve()
    if not shutil.which('git'):
        raise ValueError('Install Git on the Pi first')
    created = False
    if not destination.exists():
        destination.parent.mkdir(parents=True, exist_ok=True)
        pending = destination.with_name(destination.name + '.clone-pending')
        if pending.exists():
            raise ValueError('An interrupted clone exists; inspect it before retrying')
        # No arbitrary hooks or local file transport during the network clone.
        command(['git', '-c', 'core.hooksPath=/dev/null', '-c', 'protocol.file.allow=never',
                 'clone', '--origin', 'origin', '--', URL, str(pending)])
        os.rename(str(pending), str(destination))
        created = True
    def git(*args):
        return command(['git', '-C', str(destination), *args])
    if git('remote', 'get-url', 'origin').lower() != URL.lower():
        raise ValueError('Existing checkout belongs to another remote; left unchanged')
    return {'status': 'completed', 'created': created, 'path': str(destination),
            'remote': URL, 'head': git('rev-parse', 'HEAD'), 'branch': git('branch', '--show-current'),
            'changes': git('status', '--porcelain'), 'git': command(['git', '--version']),
            'github_cli_installed': bool(shutil.which('gh')),
            'authentication': 'not checked; public clone requires no credentials'}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--destination', type=Path, default=Path.home() / 'Projects/Termic-Amiga')
    parser.add_argument('--receipt', type=Path, required=True)
    args = parser.parse_args()
    try:
        result = setup(args.destination)
    except Exception as error:
        result = {'status': 'failed', 'error': str(error)}
    args.receipt.write_text(json.dumps(result, indent=2))
    print(json.dumps(result, indent=2))
    return int(result['status'] != 'completed')


if __name__ == '__main__':
    sys.exit(main())
