#!/usr/bin/env python3
"""Physical MUI project/task navigation acceptance with isolated preferences and synthetic screenshot."""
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


def navigation_stage(nonce):
    """Keep every drawer component within the classic 30-character limit."""
    if not re.fullmatch(r'[0-9a-f]{16}', nonce):
        raise ValueError('Use a 16-digit hexadecimal fixture nonce')
    return 'SD032G:Termic-Amiga/Program/Acceptance/nav-' + nonce


async def acknowledge(bridge, phase):
    if phase not in ('collapsed', 'expanded', 'compact', 'pointer', 'keyboard'):
        raise ValueError('Unknown navigation fixture phase')
    # The fixture leaves acknowledgements in place. A resumed poll must not
    # publish the same mailbox twice; Bridge.write deliberately refuses that.
    if not await bridge.read(phase+'.next'):
        await bridge.write(phase+'.next', 'next')


async def main(args):
    out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=True)
    files = {'NavigationCheck': args.fixture, 'ChromeProbe': args.probe}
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
        stage = navigation_stage(uuid.uuid4().hex[:16])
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
                launch = out/'launch'
                launch.write_text('Stack 262144\n'+stage+'/NavigationCheck '+stage+'\n')
                await bridge.call('amiga_push_file', {'local_path': str(launch), 'amiga_path': stage+'/launch'})
                await bridge.shell('\n'.join('Protect '+stage+'/'+name+' +e' for name in files))
                print(await bridge.call('amiga_launch', {'command': 'Execute '+stage+'/launch'}), flush=True)
            captured = {phase for phase in ('collapsed', 'expanded', 'compact')
                        if (out/(phase+'.captured')).exists() and (out/(phase+'.png')).exists()}
            input_phases = {phase for phase in ('pointer', 'keyboard') if (out/(phase+'.done')).exists()}
            until = time.monotonic()+900
            while time.monotonic()<until:
                values = await bridge.read_many('window.ready', 'window.result')
                if values['window.result']:
                    assert values['window.result'].strip() == 'PASS line=0 closed=1', values['window.result']
                    break
                phase = (values['window.ready'] or '').strip()
                if phase in captured or phase in input_phases:
                    await acknowledge(bridge, phase)
                if phase in ('pointer', 'keyboard') and phase not in input_phases:
                    title = 'Termic: Navigation test'
                    await bridge.shell(stage+'/ChromeProbe front "'+title+'"')
                    attempt = out/(phase+'.attempt')
                    replay = attempt.exists()
                    attempt.write_text('Native input attempted; resume acknowledges without replay.\n')
                    if replay:
                        print('Acknowledging previous '+phase+' attempt; fixture will validate it', flush=True)
                    elif phase == 'pointer':
                        target = json.loads(await bridge.read('pointer.json'))
                        for _ in range(5):
                            raw = await bridge.shell(stage+'/ChromeProbe query "'+title+'"')
                            state = dict(re.findall(r'(\w+)=([0-9a-f]+)', raw))
                            assert state.get('front') == '1' and state.get('active') == '1', raw
                            dx, dy = target['x']-int(state['mx']), target['y']-int(state['my'])
                            if abs(dx)<=1 and abs(dy)<=1:break
                            await bridge.call('amiga_input_mouse_move', {'dx': dx, 'dy': dy})
                        else:raise AssertionError('Pointer did not reach disclosure control')
                        try:
                            await bridge.call('amiga_input_click', {'button': 'left', 'direction': 'down'})
                        finally:
                            await bridge.call('amiga_input_click', {'button': 'left', 'direction': 'up'})
                    else:
                        try:
                            await bridge.call('amiga_input_key', {'rawkey': '0x4e', 'direction': 'down'})
                        finally:
                            await bridge.call('amiga_input_key', {'rawkey': '0x4e', 'direction': 'up'})
                    await acknowledge(bridge, phase)
                    (out/(phase+'.done')).write_text('acknowledged\n')
                    input_phases.add(phase)
                    print('Exercised native '+phase, flush=True)
                if phase in ('collapsed', 'expanded', 'compact') and phase not in captured:
                    print('Capturing '+phase, flush=True)
                    title = 'Termic: Navigation test'
                    await bridge.shell(stage+'/ChromeProbe front "'+title+'"')
                    capture = await bridge.session.call_tool('amiga_screenshot', {'window': title})
                    raw = text(capture)
                    match = re.search(r'Screenshot saved: (.+) \((\d+)x(\d+), (RLE|truecolor), (\d+) rows received\)', raw)
                    assert not capture.isError and match and match[3] == match[5], raw
                    frame = out/(phase+'.ppm')
                    await retrieve(bridge, stage, match[1], frame, args.pi_ssh_config)
                    subprocess.run(['sips', '-s', 'format', 'png', str(frame), '--out', str(out/(phase+'.png'))], check=True, capture_output=True)
                    (out/(phase+'.captured')).write_text('captured\n')
                    captured.add(phase)
                    await acknowledge(bridge, phase)
                    print('Captured '+phase, flush=True)
                await asyncio.sleep(1)
            else:
                bridge.session.uncertain = True
                raise TimeoutError('Navigation fixture did not finish; inspect before retrying')
            for _ in range(30):
                result = await bridge.read('window.result')
                if result:
                    assert result.strip() == 'PASS line=0 closed=1', result
                    ports = await bridge.call('amiga_list_ports', {})
                    assert 'TermicCLI.' not in ports and 'TermicCLIui.' not in ports, 'Console resources remain active'
                    assert captured == {'collapsed', 'expanded', 'compact'}, 'Missing screenshot evidence'
                    assert input_phases == {'pointer', 'keyboard'}, 'Missing native input evidence'
                    run.passed = {'hierarchy': True, 'disclosure': True, 'keyboard': True, 'native_input': True,
                                  'duplicate_names': True, 'unsaved_buffers': True, 'failed_save': True,
                                  'create_project_task': True, 'board_open': True, 'mcp_refresh': True,
                                  'status_rename': True, 'resize': True, 'shutdown': True,
                                  'screenshots': sorted(captured), 'stage': stage}
                    print(result.strip(), flush=True)
                    return
                await asyncio.sleep(1)
            bridge.session.uncertain = True
            raise TimeoutError('Navigation shutdown did not finish')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('fixture', 'probe', 'output', 'pi-ssh-config'):
        parser.add_argument('--'+name, type=Path, required=True)
    parser.add_argument('--server', default=DEFAULT_BRIDGE)
    parser.add_argument('--resume', action='store_true')
    asyncio.run(main(parser.parse_args()))
