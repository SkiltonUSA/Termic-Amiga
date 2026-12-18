# Studio313, Dominic Skilton - 2026-12-08
# - Verify native scheduling and Pi review with isolated test data.
# - Preserve recovery evidence instead of replaying uncertain work.
# Licence: AGPL-3.0-or-later; see LICENSE.
"""Selective staging and review use real Git with synthetic local sources."""
import test_pi_git as fixture
import test_pi_worker
import unittest
from unittest.mock import patch


@unittest.skipUnless(fixture.shutil.which("git"), "Git needed")
class GitReviewTests(unittest.TestCase):
    setUp = fixture.PiGitTests.setUp
    tearDown = fixture.PiGitTests.tearDown
    git = fixture.PiGitTests.git
    prepare = fixture.PiGitTests.prepare
    action = fixture.PiGitTests.action
    def test_prepare_stage_unstage_and_commit_preserve_other_edits(self):
        self.prepare()
        self.options['title'] = 'Selected edit'
        original = self.git('rev-parse', 'HEAD')
        options = dict(self.options, action='prepare')
        result = self.worker.git(self.workspace, options, {'main.c': 'selected\n', 'other.c': 'unselected\n'},
                                 {'main.c': b'original\n'.hex()})
        self.assertIn('nothing committed', result['text'])
        self.assertEqual(self.git('rev-parse', 'HEAD'), original)
        self.assertFalse(self.git('diff', '--cached', '--name-only').strip())
        self.options['path'] = 'main.c'
        self.action('stage'); self.assertEqual(self.git('diff', '--cached', '--name-only').strip(), 'main.c')
        self.action('unstage'); self.assertFalse(self.git('diff', '--cached', '--name-only').strip())
        self.assertEqual((self.repo / 'main.c').read_text(), 'selected\n')
        self.action('stage'); self.action('commit-staged')
        self.assertNotEqual(self.git('rev-parse', 'HEAD'), original)
        self.assertEqual(self.git('show', 'HEAD:main.c'), 'selected\n')
        self.assertIn('?? other.c', self.git('status', '--short'))
        self.assertIn('Nothing staged', self.action('commit-staged'))
        self.assertIn('Selected edit', self.action('history'))
        self.options.update(from_ref='origin/main', to_ref='HEAD')
        self.assertIn('+selected', self.action('compare'))
        self.assertIn('other.c', self.action('changes'))

    def test_hunks_change_only_the_index_and_refuse_stale_patch(self):
        self.prepare()
        base = ''.join('line %d\n' % i for i in range(30))
        (self.repo / 'main.c').write_text(base)
        self.git('add', 'main.c'); self.git('commit', '-m', 'Multiple hunks')
        (self.repo / 'main.c').write_text(base.replace('line 1\n', 'first edit\n').replace('line 25\n', 'second edit\n'))
        full = self.git('diff', '--', 'main.c')
        head, first, second = full.split('@@ -', 2)
        chosen = head + '@@ -' + first
        self.options.update(path='main.c', patch=chosen)
        self.action('stage-hunk')
        staged = self.git('diff', '--cached')
        self.assertIn('+first edit', staged); self.assertNotIn('+second edit', staged)
        self.assertIn('+second edit', self.git('diff'))
        with self.assertRaises(RuntimeError): self.action('stage-hunk')
        self.assertEqual(self.git('diff', '--cached'), staged)
        self.action('unstage-hunk')
        self.assertFalse(self.git('diff', '--cached').strip())
        self.assertIn('first edit', (self.repo / 'main.c').read_text())

    def test_browser_selects_one_hunk_from_each_side_and_reverses_only_that_hunk(self):
        self.prepare()
        base = ''.join('line %d\n' % i for i in range(30))
        path = self.repo / 'main.c'
        path.write_text(base)
        self.git('add','main.c')
        self.git('commit','-m','Base for diff')
        path.write_text(base.replace('line 1\n','first\n').replace('line 25\n','second\n'))
        rows = fixture.pi.review_rows('changes', self.action('changes'))
        self.assertEqual([row['kind'] for row in rows], ['stage','stage'])
        self.options.update(path=rows[1]['path'],patch=rows[1]['patch'])
        self.action('stage-hunk')
        self.assertIn('+second',self.git('diff','--cached'))
        self.assertNotIn('+first',self.git('diff','--cached'))
        rows = fixture.pi.review_rows('changes', self.action('changes'))
        self.assertEqual([row['kind'] for row in rows], ['unstage','stage'])
        self.options.update(patch=rows[0]['patch'])
        self.action('unstage-hunk')
        self.assertEqual(self.git('diff','--cached'),'')
        path.write_text('x'*5000)
        self.assertEqual(fixture.pi.review_rows('changes',self.action('changes')),[])

    def test_queue_delivers_review_rows_with_the_existing_activity_output(self):
        self.prepare()
        (self.repo / 'main.c').write_text('new line\n')
        value = fixture.job('git',dict(self.options,action='changes'))
        result = test_pi_worker.PiWorkerTests.submit(self,value)
        self.assertEqual(result['status'],'completed')
        self.assertIn('+new line',result['text'])
        self.assertEqual(len(result['review_rows']),1)
        row=result['review_rows'][0]
        self.assertEqual(row['path'],'main.c')
        self.assertIn('+new line',row['patch'])
        self.assertEqual(row['kind'],'stage')

    def test_github_rows_are_bounded_display_text(self):
        text=fixture.json.dumps([dict(number=33,title='Title'+chr(27)+'X'*200)]*100)
        for op, kind in [('pulls','pr'), ('issues','issue')]:
            rows=fixture.pi.review_rows(op,text)
            self.assertEqual(len(rows),40)
            self.assertEqual(rows[0]['kind'],kind)
            self.assertEqual(rows[0]['number'],33)
            self.assertNotIn(chr(27),rows[0]['label'])
            self.assertLess(len(rows[0]['label']),180)

    def test_conflict_choice_is_explicit_and_unresolved_commit_refused(self):
        self.prepare()
        self.git('checkout', '-b', 'base')
        (self.repo / 'main.c').write_text('base version\n')
        self.git('add', 'main.c'); self.git('commit', '-m', 'Base edit')
        self.git('checkout', 'termic/test')
        (self.repo / 'main.c').write_text('task version\n')
        self.git('add', 'main.c'); self.git('commit', '-m', 'Task edit')
        with self.assertRaises(RuntimeError): self.git('merge', 'base')
        self.assertIn('main.c', self.action('conflicts'))
        self.options.update(path='main.c', title='Resolve selected file')
        with self.assertRaisesRegex(ValueError, 'Resolve all'): self.action('commit-staged')
        self.action('resolve-theirs')
        self.assertEqual((self.repo / 'main.c').read_text(), 'base version\n')
        self.assertIn('No unresolved', self.action('conflicts'))
        self.action('commit-staged')
        self.assertFalse((self.repo / '.git/MERGE_HEAD').exists())
        with self.assertRaisesRegex(ValueError, 'not an unresolved'): self.action('resolve-ours')

    def test_bad_selections_are_rejected_without_index_mutation(self):
        self.prepare()
        for path in ('../main.c', '/main.c', '--all', 'main.c\nother.c'):
            self.options['path'] = path
            # --all is a literal filename, never a Git flag.
            if path == '--all':
                with self.assertRaises(RuntimeError): self.action('stage')
            else:
                with self.assertRaises(ValueError): self.action('stage')
        self.options.update(path='main.c', patch='diff --git a/other.c b/other.c\n')
        with self.assertRaises(ValueError): self.action('stage-hunk')
        for ref in ('--output=outside', 'HEAD;touch', 'HEAD~1'):
            self.options.update(from_ref=ref, to_ref='HEAD')
            with self.assertRaises(ValueError): self.action('compare')
        (self.repo / 'link.c').symlink_to(self.repo / 'main.c')
        self.options['path'] = 'link.c'
        with self.assertRaisesRegex(ValueError, 'Symbolic'): self.action('stage')
        self.assertFalse(self.git('diff', '--cached').strip())

    def test_forge_reads_need_no_checkout_and_never_invoke_mutation(self):
        self.prepare()
        for action in ('issues', 'pulls', 'issue', 'pull-review'):
            self.options['number'] = 42
            with patch.object(self.worker, 'command', return_value='[{"title":"Fixture"}]') as command, \
                 patch('shutil.which', return_value='/fixture/tool'):
                result = self.action(action)
            self.assertIn('Fixture', result)
            args = command.call_args.args[0]
            self.assertEqual(args[0], 'gh')
            self.assertIn(args[2], ('view', 'list'))
            self.assertIn('example/fixture', args)
        self.options['number'] = True
        with self.assertRaises(ValueError): self.action('issue')

    def test_native_latin1_hunk_round_trip(self):
        self.prepare()
        (self.repo / 'main.c').write_bytes('/* café */\n'.encode('latin1'))
        self.git('add', 'main.c'); self.git('commit', '-m', 'Latin1 source')
        (self.repo / 'main.c').write_bytes('/* crème */\n'.encode('latin1'))
        changes = self.action('changes')
        patch_text = changes[changes.index('diff --git '):]
        self.options.update(path='main.c', patch=patch_text)
        self.action('stage-hunk')
        self.assertFalse(self.git('diff', '--name-only').strip())
        self.action('unstage-hunk')
        self.assertFalse(self.git('diff', '--cached', '--name-only').strip())
        self.assertEqual((self.repo / 'main.c').read_bytes(), '/* crème */\n'.encode('latin1'))
