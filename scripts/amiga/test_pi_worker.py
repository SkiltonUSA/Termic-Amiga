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
    def test_group_search_keeps_member_boundaries_and_missing_indexes(self):
        names = [job()['workspace'], 'Work:Other/Tasks/client', 'Work:Missing']
        self.worker.index(self.workspace, {'main.c': 'same FIRST'})
        self.worker.index(self.worker.workspace(names[1]), {'main.c': 'same SECOND'})
        options = dict(mode='search', query='same', members=names)
        result = self.submit(job('group', options))
        self.assertEqual(result['status'], 'completed')
        self.assertIn('[1] '+names[0]+'\nmain.c:1: same FIRST', result['text'])
        self.assertIn('[2] '+names[1]+'\nmain.c:1: same SECOND', result['text'])
        self.assertIn('[3] '+names[2]+'\nUnavailable:', result['text'])
        self.assertFalse(self.worker.workspace_path(names[2]).exists())

    def test_dashboard_is_read_only_bounded_and_deduplicates_origins(self):
        members = [job()['workspace'], 'Work:Other', 'Work:Missing']
        for name in members[:2]:
            repo = self.worker.workspace(name)/'git'
            subprocess.check_call(['git','init','-q',str(repo)])
            subprocess.check_call(['git','remote','add','origin','https://github.com/Studio/Sample.git'],cwd=repo)
        command = self.worker.command
        calls = []
        def run(args, **options):
            if args[0]=='git':
                return command(args,**options)
            calls.append(args)
            self.assertEqual(args[0], 'gh')
            self.assertEqual(args[2:5], ['list', '--repo', 'github.com/Studio/Sample'])
            if args[1]=='issue':
                return json.dumps([dict(number=i+1,title='Example\n\033'*80) for i in range(9)])
            return json.dumps([dict(number=32, title='Feature',reviewDecision='APPROVED',
                                    statusCheckRollup=[dict(conclusion='SUCCESS'),dict(state='FAILURE')])])
        with patch.object(self.worker,'command',side_effect=run):
            reply = self.submit(job('group',dict(mode='github', members=members,query='')))
        dashboard = reply['dashboard']
        self.assertEqual(dashboard['members'],members)
        rows = dashboard['rows']
        self.assertEqual(len(rows),13)
        self.assertEqual(len(calls),2)
        self.assertEqual([rows[i]['member'] for i in (0,6,12)],[0,1,2])
        self.assertEqual(rows[0]['ci'],'Failed')
        self.assertEqual(rows[0]['review'],'Approved')
        self.assertEqual(rows[-1]['kind'],'info')
        self.assertLessEqual(len(rows[1]['title']),120)
        self.assertNotIn('\n',rows[1]['title'])
        self.assertNotIn('\033',rows[1]['title'])
        self.assertFalse(self.worker.workspace_path(members[2]).exists())

    def test_dashboard_partial_results_and_cancel(self):
        with patch.object(self.worker,'checkout_read',side_effect=['https://github.com/studio/test.git',
                                                                  'https://secret@github.com/x/y.git']), \
             patch.object(self.worker,'command',side_effect=[TimeoutError('secret'),'[{"number":7,"title":"Hello"}]']) as gh:
            rows=self.worker.github_dashboard(['first','second'])['dashboard']['rows']
        self.assertEqual(gh.call_count,2)
        self.assertEqual([r['kind'] for r in rows],['info','issue','info'])
        self.assertNotIn('secret',str(rows))
        with patch.object(self.worker,'checkout_read',side_effect=pi.Cancelled('stop')):
            with self.assertRaises(pi.Cancelled):
                self.worker.github_dashboard(['first','second'])

    def test_dashboard_check_status(self):
        for checks, label in [([], 'No checks'),([dict(status='IN_PROGRESS')],'Pending'),
                              ([dict(state='SUCCESS')],'Passed'),([dict(conclusion='SKIPPED')],'Skipped'),
                              ([dict(state='SUCCESS'),dict(state='other')],'Unknown')]:
            self.assertEqual(pi.dashboard_checks(checks),label)

    def test_group_validation(self):
        name = job()['workspace']
        opts = dict(mode='search', query='foo', members=[name, 'Work:Client'])
        for invalid in ([name], [name, name.upper()], ['one','two'], [name,1], [name,'foo\n'],
                        [name]+['m%d'%i for i in range(8)]):
            with self.assertRaises(ValueError):
                pi.request(job('group', dict(opts, members=invalid)))
        for invalid in (dict(query=' '), dict(mode='push'), dict(mode='status'), dict(query='x'*257)):
            with self.assertRaises(ValueError):
                pi.request(job('group', dict(opts, **invalid)))
        with self.assertRaises(ValueError):
            pi.request(job('group', opts, {'main.c':'new'}))

    def test_group_git_reports_scoped_and_read_only(self):
        names = [job()['workspace'], 'Work:Client']
        for i,name in enumerate(names):
            repo = self.worker.workspace(name)/'git'
            repo.mkdir()
            def git(*args):
                return subprocess.check_output(['git','-c','user.name=Test','-c','user.email=test@example.invalid',
                                                *args], cwd=repo)
            git('init','-q')
            (repo/'main.c').write_text('old\n')
            git('add','main.c')
            git('commit','-qm','start')
            (repo/'main.c').write_text('changed%d\n'%i)
            if i:
                git('add','main.c')
        def report(mode):
            return self.worker.execute(pi.request(job('group',dict(mode=mode,members=names,query=''))))
        before = report('status')
        self.assertIn(' M main.c',before)
        self.assertIn('M  main.c',before)
        diff = report('diff')
        self.assertIn('+changed0',diff)
        self.assertIn('+changed1',diff)
        self.assertEqual(report('status'),before)
        with patch.object(self.worker,'checkout_read',return_value='\033[32m'+'x'*9000):
            text = report('diff')
            self.assertNotIn('\033',text)
            self.assertEqual(text.count('[Truncated.'),2)
        with patch.object(self.worker,'check',side_effect=pi.Cancelled('cancel')):
            with self.assertRaises(pi.Cancelled):
                report('status')

    def test_clangd_requires_explicit_file_and_handles_missing_server(self):
        for name in ('../outside.c', '/source.c', 'run.py', '.hidden.h', 'a.c;echo'):
            with self.assertRaises(ValueError):
                pi.request(job('navigate',dict(mode='clangd',query=name)))
        with self.assertRaises(ValueError):
            pi.request(job('plan-set',dict(mode='clangd',query='main.c',minutes=5)))
        with patch.object(pi,'clang_binary',return_value=None):
            with self.assertRaisesRegex(ValueError,'unavailable'):
                self.worker.execute(pi.request(job('index-search',dict(mode='clangd',query='main.c'),
                                                   {'main.c':'int main(void);'})))
        with self.assertRaisesRegex(ValueError,'Truncated'):
            pi.symbol_report(b'Content-Length: 100\r\n\r\n{}', 'main.c')
        with self.assertRaisesRegex(ValueError,'session key'):
            pi.request(job('index',files={'s5-0123456789abcdef.txt': 'private'}))

    @unittest.skipUnless(shutil.which('clangd'), 'optional clangd missing')
    def test_real_clangd_document_symbols(self):
        task = job('index-search',dict(mode='clangd',query='code/main.c'),
                   {'code/main.c':'/* copyright */\nstatic int answer(void) { return 42; }\nint count;'})
        text = self.worker.execute(pi.request(task))
        self.assertIn('code/main.c:2:1: answer', text)
        self.assertIn('code/main.c:3:1: count', text)

    def test_live_checkout_works_without_snapshot_and_recovers(self):
        opts = dict(mode='git-status',query='',minutes=5)
        setup = pi.request(job('plan-set',opts))
        with self.assertRaisesRegex(ValueError,'checkout'):
            self.worker.execute(setup)
        checkout = self.workspace/'git'
        subprocess.run(['git','init','-q',str(checkout)],check=True)
        self.assertIn('live Pi checkout',self.worker.execute(setup))
        (checkout/'created.c').write_text('hello\n')
        worker = pi.Worker(self.worker.shared,self.worker.state)
        with patch.object(pi.time,'time',return_value=time.time()+360):
            self.assertTrue(worker.tick())
            self.assertFalse(worker.tick())
        self.assertIn('created.c',worker.execute(job('plan-report')))
        self.assertFalse((checkout/'.git/index').exists())
        self.assertFalse((self.workspace/'index.db').exists())
        for task in (job('plan-set',dict(opts,query='elsewhere')),
                     job('index-search',dict(mode='git-status',query=''),{'main.c':'ignored'})):
            with self.assertRaises(ValueError):
                pi.request(task)

    def test_clang_location_bounds_and_host_paths(self):
        for query in ('../x.h:1:1','x.h:1:0','x.h:1:1:1','x.h:-1:2',None):
            with self.assertRaises(ValueError):
                pi.clang_target(query)
        response=json.dumps(dict(id=2,result=[dict(uri='file:///usr/include/stdio.h')])).encode()
        report=pi.symbol_report(b'Content-Length: %d\r\n\r\n'%len(response)+response,'main.c',{})
        self.assertNotIn('/usr/',report)
        self.assertIn('No definition',report)

    @unittest.skipUnless(shutil.which('clangd'), 'optional clangd missing')
    def test_cross_header_definition_with_real_clangd(self):
        files={'main.c':'#include "inc/display.h"\nint main(void) { return start(); }\n',
               'inc/display.h':'static int start(void) { return 42; }\n'}
        text=self.worker.execute(pi.request(job('index-search',dict(mode='clangd',query='main.c:2:25'),files)))
        self.assertIn('inc/display.h:1:12: definition',text)
        with self.assertRaisesRegex(ValueError,'outside'):
            self.worker.search(self.workspace,'main.c:10:10','clangd')

    def test_clangd_reports_reused_and_invalidated_by_headers(self):
        files = {'a.c': '#include "a.h"', 'a.h': 'int a;'}
        response = 'Content-Length: 20\r\n\r\n{"id":2,"result":[]}'
        lookup = job('index-search', dict(mode='clangd', query='a.c'), files)
        with patch.object(pi, 'clang_binary', return_value='clangd'), \
             patch.object(self.worker, 'command', return_value=response) as command:
            for _ in range(2):
                self.worker.execute(lookup)
            self.assertEqual(command.call_count, 1)
            files['a.h'] = 'int b;'
            self.worker.execute(lookup)
            del files['a.h']
            self.worker.execute(lookup)
            self.assertEqual(command.call_count, 3)
            for i in range(10):
                files['a.c'] = 'int n%d;' % i
                self.worker.execute(lookup)
            self.assertEqual(len(self.worker.clang_reports), 8)

    def test_live_python_tracks_disk_without_import_or_index_upload(self):
        checkout = self.workspace/'git'
        subprocess.run(['git','init','-q',str(checkout)],check=True)
        (checkout/'nested').mkdir()
        source=checkout/'nested/code.py'
        source.write_text('raise RuntimeError()')
        (checkout/'draft.py').write_text('if :')
        subprocess.run(['git','add','nested/code.py'],cwd=checkout,check=True)
        opts=dict(mode='git-python',query='')
        run=pi.request(job('navigate',opts))
        self.assertIn('1 files. 0 with errors',self.worker.execute(run))
        self.worker.execute(pi.request(job('plan-set',dict(opts,minutes=5))))
        source.write_text('pass\nif :')
        with patch.object(pi.time,'time',return_value=time.time()+360):
            self.assertTrue(self.worker.tick())
            self.assertFalse(self.worker.tick())
        report=self.worker.execute(job('plan-report'))
        self.assertIn('nested/code.py:2:',report)
        self.assertIn('live Pi checkout',report)
        self.assertFalse((self.workspace/'index.db').exists())
        source.unlink()
        source.symlink_to(checkout/'draft.py')
        self.assertIn('Cannot check',self.worker.execute(run))
        source.unlink()
        source.write_bytes(b'x'*32769)
        self.assertIn('Cannot check',self.worker.execute(run))
        source.unlink()
        self.assertIn('Cannot check',self.worker.execute(run))
        with self.assertRaises(ValueError):
            pi.request(job('index-search',opts,{'local.py':'pass'}))
        with self.assertRaises(ValueError):
            pi.request(job('navigate',dict(opts,query='other.py')))

    def test_clang_settings_reject_external_flags(self):
        for flag in ('-I/absolute','-I../other','-include path','-Xclang','@response','-DNAME=foo bar','-I.','-std=c23'):
            with self.subTest(flag=flag), self.assertRaises(ValueError):
                pi.clang_settings(flag,None)

    @unittest.skipUnless(shutil.which('clangd'), 'optional clangd missing')
    def test_clang_project_and_private_sdk_headers(self):
        sdk=self.root/'ndk'
        (sdk/'exec').mkdir(parents=True)
        (sdk/'exec/types.h').write_text('typedef unsigned long ULONG;\n')
        files={'main.c':'#include <exec/types.h>\nULONG a;\n#include "lib.h"\nint main(void){return lookup();}\n',
               'inc/lib.h':'#ifdef ALPHA\nint lookup(void);\n#endif\n',
               'termic-clang.txt':'-std=c11\n-Iinc\n-DALPHA=1'}
        with patch.object(pi,'NDK',sdk):
            self.worker.index(self.workspace,files)
            report=self.worker.clang_symbols(self.workspace,'main.c:2:2')
            self.assertIn('Amiga NDK exec/types.h',report)
            self.assertNotIn(str(self.root),report)
            self.assertIn('inc/lib.h:2:5:',self.worker.clang_symbols(self.workspace,'main.c:4:25'))
            files['termic-clang.txt']='-Iinc'
            self.worker.index(self.workspace,files)
            self.assertNotIn('inc/lib.h:2:5:',self.worker.clang_symbols(self.workspace,'main.c:4:25'))

    def test_idle_check_sleeps_until_earliest_slot_and_invalidates_on_changes(self):
        self.worker.execute(job('index', files={'a.py': 'pass'}))
        with patch.object(pi.time, 'time', return_value=1000):
            self.worker.execute(job('plan-set', dict(mode='python', query='', minutes=60)))
            self.assertFalse(self.worker.check_plans())
            self.assertEqual(self.worker.next_check, 4600)
            self.worker.execute(job('plan-set', dict(mode='python', query='', minutes=5)))
            self.assertFalse(self.worker.check_plans())
            self.assertEqual(self.worker.next_check, 1300)
        with patch.object(Path, 'glob', side_effect=AssertionError('Premature scan')):
            for second in range(1030, 1300, 30):
                with patch.object(pi.time, 'time', return_value=second):
                    self.assertFalse(self.worker.check_plans())
        with patch.object(pi.time, 'time', return_value=1300):
            self.assertTrue(self.worker.check_plans())
            self.assertFalse(self.worker.check_plans())
            self.worker.execute(job('plan-stop'))
            self.assertEqual(self.worker.next_check, 0)

    def test_background_schedule_survives_restart_and_coalesces_missed_slots(self):
        config=job('plan-set',dict(mode='python',query='',minutes=5))
        with self.assertRaises(ValueError):
            self.worker.execute(pi.request(config))
        self.worker.execute(job('index',files={'main.py':'if :'}))
        with patch.object(pi.time,'time',return_value=1000):
            self.worker.execute(pi.request(config))
            self.assertFalse(self.worker.tick())
        restarted=pi.Worker(self.worker.shared,self.worker.state)
        with patch.object(pi.time,'time',return_value=2001):
            self.assertTrue(restarted.tick())
            self.assertFalse(restarted.tick())
            report=restarted.execute(job('plan-report'))
            self.assertIn('Runs: 1',report)
            self.assertIn('main.py:1:',report)
            path=next(restarted.plans.glob('*.json'))
            self.assertEqual(json.loads(path.read_text())['due'],2200)
            self.assertIn('stopped',restarted.execute(job('plan-stop')))
        with patch.object(pi.time,'time',return_value=9000):
            self.assertFalse(restarted.tick())
        for options in [dict(mode='shell',query='run',minutes=60),dict(mode='python',query='',minutes=-5)]:
            with self.assertRaises(ValueError):
                pi.request(job('plan-set', options))

    def test_github_issue_rows_and_empty_list_are_readable(self):
        for operation, data, expected in [('issues', [dict(number=123,title='Title')], '#123  Title'),
                                           ('pulls', [], 'No open pull requests.')]:
            rows=pi.review_rows(operation,json.dumps(data))
            self.assertIn(expected,pi.review_text(operation,json.dumps(data),rows))
        opts=dict(repository='demo/example',action='issues',branch='draft',base='main',title='',body='')
        with patch.object(self.worker,'forge_review',return_value='[{"number":123,"title":"Title"}]'), \
             patch('shutil.which',return_value='git'):
            result=self.submit(job('git',opts))
        self.assertEqual(result['review_rows'][0]['number'],123)
        self.assertIn('#123  Title',result['text'])

    def test_github_comments_and_checks_render_as_bounded_plain_text(self):
        data=dict(number=3,title='Test\x1b',state='OPEN',body='First\r\nSecond',
                  reviews=[dict(author=None,state='APPROVED')],
                  statusCheckRollup=[dict(name='Build',status='IN_PROGRESS',conclusion=''),
                                     dict(context='CI',state='SUCCESS')],
                  comments=[dict(author={'login':'demo'},body='Oldest')]+
                           [dict(author={'login':'test'},body='x'*5000) for _ in range(8)])
        opts=dict(repository='demo/example',action='pull-review',number=3,branch='draft',base='main',title='',body='')
        with patch.object(self.worker,'forge_review',return_value=json.dumps(data)), \
             patch('shutil.which',return_value='git'):
            reply=self.submit(job('git',opts))
        self.assertEqual(reply['status'],'completed')
        text=reply['text']
        for expected in ('First\nSecond','IN_PROGRESS  Build','SUCCESS  CI','@unknown  APPROVED','@test','latest 8 of 9'):
            self.assertIn(expected,text)
        self.assertNotIn('Oldest',text)
        self.assertNotIn('\x1b',text)
        self.assertLess(len(text),8000)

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
    def test_symbol_navigation_and_incremental_index(self):
        files = {'main.c': 'int sample(void) {\n    return sample();\n}\nint sample_extra(void);',
                 'helper.py': 'def hello():\n    pass', 'src/lib.rs':'pub fn start() {}',
                 'task.rexx': 'MAIN:\n say "hi"'}
        self.assertIn('4 changed', self.worker.index(self.workspace, files))
        with patch.object(pi, 'outline', side_effect=AssertionError('Unchanged file rescanned')):
            self.assertIn('0 changed', self.worker.index(self.workspace, files))
        self.assertIn('main.c:1:5:', self.worker.search(self.workspace,'sample','definition'))
        self.assertEqual(self.worker.search(self.workspace,'sample','references').count('main.c:'),2)
        self.assertEqual(self.worker.search(self.workspace,'sam','prefix').count('main.c:'),2)
        for expected in ('helper.py:1:5:', 'src/lib.rs:1:8:', 'task.rexx:1:1:'):
            self.assertIn(expected, self.worker.search(self.workspace,'','outline'))
        self.worker.index(self.workspace, {'main.c':'int other(void);'})
        self.assertNotIn('sample',self.worker.search(self.workspace,'','outline'))
        self.assertNotIn('helper.py',self.worker.search(self.workspace,'','outline'))
        reply=self.submit(job('navigate', {'mode':'definition','query':'other'}))
        self.assertEqual(reply['status'],'completed')
        self.assertIn('main.c:1:5:', reply['text'])

    def test_index_and_query_use_one_request_and_only_fresh_results(self):
        self.worker.index(self.workspace, {'removed.c':'int foo(void);'})
        result=self.submit(job('index-search',dict(mode='definition',query='foo'),
                               {'new.c':'int foo(void);'}))
        self.assertEqual(result['status'],'completed')
        self.assertIn('new.c:1:5:',result['text'])
        self.assertNotIn('removed.c',result['text'])
        self.assertIn('new.c:1:',self.worker.search(self.workspace,'foo'))
        for mode,query in [('text',''),('python','wrong'),('unknown',''),('references','foo()')]:
            with self.assertRaises(ValueError):
                pi.request(job('index-search',dict(mode=mode,query=query),{'demo.c':'x'}))
        self.assertIn('new.c:1:',self.worker.search(self.workspace,'foo'))

    def test_pi_python_check_never_executes_source(self):
        witness=self.root/'executed'
        result=self.submit(job('index-search',dict(mode='python',query=''),
            {'valid.py':f"open({str(witness)!r}, 'w').close()", 'broken.py':'x=1\nif :',
             'scripts/logic.py':'return 5', 'main.c':'not python'}))
        self.assertEqual(result['status'],'completed')
        self.assertFalse(witness.exists())
        self.assertIn('broken.py:2:4:',result['text'])
        self.assertIn('scripts/logic.py:1:',result['text'])
        self.assertIn('3 files. 2 with errors',result['text'])
        self.worker.index(self.workspace,{'main.c':'int x;'})
        self.assertIn('No Python files',self.worker.search(self.workspace,'','python'))

    def test_navigation_requires_valid_query_and_snapshot(self):
        for mode, query in [('other','foo'), ('prefix',''), ('references','expr()'), ('definition','a\nb')]:
            with self.assertRaises(ValueError):
                pi.request(job('navigate', {'mode':mode,'query':query}))
        with self.assertRaisesRegex(ValueError, 'Index'):
            self.worker.search(self.workspace,'foo','definition')
        self.worker.index(self.workspace, {'main.c':'int foo(void);\n'*70})
        self.assertIn('Stopped at 64',self.worker.search(self.workspace,'foo','definition'))

    def test_index_search_and_snapshot_replacement(self):
        self.worker.index(self.workspace, {'main.c': 'one\nNeedle café\n', 'src/test.py': 'needle\n'})
        result = self.worker.search(self.workspace, 'NEEDLE')
        self.assertIn('main.c:2:', result); self.assertIn('src/test.py:1:', result)
        self.worker.index(self.workspace, {'main.c': 'replacement'})
        self.assertEqual(self.worker.search(self.workspace, 'needle'), 'No matches in the Pi snapshot.\n')
        self.assertEqual(self.worker.workspace('projects:fixture/tasks/TEST'), self.workspace)
        self.assertNotEqual(self.worker.workspace('Projects:Other'), self.workspace)
    def test_cancel_before_commit_retains_old_symbols(self):
        self.worker.index(self.workspace, {'main.c':'int previous(void);'})
        with patch.object(self.worker,'check',side_effect=[None,pi.Cancelled()]), self.assertRaises(pi.Cancelled):
            self.worker.index(self.workspace,{'main.c':'int replaced(void);'})
        outline=self.worker.search(self.workspace,'','outline')
        self.assertIn('previous',outline)
        self.assertNotIn('replaced',outline)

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
