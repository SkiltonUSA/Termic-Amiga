"""Index the two isolated tasks from --group-only, then run the UI's saved query."""
import argparse
import asyncio
import json
import re
from pathlib import Path

from bridge_client import AcceptanceRun, DEFAULT_BRIDGE
from codex_relay import Bridge


async def main(args):
    evidence = json.loads((args.fixture / 'passed.json').read_text())
    stage = evidence['stage']
    if not evidence.get('group') or not re.fullmatch(
            r'SD032G:Termic-Amiga/Program/Acceptance/workspace-[a-f0-9]{16}', stage):
        raise ValueError('Expected a completed, isolated repository group fixture')
    out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=False)
    members = [stage + '/' + name + '/Tasks/review' for name in ('alpha', 'beta')]
    async with AcceptanceRun(out, DEFAULT_BRIDGE, resume=False) as run:
        async with Bridge(DEFAULT_BRIDGE, stage, reservation_path=run.path) as bridge:
            bridge.session.operation_timeout = 200
            bridge.session.cleanup_timeout = 150
            if 'TermicJob.' in await bridge.call('amiga_list_ports', {}):
                raise RuntimeError('Wait for active jobs to finish')
            if 'groupagent' in await bridge.entries():
                raise RuntimeError('Use a fresh group fixture. Prior run may still be active.')
            bridge.root = members[0]
            query = json.loads(await bridge.read('.group-check'))
            expected = dict(mode='search', query='task', members=members)
            if query != dict(action='group', options=expected):
                raise ValueError('The MUI request did not identify the expected two tasks')
            bridge.root = stage
            await bridge.call('amiga_push_file', {'local_path': str(args.worker.resolve()),
                                                  'amiga_path': stage + '/GroupAgent'})
            await bridge.verify_file('GroupAgent', args.worker.read_bytes())
            await bridge.write('index.input', {'action': 'index', 'options': {}})
            # Run serially on Workbench. FailAt prevents a failed index from
            # silently substituting stale Pi data for the requested snapshot.
            commands = ['FailAt 5', 'Stack 262144', 'CD ' + stage, 'Protect GroupAgent +e']
            for name, task, request in [('one', members[0], 'index.input'),
                                         ('two', members[1], 'index.input'),
                                         ('both', members[0], 'alpha/Tasks/review/.group-check')]:
                commands += ['Copy '+request+' TO '+task+'/.pi-request',
                             stage+'/GroupAgent >'+stage+'/'+name+'.log --pi-job --project '+task]
            commands.append('Echo >group.done PASS')
            script = ('\n'.join(commands)+'\n').encode()
            for offset in range(0, len(script), 1024):
                await bridge.call('amiga_write_file', {'path': stage+'/group.run', 'offset': offset,
                                                       'hex_data': script[offset:offset+1024].hex()})
            await bridge.verify_file('group.run', script)
            await bridge.call('amiga_launch', {'command':'Execute '+stage+'/group.run'})
            for _ in range(45):
                if await bridge.read('group.done'):
                    break
                await asyncio.sleep(1)
            else:
                raise TimeoutError('Missing group receipt. Inspect the fixture logs before retrying.')
            logs = await bridge.read_many('one.log', 'two.log', 'both.log')
            (out/'results.json').write_text(json.dumps(logs, indent=2))
            for text in logs.values():
                assert 'Finished with exit code 0.' in text, text
            for i, token in enumerate(('Alpha task', 'Beta task')):
                assert '[%d] %s' % (i+1, members[i]) in logs['both.log']
                assert '[Group] main.c:1: /* '+token+' */' in logs['both.log']
            run.passed = dict(group_search=True, members=members)
            print('PASS: native group lookup across two Pi indexes')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('fixture', 'worker', 'output'):
        parser.add_argument('--'+name, type=Path, required=True)
    asyncio.run(main(parser.parse_args()))
