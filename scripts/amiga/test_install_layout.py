"""Reject clutter and misplaced components; exercise native project defaults."""
from pathlib import Path
import subprocess
import tempfile
import unittest
from install_layout import check_native_layout, ROOT_FILES, ROOT_DRAWERS

ROOT = Path(__file__).resolve().parents[2]


class LayoutTests(unittest.TestCase):
    def test_native_defaults(self):
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / 'layout'
            subprocess.run(['cc', '-std=c99', '-Wall', '-Wextra', '-Werror',
                            '-fsanitize=address,undefined',
                            str(ROOT/'amiga/native/tests/test_install_layout.c'),
                            '-o', str(binary)], check=True)
            subprocess.run([str(binary)], check=True)

    def test_package_contract(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for name in ROOT_FILES: (root/name).write_bytes(b'fixture')
            for name in ROOT_DRAWERS: (root/name).mkdir()
            for name in ('TermicNative', 'TermicCLI', 'TermicAgent', 'TermicMCP', 'TermicStorage', 'TermicCheck',
                         'Termic.guide', 'BuildNative', 'Setup', 'InstallSDK', 'InstallUI'):
                (root/'Program'/name).write_bytes(b'fixture')
            (root/'Projects/Starter').mkdir()
            (root/'Projects/Starter/main.c').write_text('int main(void) { return 0; }')
            check_native_layout(root)
            for name in ('TermicNative', 'TermicNative.info', 'ReadMe', 'screenshot.png', 'Backup'):
                with self.subTest(name=name):
                    (root/name).write_bytes(b'clutter')
                    with self.assertRaises(ValueError): check_native_layout(root)
                    (root/name).unlink()
            (root/'Program/TermicNative').rename(root/'TermicNative')
            with self.assertRaises(ValueError): check_native_layout(root)
