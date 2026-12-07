#!/usr/bin/env python3
"""Physical MUI profile-options acceptance with isolated preferences and synthetic screenshot."""
import argparse
import asyncio
import hashlib
import json
import re
import subprocess
import time
import uuid
from pathlib import Path
from bridge_client import AcceptanceRun, DEFAULT_BRIDGE, text
from codex_relay import Bridge
from pi_capture import retrieve


def profile_stage(nonce):
    """Keep every drawer component within the classic 30-character limit."""
    if not re.fullmatch(r'[0-9a-f]{16}', nonce):
        raise ValueError('Use a 16-digit hexadecimal fixture nonce')
    return 'SD032G:Termic-Amiga/Program/Acceptance/profile-' + nonce


async def main(args):
    out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=True)
    files = {'ProfileOptionsCheck': args.fixture, 'ChromeProbe': args.probe}
    hashes = {name: hashlib.sha256(path.read_bytes()).hexdigest() for name, path in files.items()}
    manifest = out/'fixture.json'
    if args.resume:
        saved = json.loads(manifest.read_text())
        if saved['sha256'] != hashes:
            raise ValueError('Resume with the original binaries')
        stage = saved['stage']
    else:
        if manifest.exists():
            raise ValueError('Choose a new output directory or --resume')
        stage = profile_stage(uuid.uuid4().hex[:16])
        manifest.write_text(json.dumps({'stage': stage, 'sha256': hashes}, indent=2))
    async with AcceptanceRun(out, args.server, resume=args.resume) as run:
        async with Bridge(args.server, stage, reservation_path=run.path) as bridge:
            bridge.session.operation_timeout = 180
            if not args.resume:
                ports = await bridge.call('amiga_list_ports', {})
                assert 'TermicJob.' not in ports and 'TermicCLI.' not in ports, 'A worker or console fixture remains active'
                await bridge.shell('MakeDir '+stage)
                for name, path in files.items():
                    print('Staging '+name, flush=True)
                    result = await bridge.session.call_tool('amiga_push_file', {'local_path': str(path.resolve()), 'amiga_path': stage+'/'+name})
                    assert not result.isError, text(result)
                    await bridge.verify_file(name, path.read_bytes())
                from accept_agent_images import fixture_png
                image = out/'fixture.png';image.write_bytes(fixture_png())
                await bridge.call('amiga_push_file', {'local_path': str(image), 'amiga_path': stage+'/fixture.png'})
                launch = out/'launch'
                launch.write_text('Stack 262144\n'+stage+'/ProfileOptionsCheck '+stage+'\n')
                await bridge.call('amiga_push_file', {'local_path': str(launch), 'amiga_path': stage+'/launch'})
                await bridge.shell('\n'.join('Protect '+stage+'/'+name+' +e' for name in files))
                print(await bridge.call('amiga_launch', {'command': 'Execute '+stage+'/launch'}), flush=True)
            until = time.monotonic()+180
            while time.monotonic()<until:
                values = await bridge.read_many('window.ready', 'window.result')
                if values['window.result']:
                    assert values['window.result'].strip() == 'PASS line=0 closed=1', values['window.result']
                    break
                if values['window.ready']:
                    title = 'Termic: Profile options test'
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
                    frame = out/'profile-options.ppm'
                    await retrieve(bridge, stage, match[1], frame, args.pi_ssh_config)
                    subprocess.run(['sips', '-s', 'format', 'png', str(frame), '--out', str(out/'profile-options.png')], check=True, capture_output=True)
                    await bridge.write('window.close', 'close')
                    break
                await asyncio.sleep(1)
            else:
                bridge.session.uncertain = True
                raise TimeoutError('Profile options window fixture did not become ready; inspect before retrying')
            for _ in range(60):
                if await bridge.read('images.ready'):
                    title='Termic: Task images'
                    await bridge.shell(stage+'/ChromeProbe front "'+title+'"')
                    capture=await bridge.session.call_tool('amiga_screenshot', {'window': title})
                    match=re.search(r'Screenshot saved: (.+) \((\d+)x(\d+), (RLE|truecolor), (\d+) rows received\)',text(capture))
                    assert not capture.isError and match and match[3]==match[5],text(capture)
                    frame=out/'task-images.ppm'
                    await retrieve(bridge,stage,match[1],frame,args.pi_ssh_config)
                    subprocess.run(['sips','-s','format','png',str(frame),'--out',str(out/'task-images.png')],check=True,capture_output=True)
                    await bridge.write('images.close','close')
                    break
                result=await bridge.read('window.result')
                if result:raise AssertionError(result)
                await asyncio.sleep(1)
            else:raise TimeoutError('Task image fixture did not become ready')
            for _ in range(30):
                result = await bridge.read('window.result')
                if result:
                    assert result.strip() == 'PASS line=0 closed=1', result
                    ports = await bridge.call('amiga_list_ports', {})
                    assert 'TermicCLI.' not in ports and 'TermicCLIui.' not in ports, 'Console resources remain active'
                    run.passed = {'save': True, 'use': True, 'cancel': True, 'legacy_default': True,
                                  'provider_choices': True, 'hooks':True, 'fork':True, 'second_opinion':True, 'image_add_remove':True, 'image_busy_guard':True, 'presets': True, 'profile_instructions': True, 'prompt_destinations': True, 'resize': True, 'shutdown': True,
                                  'screenshot': (out/'profile-options.png').exists(), 'stage': stage}
                    print(result.strip(), flush=True)
                    return
                await asyncio.sleep(1)
            bridge.session.uncertain = True
            raise TimeoutError('Profile options shutdown did not finish')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('fixture', 'probe', 'output', 'pi-ssh-config'):
        parser.add_argument('--'+name, type=Path, required=True)
    parser.add_argument('--server', default=DEFAULT_BRIDGE)
    parser.add_argument('--resume', action='store_true')
    asyncio.run(main(parser.parse_args()))
