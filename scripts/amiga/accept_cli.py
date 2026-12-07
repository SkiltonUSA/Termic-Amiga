#!/usr/bin/env python3
"""Opt-in physical acceptance of persistent Shell sessions in an isolated drawer."""
import argparse
import asyncio
import hashlib
import json
from pathlib import Path
import time
from bridge_client import AcceptanceRun, DEFAULT_BRIDGE, text
from codex_relay import Bridge


async def main(args):
    out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=True)
    manifest = out/'fixture.json'
    binaries = {'TermicCLI': args.worker.resolve(), 'SessionCheck': args.fixture.resolve()}
    hashes = {name: hashlib.sha256(path.read_bytes()).hexdigest() for name, path in binaries.items()}
    if args.resume:
        saved = json.loads(manifest.read_text())
        if saved['sha256'] != hashes:
            raise ValueError('Resume requires the original fixture binaries')
        stage = saved['stage']
    else:
        if manifest.exists():
            raise ValueError('Use a new output drawer or --resume')
        stage = 'SD032G:Termic-Amiga/Program/Acceptance/cli-session-'+str(int(time.time()))
        manifest.write_text(json.dumps({'stage': stage, 'sha256': hashes}, indent=2))
    async with AcceptanceRun(out, args.server, resume=args.resume) as run:
        async with Bridge(args.server, stage, reservation_path=run.path) as bridge:
            if not args.resume:
                ports = await bridge.call('amiga_list_ports', {})
                assert 'TermicJob.' not in ports, 'A workspace worker is active'
                tasks = await bridge.call('amiga_list_tasks', {})
                assert 'Termic CLI probe' not in tasks, 'Previous console probe has not closed'
                await bridge.shell('MakeDir '+stage)
                for name, path in binaries.items():
                    reply = await bridge.session.call_tool('amiga_push_file', {
                        'local_path': str(path), 'amiga_path': stage+'/'+name})
                    assert not reply.isError, text(reply)
                    await bridge.verify_file(name, path.read_bytes())
                launch = out/'launch'
                launch.write_text('Stack 262144\n'+stage+'/SessionCheck '+stage+'/TermicCLI '+stage+'\n')
                await bridge.call('amiga_push_file', {'local_path': str(launch), 'amiga_path': stage+'/launch'})
                await bridge.shell('Protect '+stage+'/TermicCLI +e\nProtect '+stage+'/SessionCheck +e')
                print(await bridge.call('amiga_launch', {'command': 'Execute '+stage+'/launch'}), flush=True)
            deadline = time.monotonic()+180
            while time.monotonic()<deadline:
                result = await bridge.read('session.result')
                if result:
                    await bridge.call('amiga_pull_file', {'amiga_path': stage+'/session.log', 'local_path': str(out/'session.raw')})
                    (out/'session.log').write_text((out/'session.raw').read_bytes().decode('latin1'))
                    result = result.strip()
                    print(result, flush=True)
                    if result != 'PASS exited=1':
                        if 'exited=0' in result:
                            bridge.session.uncertain = True
                        raise AssertionError(result)
                    await asyncio.sleep(1)
                    ports = await bridge.call('amiga_list_ports', {})
                    assert 'TermicCLItest.' not in ports and 'TermicCLI.' not in ports, 'Console ports remain open'
                    run.passed = {'persistent_variables': True, 'interactive_prompt': True,
                                  'working_directory': True, 'resize': True,
                                  'cooperative_stop': True, 'raw_input': True, 'wait_for_char': True,
                                  'micropython_repl': True, 'pi_python_repl': True,
                                  'pi_pty_resize': True, 'pi_interrupt': True, 'normal_exit': True, 'stage': stage}
                    return
                await asyncio.sleep(1)
            bridge.session.uncertain = True
            raise TimeoutError('Console fixture did not finish; inspect target before resuming')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--worker', type=Path, required=True)
    parser.add_argument('--fixture', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--server', default=DEFAULT_BRIDGE)
    parser.add_argument('--resume', action='store_true')
    asyncio.run(main(parser.parse_args()))
