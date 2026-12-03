"""Opt-in native Shell lifecycle acceptance in a fresh synthetic workspace.

Never redirects worker output to compiler output except for the explicit
collision regression, which must fail before launching a compiler.
"""
import argparse
import asyncio
import json
from pathlib import Path
import time
import zlib
from bridge_client import AcceptanceRun, add_bridge_arguments
from codex_relay import Bridge, decode_checksum

ROOT = Path(__file__).resolve().parents[2]

async def main(options):
    for path in (options.worker,options.stop_helper):
        if not path.is_file():raise FileNotFoundError(path)
    out=options.output.resolve();out.mkdir(parents=True,exist_ok=True)
    async with AcceptanceRun(out,options.server,options.reservation_file) as run:
        async with Bridge(options.server,reservation_path=run.path) as b:
            assert 'TermicJob.' not in await b.call('amiga_list_ports',{}), 'A worker is already active'
            fixture='SD032G:Termic-Amiga/Program/Acceptance/recovery-'+str(int(time.time()))
            (out/'fixture.json').write_text(json.dumps({'fixture':fixture}))
            await b.shell('MakeDir '+fixture)
            async def push(name,data=None,local=None):
                if local is None:
                    local=out/name;local.write_text(data)
                remote=fixture+'/'+name;raw=local.read_bytes()
                await b.call('amiga_push_file',{'local_path':str(local.resolve()),'amiga_path':remote})
                assert decode_checksum(await b.call('amiga_checksum',{'path':remote}),remote)==(zlib.crc32(raw),len(raw))
            await push('TermicAgent',local=options.worker)
            await push('StopJob',local=options.stop_helper)
            await push('main.c','#include <stdio.h>\nint main(void){puts("RECOVERY_BUILD_OK");return 0;}\n')
            await b.shell('Protect '+fixture+'/TermicAgent +e\nProtect '+fixture+'/StopJob +e\nExecute Termic:Setup')
            v=Bridge(options.server,fixture);v.session=b.session
            async def start(label,action,log=None):
                await push(label+'-launch','FailAt 21\nStack 262144\n'+fixture+'/TermicAgent '+action+' --project '+fixture+' >'+fixture+'/'+(log or label+'-worker.log')+'\nEcho DONE >'+fixture+'/'+label+'.done\n')
                await b.shell('Run >NIL: <NIL: Execute '+fixture+'/'+label+'-launch')
            async def finish(label,expected,seconds=60):
                deadline=time.monotonic()+seconds
                while time.monotonic()<deadline:
                    if await v.read(label+'.done'):break
                    await asyncio.sleep(.25)
                else:raise TimeoutError(label+' did not finish; inspect owned worker before recovery')
                result=await v.read('.result');assert result and int(result)==expected,(label,result)
                assert '.busy' not in await v.entries(), 'Worker lock remains'
                return await v.read(label+'-worker.log')
            await start('collision','--build','build.log')
            await finish('collision',20)
            assert 'Capture TermicAgent output in job.log' in await v.read('build.log')
            await start('build','--build');await finish('build',0)
            await start('run','--run');assert 'RECOVERY_BUILD_OK' in await finish('run',0)
            await push('command.txt','Wait 20 SECS\n')
            await start('stop','--shell')
            for _ in range(30):
                if 'TermicJob.' in await b.call('amiga_list_ports',{}):break
                await asyncio.sleep(.1)
            await asyncio.sleep(1)
            started=time.monotonic();await b.shell(fixture+'/StopJob '+fixture)
            log=await finish('stop',20,12)
            assert 'signalling the owned Shell' in log,log
            assert time.monotonic()-started<12
            await push('command.txt','Echo AFTER_STOP\n')
            await start('after-stop','--shell');assert 'AFTER_STOP' in await finish('after-stop',0)
            await push('command.txt','DefinitelyNoSuchTermicCommand\n')
            await start('missing','--shell');await finish('missing',10)
            assert 'TermicJob.' not in await b.call('amiga_list_ports',{})
            run.passed={'fixture':fixture,'collision_preflight':True,'native_build_run':True,
                        'cooperative_stop':True,'next_command':True,'missing_command':True}
            print(json.dumps(run.passed,indent=2))

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);add_bridge_arguments(p)
    p.add_argument('--worker',type=Path,required=True);p.add_argument('--stop-helper',type=Path,required=True)
    p.add_argument('--output',type=Path,required=True)
    asyncio.run(main(p.parse_args()))
