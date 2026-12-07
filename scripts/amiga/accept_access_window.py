#!/usr/bin/env python3
"""Physical MUI pairing acceptance through A314; isolated Pi client records."""
import argparse
import asyncio
import hashlib
import json
import re
import subprocess
import time
from pathlib import Path
from bridge_client import AcceptanceRun, DEFAULT_BRIDGE, text
from codex_relay import Bridge
from pi_capture import retrieve


async def main(args):
    out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=True)
    files = {'TermicCLI': args.worker, 'AccessWindowCheck': args.fixture, 'ChromeProbe': args.probe}
    hashes = {name: hashlib.sha256(path.read_bytes()).hexdigest() for name, path in files.items()}
    manifest = out/'fixture.json'
    if args.resume:
        saved = json.loads(manifest.read_text())
        if saved['sha256'] != hashes:
            raise ValueError('Resume with the original binaries')
        stage = saved['stage']
        assert saved['pi_shared_root'] == args.pi_shared_root
    else:
        if manifest.exists():
            raise ValueError('Choose a new output directory or --resume')
        stage = 'SD032G:Termic-Amiga/Program/Acceptance/access-window-'+str(int(time.time()))
        saved = {'stage': stage, 'sha256': hashes, 'pi_shared_root': args.pi_shared_root,
                 'launch_attempted': False}
        manifest.write_text(json.dumps(saved, indent=2))
    suffix = 'access-'+stage.rsplit('-',1)[-1]
    shared_stage = 'PI0:Termic/Acceptance/'+suffix
    pi_stage = args.pi_shared_root.rstrip('/')+'/Termic/Acceptance/'+suffix
    async with AcceptanceRun(out, args.server, resume=args.resume) as run:
        async with Bridge(args.server, stage, reservation_path=run.path) as bridge:
            bridge.session.operation_timeout = 180
            if not args.resume or not saved.get('launch_attempted', True):
                ports = await bridge.call('amiga_list_ports', {})
                assert 'TermicJob.' not in ports and 'TermicCLI.' not in ports, 'A worker or console fixture remains active'
                await bridge.shell('If NOT EXISTS '+stage+'\n MakeDir '+stage+'\nEndIf')
                for name, path in files.items():
                    print('Staging '+name, flush=True)
                    result = await bridge.session.call_tool('amiga_push_file', {'local_path': str(path.resolve()), 'amiga_path': stage+'/'+name})
                    assert not result.isError, text(result)
                    await bridge.verify_file(name, path.read_bytes())
                # Existing directories need no command; an abort during setup
                # must not be mistaken for a launched fixture on --resume.
                for directory in ('PI0:Termic/Acceptance', shared_stage):
                    await bridge.call('amiga_run_script', {
                        'script': 'If NOT EXISTS '+directory+'\n MakeDir '+directory+'\nEndIf',
                        'timeout': 30})
                for name, path in {'mcp_access.py': Path('scripts/pi/mcp_access.py'),
                    'mcp_admin.py': Path('scripts/pi/mcp_admin.py'),
                    'access_owner.py': Path('scripts/amiga/fixtures/access_owner.py')}.items():
                    result = await bridge.session.call_tool('amiga_push_file', {'local_path': str(path.resolve()), 'amiga_path': shared_stage+'/'+name})
                    assert not result.isError, text(result)
                launch = out/'launch'
                launch.write_text('Stack 262144\n'+stage+'/AccessWindowCheck '+stage+'/TermicCLI '+pi_stage+'/access_owner.py '+stage+'\n')
                await bridge.call('amiga_push_file', {'local_path': str(launch), 'amiga_path': stage+'/launch'})
                await bridge.shell('\n'.join('Protect '+stage+'/'+name+' +e' for name in files if name != 'Termic.guide'))
                saved['launch_attempted'] = True
                manifest.write_text(json.dumps(saved, indent=2))
                print(await bridge.call('amiga_launch', {'command': 'Execute '+stage+'/launch'}), flush=True)
            until = time.monotonic()+180
            while time.monotonic()<until:
                values = await bridge.read_many('window.ready', 'window.result')
                if values['window.result']:
                    assert values['window.result'].strip() == 'PASS line=0 closed=1', values['window.result']
                    break
                if values['window.ready']:
                    title = 'Termic: Pairing test'
                    await bridge.shell(stage+'/ChromeProbe front "'+title+'"')
                    previous = bridge.session.operation_timeout
                    try:
                        bridge.session.operation_timeout = 180
                        capture = await bridge.session.call_tool('amiga_screenshot', {'window': title})
                    finally:
                        bridge.session.operation_timeout = previous
                    raw = text(capture)
                    match = re.search(r'Screenshot saved: (.+) \((\d+)x(\d+), (RLE|truecolor), (\d+) rows received\)', raw)
                    assert not capture.isError and match and match[3] == match[5], raw
                    frame = out/'access.ppm'
                    await retrieve(bridge, stage, match[1], frame, args.pi_ssh_config)
                    subprocess.run(['sips', '-s', 'format', 'png', str(frame), '--out', str(out/'access.png')], check=True, capture_output=True)
                    await bridge.write('window.close', 'close')
                    break
                await asyncio.sleep(1)
            else:
                bridge.session.uncertain = True
                raise TimeoutError('Pairing window fixture did not become ready; inspect before retrying')
            for _ in range(30):
                result = await bridge.read('window.result')
                if result:
                    assert result.strip() == 'PASS line=0 closed=1', result
                    ports = await bridge.call('amiga_list_ports', {})
                    assert 'TermicCLI.' not in ports and 'TermicCLIui.' not in ports, 'Console resources remain active'
                    run.passed = {'discover_requests': True, 'approve_read_only': True, 'revoke': True,
                                  'forget': True, 'decline': True, 'reconnect': True, 'shutdown': True,
                                  'screenshot': (out/'access.png').exists(), 'stage': stage}
                    print(result.strip(), flush=True)
                    return
                await asyncio.sleep(1)
            bridge.session.uncertain = True
            raise TimeoutError('Pairing shutdown did not finish')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('worker', 'fixture', 'probe', 'output', 'pi-ssh-config'):
        parser.add_argument('--'+name, type=Path, required=True)
    parser.add_argument('--pi-shared-root', required=True, help='Existing Pi path exposed as PI0:')
    parser.add_argument('--server', default=DEFAULT_BRIDGE)
    parser.add_argument('--resume', action='store_true')
    asyncio.run(main(parser.parse_args()))
