#!/usr/bin/env python3
"""Physical Workspace creation and details UI checks in isolated synthetic workspaces."""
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

PHASES = ('sidebar', 'overview', 'workspace', 'task', 'compact', 'rust', 'rust-compact')


# Keep the native fixture argument, capture phases and CLI switches together.
CAPTURES = {
    'batch': ('dashboard',),
    'bar': ('bar', 'bar-small'),
    'profiles': ('profiles',),
    'preview': ('html', 'svg'),
    'mirror': ('mirror',),
    'group': ('group', 'group-small'),
    'setup': ('setup', 'pi-live', 'notes'),
    'light': ('light',),
    'editor': ('editor', 'child', 'compare'),
}
WINDOW_TITLES = {
    'dashboard': 'GitHub dashboard',
    'profiles': 'Application profiles',
    'html': 'Source preview', 'svg': 'Source preview',
    'mirror': 'Live mirror', 'group': 'Repository group', 'group-small': 'Repository group',
    'compare': 'Compare agents', 'setup': 'Getting started', 'notes': 'Scratchpads',
    'pi-live': 'Pi / A314 jobs',
}


def workspace_stage(nonce):
    if not re.fullmatch(r'[0-9a-f]{16}', nonce):
        raise ValueError('Use a 16-digit hexadecimal fixture nonce')
    return 'SD032G:Termic-Amiga/Program/Acceptance/workspace-' + nonce


async def main(args):
    mode = args.mode
    out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=True)
    files = {'WorkspaceFormCheck': args.fixture, 'ChromeProbe': args.probe}
    if getattr(args, 'draft_input', None):
        if mode != 'setup':
            raise ValueError('A GitHub draft input requires --setup-only')
        files['review.json'] = args.draft_input
    hashes = {name: hashlib.sha256(path.read_bytes()).hexdigest() for name, path in files.items()}
    manifest = out/'fixture.json'
    if args.resume:
        saved = json.loads(manifest.read_text())
        if saved['sha256'] != hashes or saved.get('mode', mode) != mode:
            raise ValueError('Resume with the original mode and binaries')
        stage = saved['stage']
    else:
        if manifest.exists():
            raise ValueError('Choose a new output directory or --resume')
        stage = workspace_stage(uuid.uuid4().hex[:16])
        manifest.write_text(json.dumps({'stage': stage, 'mode': mode, 'sha256': hashes}, indent=2))
    async with AcceptanceRun(out, args.server, resume=args.resume) as run:
        async with Bridge(args.server, stage, reservation_path=run.path) as bridge:
            bridge.session.operation_timeout = 180
            if not args.resume:
                ports = await bridge.call('amiga_list_ports', {})
                assert not any(p in ports for p in ('TermicJob.', 'TermicCLI.', 'TermicHostSlot.')), 'A worker or console remains active'
                await bridge.shell('MakeDir '+stage)
                for name, path in files.items():
                    print('Staging '+name, flush=True)
                    await bridge.call('amiga_push_file', {'local_path': str(path.resolve()), 'amiga_path': stage+'/'+name})
                    await bridge.verify_file(name, path.read_bytes())
                launch = out/'launch'
                launch.write_text('Stack 262144\n'+stage+'/WorkspaceFormCheck '+stage+(' '+mode if mode else '')+'\n')
                await bridge.call('amiga_push_file', {'local_path': str(launch), 'amiga_path': stage+'/launch'})
                await bridge.shell('\n'.join('Protect '+stage+'/'+name+' +e' for name in files if name != 'review.json'))
                print(await bridge.call('amiga_launch', {'command': 'Execute '+stage+'/launch'}), flush=True)
            expected = set(args.capture)
            captured = {p for p in expected if (out/(p+'.captured')).exists() and (out/(p+'.png')).exists()}
            until = time.monotonic()+900
            while time.monotonic()<until:
                values = await bridge.read_many('window.ready', 'window.result')
                if values['window.result']:
                    assert values['window.result'].strip() == 'PASS line=0 closed=1', values['window.result']
                    break
                phase = (values['window.ready'] or '').strip()
                if phase == 'bar-popup' and mode == 'bar' and not (out/'dismissed').exists():
                    title = 'Termic: Workspace test'
                    state = await bridge.shell(stage+'/ChromeProbe query "'+title+'"')
                    # The popup can cover ChromeProbe's front-layer sample.
                    assert 'active=1' in state and 'width=1024 height=700' in state, state
                    (out/'dismissed').write_text('Sending Escape once to the test menu.\n')
                    try:
                        await bridge.call('amiga_input_key', {'rawkey': '0x45', 'direction': 'down'})
                    finally:
                        await bridge.call('amiga_input_key', {'rawkey': '0x45', 'direction': 'up'})
                    continue
                if phase == 'add-click':
                    attempt = out/'add-click.attempt'
                    if not attempt.exists():
                        title = 'Termic: Workspace test'
                        await bridge.shell(stage+'/ChromeProbe front "'+title+'"')
                        target = json.loads(await bridge.read('pointer.json'))
                        for _ in range(5):
                            raw = await bridge.shell(stage+'/ChromeProbe query "'+title+'"')
                            state = dict(re.findall(r'(\w+)=([0-9a-f]+)', raw))
                            assert state.get('front') == '1' and state.get('active') == '1', raw
                            dx, dy = target['x']-int(state['mx']), target['y']-int(state['my'])
                            if abs(dx)<=1 and abs(dy)<=1:break
                            await bridge.call('amiga_input_mouse_move', {'dx': dx, 'dy': dy})
                        else:raise AssertionError('Pointer did not reach Workspace add control')
                        attempt.write_text('Click attempted; never replay on resume.\n')
                        try:
                            await bridge.call('amiga_input_click', {'button': 'left', 'direction': 'down'})
                        finally:
                            await bridge.call('amiga_input_click', {'button': 'left', 'direction': 'up'})
                    if not await bridge.read('add-click.next'):
                        await bridge.write('add-click.next', 'next')
                    print('Verified native Workspace add click', flush=True)
                if phase in PHASES or phase in CAPTURES.get(mode, ()):
                    if phase in ('sidebar', 'overview', 'editor', 'child', 'light', 'bar', 'bar-small'):
                        title = 'Termic: Workspace test'
                    elif phase.startswith('rust'):
                        title = 'Termic: Pi Rust'
                    else:
                        title = 'Termic: ' + WINDOW_TITLES.get(phase, 'Workspace details')
                    if phase in expected and phase not in captured:
                        print('Capturing '+phase, flush=True)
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
                    if phase == 'workspace' and not (out/'cancel.done').exists():
                        # Escape is injected only into the observed synthetic requester.
                        observed = await bridge.shell(stage+'/ChromeProbe query "'+title+'"')
                        address = re.search(r'address=([0-9a-f]+)', observed)
                        assert address, observed
                        if int(address[1], 16):
                            await bridge.shell(stage+'/ChromeProbe front "'+title+'"')
                            try:
                                await bridge.call('amiga_input_key', {'rawkey': '0x45', 'direction': 'down'})
                            finally:
                                await bridge.call('amiga_input_key', {'rawkey': '0x45', 'direction': 'up'})
                        (out/'cancel.done').write_text('requester cancel attempted; fixture validates\n')
                    if not await bridge.read(phase+'.next'):
                        await bridge.write(phase+'.next', 'next')
                    print('Verified frame '+phase, flush=True)
                await asyncio.sleep(1)
            else:
                bridge.session.uncertain = True
                raise TimeoutError('Workspace fixture did not finish; inspect before retrying')
            assert captured == expected and (mode or (out/'cancel.done').exists()), 'Missing UI evidence'
            ports = await bridge.call('amiga_list_ports', {})
            assert 'TermicCLI.' not in ports and 'TermicCLIui.' not in ports, 'Console resources remain active'
            run.passed = dict(resize=True, shutdown=True, rust_creation=True, rust_preservation=True,
                              screenshots=sorted(captured), stage=stage)
            if mode == 'setup':
                run.passed = dict(first_launch=True, later=True, upgrade=True, preserve_unknown=True,
                                  pi_controls=True, github_draft=True, markdown_preview=True, shutdown=True, stage=stage, screenshots=sorted(captured))
            elif mode == 'batch':
                run.passed = dict(dashboard=True, compact=True, group_queue=True, shutdown=True,
                                  stage=stage, screenshots=sorted(captured))
            elif mode == 'bar':
                run.passed = dict(headers=7, compact=True, unsaved=True, shutdown=True,
                                  escape=(out/'dismissed').exists(), stage=stage, screenshots=sorted(captured))
            elif mode == 'profiles':
                run.passed = dict(profiles=True, local_apply=True, compact=True,
                                  shutdown=True, stage=stage, screenshots=sorted(captured))
            elif mode == 'preview':
                run.passed = dict(html=True, svg=True, unsaved=True, compact=True,
                                  shutdown=True, stage=stage, screenshots=sorted(captured))
            elif mode == 'mirror':
                run.passed = dict(root_guard=True, task=True, compact=True, cancel=True,
                                  shutdown=True, stage=stage, screenshots=sorted(captured))
            elif mode == 'group':
                run.passed = dict(group=True, member_switch=True, ports=True, cancel=True,
                                  conflicts=True, compact=True, shutdown=True, stage=stage, screenshots=sorted(captured))
            elif mode == 'light':
                run.passed = dict(light_editor=True, restored_weights=True, shutdown=True, stage=stage,
                                  screenshots=sorted(captured))
            elif mode == 'editor':
                run.passed = dict(editor_tabs=True, completion=True, quick_open=True,
                                  prompt_filter=True, child_tabs=True, chat_switch=True, winner=True,
                                  panel_restore=True, compact=True, shutdown=True, stage=stage, screenshots=sorted(captured))
            elif mode != 'rust':
                run.passed.update(creation=True, rename_description=True, model_persistence=True,
                                  url_validation=True, native_cancel=True, parent_selection=True, native_add=True,
                                  busy_refusal=True, save_failure=True, title_collision=True, disclosure=True)
            print('PASS line=0 closed=1', flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('fixture', 'probe', 'output', 'pi-ssh-config'):
        parser.add_argument('--'+name, type=Path, required=True)
    parser.add_argument('--server', default=DEFAULT_BRIDGE)
    parser.add_argument('--draft-input', type=Path, help='Single GitHub issue snapshot for the setup test')
    mode = parser.add_mutually_exclusive_group()
    parser.set_defaults(mode='')
    for name in (*CAPTURES, 'rust'):
        option = '--light-editor' if name == 'light' else '--'+name+'-only'
        mode.add_argument(option, dest='mode', action='store_const', const=name)
    parser.add_argument('--resume', action='store_true')
    parser.add_argument('--capture', nargs='+', choices=PHASES, default=list(PHASES))
    args = parser.parse_args()
    if args.mode in CAPTURES:
        args.capture = CAPTURES[args.mode]
    if args.mode == 'rust' and any(not phase.startswith('rust') for phase in args.capture):
        parser.error('--rust-only requires --capture rust rust-compact')
    asyncio.run(main(args))
