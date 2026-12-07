"""A314 queue and real Linux-tool semantics; synthetic files, no GitHub writes."""
import importlib.util
import io
import json
import os
from pathlib import Path
import shutil
import signal
import subprocess
import tarfile
import tempfile
import threading
import time
import unittest
from unittest.mock import patch
import zipfile

SPEC = importlib.util.spec_from_file_location('pi_worker', Path(__file__).resolve().parents[1] / 'pi/worker.py')
pi = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(pi)
JOB = '12345678-12345678-1234'


def job(action='status', options=None, files=None):
    return {'protocol': 1, 'id': JOB, 'workspace': 'Projects:Fixture/Tasks/test',
            'action': action, 'options': options or {}, 'files': files or {}}


class PiWorkerTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        self.worker = pi.Worker(self.root / 'shared', self.root / 'private')
        self.workspace = self.worker.workspace('Projects:Fixture/Tasks/test')
    def tearDown(self):
        self.temp.cleanup()
    def submit(self, value):
        pi.atomic(self.worker.jobs / (JOB + '.req'), value)
        self.assertTrue(self.worker.tick())
        return json.loads((self.worker.jobs / (JOB + '.res')).read_text())
    def test_queue_completion_and_no_replay(self):
        result = self.submit(job())
        self.assertEqual(result['status'], 'completed')
        self.assertIn('Pi/A314 worker ready', result['text'])
        self.assertFalse(self.worker.tick())
        restarted = pi.Worker(self.worker.shared, self.worker.state)
        restarted.recover()
        self.assertFalse(restarted.tick())
        self.assertEqual(json.loads((restarted.jobs / (JOB + '.res')).read_text()), result)
    def test_native_latin1_request(self):
        value = job('index', files={'main.c': '/* café */'})
        (self.worker.jobs / (JOB + '.req')).write_bytes(json.dumps(value, ensure_ascii=False).encode('latin1'))
        self.assertTrue(self.worker.tick())
        result = json.loads((self.worker.jobs / (JOB + '.res')).read_text())
        self.assertEqual(result['status'], 'completed')
        self.assertIn('café', self.worker.search(self.workspace, 'café'))

    def test_github_check_is_read_only_and_does_not_return_account_details(self):
        pi.request(job('github-check'))
        with patch.object(pi.shutil, 'which', return_value='/fixture/gh'), \
             patch.object(self.worker, 'command', return_value='private account detail') as command:
            result = self.submit(job('github-check'))
        command.assert_called_once_with(['gh', 'api', '--hostname', 'github.com', '--method', 'GET', 'user', '--silent'])
        self.assertEqual(result['status'], 'completed')
        self.assertIn('authenticated request succeeded', result['text'])
        self.assertNotIn('private account detail', result['text'])
        with self.assertRaises(ValueError):
            pi.request(job('github-check', files={'main.c': 'no source uploads'}))

    def test_github_check_handles_missing_cli_failure_permissions_and_cancel(self):
        with patch.object(pi.shutil, 'which', return_value=None), \
             patch.object(self.worker, 'command') as command:
            with self.assertRaisesRegex(ValueError, 'CLI missing'):
                self.worker.github_check()
            command.assert_not_called()
        with patch.object(pi.shutil, 'which', return_value='/fixture/gh'):
            for failure in (RuntimeError('private diagnostic'), TimeoutError(), OSError()):
                with patch.object(self.worker, 'command', side_effect=failure):
                    with self.assertRaisesRegex(ValueError, 'GitHub verification failed') as error:
                        self.worker.github_check()
                    self.assertNotIn('private diagnostic', str(error.exception))
            with patch.object(self.worker, 'command', side_effect=pi.Cancelled()):
                with self.assertRaises(pi.Cancelled): self.worker.github_check()
            with patch.object(self.worker, 'command', side_effect=['', 'false\n']):
                with self.assertRaisesRegex(ValueError, 'cannot push'):
                    self.worker.github_check('example/fixture')
            with patch.object(self.worker, 'command', side_effect=['', 'true\n']) as command:
                self.worker.github_check('example/fixture')
                self.assertEqual(command.call_args.args[0], ['gh', 'api', '--hostname', 'github.com',
                    '--method', 'GET', 'repos/example/fixture', '--jq', '.permissions.push == true'])

    def test_crash_claim_is_not_replayed(self):
        (self.worker.claims / (JOB + '.json')).write_bytes(b'')
        pi.atomic(self.worker.jobs / (JOB + '.req'), job())
        self.worker.recover()
        self.assertFalse(self.worker.tick())
        result = json.loads((self.worker.jobs / (JOB + '.res')).read_text())
        self.assertEqual(result['status'], 'interrupted')
    def test_cancel_before_start_has_no_effects(self):
        (self.worker.jobs / (JOB + '.cancel')).touch()
        result = self.submit(job('index', files={'main.c': 'int main() {}'}))
        self.assertEqual(result['status'], 'cancelled')
        self.assertFalse((self.workspace / 'index.db').exists())
    def test_mismatched_id_and_oversized_requests(self):
        value = job(); value['id'] = '00000000-00000000-0000'
        self.assertEqual(self.submit(value)['status'], 'failed')
        (self.worker.claims / (JOB + '.json')).unlink()
        (self.worker.jobs / (JOB + '.req')).write_bytes(b'x' * (pi.MAX_REQUEST + 1))
        self.assertTrue(self.worker.tick())
        self.assertIn('exceeds', json.loads((self.worker.jobs / (JOB + '.res')).read_text())['text'])
    def test_validation(self):
        bad = [dict(job(), protocol=True), dict(job(), workspace=''), dict(job(), extra=1),
               job('search', {'query': ''}), job('shell', {'command': 'whoami'}),
               job('index', files={'../outside.c': 'bad'}), job('index', files={'X.c': '', 'x.c': ''}),
               job('index', files={'a.c': '\0'}), job('index', files={'a.c': '😀'}),
               job('extract', {'name': 'dir/a.zip'})]
        for value in bad:
            with self.subTest(value=value), self.assertRaises((ValueError, UnicodeError)):
                pi.request(value)
        for url in ('http://example.com/a', 'https://user:pass@example.com/a', 'file:///tmp/a', 'https://example.com/a\n'):
            with self.assertRaises(ValueError):
                pi.https_url(url)
    def test_index_search_and_snapshot_replacement(self):
        self.worker.index(self.workspace, {'main.c': 'one\nNeedle café\n', 'src/test.py': 'needle\n'})
        result = self.worker.search(self.workspace, 'NEEDLE')
        self.assertIn('main.c:2:', result); self.assertIn('src/test.py:1:', result)
        self.worker.index(self.workspace, {'main.c': 'replacement'})
        self.assertEqual(self.worker.search(self.workspace, 'needle'), 'No matches in the Pi snapshot.\n')
        self.assertEqual(self.worker.workspace('projects:fixture/tasks/TEST'), self.workspace)
        self.assertNotEqual(self.worker.workspace('Projects:Other'), self.workspace)
    def test_index_transaction_survives_cancellation(self):
        self.worker.index(self.workspace, {'main.c': 'original'})
        with patch.object(self.worker, 'check', side_effect=pi.Cancelled()), self.assertRaises(pi.Cancelled):
            self.worker.index(self.workspace, {'main.c': 'replacement'})
        self.assertIn('original', self.worker.search(self.workspace, 'original'))
    def test_real_child_cancellation_and_output_bound(self):
        self.worker.job = JOB
        stop = threading.Timer(.3, lambda: (self.worker.jobs / (JOB + '.cancel')).touch())
        stop.start()
        try:
            with self.assertRaises(pi.Cancelled):
                self.worker.command([os.sys.executable, '-c', 'import time; time.sleep(30)'])
        finally:
            stop.join()
        self.worker.job = None
        with patch.object(pi, 'MAX_REQUEST', 1000), self.assertRaises(ValueError):
            self.worker.command([os.sys.executable, '-c', 'print("x"*10000)'])
    def archive(self, kind, name, content=b'hello', link=False):
        folder = self.workspace / 'downloads'; folder.mkdir(exist_ok=True)
        path = folder / ('fixture.' + kind)
        if kind == 'zip':
            with zipfile.ZipFile(path, 'w') as archive:
                info = zipfile.ZipInfo(name)
                if link:
                    info.external_attr = 0o120777 << 16
                archive.writestr(info, content)
        else:
            with tarfile.open(path, 'w') as archive:
                info = tarfile.TarInfo(name)
                if link:
                    info.type = tarfile.SYMTYPE; info.linkname = '/tmp/outside'
                else:
                    info.size = len(content)
                archive.addfile(info, io.BytesIO(content))
        return path.name
    def test_extract_zip_and_tar(self):
        for kind in ('zip', 'tar'):
            name = self.archive(kind, 'src/main.c')
            result = self.worker.extract(self.workspace, name)
            self.assertIn('Extracted 1 entries', result)
            self.assertEqual((self.workspace / 'extracted' / name / 'src/main.c').read_bytes(), b'hello')
            with self.assertRaisesRegex(ValueError, 'already exists'):
                self.worker.extract(self.workspace, name)
    def test_archive_traversal_symlinks_and_expansion_are_refused(self):
        for kind in ('zip', 'tar'):
            for name, link in (('../escape', False), ('/absolute', False), ('link', True)):
                archive = self.archive(kind, name, link=link)
                with self.subTest(kind=kind, name=name), self.assertRaises(ValueError):
                    self.worker.extract(self.workspace, archive)
        archive = self.archive('zip', 'main.c')
        with patch.object(pi, 'MAX_EXPANDED', 2), self.assertRaises(ValueError):
            self.worker.extract(self.workspace, archive)
        self.assertFalse(any((self.workspace / 'extracted').iterdir()))
    def test_download_checksum_and_preservation(self):
        data = b'archive bytes'
        opts = {'url': 'https://example.com/fixture.zip', 'name': 'fixture.zip', 'sha256': pi.hashlib.sha256(data).hexdigest()}
        class Opener:
            def open(self, *_args, **_kwargs):
                return io.BytesIO(data)
        with patch.object(pi.urllib.request, 'build_opener', return_value=Opener()):
            self.assertIn('Verified 13 bytes', self.worker.download(self.workspace, opts))
            with self.assertRaises(ValueError):
                self.worker.download(self.workspace, opts)
            opts['name'] = 'invalid.zip'; opts['sha256'] = '0' * 64
            with self.assertRaisesRegex(ValueError, 'SHA256'):
                self.worker.download(self.workspace, opts)
        self.assertEqual([p.name for p in (self.workspace / 'downloads').iterdir()], ['fixture.zip'])
    @unittest.skipUnless(shutil.which('git'), 'Git needed')
    def test_real_git_sync_preserves_branch_and_refuses_dirty_or_foreign_checkout(self):
        repo = self.workspace / 'git'; repo.mkdir()
        def git(*args):
            return self.worker.command(['git', '-C', str(repo), *args])
        git('init', '-b', 'termic/test')
        git('config', 'user.name', 'Fixture'); git('config', 'user.email', 'user@example.com')
        (repo / 'main.c').write_text('old\n')
        git('add', 'main.c'); git('commit', '-m', 'Initial fixture')
        git('remote', 'add', 'origin', 'https://github.com/example/fixture.git')
        options = {'action': 'sync', 'repository': 'example/fixture', 'branch': 'termic/test',
                   'base': 'main', 'title': 'Fixture update', 'body': ''}
        pi.request(job('git', options, {'main.c': 'new\n'}))
        with self.assertRaisesRegex(ValueError, 'changed since last sync'):
            self.worker.git(self.workspace, options, {'main.c': 'new\n'})
        self.worker.git(self.workspace, options, {'main.c': 'new\n'}, {'main.c': b'old\n'.hex()})
        self.assertEqual(git('log', '-1', '--format=%s').strip(), 'Fixture update')
        self.assertEqual((repo / 'main.c').read_text(), 'new\n')
        (repo / 'main.c').write_text('dirty\n')
        with self.assertRaisesRegex(ValueError, 'uncommitted'):
            self.worker.git(self.workspace, options, {'main.c': 'must not overwrite'})
        self.assertEqual((repo / 'main.c').read_text(), 'dirty\n')
        options['repository'] = 'example/different'
        with self.assertRaisesRegex(ValueError, 'different remote'):
            self.worker.git(self.workspace, options, {})


if __name__ == '__main__':
    unittest.main()
