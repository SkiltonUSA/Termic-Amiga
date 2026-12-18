"""Private Pi tool installation. Never invoke APT on the test host."""
import importlib.util
from pathlib import Path
import unittest

spec = importlib.util.spec_from_file_location('installer', Path(__file__).resolve().parents[1]/'pi/install_clangd.py')
installer = importlib.util.module_from_spec(spec)
spec.loader.exec_module(installer)


class PrivateInstallTests(unittest.TestCase):
    def test_exact_versions_including_epoch(self):
        output = ('Inst libllvm19 (19.1 Raspbian:trixie [armhf])\n'
                  'Inst clangd-19 (1:19.1.7-3+rpi2 Raspbian:trixie [armhf])\n'
                  'Conf clangd-19 (1:19.1.7-3+rpi2 Raspbian:trixie [armhf])')
        self.assertEqual(installer.packages(output), ['libllvm19=19.1', 'clangd-19=1:19.1.7-3+rpi2'])

    def test_reject_ambiguous_or_system_changing_plan(self):
        for change in ('Remv existing', 'Inst existing [1] (2 distro)', 'Inst unexpected'):
            with self.subTest(change=change), self.assertRaises(ValueError):
                installer.packages('Inst clangd-19 (1:19 pi)\n' + change)
        with self.assertRaises(ValueError):
            installer.packages('')
