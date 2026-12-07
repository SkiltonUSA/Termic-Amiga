"""Native MUI Git/Pi window acceptance using the isolated scaling fixture.

Compile tests/test_responsive_window.c against the GUI dependencies. The
production application stays open. No mouse injection or user project writes.
"""
import argparse
import asyncio
import json
from pathlib import Path
import time
import re
import subprocess

from bridge_client import AcceptanceRun, DEFAULT_BRIDGE, capture_png, text
from codex_relay import Bridge
from pi_capture import retrieve


async def main(args):
    output = args.output.resolve(); output.mkdir(parents=True, exist_ok=True)
    stage = 'SD032G:Termic-Amiga/Program/Acceptance/pi-ui-' + str(int(time.time()))
    (output / 'stage.json').write_text(json.dumps({'stage': stage}))
    async with AcceptanceRun(output, DEFAULT_BRIDGE,
                             resume=(output / 'bridge-recovery.json').exists()) as run:
        async with Bridge(DEFAULT_BRIDGE, stage, reservation_path=run.path) as bridge:
            bridge.session.operation_timeout=180
            await bridge.shell('MakeDir ' + stage)
            await bridge.call('amiga_push_file', {'local_path': str(args.binary.resolve()),
                                                 'amiga_path': stage + '/ScalingCheck'})
            await bridge.verify_file('ScalingCheck', args.binary.read_bytes())
            async def wait(name, predicate, seconds=180):
                deadline = time.monotonic() + seconds
                while time.monotonic() < deadline:
                    values = await bridge.read_many(name, 'result.txt')
                    if (values['result.txt'] or '').startswith('SCALING_FAIL'):
                        raise RuntimeError(values['result.txt'])
                    if values[name] and predicate(values[name]):
                        return values[name]
                    await asyncio.sleep(.5)
                raise TimeoutError('MUI fixture did not publish ' + name)
            launched = False
            try:
                await bridge.shell('Stack 262144\nRun >NIL: <NIL: ' + stage + '/ScalingCheck ' + stage)
                launched = True
                await wait('ready.txt', lambda value: value == 'MATRIX_PASS')
                print('Native workspace layout matrix passed', flush=True)
                states = []
                for panel, title, width, height in (
                    ('git', 'Termic: Git branches and worktrees', 780, 480),
                    ('git', 'Termic: Git branches and worktrees', 340, 280),
                    ('pi', 'Termic: Pi / A314 jobs', 680, 400),
                    ('pi', 'Termic: Pi / A314 jobs', 340, 280),
                ):
                    frame = dict(panel=panel, width=width, height=height, view=1)
                    await bridge.write('control.json', frame)
                    raw = await wait('state.json', lambda value: all(json.loads(value).get(k) == v for k, v in frame.items()))
                    state = json.loads(raw)
                    assert state['preserved']
                    target=output / ('%s-%dx%d.png' % (panel,width,height))
                    if args.pi_ssh_config:
                        capture=await bridge.session.call_tool('amiga_screenshot',{'window':title})
                        raw=text(capture)
                        match=re.search(r'Screenshot saved: (.+) \((\d+)x(\d+), (RLE|truecolor), (\d+) rows received\)',raw)
                        assert not capture.isError and match and match[3]==match[5],raw
                        frame=target.with_suffix('.ppm')
                        await retrieve(bridge,stage,match[1],frame,args.pi_ssh_config)
                        subprocess.run(['sips','-s','format','png',str(frame),'--out',str(target)],check=True,capture_output=True)
                    else:
                        await capture_png(bridge.session,target,title)
                    states.append(state)
                    print('Verified %s %dx%d' % (panel, width, height), flush=True)
                run.passed = {'fixture': stage, 'matrix': True, 'states': states}
            finally:
                if launched and not bridge.session.uncertain and not await bridge.read('result.txt'):
                    await bridge.write('control.json', {'panel': 'close'})
                    await wait('result.txt', lambda value: value.startswith('SCALING_PASS'), 30)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--binary', required=True, type=Path)
    parser.add_argument('--output', required=True, type=Path)
    parser.add_argument('--pi-ssh-config',type=Path)
    asyncio.run(main(parser.parse_args()))
