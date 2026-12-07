"""Real Git state transitions in synthetic repositories; no network writes."""
import test_pi_worker as fixture
pi, job = fixture.pi, fixture.job
import json
import shutil
import unittest
from unittest.mock import patch


@unittest.skipUnless(shutil.which('git'), 'Git needed')
class PiGitTests(unittest.TestCase):
    setUp = fixture.PiWorkerTests.setUp
    tearDown = fixture.PiWorkerTests.tearDown

    def git(self, *args):
        return self.worker.command(['git', '-C', str(self.repo), *args])

    def prepare(self):
        self.repo = self.workspace / 'git'; self.repo.mkdir()
        self.git('init', '-b', 'termic/test')
        self.git('config', 'user.name', 'Fixture')
        self.git('config', 'user.email', 'user@example.com')
        (self.repo / 'main.c').write_text('original\n')
        self.git('add', 'main.c'); self.git('commit', '-m', 'Fixture base')
        self.git('remote', 'add', 'origin', 'https://github.com/example/fixture.git')
        self.git('update-ref', 'refs/remotes/origin/main', 'HEAD')
        self.options = {'action': 'status', 'repository': 'example/fixture',
                        'branch': 'termic/test', 'base': 'main', 'title': '', 'body': ''}

    def action(self, action, files=None):
        options = dict(self.options, action=action)
        pi.request(job('git', options, files))
        return self.worker.git(self.workspace, options, files or {})

    def test_branch_controls_preserve_dirty_files(self):
        self.prepare()
        self.assertIn('termic/test', self.action('branches'))
        self.assertIn('example/fixture', self.action('remotes'))
        self.options['branch'] = 'termic/second'
        self.action('create')
        self.assertEqual(self.git('branch', '--show-current').strip(), 'termic/second')
        self.options['branch'] = 'termic/test'
        (self.repo / 'main.c').write_text('uncommitted\n')
        with self.assertRaisesRegex(ValueError, 'uncommitted'):
            self.action('checkout')
        self.assertEqual((self.repo / 'main.c').read_text(), 'uncommitted\n')
        self.git('restore', 'main.c'); self.action('checkout')
        self.assertEqual(self.git('branch', '--show-current').strip(), 'termic/test')
        self.options['branch'] = 'termic/missing'
        with self.assertRaises(RuntimeError): self.action('checkout')
        self.assertEqual(self.git('branch', '--show-current').strip(), 'termic/test')

    def test_diff_and_committed_pi_edits_are_not_overwritten(self):
        self.prepare(); self.options['title'] = 'Sync fixture'
        self.action('sync', {'main.c': 'original\n'})
        self.action('sync', {'main.c': 'synced\n', 'other.c': 'keep\n'})
        self.assertIn('+synced', self.action('diff'))
        (self.repo / 'main.c').write_text('newer Pi commit\n')
        self.git('add', 'main.c'); self.git('commit', '-m', 'Pi edit')
        with self.assertRaisesRegex(ValueError, 'changed since last sync'):
            self.action('sync', {'other.c': 'must not be written\n', 'main.c': 'synced\n'})
        self.assertEqual((self.repo / 'other.c').read_text(), 'keep\n')
        self.assertEqual((self.repo / 'main.c').read_text(), 'newer Pi commit\n')
        self.assertEqual(self.git('status', '--porcelain').strip(), '')
        self.action('sync', {'main.c': 'newer Pi commit\n'})
        baseline = self.workspace / ('git-sync-' + pi.hashlib.sha256(b'termic/test').hexdigest()[:16] + '.json')
        self.assertEqual(json.loads(baseline.read_text())['main.c'],
                         pi.hashlib.sha256(b'newer Pi commit\n').hexdigest())

    def test_merge_conflicts_remain_visible_and_abort_restores_task(self):
        self.prepare()
        self.git('checkout', '-b', 'fixture-base')
        (self.repo / 'main.c').write_text('base edit\n')
        self.git('add', 'main.c'); self.git('commit', '-m', 'Changed base')
        self.git('update-ref', 'refs/remotes/origin/main', 'HEAD')
        self.git('checkout', 'termic/test')
        (self.repo / 'main.c').write_text('task edit\n')
        self.git('add', 'main.c'); self.git('commit', '-m', 'Changed task')
        original = self.git('rev-parse', 'HEAD')
        command = self.worker.command
        def offline_fetch(args, **kwargs):
            if args[-3:] == ['fetch', '--no-tags', 'origin']:
                return 'Fixture remote already fetched\n'
            return command(args, **kwargs)
        with patch.object(self.worker, 'command', side_effect=offline_fetch):
            self.assertIn('Fetched origin', self.action('fetch'))
            with self.assertRaisesRegex(RuntimeError, 'Merge needs attention'):
                self.action('merge-base')
        self.assertTrue((self.repo / '.git/MERGE_HEAD').exists())
        self.assertIn('Unmerged paths', self.action('status'))
        self.options['title'] = 'Blocked sync'
        with self.assertRaisesRegex(ValueError, 'unresolved'):
            self.action('sync', {'main.c': 'unsafe'})
        self.action('abort-merge')
        self.assertFalse((self.repo / '.git/MERGE_HEAD').exists())
        self.assertEqual(self.git('rev-parse', 'HEAD'), original)
        self.assertEqual((self.repo / 'main.c').read_text(), 'task edit\n')
        with self.assertRaisesRegex(ValueError, 'No merge'):
            self.action('abort-merge')

    def test_unsupported_action_is_rejected_before_git(self):
        self.prepare()
        with self.assertRaisesRegex(ValueError, 'Unsupported Git'):
            self.action('reset')

    def test_pr_checks_credentials_before_any_git_changes(self):
        self.prepare(); self.options['title'] = 'Fixture PR'
        original = self.git('rev-parse', 'HEAD')
        with patch.object(self.worker, 'github_check', side_effect=ValueError('Sign in on Pi')) as check:
            with self.assertRaisesRegex(ValueError, 'Sign in'):
                self.action('pr', {'main.c': 'must not be written\n'})
        check.assert_called_once_with('example/fixture')
        self.assertEqual((self.repo / 'main.c').read_text(), 'original\n')
        self.assertEqual(self.git('rev-parse', 'HEAD'), original)
        self.assertEqual(self.git('status', '--porcelain').strip(), '')
        self.assertFalse(list(self.workspace.glob('git-sync-*.json')))

    def test_filtered_clone_keeps_history_and_fetches_current_sources(self):
        self.prepare()
        (self.repo / 'old.bin').write_bytes(b'historical fixture\n' * 1000)
        self.git('add', 'old.bin'); self.git('commit', '-m', 'Old binary')
        self.git('rm', 'old.bin'); self.git('commit', '-m', 'Remove binary')
        self.git('checkout', '-b', 'main')
        self.git('config', 'uploadpack.allowFilter', 'true')
        target = self.worker.workspace('Projects:Fixture/Tasks/partial')
        command = self.worker.command
        # A local upload-pack server supplies the synthetic remote. No GitHub
        # access; the production file-protocol prohibition remains unchanged.
        def local_remote(args, **kwargs):
            args = list(args)
            if args[-3:] == ['remote', 'get-url', 'origin']:
                return 'https://github.com/example/fixture.git\n'
            args = [a.replace('protocol.file.allow=never', 'protocol.file.allow=always') for a in args]
            if 'clone' in args:
                args[-2] = self.repo.as_uri()
                result = command(args, **kwargs)
                objects = command(['git', '-C', str(target / 'clone-pending'),
                                   'cat-file', '--batch-all-objects', '--batch-check=%(objecttype)'])
                self.assertNotIn('blob', objects)
                return result
            return command(args, **kwargs)
        with patch.object(self.worker, 'command', side_effect=local_remote):
            result = self.worker.git(target, self.options, {})
        self.assertIn('On branch termic/test', result)
        self.assertEqual((target / 'git/main.c').read_text(), 'original\n')
        self.assertEqual(command(['git', '-C', str(target / 'git'), 'rev-list', '--count', 'HEAD']).strip(), '3')
        self.assertEqual(command(['git', '-C', str(target / 'git'), 'rev-parse', '--is-shallow-repository']).strip(), 'false')
