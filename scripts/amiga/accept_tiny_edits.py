"""Physical Tiny edits in a synthetic task; no inference, host or global settings.

Build the worker with TERMIC_CONFIG and TERMIC_ENV set to TinyConfig/.
The fixture supplies both read-only and explicit-edit Tiny profiles.
"""
import argparse
import asyncio
import json
from pathlib import Path
import time
from bridge_client import AcceptanceRun, DEFAULT_BRIDGE
from codex_relay import Bridge


async def main(args):
    output = args.output.resolve(); output.mkdir(parents=True, exist_ok=True)
    raw = args.worker.read_bytes()
    if b'TinyConfig/' not in raw:
        raise ValueError('Use the worker built with isolated TinyConfig/ preferences')
    fixture = 'TMGIT:Projects/tiny-edit-' + str(int(time.time()))
    profiles = []
    for ident, kind, readonly in [('openai', 0, 1), ('shell', 2, 1), ('tiny', 8, 1), ('edit-fixture', 8, 0)]:
        profile = {key: '' for key in ('id', 'name', 'model', 'command', 'args', 'yolo', 'resume_args', 'env')}
        profile.update(id=ident, name=ident, kind=kind, visible=1, readonly=readonly, resume=0, steps=8, tokens=4096, usage=0)
        if kind == 2: profile['command'] = 'C:NewShell'
        if kind == 8: profile.update(model='tiny-2.1', command='Termic:Tools/Tiny/tiny68k')
        profiles.append(profile)
    original = '/* TINY_EDIT_FIXTURE */\nint main(void) { return 0; }\n'
    changed = original.replace('return 0;', 'return 1;')
    async with AcceptanceRun(output, DEFAULT_BRIDGE, resume=(output / 'bridge-recovery.json').exists()) as run:
        async with Bridge(DEFAULT_BRIDGE, fixture, reservation_path=run.path) as bridge:
            await bridge.shell('MakeDir ' + fixture + '\nMakeDir ' + fixture + '/TinyConfig')
            await bridge.call('amiga_push_file', {'local_path': str(args.worker.resolve()), 'amiga_path': fixture + '/TinyEditCheck'})
            async def put(name, content):
                local = output / name.replace('/', '-')
                local.write_text(content)
                await bridge.call('amiga_push_file', {'local_path': str(local), 'amiga_path': fixture + '/' + name})
            await put('TinyConfig/agents.json', json.dumps({'version': 1, 'next_id': 1, 'profiles': profiles}))
            await put('main.c', original)
            results = []
            async def operation(profile, command, expected, message, source):
                await put('agent-profile', profile); await put('task.txt', command)
                await bridge.shell('If EXISTS ' + fixture + '/.result\n Delete ' + fixture + '/.result\nEndIf')
                await bridge.shell('Stack 262144\nRun >NIL: <NIL: ' + fixture + '/TinyEditCheck --agent --project ' + fixture + ' >' + fixture + '/job.log')
                for _ in range(60):
                    result = await bridge.read('.result')
                    if result is not None and '.busy' not in await bridge.entries_once():
                        log = await bridge.read('job.log')
                        assert int(result) == expected and message in log, (result, log)
                        assert await bridge.read('main.c') == source
                        print(profile, expected, message, flush=True)
                        results.append({'profile': profile, 'exit': expected, 'message': message})
                        return
                    await asyncio.sleep(.5)
                raise TimeoutError('Tiny edit worker did not finish')
            edit = '/edit ' + json.dumps({'file': 'main.c', 'find': 'return 0;', 'replace': 'return 1;'})
            await operation('tiny', edit, 20, 'Read-only Tiny profile', original)
            await operation('edit-fixture', edit, 0, 'Applied one literal replacement', changed)
            await operation('edit-fixture', '/edit ' + json.dumps({'file': 'main.c', 'find': ' ', 'replace': ''}),
                            20, 'match exactly once', changed)
            await operation('edit-fixture', '/edit ' + json.dumps({'file': '../outside.c', 'find': 'x', 'replace': 'y'}),
                            20, 'Edit denied', changed)
            await operation('tiny', '/read main.c', 0, 'return 1;', changed)
            review = json.loads(await bridge.read('.review.json'))
            assert len(review['files']) == 1 and review['files'][0]['name'] == 'main.c'
            slot = review['files'][0]['slot']
            assert await bridge.read('.review-%02d.before' % slot) == original
            assert await bridge.read('.review-%02d.after' % slot) == changed
            run.passed = {'fixture': fixture, 'results': results, 'review_backups_verified': True, 'model_invoked': False}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--worker', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    asyncio.run(main(parser.parse_args()))
