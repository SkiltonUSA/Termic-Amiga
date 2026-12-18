#!/usr/bin/env python3
"""Install a private clangd 19 for Termic from the Pi's authenticated APT catalogue.

No system package changes, maintainer scripts, shell profile edits or sudo.
The wrapper confines the private library search path to this process.
"""
import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile


def packages(simulation):
    items = []
    for line in simulation.splitlines():
        if line.startswith('Remv '):
            raise ValueError('APT proposed removals. Use a supported OS package set.')
        if line.startswith('Inst '):
            match = re.match(r'Inst ([a-z0-9.+-]+) \(([^ ]+) ', line)
            if not match:
                raise ValueError('APT proposed upgrades or an unknown dependency format')
            items.append('='.join(match.groups()))
    if not any(item.startswith('clangd-19=') for item in items):
        raise ValueError('No clangd-19 candidate. Check the Pi package catalogue.')
    return items


def install():
    if os.getuid() == 0:
        raise ValueError('Run as the Pi login user')
    root = Path.home()/'.local/lib/termic-clangd'
    dest = root/'clangd'
    def version(path):
        return subprocess.check_output([str(path),'--version'],text=True,timeout=45).splitlines()[0]
    if shutil.which('clangd'):
        return version(shutil.which('clangd'))
    if dest.is_file():
        return version(dest)
    if root.exists():
        raise ValueError('Inspect the existing private installation first')
    env = dict(os.environ, LC_ALL='C')
    apt = ['apt-get','-o','Acquire::AllowInsecureRepositories=false',
           '-o','APT::Get::AllowUnauthenticated=false','-o','Acquire::Retries=2']
    simulation = subprocess.check_output(apt + ['--simulate','--no-install-recommends','install','clangd-19'],
                                         env=env,text=True,timeout=180)
    wanted = packages(simulation)
    root.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=root.parent,prefix='clang-stage-') as tmp:
        folder = Path(tmp)/'tool'
        folder.mkdir()
        subprocess.run(apt + ['download', *wanted],cwd=tmp,env=env,check=True,timeout=900)
        files = list(Path(tmp).glob('*.deb'))
        if len(files) != len(wanted):
            raise ValueError('Incomplete dependency download')
        for archive in files:
            subprocess.run(['dpkg-deb','--extract',str(archive),str(folder)],check=True,timeout=180)
        runner = folder/'clangd'
        runner.write_text('''#!/bin/sh
root=$(dirname "$0")
export LD_LIBRARY_PATH="$root/usr/lib/arm-linux-gnueabihf:$root/usr/lib/llvm-19/lib"
exec "$root/usr/lib/llvm-19/bin/clangd" "$@"
''')
        runner.chmod(0o700)
        (folder/'packages.txt').write_text('\n'.join(wanted)+'\n')
        checked = version(runner)
        folder.rename(root)
        return checked


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--receipt',type=Path)
    args = parser.parse_args()
    try:
        outcome = dict(status='completed',version=install())
    except Exception as exc:
        outcome = dict(status='failed',reason=str(exc)[:500])
    if args.receipt:
        temp = args.receipt.with_suffix('.tmp')
        temp.write_text(json.dumps(outcome))
        temp.replace(args.receipt)
    print(json.dumps(outcome))
    raise SystemExit(outcome['status'] != 'completed')
