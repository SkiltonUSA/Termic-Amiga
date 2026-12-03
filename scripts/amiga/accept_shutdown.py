#!/usr/bin/env python3
"""Opt-in native GUI shutdown regression on the reserved Amiga gateway.

Requires VBCC-built TermicNative, ChromeProbe, BreakWorkspace, BreakDefault,
and BreakHandled in --binaries. Production must be idle. Settings stay on the
Amiga; only synthetic fixtures are transferred. On an uncertain outcome keep
the reservation and installation intact. Inspect the target, then --restore
with the same output directory; this never replays a failed GUI launch.
"""
import argparse
import asyncio
import hashlib
import json
import re
import time
import zlib
from pathlib import Path

from bridge_client import AcceptanceRun, add_bridge_arguments
from codex_relay import Bridge, decode_checksum

ROOT = Path(__file__).resolve().parents[2]


async def main(args):
    out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=True)
    journal = out / 'shutdown.json'
    if journal.exists() and not args.restore:
        raise ValueError('Use a new output directory, or --restore after inspecting the target')
    if args.restore:
        record = json.loads(journal.read_text())
        if record['production'] != args.production:
            raise ValueError('Recovery must use the original production drawer')
    else:
        binaries = {}
        for name in ('TermicNative', 'ChromeProbe', 'BreakWorkspace', 'BreakDefault', 'BreakHandled'):
            data = (args.binaries / name).read_bytes()
            if data[:4] != b'\0\0\3\xf3':
                raise ValueError('Not an Amiga Hunk executable: ' + name)
            binaries[name] = {'size': len(data), 'sha256': hashlib.sha256(data).hexdigest()}
        record = {'production': args.production, 'fixture': args.production + '/Acceptance/shutdown-' + str(time.time_ns()),
                  'phase': 'new', 'cycles': [], 'binaries': binaries}
    fixture = record['fixture']
    program = fixture + '/Program'

    def save():
        pending = journal.with_suffix('.tmp')
        pending.write_text(json.dumps(record, indent=2))
        pending.replace(journal)

    save()
    async with AcceptanceRun(out, args.server, args.reservation_file, resume=args.restore) as run:
        async with Bridge(args.server, fixture, reservation_path=run.path) as b:
            async def shell(script):
                return await b.shell('Stack 262144\n' + script)

            async def push(local, remote):
                data = local.read_bytes()
                await b.call('amiga_push_file', {'local_path': str(local.resolve()), 'amiga_path': remote})
                assert decode_checksum(await b.call('amiga_checksum', {'path': remote}), remote) == (zlib.crc32(data), len(data))

            async def write(name, text):
                local = out / name
                local.write_text(text)
                await push(local, fixture + '/' + name)

            async def state(front=False):
                text = await shell(program + '/ChromeProbe ' + ('front' if front else 'query'))
                values = dict(re.findall(r'(\w+)=([0-9a-f]+)', text))
                assert 'address' in values, text
                return {k: int(v, 16 if k == 'address' else 10) for k, v in values.items()}

            async def healthy():
                windows = await b.call('amiga_list_screen_windows', {})
                assert 'Software Failure' not in windows, windows
                assert 'TermicJob.' not in await b.call('amiga_list_ports', {}), 'Worker active'
                return windows

            async def closed():
                for _ in range(45):
                    p = await state()
                    if not p['address'] and not p['control']:
                        await healthy()
                        return
                    await asyncio.sleep(1)
                raise RuntimeError('GUI did not finish closing; inspect the target before restoration')

            async def opened():
                for _ in range(45):
                    await healthy()
                    p = await state()
                    if p['address'] and p['control']:
                        return p
                    await asyncio.sleep(1)
                raise RuntimeError('GUI did not open')

            async def normal_close():
                await state(front=True)
                for _ in range(5):
                    p = await state()
                    assert p['address'] and p['front'], p
                    x = p['x'] + (8 if p['border'] else p['width'] - 26)
                    y = p['y'] + (p['border'] // 2 if p['border'] else 57)
                    if abs(p['mx'] - x) <= 1 and abs(p['my'] - y) <= 1:
                        break
                    await b.call('amiga_input_mouse_move', {'dx': x - p['mx'], 'dy': y - p['my']})
                else:
                    raise RuntimeError('Could not position pointer on native close gadget')
                try:
                    await b.call('amiga_input_click', {'button': 'left', 'direction': 'down'})
                finally:
                    await b.call('amiga_input_click', {'button': 'left', 'direction': 'up'})
                await closed()

            async def key(code, modifiers=()):
                await state(front=True)
                try:
                    for modifier in modifiers:
                        await b.call('amiga_input_key', {'rawkey': modifier, 'direction': 'down'})
                    await b.call('amiga_input_key', {'rawkey': code, 'direction': 'down'})
                finally:
                    await b.call('amiga_input_key', {'rawkey': code, 'direction': 'up'})
                    for modifier in reversed(modifiers):
                        await b.call('amiga_input_key', {'rawkey': modifier, 'direction': 'up'})

            async def dirty_editor():
                await opened()
                await asyncio.sleep(2)
                await key('51')  # F2: select and focus source editor.
                await key('20', ('67',))  # Right Amiga A: select all.
                for code in ('17', '36', '14', '40', '32', '29', '44'):  # int x;\n
                    await key(code)

            async def launch(name, command):
                await write(name + '.script', 'FailAt 21\nStack 262144\n' + command + ' >' + fixture + '/' + name + '.log\nEcho $RC >' + fixture + '/' + name + '.rc\n')
                await shell('Run >NIL: <NIL: Execute ' + fixture + '/' + name + '.script')

            async def receipt(name):
                for attempt in range(60):
                    if attempt % 5 == 0:
                        await healthy()
                    value = await b.read(name + '.rc')
                    if value is not None:
                        assert value.strip() == '0', name + ' returned ' + value
                        return
                    await asyncio.sleep(1)
                raise RuntimeError('No completion receipt for ' + name + '; do not replay')

            async def restore():
                await healthy()
                await closed()
                if record.get('env_isolated'):
                    await shell('If EXISTS ENV:Termic\n Delete ENV:Termic ALL\nEndIf')
                    if record.get('env_saved'):
                        await shell('Copy ' + fixture + '/EnvBackup ENV:Termic ALL')
                    record['env_isolated'] = False
                    save()
                await shell('Assign Termic: ' + args.production)
                if record.get('production_open'):
                    await shell('Run >NIL: <NIL: ' + args.production + '/TermicNative')
                    await opened()
                record['phase'] = 'restored'
                save()

            if args.restore:
                if record['phase'] == 'restored':
                    await healthy()
                    print('Production was already restored; no launch replayed', flush=True)
                    return
                await restore()
                print('Production restored; failed tests were not replayed', flush=True)
                return

            await healthy()
            relay = Bridge('', args.production + '/Relay')
            relay.session = b.session
            assert await relay.read('request.json') is None, 'Relay request pending'
            await shell('MakeDir ' + fixture + '\nMakeDir ' + program + '\nMakeDir ' + program + '/Config\nMakeDir ' + fixture + '/Projects\nMakeDir ' + fixture + '/Projects/Starter')
            for name in ('TermicNative', 'ChromeProbe', 'BreakWorkspace', 'BreakDefault', 'BreakHandled'):
                await push(args.binaries / name, program + '/' + name)
                await shell('Protect ' + program + '/' + name + ' +e')
            for path in (ROOT / 'amiga/native/Project').iterdir():
                if path.is_file():
                    await push(path, fixture + '/Projects/Starter/' + path.name)
            # Run both read and write controls without any live GUI resources.
            await write('input', 'X')
            record['stdio'] = {}
            for mode in ('read', 'write'):
                for name, expected in (('BreakDefault', 20), ('BreakHandled', 0)):
                    path = fixture + ('/input' if mode == 'read' else '/' + name + '.output')
                    text = await b.call('amiga_run_script', {'script': 'FailAt 21\nStack 262144\n' + program + '/' + name + ' ' + mode + ' ' + path + '\nEcho RESULT=$RC', 'timeout': 10})
                    assert 'RESULT ' + str(expected) in text, text
                    record['stdio'][mode + '-' + name] = expected
                    print(mode, name, expected, flush=True)
            record['production_open'] = bool((await state())['address'])
            save()
            if record['production_open']:
                await normal_close()
            record['env_saved'] = 'ENV_PRESENT' in await shell('If EXISTS ENV:Termic\n Copy ENV:Termic ' + fixture + '/EnvBackup ALL\n Echo ENV_PRESENT\nEndIf')
            record['env_isolated'] = True
            record['phase'] = 'testing'
            save()
            try:
                await shell('If EXISTS ENV:Termic\n Delete ENV:Termic ALL\nEndIf\nAssign Termic: ' + program)
                for iteration in range(args.repeats):
                    for mode in args.modes:
                        name = mode + '-' + str(iteration)
                        if mode == 'save':
                            await push(ROOT / 'amiga/native/Project/main.c', fixture + '/Projects/Starter/main.c')
                        await shell('If EXISTS ' + program + '/Config/last-workspace\n Delete ' + program + '/Config/last-workspace\nEndIf')
                        record['pending'] = name
                        save()
                        if mode in ('startup', 'window', 'burst'):
                            await launch(name + '-trigger', program + '/BreakWorkspace ' + mode)
                        await launch(name, program + '/TermicNative')
                        if mode == 'normal':
                            await opened()
                            await asyncio.sleep(2)
                            await normal_close()
                        else:
                            if mode == 'save':
                                await dirty_editor()
                                baseline = (ROOT / 'amiga/native/Project/main.c').read_bytes()
                                remote = fixture + '/Projects/Starter/main.c'
                                assert decode_checksum(await b.call('amiga_checksum', {'path': remote}), remote) == (zlib.crc32(baseline), len(baseline)), 'Editor saved before shutdown was requested'
                                await launch(name + '-trigger', program + '/BreakWorkspace burst')
                            await receipt(name + '-trigger')
                        await receipt(name)
                        await closed()
                        if mode == 'save':
                            remote = fixture + '/Projects/Starter/main.c'
                            local = out / (name + '.c')
                            await b.call('amiga_pull_file', {'amiga_path': remote, 'local_path': str(local)})
                            assert local.read_bytes() == b'int x;\n', 'Shutdown did not save the edited source'
                            assert decode_checksum(await b.call('amiga_checksum', {'path': remote}), remote) == (zlib.crc32(local.read_bytes()), local.stat().st_size)
                        record.pop('pending')
                        record['cycles'].append(name)
                        save()
                        print('PASS', name, flush=True)
                await restore()
            except BaseException:
                # A live or uncertain GUI may still own MUI objects/files.
                # Never redirect its assign, delete ENV, or replay its launch.
                b.session.uncertain = True
                raise
            run.passed = {'stdio': record['stdio'], 'cycles': record['cycles'],
                          'binaries': record['binaries'], 'production_restored': True}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--binaries', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--production', default='SD032G:Termic-Amiga/Program')
    parser.add_argument('--repeats', type=int, choices=range(1, 11), default=3)
    parser.add_argument('--modes', nargs='+', choices=('normal', 'startup', 'window', 'burst', 'save'),
                        default=('normal', 'startup', 'window', 'burst', 'save'))
    parser.add_argument('--restore', action='store_true')
    add_bridge_arguments(parser)
    asyncio.run(main(parser.parse_args()))
