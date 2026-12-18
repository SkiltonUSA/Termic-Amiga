"""Physical native Git routing over A314 in a new isolated task.

Clones the public Termic-Amiga repository into private Pi worker state and
exercises status, diff, create/switch/list and fetch. Offline mode uses a
local clone and a synthetic commit instead of network fetch. No pushes;
no production GUI binaries or existing checkouts are replaced.
"""
import argparse
import asyncio
import hashlib
import json
from pathlib import Path
import time

from bridge_client import AcceptanceRun, DEFAULT_BRIDGE
from codex_relay import Bridge


async def main(args):
    output = args.output.resolve(); output.mkdir(parents=True, exist_ok=True)
    plan = output / 'fixture.json'
    if args.resume:
        saved = json.loads(plan.read_text())
        if (output / 'seed-started').exists() or (output / 'native-started').exists():
            raise ValueError('Inspect existing Pi setup/job receipts before continuing; automatic replay is disabled')
        stamp = saved['fixture'].rsplit('pi-git-', 1)[1]
    else:
        if plan.exists(): raise ValueError('Use a new output directory, or --resume for staging only')
        stamp = str(int(time.time()))
    if args.review and not args.offline:
        raise ValueError('Git review acceptance requires --offline; no GitHub operations are submitted')
    fixture = ('SD032G:Termic-Amiga/Program/Acceptance/pi-git-' if args.review else 'TMGIT:Projects/pi-git-') + stamp
    digest = hashlib.sha256(args.worker.read_bytes()).hexdigest()
    if args.resume and saved.get('sha256', digest) != digest: raise ValueError('Resume with the original worker')
    plan.write_text(json.dumps({'fixture': fixture, 'worker': str(args.worker.resolve()), 'sha256': digest}))
    first, second = 'termic/check-' + stamp, 'termic/other-' + stamp
    options = {'action': 'status', 'repository': 'SkiltonUSA/Termic-Amiga',
               'branch': first, 'base': 'main', 'title': '', 'body': ''}
    async with AcceptanceRun(output, DEFAULT_BRIDGE,
                             resume=(output / 'bridge-recovery.json').exists()) as run:
        async with Bridge(DEFAULT_BRIDGE, fixture, reservation_path=run.path) as bridge:
            bridge.session.operation_timeout = 180
            bridge.session.cleanup_timeout = 180
            async def put(name, contents):
                local = output / name
                local.write_text(contents)
                await bridge.call('amiga_push_file', {'local_path': str(local), 'amiga_path': fixture + '/' + name})
            parent, name = fixture.rsplit('/', 1)
            bridge.root = parent; entries = await bridge.entries(); bridge.root = fixture
            if name.casefold() not in entries: await bridge.shell('MakeDir ' + fixture)
            entries = await bridge.entries()
            if 'termicagent' not in entries:
                await bridge.call('amiga_push_file', {'local_path': str(args.worker.resolve()), 'amiga_path': fixture + '/TermicAgent'})
            await bridge.verify_file('TermicAgent', args.worker.read_bytes())
            await put('.host-git.json', json.dumps(options))
            if args.offline:
                # Seed only this synthetic task from the existing public source
                # clone. The published remote URL stays configured, but no
                # network result is claimed by this offline acceptance mode.
                where = await bridge.shell('CD ' + fixture + '\nCD')
                identities = [line.strip() for line in where.splitlines()
                              if ':' in line and line.strip().endswith('/pi-git-' + stamp)]
                if len(identities) != 1:
                    raise RuntimeError('Cannot determine canonical Amiga task identity')
                setup = Bridge(DEFAULT_BRIDGE, 'PI0:Termic/Setup'); setup.session = bridge.session
                data = {'identity': identities[0], 'branch': first, 'review': args.review}
                code = '''import hashlib,json,os,subprocess
from pathlib import Path
d=json.loads(Path('git-seed.json').read_text())
def git(*args):
 p=subprocess.run(['git','-c','core.hooksPath=/dev/null',*args],stdin=subprocess.DEVNULL,capture_output=True,text=True,timeout=180)
 if p.returncode:raise RuntimeError(p.stderr[-2048:])
 return p.stdout.strip()
try:
 source=Path.home()/'Projects/Termic-Amiga'
 url='https://github.com/SkiltonUSA/Termic-Amiga.git'
 if not d['review'] and git('-C',str(source),'remote','get-url','origin')!=url:raise ValueError('Source remote mismatch')
 root=Path.home()/'.local/state/termic-pi/projects'/hashlib.sha256(d['identity'].casefold().encode()).hexdigest()[:24]
 repo=root/'git'
 if repo.exists():raise ValueError('Fixture checkout already exists; preserved')
 root.mkdir(parents=True,exist_ok=True)
 if d['review']:
  repo.mkdir();git('-C',str(repo),'init','-b','main')
  git('-C',str(repo),'config','user.name','Termic fixture');git('-C',str(repo),'config','user.email','user@example.com')
  (repo/'seed.txt').write_text('Synthetic fixture only')
  git('-C',str(repo),'add','seed.txt');git('-C',str(repo),'commit','-m','Fixture base')
  git('-C',str(repo),'remote','add','origin',url);git('-C',str(repo),'update-ref','refs/remotes/origin/main','HEAD')
 else:
  git('clone','--no-hardlinks','--branch','main','--',str(source),str(repo))
  git('-C',str(repo),'remote','set-url','origin',url)
 git('-C',str(repo),'checkout','-b',d['branch'],'origin/main')
 git('-C',str(repo),'config','user.name','Termic fixture')
 git('-C',str(repo),'config','user.email','user@example.com')
 result={'status':'completed','source_unchanged':True}
except Exception as e:result={'status':'failed','error':str(e)}
Path('git-seeded.json').write_text(json.dumps(result))
'''
                for name, content in [('git-seed.json', json.dumps(data)), ('git-seed.py', code),
                                      ('git-launch', 'CD PI0:Termic/Setup\nPi python3 git-seed.py >T:TermicGitSeed.log\nEndCLI\n')]:
                    local = output / name; local.write_text(content)
                    await bridge.call('amiga_push_file', {'local_path': str(local), 'amiga_path': setup.root + '/' + name})
                (output / 'seed-started').write_text('Pi setup submitted once; inspect git-seeded.json on failure.\n')
                await bridge.shell('If EXISTS PI0:Termic/Setup/git-seeded.json\n Delete PI0:Termic/Setup/git-seeded.json\nEndIf\n'
                                   'NewShell "CON:20/30/640/160/Termic Git fixture/CLOSE" FROM PI0:Termic/Setup/git-launch')
                for _ in range(240):
                    seeded = await setup.read('git-seeded.json')
                    if seeded:
                        if json.loads(seeded)['status'] != 'completed': raise RuntimeError(seeded)
                        break
                    await asyncio.sleep(.5)
                else: raise TimeoutError('Pi offline fixture setup incomplete')
            results = []
            async def operation(action, expected):
                print('Running ' + action + ' (' + options['action'] + ')', flush=True)
                await bridge.shell('If EXISTS ' + fixture + '/.result\n Delete ' + fixture + '/.result\nEndIf')
                (output / 'native-started').write_text(json.dumps({'action': action, 'completed_operations': len(results)}))
                await bridge.shell('Stack 262144\nRun >NIL: <NIL: ' + fixture + '/TermicAgent ' + action +
                                   ' --project ' + fixture + ' >' + fixture + '/job.log')
                for _ in range(360):
                    receipt = await bridge.read('.result')
                    if receipt is not None and '.busy' not in await bridge.entries_once():
                        local = output / (str(len(results)) + '.log')
                        await bridge.call('amiga_pull_file', {'amiga_path': fixture + '/job.log', 'local_path': str(local)})
                        log = local.read_bytes().decode('latin1')
                        print(action, receipt, log, flush=True)
                        if int(receipt) or expected not in log:
                            raise RuntimeError('Pi Git acceptance failed: ' + action)
                        results.append({'action': action, 'exit': int(receipt), 'log': log})
                        return
                    await asyncio.sleep(.5)
                raise RuntimeError('Native Git receipt missing; inspect retained fixture')
            if args.review:
                await put('main.c', '/* Selected native Pi fixture */\nint main(void) { return 0; }\n')
                await put('other.c', '/* This file stays unstaged */\n')
                options.update(path='main.c', title='Selected native Pi fixture')
                for action, expected in (
                    ('prepare', 'nothing committed'), ('stage', 'Selected staged diff:'),
                    ('unstage', '?? main.c'), ('stage', 'Selected staged diff:'),
                    ('commit-staged', '?? other.c'), ('history', 'Selected native Pi fixture'),
                    ('conflicts', 'No unresolved conflicts.')):
                    options['action'] = action
                    await put('.host-git-request', json.dumps(options))
                    await operation('--host-git', expected)
                run.passed = {'fixture': fixture, 'results': results, 'network_tested': False,
                              'selective_commit': True, 'no_pushes': True}
                return
            await operation('--init', 'On branch ' + first)
            await operation('--branches', first)
            await operation('--diff', 'Task branch against cached origin/main')
            await put('branch.txt', second)
            await operation('--branch', second)
            await operation('--status', 'On branch ' + second)
            await put('branch.txt', first)
            await operation('--checkout', first)
            await operation('--status', 'On branch ' + first)
            if args.offline:
                await put('main.c', '/* PI_GIT_ACCEPTANCE_FIXTURE */\nint main(void) { return 0; }\n')
                await put('commit.txt', 'Synthetic Pi acceptance')
                await operation('--commit', first + '...origin/main [ahead 1]')
                await operation('--diff', 'PI_GIT_ACCEPTANCE_FIXTURE')
            else:
                options['action'] = 'fetch'
                await put('.host-git-request', json.dumps(options))
                await operation('--host-git', 'Fetched origin on the Pi')
            run.passed = {'fixture': fixture, 'results': results, 'network_tested': not args.offline,
                          'fixture_commit': args.offline, 'no_pushes': True}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--worker', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--resume', action='store_true', help='Resume interrupted staging only; never replay native jobs or Pi setup')
    parser.add_argument('--review', action='store_true', help='Test selective staging in an empty synthetic Pi repository (requires --offline)')
    parser.add_argument('--offline', action='store_true', help='Seed a private fixture from the Pi source clone; test a synthetic commit, skip network fetch')
    asyncio.run(main(parser.parse_args()))
