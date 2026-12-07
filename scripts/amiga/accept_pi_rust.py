#!/usr/bin/env python3
"""Real Amiga -> A314 -> Cargo acceptance in a new synthetic task.

Requires the installed Rust-capable Pi worker and toolchain. Preserves open
Termic windows and user projects. A failure retains evidence and ownership
until the native worker is confirmed idle; never replay an uncertain run.
"""
import argparse
import asyncio
import json
import re
from pathlib import Path
import time
from bridge_client import AcceptanceRun, DEFAULT_BRIDGE
from codex_relay import Bridge

MANIFEST = '[package]\nname="termic_fixture"\nversion="0.1.0"\nedition="2021"\n'
SOURCE = '''fn main() { println!("RUST_A314_OK"); }
#[cfg(test)] mod tests { #[test] fn addition() { assert_eq!(2 + 2, 4); } }
'''
WAIT = '''fn main() {
 println!("RUST_A314_WAITING");
 loop { std::thread::sleep(std::time::Duration::from_secs(1)); }
}
'''


async def main(args):
    out = args.output.resolve(); out.mkdir(parents=True, exist_ok=True)
    if (out/'stage.json').exists():
        raise ValueError('Use a new evidence directory. Inspect an interrupted job before retrying.')
    stage = 'SD032G:Termic-Amiga/Program/Acceptance/rust-' + str(int(time.time()))
    (out/'stage.json').write_text(json.dumps({'stage': stage}))
    async with AcceptanceRun(out, DEFAULT_BRIDGE) as run:
        async with Bridge(DEFAULT_BRIDGE, stage, reservation_path=run.path) as b:
            b.session.operation_timeout = 180
            ports = await b.call('amiga_list_ports', {})
            assert not any(p in ports for p in ('TermicJob.', 'TermicCLI.', 'TermicHostSlot.'))
            await b.shell('MakeDir '+stage+'\nMakeDir '+stage+'/src')
            await b.call('amiga_push_file', {'local_path': str(args.worker.resolve()), 'amiga_path': stage+'/TermicAgent'})
            await b.verify_file('TermicAgent', args.worker.read_bytes())
            await b.call('amiga_push_file', {'local_path': str(args.stopper.resolve()), 'amiga_path': stage+'/StopJob'})
            await b.verify_file('StopJob', args.stopper.read_bytes())
            await b.shell('Protect '+stage+'/TermicAgent +e\nProtect '+stage+'/StopJob +e')
            queue = Bridge(DEFAULT_BRIDGE, 'PI0:Termic/jobs'); queue.session=b.session
            async def put(name, text):
                local = out/name.replace('/', '-')
                local.write_text(text)
                await b.call('amiga_push_file', {'local_path': str(local), 'amiga_path': stage+'/'+name})
            await put('Cargo.toml', MANIFEST); await put('src/main.rs', SOURCE)
            async def exercise(label, action, expected, code=0, stop=False):
                await b.shell('If EXISTS '+stage+'/.result\n Delete '+stage+'/.result\nEndIf')
                await b.shell('Stack 262144\nRun >NIL: <NIL: '+stage+'/TermicAgent '+action+' --project '+stage+' >'+stage+'/job.log')
                end, cancelled = time.monotonic()+1900, False
                while time.monotonic()<end:
                    receipt = await b.read('.result')
                    if receipt is not None:
                        log = await b.read('job.log') or ''
                        (out/(label+'.log')).write_text(log)
                        assert int(receipt)==code and expected in log, (label, receipt, log)
                        if stop: assert cancelled, 'Process ended before Stop could be tested'
                        print(label+': PASS', flush=True)
                        return
                    if stop and not cancelled:
                        # Heartbeats change every two seconds; checksum a stable copy.
                        await b.shell('Copy PI0:Termic/jobs/ready.json '+stage+'/pi-ready.json QUIET')
                        ready=json.loads(await b.read('pi-ready.json') or '{}')
                        identity=ready.get('job') or ''
                        if re.fullmatch(r'[0-9a-f]{8}-[0-9a-f]{8}-[0-9a-f]{4}', identity):
                            request=json.loads(await queue.read(identity+'.req') or '{}')
                            progress=json.loads(await queue.read(identity+'.prog') or '{}')
                            if request.get('workspace', '').casefold()==stage.casefold() and 'RUST_A314_WAITING' in progress.get('text', ''):
                                await b.shell(stage+'/StopJob '+stage); cancelled=True
                    await asyncio.sleep(2)
                b.session.uncertain=True
                raise TimeoutError('Native Rust job did not complete. Preserve the task and inspect the Pi.')
            await put('.pi-request', '{"action":"rust","options":{"operation":"status"}}')
            await exercise('toolchain', '--pi-job', 'arm-unknown-linux-gnueabihf')
            await exercise('build', '--build', 'Pi Rust build completed')
            await put('.pi-request', '{"action":"rust","options":{"operation":"test"}}')
            await exercise('test', '--pi-job', '1 passed')
            await exercise('run', '--run', 'RUST_A314_OK')
            await put('src/main.rs', 'fn main() { invalid Rust syntax; }\n')
            await exercise('compile-error', '--build', 'error', code=20)
            await put('src/main.rs', WAIT)
            await exercise('stop', '--run', 'Stopped on the Pi', code=20, stop=True)
            await put('src/main.rs', SOURCE)
            await exercise('after-stop', '--run', 'RUST_A314_OK')
            ports=await b.call('amiga_list_ports', {})
            assert 'TermicJob.' not in ports
            run.passed={'stage':stage, 'build':True, 'test':True, 'run':True,
                        'compile_failure':True, 'stop':True, 'recovery':True}


if __name__ == '__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--worker', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--stopper', type=Path, required=True)
    asyncio.run(main(parser.parse_args()))
