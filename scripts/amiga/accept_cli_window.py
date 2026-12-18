#!/usr/bin/env python3
"""Physical MUI CLI acceptance; isolated sessions and synthetic screenshot only."""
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


def console_ports(reply):
    return sorted(set(re.findall(r'TermicCLI(?:ui)?\.[0-9a-fA-F]+', reply)))


async def main(args):
    native_build = getattr(args, 'native_build', False)
    out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=True)
    files = {'TermicCLI': args.worker, 'CliWindowCheck': args.fixture, 'ChromeProbe': args.probe}
    hashes = {name: hashlib.sha256(path.read_bytes()).hexdigest() for name, path in files.items()}
    manifest = out/'fixture.json'
    if args.resume:
        saved = json.loads(manifest.read_text())
        if saved['sha256'] != hashes or saved.get('native_build', False) != native_build:
            raise ValueError('Resume with the original build mode and binaries')
        stage = saved['stage']
    else:
        if manifest.exists():
            raise ValueError('Choose a new output directory or --resume')
        stage = 'SD032G:Termic-Amiga/Program/Acceptance/cli-window-'+str(int(time.time()))
        manifest.write_text(json.dumps({'stage': stage, 'sha256': hashes, 'native_build': native_build}, indent=2))
    async with AcceptanceRun(out, args.server, reservation_file=args.reservation_file, resume=args.resume) as run:
        async with Bridge(args.server, stage, reservation_path=run.path) as bridge:
            bridge.session.operation_timeout = 180
            bridge.session.cleanup_timeout = 60
            if not args.resume:
                ports = await bridge.call('amiga_list_ports', {})
                assert 'TermicJob.' not in ports, 'An agent worker remains active'
                # Keep the user's existing Shells open; this fixture owns only
                # the additional ports it creates in its isolated drawers.
                (out/'console-ports.json').write_text(json.dumps(console_ports(ports)))
                await bridge.shell('MakeDir '+stage)
                for name, path in files.items():
                    print('Staging '+name, flush=True)
                    result = await bridge.session.call_tool('amiga_push_file', {'local_path': str(path.resolve()), 'amiga_path': stage+'/'+name})
                    assert not result.isError, text(result)
                    await bridge.verify_file(name, path.read_bytes())
                launch = out/'launch'
                launch.write_text('Stack 262144\n'+stage+'/CliWindowCheck '+stage+'/TermicCLI '+stage+(' compile' if native_build else '')+'\n')
                await bridge.call('amiga_push_file', {'local_path': str(launch), 'amiga_path': stage+'/launch'})
                await bridge.shell('\n'.join('Protect '+stage+'/'+name+' +e' for name in files))
                print(await bridge.call('amiga_launch', {'command': 'Execute '+stage+'/launch'}), flush=True)
            until = time.monotonic()+600
            while time.monotonic()<until:
                values = await bridge.read_many('window.ready', 'window.result')
                if values['window.result']:
                    assert values['window.result'].strip() == 'PASS line=0 closed=1', values['window.result']
                    break
                if values['window.ready']:
                    title = 'Termic: interactive CLI test'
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
                    frame = out/'cli.ppm'
                    await retrieve(bridge, stage, match[1], frame, args.pi_ssh_config)
                    subprocess.run(['sips', '-s', 'format', 'png', str(frame), '--out', str(out/'cli.png')], check=True, capture_output=True)
                    await bridge.write('window.close', 'close')
                    break
                await asyncio.sleep(1)
            else:
                bridge.session.uncertain = True
                raise TimeoutError('CLI window fixture did not become ready; inspect before retrying')
            for _ in range(30):
                result = await bridge.read('window.result')
                if result:
                    assert result.strip() == 'PASS line=0 closed=1', result
                    ports = await bridge.call('amiga_list_ports', {})
                    assert console_ports(ports) == json.loads((out/'console-ports.json').read_text()), 'Console port set changed after fixture shutdown'
                    timing = await bridge.read('menu-timing.txt')
                    assert timing and 'new memory=' in timing, 'Menu timing report missing'
                    (out/'menu-timing.txt').write_text(timing)
                    load = await bridge.read('load-timing.txt')
                    assert load and load.startswith('32 progress updates'), 'Missing mixed load result'
                    if native_build:
                        assert 'native build=1' in load, 'Missing native compile/run result'
                    (out/'load-timing.txt').write_text(load)
                    cache = await bridge.read('view-cache.txt')
                    assert cache and cache.startswith('PASS RAM cache'), 'Cache/patch checks missing'
                    (out/'view-cache.txt').write_text(cache)
                    run.passed = {'input_cursors': True, 'mixed_load': True, 'native_build': native_build, 'workspace_sessions': True, 'field_input': True, 'keyboard_input': True,
                                  'resize': True, 'stop': True, 'pi_python': True, 'shutdown': True,
                                  'scrollback': True, 'selection': True, 'bounded_polling': True,
                                  'menu_guard': True, 'incremental_console': True,
                                  'ram_log_cache': True, 'catalog_cache': True, 'cache_cleanup': True,
                                  'screenshot': (out/'cli.png').exists(), 'stage': stage}
                    print(result.strip(), flush=True)
                    return
                await asyncio.sleep(1)
            bridge.session.uncertain = True
            raise TimeoutError('Console shutdown did not finish')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('worker', 'fixture', 'probe', 'output', 'pi-ssh-config'):
        parser.add_argument('--'+name, type=Path, required=True)
    parser.add_argument('--server', default=DEFAULT_BRIDGE)
    parser.add_argument('--reservation-file', type=Path)
    parser.add_argument('--native-build', action='store_true', help='Compile and run a disposable C program with the SD032G Termic SDK')
    parser.add_argument('--resume', action='store_true')
    asyncio.run(main(parser.parse_args()))
