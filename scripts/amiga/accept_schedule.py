#!/usr/bin/env python3
# Studio313, Dominic Skilton - 2026-12-08
# - Verify native scheduling and Pi review with isolated test data.
# - Preserve recovery evidence instead of replaying uncertain work.
# Licence: AGPL-3.0-or-later; see LICENSE.
"""Native schedule acceptance: isolated sources/preferences, real builds and Tiny message."""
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
from accept_cli_window import console_ports
from pi_capture import retrieve


async def write_launch(bridge, stage, executable="ScheduleCheck"):
    # Bridge.write publishes JSON mailboxes. Execute needs real line breaks.
    raw = ('Stack 262144\n' + stage + '/' + executable + ' ' + stage + '\n').encode('ascii')
    await bridge.call('amiga_write_file', {'path': stage + '/launch', 'offset': 0, 'hex_data': raw.hex()})
    await bridge.verify_file('launch', raw)


async def check_schedule_client(b, stage, out):
    # Use a private port and a future fixture time. Never repeat an ambiguous
    # write when resuming a hardware test.
    if (out / 'client-pass').exists():
        return
    marker = out / 'client-attempt'
    if not marker.exists():
        await submit_client(b, stage, marker)
    for _ in range(100):
        if 'client.done' in await b.entries():
            break
        await asyncio.sleep(.5)
    else:
        raise TimeoutError('Check existing client run. Never resubmit on resume.')
    await check_client_receipts(b,out)


async def submit_client(b, stage, marker):
    def request(tool, **fields):
        return dict(jsonrpc='2.0', id=1, method='tools/call',
                    params=dict(name=tool, arguments=dict(project='Workspace', **fields)))

    await b.write('create.json', request('schedule_create', name='Client build',
                  due_local='2090-01-02 09:15', action='build', repeat='daily'))
    await b.write('pause.json', request('schedule_pause', id='3'))
    await b.write('draft.json', dict(project='Workspace', name='CLI build',
                  due_local='2090-01-02 09:16', action='build'))
    client = stage + '/ScheduleClient'
    commands = ['--request create.json --reply created.json',
                '>enabled.json --schedule enable Workspace 3',
                '>active.json --schedules Workspace 3',
                '--request pause.json --reply paused.json',
                '>state.json --schedules Workspace 3',
                '>drafted.json --schedule create draft.json']
    # Keep the bridge responsive on slow systems. Save receipts, then poll
    # only the completion marker. Resume can never rerun the create calls.
    script = ('FailAt 21\nStack 262144\nCD ' + stage + '\n' + '\n'.join(
        client + ' ' + cmd for cmd in commands) + '\nEcho >client.done finished\n')
    raw = script.encode('ascii')
    await b.call('amiga_write_file', {'path': stage+'/client.run','offset':0,'hex_data':raw.hex()})
    await b.verify_file('client.run',raw)
    marker.touch(exist_ok=False)
    await b.call('amiga_launch', {'command': 'Execute ' + stage + '/client.run'})


async def check_client_receipts(b,out):
    answers = await b.read_many('created.json','enabled.json','active.json',
                                'paused.json','state.json','drafted.json')
    (out / 'client-replies.json').write_text(json.dumps(answers, indent=2))
    for key in ('created.json','paused.json'):
        reply = json.loads(answers[key])['result']
        assert not reply['isError'], reply
        assert json.loads(reply['content'][0]['text']) == dict(id='3', status='paused')
    assert json.loads(answers['enabled.json']) == dict(id='3',status='enabled')
    active = json.loads(answers['active.json'])[0]
    assert active['enabled'] is True
    state = json.loads(answers['state.json'])[0]
    # This Amiga timestamp exceeds signed LONG. Both native reads must round-trip.
    assert active['due_local'] == state['due_local'] == '2090-01-02 09:15'
    assert not state['enabled'] and state['runs'] == 0 and state['repeat'] == 'daily'
    assert json.loads(answers['drafted.json']) == dict(id='4',status='paused')
    (out / 'client-pass').touch()


async def main(args):
    out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=True)
    kind = getattr(args, 'kind', 'schedule')
    executable = 'ScheduleCheck' if kind == 'schedule' else 'GitReviewCheck'
    files = {executable: args.fixture, 'ChromeProbe': args.probe}
    if getattr(args, 'client', None):
        assert kind == 'schedule' and args.client.name == 'ScheduleClient'
        files['ScheduleClient'] = args.client
    hashes = {name: hashlib.sha256(path.read_bytes()).hexdigest() for name, path in files.items()}
    manifest = out / 'fixture.json'
    if args.resume:
        saved = json.loads(manifest.read_text())
        assert saved['sha256'] == hashes, 'Resume with the original binaries'
        stage = saved['stage']
    else:
        assert not manifest.exists(), 'Choose a new output directory or --resume'
        stage = 'SD032G:Termic-Amiga/Program/Acceptance/sched-' + str(int(time.time()))
        manifest.write_text(json.dumps({'stage': stage, 'sha256': hashes}, indent=2))
    async with AcceptanceRun(out, args.server, resume=args.resume) as run:
        async with Bridge(args.server, stage, reservation_path=run.path) as b:
            b.session.operation_timeout = 180
            b.session.cleanup_timeout = 180
            if not (out / 'launch-attempt').exists():
                state = await b.session.control('amiga_bridge_status', {})
                assert state['enabled'] and not state['active'] and not state['queued'], state
                ports = await b.call('amiga_list_ports', {})
                assert 'TermicJob.' not in ports, 'An existing worker is active'
                baseline = out / 'console-ports.json'
                if not baseline.exists():
                    baseline.write_text(json.dumps(console_ports(ports)))
                b.root, name = stage.rsplit('/', 1)
                present = name.casefold() in await b.entries()
                b.root = stage
                if not present:
                    await b.shell('MakeDir ' + stage)
                entries = await b.entries()
                for name, local in files.items():
                    if name.casefold() in entries:
                        await b.verify_file(name, local.read_bytes())
                    else:
                        print('Staging ' + name, flush=True)
                        r = await b.session.call_tool('amiga_push_file', {'local_path': str(local.resolve()), 'amiga_path': stage + '/' + name})
                        assert not r.isError, text(r)
                        await b.verify_file(name, local.read_bytes())
                await write_launch(b, stage, executable)
                await b.shell('\n'.join('Protect ' + stage + '/' + name + ' +e' for name in files))
                (out / 'launch-attempt').write_text('Submitted once; resume polls this run, never relaunches.\n')
                print(await b.call('amiga_launch', {'command': 'Execute ' + stage + '/launch'}), flush=True)
            progress = None
            deadline = time.monotonic() + 900
            while time.monotonic() < deadline:
                values = await b.read_many('window.ready', 'window.result', 'progress.txt', 'window.close')
                if values['progress.txt'] != progress:
                    progress = values['progress.txt']
                    print('Fixture: ' + str(progress), flush=True)
                if values['window.result']:
                    (out / 'window.result').write_text(values['window.result'])
                    assert values['window.result'].strip() == 'PASS line=0 closed=1', values['window.result']
                    ports = await b.call('amiga_list_ports', {})
                    assert 'TermicJob.' not in ports
                    assert console_ports(ports) == json.loads((out / 'console-ports.json').read_text())
                    assert (out / (kind + '.png')).exists(), 'UI evidence missing'
                    run.passed = {'stage': stage, 'kind': kind, 'native_assertions': True,
                                  'compact': True, 'screenshot': True}
                    print(values['window.result'].strip(), flush=True)
                    return
                if values['window.ready']:
                    if 'ScheduleClient' in files:
                        await check_schedule_client(b, stage, out)
                    if not (out / (kind + '.png')).exists():
                        title = 'Termic: Scheduled work' if kind == 'schedule' else 'Termic: Git review'
                        await b.shell(stage + '/ChromeProbe front "' + title + '"')
                        capture = await b.session.call_tool('amiga_screenshot', {'window': title})
                        raw = text(capture)
                        found = re.search(r'Screenshot saved: (.+) \((\d+)x(\d+), (RLE|truecolor), (\d+) rows received\)', raw)
                        assert not capture.isError and found and found[3] == found[5], raw
                        frame = out / (kind + '.ppm')
                        await retrieve(b, stage, found[1], frame, args.pi_ssh_config)
                        subprocess.run(['sips', '-s', 'format', 'png', str(frame), '--out', str(out / (kind + '.png'))], check=True, capture_output=True)
                    if values['window.close'] is None:
                        await b.write('window.close', 'close')
                await asyncio.sleep(1)
            b.session.uncertain = True
            raise TimeoutError('Inspect the existing schedule fixture before resuming; no launch is replayed')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('fixture', 'probe', 'output', 'pi-ssh-config'):
        parser.add_argument('--' + name, type=Path, required=True)
    parser.add_argument('--client', type=Path, help='ScheduleClient built from tests/test_schedule_client.c')
    parser.add_argument('--kind', choices=('schedule', 'git-review'), default='schedule')
    parser.add_argument('--server', default=DEFAULT_BRIDGE)
    parser.add_argument('--resume', action='store_true')
    asyncio.run(main(parser.parse_args()))
