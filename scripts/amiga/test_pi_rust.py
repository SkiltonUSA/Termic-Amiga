"""Rust queue validation, isolated snapshots, failure and cancellation."""
import unittest
from pathlib import Path
import sys
import threading
import time
from unittest.mock import patch
import test_pi_worker as base
pi, job = base.pi, base.job


class RustTests(unittest.TestCase):
    setUp = base.PiWorkerTests.setUp
    tearDown = base.PiWorkerTests.tearDown
    submit = base.PiWorkerTests.submit
    def test_rust_request_validation(self):
        files = {'Cargo.toml': '[package]\n', 'src/main.rs': 'fn main() {}', 'Cargo.lock': '# lock'}
        pi.request(job('rust', {'operation': 'build'}, files))
        for value in (job('rust', {'operation': 'install'}), job('rust', {'operation': 'status'}, files),
                      job('rust', {'operation': 'run', 'args': 'shell'}),
                      job('rust', {'operation': 'build'}, {'.cargo/config.toml': 'bad'}),
                      job('rust', {'operation': 'build'}, {'nested/Cargo.lock': 'bad'})):
            with self.assertRaises(ValueError): pi.request(value)

    def test_toolchain_missing_is_explicit(self):
        with patch.object(pi.Path, 'home', return_value=self.root):
            result = self.submit(job('rust', {'operation': 'status'}))
        self.assertEqual(result['status'], 'failed')
        self.assertIn('not installed', result['text'])

    def test_snapshot_is_fresh_and_build_cache_persists(self):
        home = self.root / '.local/share/termic-rust'
        cargo = home / 'cargo/bin/cargo'
        cargo.parent.mkdir(parents=True);cargo.touch()
        observed = []
        def command(args, cwd=None, environment=None, timeout=None, progress=False):
            observed.append((args, environment, timeout))
            self.assertEqual((cwd/'src/main.rs').read_text(), 'fn main() {}')
            self.assertFalse((cwd/'old.rs').exists())
            cache = Path(environment['CARGO_TARGET_DIR']);cache.mkdir(exist_ok=True)
            (cache/'sentinel').touch()
            self.assertEqual(environment['CARGO_BUILD_JOBS'], '1')
            return 'synthetic Cargo output\n'
        files = {'Cargo.toml': '[package]\n', 'src/main.rs': 'fn main() {}'}
        with patch.object(pi.Path, 'home', return_value=self.root), patch.object(self.worker, 'command', side_effect=command):
            for operation in ('build', 'test', 'run'):
                text = self.worker.rust(self.workspace, operation, files)
                self.assertIn('Pi Linux', text)
        self.assertTrue((self.workspace/'rust/target/sentinel').exists())
        self.assertEqual(list((self.workspace/'rust').iterdir()), [self.workspace/'rust/target'])
        self.assertEqual([args[1] for args, _, _ in observed], ['build', 'test', 'run'])
        self.assertTrue(all('--offline' in args and timeout == 1800 for args, _, timeout in observed))

    def test_failure_receipt_and_cleanup(self):
        cargo = self.root / '.local/share/termic-rust/cargo/bin/cargo'
        cargo.parent.mkdir(parents=True);cargo.touch()
        with patch.object(pi.Path, 'home', return_value=self.root), patch.object(self.worker, 'command', side_effect=RuntimeError('synthetic compile error')):
            result = self.submit(job('rust', {'operation': 'build'}, {'Cargo.toml': '[package]'}))
        self.assertEqual(result['status'], 'failed')
        self.assertIn('synthetic compile error', result['text'])
        self.assertEqual(list((self.workspace/'rust').iterdir()), [])

    def test_progress_preserves_full_output_and_job_identity(self):
        self.worker.job='12345678-12345678-1234'
        text=self.worker.command([sys.executable, '-c', 'import time;print("progress marker",flush=True);time.sleep(2.3);print("done")'], progress=True)
        self.assertEqual(text, 'progress marker\ndone\n')
        import json
        progress=json.loads((self.worker.jobs/(self.worker.job+'.prog')).read_text())
        self.assertEqual(progress['id'], self.worker.job)
        self.assertEqual(progress['text'], 'progress marker\n')

    def test_timeout_and_stop_kill_the_command(self):
        self.worker.job = '12345678-12345678-1234'
        marker = self.root/'started'
        code = 'import time;from pathlib import Path;Path(%r).write_text("started");time.sleep(30)' % str(marker)
        with self.assertRaises(TimeoutError):
            self.worker.command([sys.executable, '-c', code], timeout=.4)
        marker.unlink(missing_ok=True)
        def cancel():
            end=time.monotonic()+5
            while not marker.exists() and time.monotonic()<end: time.sleep(.02)
            (self.worker.jobs/(self.worker.job+'.cancel')).touch()
        thread=threading.Thread(target=cancel);thread.start()
        try:
            with self.assertRaises(pi.Cancelled): self.worker.command([sys.executable, '-c', code], timeout=8)
        finally: thread.join()
