import hashlib
import importlib.util
import io
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

spec = importlib.util.spec_from_file_location('rust_install', Path(__file__).resolve().parents[1]/'pi/install_rust.py')
installer = importlib.util.module_from_spec(spec)
spec.loader.exec_module(installer)


class RustInstallTests(unittest.TestCase):
    def test_refuses_root_or_wrong_cpu(self):
        with patch.object(installer.os, 'getuid', return_value=0):
            with self.assertRaises(ValueError): installer.install()
        with patch.object(installer.os, 'getuid', return_value=1000), patch.object(installer.platform, 'machine', return_value='armv7l'):
            with self.assertRaises(ValueError): installer.install()

    def test_checksum_and_minimal_private_toolchain(self):
        with tempfile.TemporaryDirectory() as directory, \
             patch.object(installer.Path, 'home', return_value=Path(directory)), \
             patch.object(installer.os, 'getuid', return_value=1000), \
             patch.object(installer.platform, 'system', return_value='Linux'), \
             patch.object(installer.platform, 'machine', return_value='armv6l'), \
             patch.object(installer.shutil, 'which', return_value='/usr/bin/cc'), \
             patch.object(installer, 'verify_toolchain') as verify, \
             patch.object(installer.subprocess, 'run') as execute, \
             patch.object(installer.subprocess, 'check_output', return_value=b'synthetic version\n'):
            with patch.object(installer.urllib.request, 'urlopen', return_value=io.BytesIO(b'corrupted')):
                with self.assertRaisesRegex(ValueError, 'checksum'): installer.install()
            execute.assert_not_called()
            raw=b'synthetic bootstrap'
            with patch.object(installer, 'SHA256', hashlib.sha256(raw).hexdigest()), \
                 patch.object(installer.urllib.request, 'urlopen', return_value=io.BytesIO(raw)):
                result=installer.install()
            self.assertEqual(result['status'], 'completed')
            verify.assert_called_once()
            self.assertTrue(result['compile_run_test'])
            args, kwargs=execute.call_args
            self.assertIn('--no-modify-path', args[0])
            self.assertIn('minimal', args[0])
            self.assertIn('arm-unknown-linux-gnueabihf', args[0])
            self.assertEqual(kwargs['env']['RUSTUP_IO_THREADS'], '1')
            self.assertTrue(kwargs['env']['CARGO_HOME'].endswith('/.local/share/termic-rust/cargo'))
            self.assertFalse((Path(directory)/'.cargo').exists())

    def test_compiler_crash_cannot_report_installation_success(self):
        from types import SimpleNamespace
        with tempfile.TemporaryDirectory() as directory:
            root=Path(directory)
            with patch.object(installer.subprocess, 'run', return_value=SimpleNamespace(returncode=-4, stdout=b'synthetic illegal instruction')):
                with self.assertRaisesRegex(RuntimeError, 'self-test failed'):
                    installer.verify_toolchain(root, {})
            self.assertEqual(list(root.iterdir()), [])
            with patch.object(installer.subprocess, 'run', side_effect=[
                SimpleNamespace(returncode=0, stdout=b'TERMIC_RUST_READY\n'),
                SimpleNamespace(returncode=0, stdout=b'1 passed')]) as execute:
                installer.verify_toolchain(root, {})
            self.assertEqual([call.args[0][1] for call in execute.call_args_list], ['run', 'test'])
            self.assertEqual(execute.call_args.kwargs['env']['CARGO_BUILD_JOBS'], '1')
