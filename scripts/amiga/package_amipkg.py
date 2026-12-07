#!/usr/bin/env python3
"""Generate a pinned AmiPkg entry for an already-built Termic LHA.

The URL must identify the exact archive being published. This does not upload
an archive, change a catalog, or install anything on a machine.
"""
import argparse
from datetime import date
import hashlib
import json
from pathlib import Path
from urllib.parse import urlparse
import re


DEFAULT_INSTALL_DIR = 'SYS:Programs/Termic-Amiga'
MANAGED_DRAWERS = ('Source', 'SDK', 'Tools', 'apps', 'Template', 'Examples', 'Defaults')


def recipe(install_dir=DEFAULT_INSTALL_DIR):
    # Paths become AmigaDOS commands as well as recipe destinations.
    if not re.fullmatch(r'[A-Za-z0-9_. -]+:[A-Za-z0-9_./ -]+', install_dir) or len(install_dir) > 100:
        raise ValueError('Supply a volume-absolute installation drawer (maximum 100 characters)')
    if any(part in ('', '.', '..') for part in install_dir.split(':', 1)[1].split('/')):
        raise ValueError('Installation drawer must not contain parent or empty components')
    program = install_dir + '/Program'
    return {'recipeSchema': 2, 'ops': [
        {'op': 'preScript', 'lines': [
            'FailAt 10', 'Version muimaster.library 21', 'If WARN', ' Quit 20', 'EndIf',
            'If NOT EXISTS C:lha', ' Echo "Install LhA in C: before installing Termic."',
            ' Quit 20', 'EndIf']},
        {'op': 'copyGlob', 'src': 'Termic-Amiga/*', 'dest': install_dir},
        {'op': 'copyGlob', 'src': 'Termic-Amiga/Program/*', 'dest': program},
        *[{'op': 'copyTree', 'src': 'Termic-Amiga/Program/' + name,
           'dest': program + '/' + name} for name in MANAGED_DRAWERS],
        {'op': 'postScript', 'lines': [
            'FailAt 10', 'Stack 262144', 'Assign Termic: "' + program + '"',
            'Execute Termic:InstallDefaults', 'Execute Termic:InstallSDK',
            'Execute Termic:InstallUI', 'Termic:TermicCheck',
            '"' + install_dir + '/Termic Amiga" --make-icons',
            'Echo "Termic installed. Open the Termic Amiga Workbench icon."']}
    ]}


def entry(archive, url, version, install_dir=DEFAULT_INSTALL_DIR):
    if urlparse(url).scheme not in ('http', 'https') or not urlparse(url).netloc:
        raise ValueError('Supply the HTTP(S) URL of this exact release archive')
    if not version or len(version) > 47:
        raise ValueError('Supply a version of at most 47 characters')
    raw = Path(archive).read_bytes()
    if len(raw) < 7 or raw[2:5] != b'-lh':
        raise ValueError('Expected an LHA archive')
    return {
        'id': 'termic-amiga', 'name': 'Termic Amiga', 'version': version,
        'description': 'Native MUI agent workspace, task board, editor and build tools',
        'conflicts': [], 'provides': [],
        'category': 'Development', 'added': date.today().isoformat(), 'tier': 'A',
        'archive': {'url': url, 'mirrors': [], 'sha256': hashlib.sha256(raw).hexdigest(), 'sizeBytes': len(raw)},
        'requirements': {'minCPU': '68020', 'minKS': '3.2', 'network': True, 'amiSSL': True},
        'deps': [{'id': 'texteditormcc', 'min': '15.56'}, {'id': 'amissl', 'min': '5.27'}],
        'requiredCapabilities': ['copy-glob-v1', 'copy-tree-v1', 'pre-post-script-v1'],
        'recipe': recipe(install_dir)
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--archive', type=Path, required=True)
    parser.add_argument('--archive-url', required=True)
    parser.add_argument('--version', required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--install-dir', default=DEFAULT_INSTALL_DIR,
                        help='Installation drawer baked into this catalog entry; preserve it on upgrades')
    args = parser.parse_args()
    value = entry(args.archive, args.archive_url, args.version, args.install_dir)
    with args.output.open('x') as stream:
        stream.write(json.dumps(value, indent=2) + '\n')
    print(args.output)


if __name__ == '__main__':
    main()
