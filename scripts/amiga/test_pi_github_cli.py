import hashlib
import importlib.util
import io
from pathlib import Path
import tarfile
import unittest
from unittest.mock import patch

spec = importlib.util.spec_from_file_location('pi_gh', Path(__file__).resolve().parents[1] / 'pi/install_github_cli.py')
gh = importlib.util.module_from_spec(spec)
spec.loader.exec_module(gh)


class GitHubCLIInstallation(unittest.TestCase):
    def archive(self, link=False):
        out = io.BytesIO()
        with tarfile.open(fileobj=out, mode='w:gz') as tar:
            for name in ('bin/gh', 'LICENSE'):
                item = tarfile.TarInfo('gh_%s_linux_armv6/%s' % (gh.VERSION, name))
                if link and name == 'bin/gh':
                    item.type = tarfile.SYMTYPE
                    item.linkname = '/tmp/unsafe'
                    tar.addfile(item)
                else:
                    item.size = 7
                    tar.addfile(item, io.BytesIO(b'fixture'))
        return out.getvalue()

    def test_pi_architecture_selection(self):
        self.assertEqual(gh.architecture('armv6l'), 'armv6')
        self.assertEqual(gh.architecture('aarch64'), 'arm64')
        with self.assertRaises(ValueError):
            gh.architecture('x86_64')

    def test_verified_members_and_tampered_archive(self):
        raw = self.archive()
        with patch.dict(gh.SHA256, armv6=hashlib.sha256(raw).hexdigest()):
            self.assertEqual(gh.payload(raw, 'armv6')['bin/gh'], b'fixture')
            with self.assertRaisesRegex(ValueError, 'checksum'):
                gh.payload(raw + b'changed', 'armv6')

    def test_links_cannot_become_executables(self):
        raw = self.archive(link=True)
        with patch.dict(gh.SHA256, armv6=hashlib.sha256(raw).hexdigest()):
            with self.assertRaisesRegex(ValueError, 'member'):
                gh.payload(raw, 'armv6')
