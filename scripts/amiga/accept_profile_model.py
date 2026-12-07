#!/usr/bin/env python3
"""Verify task-local model selection with native file I/O in an isolated drawer."""
import argparse
import asyncio
import hashlib
import json
from pathlib import Path
import time
import uuid
from bridge_client import AcceptanceRun, DEFAULT_BRIDGE
from codex_relay import Bridge

async def main(args):
    out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=True)
    if (out/'fixture.json').exists():
        raise ValueError('Use a fresh evidence directory')
    stage = 'SD032G:Termic-Amiga/Program/Acceptance/model-' + uuid.uuid4().hex[:16]
    binary = args.fixture.resolve()
    (out/'fixture.json').write_text(json.dumps({'stage': stage, 'sha256': hashlib.sha256(binary.read_bytes()).hexdigest()}))
    async with AcceptanceRun(out, DEFAULT_BRIDGE) as run:
        async with Bridge(DEFAULT_BRIDGE, stage, reservation_path=run.path) as bridge:
            bridge.session.operation_timeout = 180
            await bridge.shell('MakeDir '+stage)
            await bridge.call('amiga_push_file', {'local_path': str(binary), 'amiga_path': stage+'/ProfileModelCheck'})
            await bridge.verify_file('ProfileModelCheck', binary.read_bytes())
            launch = out/'launch'
            launch.write_text('Stack 262144\n'+stage+'/ProfileModelCheck '+stage+'\n')
            await bridge.call('amiga_push_file', {'local_path': str(launch), 'amiga_path': stage+'/launch'})
            await bridge.shell('Protect '+stage+'/ProfileModelCheck +e')
            await bridge.call('amiga_launch', {'command': 'Execute '+stage+'/launch'})
            until = time.monotonic()+60
            while time.monotonic()<until:
                result = await bridge.read('profile.result')
                if result:
                    assert result.strip() == 'PASS line=0', result
                    run.passed = {'native_default': True, 'model_override': True, 'profile_isolation': True,
                                  'invalid_refusal': True, 'proxy_model': True, 'stage': stage}
                    print(result.strip(), flush=True)
                    return
                await asyncio.sleep(1)
            bridge.session.uncertain = True
            raise TimeoutError('Inspect model fixture before another run')

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--fixture', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    asyncio.run(main(parser.parse_args()))
