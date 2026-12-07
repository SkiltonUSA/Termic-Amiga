"""Enforce the user-facing native drawer layout before packaging/install checks."""
from pathlib import Path

ROOT_FILES = frozenset({'Termic Amiga', 'Termic Amiga.info', 'README.txt', 'ABOUT-LICENSE.txt'})
ROOT_DRAWERS = frozenset({'Program', 'Projects'})


def check_native_layout(root):
    root = Path(root)
    actual = {p.name for p in root.iterdir()}
    expected = ROOT_FILES | ROOT_DRAWERS
    if actual != expected:
        raise ValueError('Invalid native top level: unexpected=' + str(sorted(actual - expected))
                         + ', missing=' + str(sorted(expected - actual)))
    for name in ROOT_FILES:
        if not (root / name).is_file() or (root / name).is_symlink():
            raise ValueError('Expected a regular root file: ' + name)
    for name in ROOT_DRAWERS:
        if not (root / name).is_dir() or (root / name).is_symlink():
            raise ValueError('Expected a root drawer: ' + name)
    for name in ('TermicNative', 'TermicCLI', 'TermicAgent', 'TermicMCP', 'TermicStorage', 'TermicCheck',
                 'Termic.guide', 'BuildNative', 'Setup', 'InstallSDK', 'InstallUI'):
        if not (root / 'Program' / name).is_file():
            raise ValueError('Missing program file: ' + name)
    if not (root / 'Projects/Starter/main.c').is_file():
        raise ValueError('Missing starter project')
