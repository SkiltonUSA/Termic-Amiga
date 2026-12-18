"""Round-trip MUI settings through a fresh, isolated Amiga and Pi fixture."""
import argparse
import asyncio
import json
import re
import secrets
from pathlib import Path

from bridge_client import AcceptanceRun, DEFAULT_BRIDGE
from codex_relay import Bridge

SCOPES = ('layout', 'keys')


async def put(bridge, name, raw):
    for offset in range(0, len(raw), 1024):
        await bridge.call('amiga_write_file', dict(path=bridge.path(name), offset=offset,
                                                   hex_data=raw[offset:offset+1024].hex()))
    await bridge.verify_file(name, raw)


async def prepare(b, stage, pi, binary):
    if {'settingsagent', 'sync.run'} & set(await b.entries()):
        raise RuntimeError('Use a fresh workspace form fixture for each run')
    await b.call('amiga_push_file', dict(local_path=str(binary.resolve()), amiga_path=b.path('SettingsAgent')))
    await b.verify_file('SettingsAgent', binary.read_bytes())
    script = ['FailAt 5', 'Stack 262144', 'CD '+stage, 'Protect SettingsAgent +e']
    expected = {}
    for scope in SCOPES:
        request = json.loads(await b.read(scope+'.publish'))
        opts = request['options']
        assert request['action']=='settings' and opts['scope']==scope and opts['profile']=='work'
        assert opts['operation']=='publish' and stage not in json.dumps(opts)
        expected[scope] = opts['data']
        # The dialog used an artificial revision. Start with a new Git history.
        opts['base'] = ''
        for action in ('publish', 'fetch'):
            name = scope+'.'+action+'.req'
            if action=='fetch':
                opts.update(operation='fetch', data=None)
            await b.write(name, request)
            script.extend(['Copy '+name+' TO Profiles/work/Projects/Starter/.pi-request',
                           stage+'/SettingsAgent >'+name+'.log --profile work --pi-job'])
    script.append('Echo >sync.done PASS')
    await put(b, 'sync.run', ('\n'.join(script)+'\n').encode())
    b.root = stage+'/Profiles/work'
    await put(b, 'pi-root.txt', (pi+'/isolated/jobs').encode())
    await b.shell('MakeDir '+pi)
    b.root = pi
    await put(b, 'check-settings.py', (Path(__file__).resolve().parents[1]/'pi/check_settings.py').read_bytes())
    await put(b, 'launch', f'CD {pi}\nPi python3 check-settings.py >sync.log\nEndCLI\n'.encode())
    return expected


async def check(b, stage, pi, expected):
    await b.call('amiga_launch', dict(command='NewShell "CON:20/30/640/160/Termic settings/CLOSE" FROM '+pi+'/launch'))
    b.root = pi+'/isolated/jobs'
    await asyncio.sleep(5)
    if not await b.read('ready.json'):
        raise RuntimeError('Missing isolated worker heartbeat')
    b.root = stage
    await b.call('amiga_launch', dict(command='Execute '+stage+'/sync.run'))
    for _ in range(45):
        await asyncio.sleep(1)
        if await b.read('sync.done'):
            break
    logs = await b.read_many(*(s+'.'+a+'.req.log' for s in SCOPES for a in ('publish', 'fetch')))
    for name, log in logs.items():
        print(name, log, flush=True)
        assert log and 'Finished with exit code 0.' in log
    assert (await b.read('sync.done')).strip()=='PASS'
    b.root = pi
    assert json.loads(await b.read('done.json'))=={'completed':4}
    b.root = stage+'/Profiles/work'
    revisions = {}
    for scope in SCOPES:
        receipt = json.loads(await b.read('sync-'+scope+'.incoming'))
        assert receipt['profile']=='work' and receipt['scope']==scope
        assert receipt['data']==expected[scope] and re.fullmatch('[0-9a-f]{40}',receipt['revision'])
        assert receipt['revision']==await b.read('sync-'+scope+'.base')
        revisions[scope] = receipt['revision']
    return revisions


async def main(args):
    evidence = json.loads((args.fixture/'passed.json').read_text())
    stage = evidence['stage']
    if not (evidence.get('profiles') and evidence['shutdown'] and
            re.fullmatch(r'SD032G:Termic-Amiga/Program/Acceptance/workspace-[a-f0-9]{16}', stage)
            and b'PROGDIR:Profiles\x00' in args.worker.read_bytes()):
        raise ValueError('Requires the isolated SettingsAgent and a passed --profiles-only fixture')
    pi = 'PI0:Termic/Setup/ui-check-'+secrets.token_hex(6)
    args.output.mkdir(exist_ok=False)
    (args.output/'plan.json').write_text(json.dumps(dict(stage=stage, pi=pi)))
    async with AcceptanceRun(args.output, DEFAULT_BRIDGE, resume=False) as run:
        async with Bridge(DEFAULT_BRIDGE, stage, reservation_path=run.path) as b:
            b.session.operation_timeout = 200
            b.session.cleanup_timeout = 150
            assert 'TermicJob.' not in await b.call('amiga_list_ports', {})
            expected = await prepare(b, stage, pi, args.worker)
            print('Verified isolated fixture', flush=True)
            revisions = await check(b, stage, pi, expected)
            assert 'TermicJob.' not in await b.call('amiga_list_ports', {})
            run.passed = dict(revisions=revisions, verified=True, completed=4)


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ('fixture', 'output', 'worker'):
        parser.add_argument('--'+arg, required=True, type=Path)
    asyncio.run(main(parser.parse_args()))
