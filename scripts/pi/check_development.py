#!/usr/bin/env python3
"""Run the candidate worker on the Pi in a disposable queue. No checkout or writes to GitHub."""
import argparse
import json
import os
import subprocess
import sys
import time
from pathlib import Path
import tempfile

from worker import NDK, Worker, atomic, clang_binary


def check_worker_restart(worker):
    """Restart a real disposable worker with a pending and an interrupted job."""
    repo = worker.workspace('Work:Fixture')/'git'
    subprocess.run(['git','init','-q',str(repo)],check=True)
    worker.plan(repo.parent,'plan-set',dict(mode='git-status',query='',minutes=5))
    (repo/'live.c').write_text('/* change after scheduling */')
    plan = next(worker.plans.glob('*.json'))
    record = json.loads(plan.read_text())
    record['due'] = 1
    atomic(plan,record)
    keys = ['87654321-12345678-0001','87654321-12345678-0002']
    for key in keys:
        atomic(worker.jobs/(key+'.req'),dict(protocol=1,id=key,workspace='Work:Fixture',
               action='navigate',options=dict(mode='git-status',query=''),files={}))
    atomic(worker.claims/(keys[1]+'.json'),{})
    replies = [worker.jobs/(key+'.res') for key in keys]
    for cycle in range(2):
        with subprocess.Popen([sys.executable, str(Path(__file__).with_name('worker.py')),
                               '--shared',str(worker.shared),'--state',str(worker.state)]) as proc:
            try:
                deadline=time.monotonic()+45
                while time.monotonic()<deadline and proc.poll() is None:
                    if (worker.jobs/'ready.json').exists() and all(p.exists() for p in replies):
                        current=json.loads(plan.read_text())
                        if 'live.c' in current['result']:
                            break
                    time.sleep(.2)
                else:
                    raise RuntimeError('Disposable worker did not finish its recovery checks')
                assert current['runs']==1
                data = [p.read_bytes() for p in replies]
                if cycle==0:
                    assert 'live.c' in json.loads(data[0])['text']
                    assert json.loads(data[1])['status']=='interrupted'
                    saved = data
                else:
                    assert data==saved
            finally:
                if proc.poll() is None:
                    proc.terminate()
                try:
                    proc.wait(timeout=10)
                except subprocess.TimeoutExpired:
                    proc.kill()
            assert proc.returncode == 0
    worker.plan(repo.parent,'plan-stop',{})


def check_group_reports(worker):
    """Two separate disposable repositories, no identity or origin configuration."""
    members = ['Work:GroupOne','Work:GroupTwo']
    roots = [worker.workspace(name)/'git' for name in members]

    def git(root, *args):
        return subprocess.check_output(['git', '-c', 'user.name=Test', '-c', 'user.email=test@example.invalid',
                                        '-c', 'commit.gpgsign=false', '-c', 'core.hooksPath=/dev/null', *args],
                                       cwd=root)

    def snapshot(root):
        return (git(root, 'rev-parse', 'HEAD'), git(root, 'ls-files', '--stage'),
                (root/'shared.c').read_bytes())

    for index, root in enumerate(roots):
        root.mkdir()
        git(root, 'init', '-q')
        (root/'shared.c').write_text('initial\n')
        git(root, 'add', 'shared.c')
        git(root, 'commit', '-qm', 'fixture')
        (root/'shared.c').write_text('edit%d\n' % index)
        if index:
            git(root, 'add', 'shared.c')
    before = [snapshot(root) for root in roots]
    for mode in ('status','diff'):
        key = '55555555-12345678-' + ('0001' if mode == 'status' else '0002')
        atomic(worker.jobs/(key+'.req'), dict(protocol=1, id=key, workspace=members[0],
               action='group', options=dict(mode=mode, members=members, query=''), files={}))
        assert worker.tick()
        result = json.loads((worker.jobs/(key+'.res')).read_text())
        assert result['status']=='completed'
        text = result['text']
        assert all(member in text for member in members)
        if mode=='diff':
            assert '+edit0' in text and '+edit1' in text
        else:
            assert ' M shared.c' in text and 'M  shared.c' in text
    assert before == [snapshot(root) for root in roots]


def check_live_mirror(worker):
    """Exercise the real queue and directory exchange with synthetic checkouts."""
    parent = 'Work:Mirror'
    task = parent+'/Tasks/demo'
    original, source = [worker.workspace(name)/'git' for name in (parent,task)]
    for folder in (original,source):
        folder.mkdir()
        for args in (['init','-q'], ['remote','add','origin','https://github.com/example/fixture.git'],
                     ['add','main.c'], ['commit','-qm','initial']):
            (folder/'main.c').write_text('base')
            subprocess.run(['git','-c','user.name=Test','-c','user.email=test@example.invalid',
                            '-c','commit.gpgsign=false','-c','core.hooksPath=/dev/null',*args],
                           cwd=folder,check=True)
    (original/'main.c').write_text('private')
    inode = original.stat().st_ino

    def send(index, operation):
        key = '77777777-12345678-%04d' % index
        atomic(worker.jobs/(key+'.req'), dict(protocol=1, id=key, workspace=task,
               action='mirror', options=dict(operation=operation), files={}))
        assert worker.tick()
        result = json.loads((worker.jobs/(key+'.res')).read_text())
        if result['status']!='completed':
            raise RuntimeError('Mirror '+operation+': '+result['text'][:160])
        return result['text']

    assert 'Live' in send(1,'start')
    (source/'main.c').write_text('next')
    worker.mirror.next_scan = 0
    worker.tick()
    assert (original/'main.c').read_text()=='next'
    (original/'main.c').write_text('preview change')
    assert 'Paused' in send(2,'report')
    saved = worker.mirror.paths(worker.mirror.active)[2]
    assert 'restored' in send(3,'stop')
    assert (saved/'main.c').read_text()=='preview change'
    assert 'Live' in send(4,'start')
    Worker(worker.shared, worker.state).recover()
    assert original.stat().st_ino==inode and (original/'main.c').read_text()=='private'


def exercise(folder, repo, draft=None):
    worker = Worker(folder/'shared', folder/'private')
    count = 0

    def submit(action, options, files=None):
        nonlocal count
        count += 1
        key = '12345678-12345678-%04x' % count
        atomic(worker.jobs / (key+'.req'), dict(protocol=1, id=key,
               workspace='Work:Fixture', action=action, options=options, files=files or {}))
        assert worker.tick()
        reply = json.loads((worker.jobs / (key+'.res')).read_text())
        if reply['status'] != 'completed':
            raise RuntimeError(options.get('action', action) + ' failed')
        return reply

    sources = {'main.c': 'int open_display(void) { return 0; }',
               'broken.py': 'pass\nif :', 'valid.py': 'raise RuntimeError()'}
    hits = submit('index-search', dict(mode='definition', query='open_display'), sources)
    assert 'main.c:1:5:' in hits['text']
    report = submit('index-search', dict(mode='python', query=''), sources)['text']
    assert '0 changed.' in report and 'broken.py:2:' in report and '2 files. 1 with errors' in report
    # Advance only this disposable plan. Leave the machine clock and service alone.
    submit('plan-set',dict(mode='python',query='',minutes=5))
    path = next(worker.plans.glob('*.json'))
    plan = json.loads(path.read_text())
    plan['due'] = 1
    atomic(path,plan)
    worker = Worker(folder/'shared',folder/'private')
    worker.recover()
    assert worker.tick() and not worker.tick()
    report = submit('plan-report',{})['text']
    assert 'Runs: 1' in report and 'broken.py:2:' in report
    assert 'stopped' in submit('plan-stop',{})['text']
    result = dict(definition=True, python_check=True, pi_schedule_restart=True)
    group = ['Work:Fixture', 'Work:Other', 'Work:Missing']
    worker.index(worker.workspace(group[1]), {'peer.c': 'void open_display(void);'})
    report = submit('group',dict(mode='search',query='open_display',members=group))['text']
    assert 'main.c:1:' in report and 'peer.c:1:' in report and 'Unavailable:' in report
    assert not worker.workspace_path(group[2]).exists()
    result['group_search'] = True
    check_group_reports(worker)
    result['group_git_reports'] = True
    if repo:
        folder_git = worker.workspace('Work:Dashboard')/'git'
        subprocess.check_call(['git','init','-q',str(folder_git)])
        subprocess.check_call(['git','remote','add','origin','https://github.com/'+repo+'.git'],cwd=folder_git)
    dashboard = submit('group',dict(mode='github',query='',members=['Work:Fixture','Work:Dashboard']))['dashboard']
    assert dashboard['rows'][0]['kind']=='info'
    assert dashboard['rows'][-1]['member']==1
    result['dashboard'] = True
    if repo:
        result['dashboard_online'] = not any('unavailable' in r['title'] for r in dashboard['rows'] if r['kind']=='info')

    check_live_mirror(Worker(folder/'mshared',folder/'mprivate'))
    result['live_mirror'] = True
    ui = dict(operation='publish',profile='fixture',scope='layout',base='',data='1 1 1 0 1 22 65 23 100 100')
    saved = json.loads(submit('settings',ui)['text'])
    fetched = json.loads(submit('settings',dict(ui,operation='fetch',data=None))['text'])
    assert saved==fetched and saved['data']==ui['data']
    updated = json.loads(submit('settings',dict(ui,base=saved['revision'],data='1 0 1 0 1 22 65 23 100 100'))['text'])
    assert updated['revision']!=saved['revision']
    result['settings_git'] = True
    result['clangd'] = 'unavailable'
    check_worker_restart(worker)
    result['live_git_and_process_restart'] = True
    repo_dir=worker.workspace('Work:Fixture')/'git'
    source=repo_dir/'live.py'
    source.write_text('raise RuntimeError()')
    subprocess.run(['git','add','live.py'],cwd=repo_dir,check=True)
    submit('plan-set',dict(mode='git-python',query='',minutes=5))
    source.write_text('pass\nif :')
    plan=json.loads(path.read_text())
    plan['due']=1
    atomic(path,plan)
    worker=Worker(folder/'shared',folder/'private')
    assert worker.tick() and not worker.tick()
    assert 'live.py:2:' in submit('plan-report',{})['text']
    submit('plan-stop',{})
    source.write_text('raise RuntimeError()')
    assert '0 with errors' in submit('navigate',dict(mode='git-python',query=''))['text']
    result['live_python_restart']=True
    if clang_binary():
        start=time.monotonic()
        report = submit('navigate', dict(mode='clangd', query='main.c'))
        assert 'open_display' in report['text']
        result['clangd'] = 'passed'
        files={'main.c':'#include "inc/display.h"\nint main(void) { return start(); }\n',
               'inc/display.h':'static int start(void) { return 42; }\n'}
        first=time.monotonic()
        report = submit('index-search',dict(mode='clangd',query='main.c:2:25'),files)
        result['first_definition_seconds'] = round(time.monotonic()-first,3)
        assert 'inc/display.h:1:12: definition' in report['text']
        result['two_clangd_requests_seconds'] = round(time.monotonic()-start,2)
        start=time.monotonic()
        repeated = submit('index-search',dict(mode='clangd',query='main.c:2:25'),files)
        assert 'inc/display.h:1:12: definition' in repeated['text']
        result['repeat_definition_seconds'] = round(time.monotonic()-start,3)
        if (NDK/'exec/types.h').is_file():
            files={'main.c':'#include <exec/types.h>\nULONG answer;\n#include "test.h"\nint main(void){return lookup();}\n',
                   'inc/test.h':'#ifdef TERMIC\nint lookup(void);\n#endif\n',
                   'termic-clang.txt':'-Iinc\n-DTERMIC=1\n-std=c11'}
            row=submit('index-search',dict(mode='clangd',query='main.c:2:2'),files)['text']
            assert 'Amiga NDK exec/types.h' in row
            result['ndk']=True
            assert 'inc/test.h:2:5:' in submit('navigate',dict(mode='clangd',query='main.c:4:25'))['text']
            result['clang_settings']=True
    if repo:
        submit('github-check', {})
        options = dict(repository=repo, branch='termic/test', base='main', title='', body='')
        for operation, detail in [('issues','issue'), ('pulls','pull-review')]:
            rows = submit('git', dict(options, action=operation))['review_rows']
            result[operation] = len(rows)
            if rows:
                if draft and operation == 'issues':
                    atomic(draft,dict(repository=repo,branch=options['branch'],rows=rows[:1]))
                number = rows[0]['number']
                view = submit('git', dict(options, action=detail, number=number))
                assert view['text'].startswith('#%d  ' % number)
                result[detail] = True
    return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--repository', help='Optional read-only GitHub checks on owner/repo')
    parser.add_argument('--receipt', type=Path)
    parser.add_argument('--draft', type=Path, help='Save one public issue row for isolated MUI draft acceptance')
    args = parser.parse_args()
    if args.draft and (not args.repository or args.draft.exists() or args.draft == args.receipt):
        parser.error('Use a new draft path and specify a repository')
    os.environ['PATH'] = str(Path.home()/'.local/bin') + os.pathsep + os.environ['PATH']
    try:
        with tempfile.TemporaryDirectory(prefix='termic-check-') as tmp:
            result = dict(exercise(Path(tmp), args.repository, args.draft), status='completed')
    except Exception as error:
        result = dict(status='failed', reason=str(error) if type(error) is RuntimeError else type(error).__name__)
    if args.receipt:
        atomic(args.receipt, result)
    print(json.dumps(result))
    raise SystemExit(result['status'] != 'completed')
