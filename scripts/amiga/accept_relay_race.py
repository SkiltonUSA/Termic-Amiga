"""Two real native relay workers and first-success scheduler cancellation.

Deterministic host replies exercise transport/dispatch without billing a model.
All tasks, profile settings, queues and the temporary assign are fixture-owned.
"""
import argparse
import asyncio
import json
from pathlib import Path
import time
from bridge_client import AcceptanceRun, DEFAULT_BRIDGE
from codex_relay import Bridge, Mailbox
from relay_dispatch import Dispatcher, requests, advertise
from accept_agent_images import profiles


async def main(args):
    out = args.output.resolve(); out.mkdir(parents=True, exist_ok=True)
    stage = 'SD032G:Termic-Amiga/Program/Acceptance/race-' + str(int(time.time()))
    if args.reuse:
        stage=json.loads((args.reuse/'stage.json').read_text())['stage']
        if not stage.startswith('SD032G:Termic-Amiga/Program/Acceptance/race-'):raise ValueError('Not a race fixture')
    (out/'stage.json').write_text(json.dumps({'stage': stage}))
    async with AcceptanceRun(out, DEFAULT_BRIDGE) as run:
        async with Bridge(DEFAULT_BRIDGE, stage, reservation_path=run.path) as b:
            b.session.operation_timeout = 180
            ports = await b.call('amiga_list_ports', {})
            assert not any(p in ports for p in ('TermicJob.', 'TermicHostSlot.', 'TermicCodexRelay'))
            existing = await b.shell('Assign')
            assert 'TPTestRelay' not in existing, 'An earlier race fixture needs recovery'
            if not args.reuse:await b.shell('MakeDir '+stage)
            async def put(name, data):
                local = out/name.replace('/', '_')
                local.write_bytes(data.encode() if isinstance(data, str) else data)
                await b.call('amiga_push_file', {'local_path': str(local), 'amiga_path': stage+'/'+name})
            for drawer in (() if args.reuse else ('Relay', 'Config', 'Demo', 'Demo/Tasks', 'Demo/Tasks/first', 'Demo/Tasks/second',
                           'Demo/Tasks/first/Config', 'Demo/Tasks/second/Config')):
                await b.shell('MakeDir '+stage+'/'+drawer)
            data = json.dumps(profiles('codex'))
            if not args.reuse:
                await put('Config/agents.json', data)
                for name in ('first', 'second'):
                    prefix = 'Demo/Tasks/'+name+'/'
                    for file, value in (('Config/agents.json', data), ('agent-profile', 'fixture'),
                                        ('task.txt', 'Synthetic race '+name), ('name.txt', name)):
                        await put(prefix+file, value)
                await put('RaceCheck', args.fixture.read_bytes())
                await put('RaceWorker', args.worker.read_bytes())
            else:
                if args.replace_fixture:
                    await put('RaceCheck',args.fixture.read_bytes())
                    await put('RaceWorker',args.worker.read_bytes())
                await b.verify_file('RaceCheck',args.fixture.read_bytes())
                await b.verify_file('RaceWorker',args.worker.read_bytes())
                await b.remove('race.result','overlap.txt','queue.json')
            relay = Bridge(DEFAULT_BRIDGE, stage+'/Relay'); relay.session = b.session
            ready = asyncio.Event(); started = set(); cancelled = []
            async def execute(job):
                mailbox = Mailbox(relay, job)
                name = job['workspace'].rsplit('/', 1)[-1]
                await mailbox.send('ping', effort_control=True, session_control=True, image_control=True, advice_control=True)
                await mailbox.text('Synthetic isolated reply for '+name+'\n')
                await mailbox.send('session', thread='aaaa-1111' if name=='first' else 'bbbb-2222')
                started.add(name)
                if len(started)==2: ready.set()
                await asyncio.wait_for(ready.wait(), 60)
                if name == 'first':
                    await mailbox.send('done', status='completed')
                    return True
                try:
                    while True:
                        await asyncio.sleep(.5)
                        await mailbox.send('ping')
                except ConnectionError:
                    cancelled.append(name)
                    return False
            dispatcher = Dispatcher(out/'dispatch', 2, execute)
            await b.shell('Assign TPTestRelay: '+stage)
            try:
                await put('launch', 'CD '+stage+'\nStack 262144\n'+stage+'/RaceCheck '+stage+'\n')
                await advertise(relay, 2)
                await b.shell('Run >'+stage+'/gui.log <NIL: Execute '+stage+'/launch')
                deadline = time.monotonic()+300
                advertised=0
                while time.monotonic()<deadline:
                    if time.monotonic()>=advertised:
                        await advertise(relay, 2)
                        advertised=time.monotonic()+10
                    for job in await requests(relay): dispatcher.submit(job)
                    await dispatcher.reap()
                    result = await b.read('race.result')
                    if result:
                        if result.strip()!='PASS line=0 overlap=1':
                            log=await b.read('gui.log');print(log,flush=True)
                            raise AssertionError(result)
                        break
                    await asyncio.sleep(.25)
                else: raise TimeoutError('Parallel/race fixture did not finish')
                for _ in range(20):
                    await dispatcher.reap()
                    if not dispatcher.active: break
                    await asyncio.sleep(.25)
                assert started == {'first', 'second'} and cancelled == ['second']
                assert sorted(dispatcher.results) == [False, True]
                assert await b.read('overlap.txt') == 'BOTH_REGISTERED'
                for name, token in (('first', 'aaaa-1111'), ('second', 'bbbb-2222')):
                    task = Bridge(DEFAULT_BRIDGE, stage+'/Demo/Tasks/'+name); task.session=b.session
                    assert await task.read('session-fixture.txt') == token
                    transcript=await task.read('transcript.txt')
                    other='second' if name=='first' else 'first'
                    assert 'reply for '+name in transcript and 'reply for '+other not in transcript
                ports=await b.call('amiga_list_ports', {})
                assert 'TermicHostSlot.' not in ports and 'TermicJob.' not in ports
                run.passed={'stage':stage, 'two_native_workers':True, 'session_isolation':True,
                            'first_success_cancels_sibling':True, 'no_replayed_dispatch':True}
                print('Parallel native relay, isolated sessions and automatic race Stop passed.',flush=True)
            finally:
                await dispatcher.close()
                ports=await b.call('amiga_list_ports', {})
                if 'TermicJob.' not in ports: await b.shell('Assign TPTestRelay: REMOVE')


if __name__ == '__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('fixture','worker','output'): parser.add_argument('--'+name,type=Path,required=True)
    parser.add_argument('--replace-fixture',action='store_true',help='Update both stopped fixture binaries when reusing')
    parser.add_argument('--reuse',type=Path,help='Reuse a stopped fixture after verifying both binary checksums')
    asyncio.run(main(parser.parse_args()))
