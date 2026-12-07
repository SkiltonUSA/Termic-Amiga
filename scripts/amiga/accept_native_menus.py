#!/usr/bin/env python3
"""Exercise real screen-bar menus, cancellation and iconify in an isolated MUI fixture."""
import argparse
import asyncio
import hashlib
import json
from pathlib import Path
import re
import subprocess
import time
import uuid
from accept_workspace_form import workspace_stage
from bridge_client import AcceptanceRun, DEFAULT_BRIDGE, text
from codex_relay import Bridge
from pi_capture import retrieve

PHASES = ('menu-main', 'menu-utility', 'menu-iconify')

async def main(args):
    out = args.output.resolve(); out.mkdir(parents=True, exist_ok=True)
    if (out/'fixture.json').exists():
        raise ValueError('Use new evidence; inspect an interrupted fixture before retrying')
    stage = workspace_stage(uuid.uuid4().hex[:16])
    files = {'WorkspaceFormCheck': args.fixture, 'ChromeProbe': args.probe}
    (out/'fixture.json').write_text(json.dumps({'stage': stage, 'sha256': {
        n: hashlib.sha256(p.read_bytes()).hexdigest() for n, p in files.items()}}, indent=2))
    async with AcceptanceRun(out, DEFAULT_BRIDGE) as run:
        async with Bridge(DEFAULT_BRIDGE, stage, reservation_path=run.path) as b:
            b.session.operation_timeout = 300
            ports = await b.call('amiga_list_ports', {})
            assert not any(p in ports for p in ('TermicJob.', 'TermicCLI.', 'TermicHostSlot.'))
            await b.shell('MakeDir '+stage)
            for name, path in files.items():
                print('Staging '+name, flush=True)
                await b.call('amiga_push_file', {'local_path': str(path.resolve()), 'amiga_path': stage+'/'+name})
                await b.verify_file(name, path.read_bytes())
            launch = out/'launch';launch.write_text('Stack 262144\n'+stage+'/WorkspaceFormCheck '+stage+' menus\n')
            await b.call('amiga_push_file', {'local_path': str(launch), 'amiga_path': stage+'/launch'})
            await b.shell('\n'.join('Protect '+stage+'/'+n+' +e' for n in files))
            await b.call('amiga_launch', {'command': 'Execute '+stage+'/launch'})
            async def input_call(name, arguments):
                reply = await b.session.call_tool(name, arguments)
                if reply.isError or text(reply).startswith(('ERROR:', 'Error:', '[ERROR]')):
                    with (out/'input-error.txt').open('a') as log:
                        log.write(name+'\n'+text(reply)+'\n')
                    raise ConnectionError('Input rejected; see input-error.txt')
                return text(reply)
            completed = set()
            deadline = time.monotonic()+900
            async def query(title):
                raw = await b.shell(stage+'/ChromeProbe query "'+title+'"')
                state = dict(re.findall(r'(\w+)=([0-9a-f]+)', raw))
                assert int(state.get('address', '0'), 16), raw
                return state
            async def move(title, x, y):
                for _ in range(6):
                    state = await query(title)
                    dx, dy = x-int(state['mx']), y-int(state['my'])
                    if abs(dx)<=1 and abs(dy)<=1:return
                    await input_call('amiga_input_mouse_move', {'dx': dx, 'dy': dy})
                raise AssertionError('Pointer did not reach the observed menu target')
            while time.monotonic()<deadline:
                state = await b.read_many('window.ready', 'window.result')
                if state['window.result']:
                    assert state['window.result'].strip()=='PASS line=0 closed=1', state['window.result']
                    break
                phase = (state['window.ready'] or '').strip()
                if phase in PHASES and phase not in completed:
                    title = 'Termic: Workspace test' if phase=='menu-main' else 'Termic: Pi Rust'
                    target = json.loads(await b.read('menu-target.json'))
                    (out/(phase+'.json')).write_text(json.dumps(target, indent=2))
                    await b.shell(stage+'/ChromeProbe front "'+title+'"')
                    observed = await query(title)
                    assert observed.get('active')=='1' and observed.get('front')=='1'
                    (out/(phase+'.attempt')).write_text('Native input attempted; never replay.\n')
                    capture = None
                    if phase!='menu-iconify':
                        await move(title, target['menu_x'], target['menu_y'])
                        try:
                            await input_call('amiga_input_click', {'button': 'right', 'direction': 'down'})
                            print('Capturing '+phase, flush=True)
                            capture = await b.session.call_tool('amiga_screenshot', {})
                            (out/(phase+'.capture.txt')).write_text(text(capture))
                            # Move from the observed start; query geometry before opening menus.
                            await input_call('amiga_input_mouse_move', {
                                'dx': target['cancel_x']-target['menu_x'],
                                'dy': target['cancel_y']-target['menu_y']})
                        finally:
                            await input_call('amiga_input_click', {'button': 'right', 'direction': 'up'})
                    if phase in ('menu-main','menu-iconify'):
                        # Real menu commands: Git/worktrees, or Iconify in the utility strip.
                        try:
                            await input_call('amiga_input_key', {'rawkey':'0x67','direction':'down'})
                            await input_call('amiga_input_key', {'rawkey':'0x24' if phase=='menu-main' else '0x25','direction':'down'})
                        finally:
                            await input_call('amiga_input_key', {'rawkey':'0x24' if phase=='menu-main' else '0x25','direction':'up'})
                            await input_call('amiga_input_key', {'rawkey':'0x67','direction':'up'})
                    if capture is not None:
                        raw = text(capture)
                        match = re.search(r'Screenshot saved: (.+) \((\d+)x(\d+), (RLE|truecolor), (\d+) rows received\)', raw)
                        assert not capture.isError and match and match[3]==match[5], raw
                        frame = out/(phase+'.ppm')
                        await retrieve(b, stage, match[1], frame, args.pi_ssh_config)
                        subprocess.run(['sips','-s','format','png',str(frame),'--out',str(out/(phase+'.png'))], check=True, capture_output=True)
                    await b.write(phase+'.next', 'next')
                    completed.add(phase);print('Verified '+phase, flush=True)
                await asyncio.sleep(1)
            else:
                b.session.uncertain = True
                raise TimeoutError('Menu fixture did not finish; inspect it before retrying')
            assert completed==set(PHASES)
            run.passed = dict(stage=stage, native_shortcuts=True, shared_utility_menus=True,
                              cancellation=True, ghosting=True, iconify_restore=True, unsaved_buffer=True,
                              screenshots=['menu-main', 'menu-utility'], shutdown=True)
            print('PASS line=0 closed=1', flush=True)

if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('fixture', 'probe', 'output', 'pi-ssh-config'):
        parser.add_argument('--'+name, type=Path, required=True)
    asyncio.run(main(parser.parse_args()))
