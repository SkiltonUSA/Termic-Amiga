"""Verify the installed Terminal icon through Workbench's WBLoad launcher.

Leaves the Pi console open for the user. Does not inject mouse presses or
type into password prompts. Inspect the captured image for the Linux prompt.
"""
import argparse
import asyncio
from pathlib import Path

from bridge_client import AcceptanceRun, DEFAULT_BRIDGE, capture_png
from codex_relay import Bridge

TITLE = 'Terminal - Pi Linux'


async def main(args):
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    async with AcceptanceRun(output, DEFAULT_BRIDGE,
                             resume=(output / 'bridge-recovery.json').exists()) as run:
        async with Bridge(DEFAULT_BRIDGE, args.drawer, reservation_path=run.path) as bridge:
            before = await bridge.call('amiga_list_screen_windows', {})
            count = before.count(TITLE)
            if args.inspect_open:
                if count != 1:
                    raise RuntimeError('Expected exactly one already-open Pi console')
            else:
                if count:
                    raise RuntimeError('Close the existing Pi console or use --inspect-open')
                await bridge.shell('Run >NIL: WBLoad ' + bridge.root + '/Terminal')
                for _ in range(40):
                    windows = await bridge.call('amiga_list_screen_windows', {})
                    if windows.count(TITLE) == 1:
                        break
                    await asyncio.sleep(.5)
                else:
                    raise RuntimeError('Workbench did not open the Terminal console')
            await capture_png(bridge.session, output / 'terminal.png', TITLE)
            run.passed = {'console_window': TITLE, 'mode': 'inspect' if args.inspect_open else 'WBLoad',
                          'visual_prompt_review_required': True}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--drawer', default='SD032G:Termic-Amiga/Program/Tools/Pi')
    parser.add_argument('--inspect-open', action='store_true')
    parser.add_argument('--output', required=True, type=Path)
    asyncio.run(main(parser.parse_args()))
