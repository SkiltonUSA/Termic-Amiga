"""Opt-in installed-release smoke: background checksum, Tiny and the native Guide."""
import argparse
import asyncio
import json
import re
from pathlib import Path
import time
from bridge_client import AcceptanceRun,add_bridge_arguments,capture_png
from codex_relay import Bridge
from checksum_remote import checksum_remote

async def main(options):
    out=options.output.resolve();out.mkdir(parents=True,exist_ok=True)
    program='SD032G:Termic-Amiga/Program'
    root=Path(__file__).resolve().parents[2]
    version=re.search(r'#define TERMIC_VERSION "([^"]+)"', (root/'amiga/native/version.h').read_text())[1]
    async with AcceptanceRun(out,options.server,options.reservation_file) as run:
        async with Bridge(options.server,program+'/Relay',reservation_path=run.path) as b:
            assert 'TermicJob.' not in await b.call('amiga_list_ports',{})
            assert await b.read('request.json') is None
            fixture=program+'/Acceptance/release-smoke-'+str(int(time.time()))
            await b.shell('MakeDir '+fixture)
            (out/'fixture.json').write_text(json.dumps({'fixture':fixture}))
            # Read the installed image only; do not unmount or alter it. The
            # result is a point-in-time CRC, not an immutable image identity.
            task=asyncio.create_task(checksum_remote(b,program+'/Projects.hdf',fixture+'/checksum',timeout=180))
            ping_count=0;max_ping=0
            try:
                while not task.done():
                    start=time.monotonic();reply=await b.call('amiga_ping',{})
                    assert reply;max_ping=max(max_ping,time.monotonic()-start);ping_count+=1
                    await asyncio.sleep(.5)
                crc,size=await task
                assert size==67108864 and ping_count>1
            finally:
                if not task.done():task.cancel();await asyncio.gather(task,return_exceptions=True)
            print('Background 64 MiB checksum, responsive gateway:',ping_count,'pings, max',round(max_ping,2),'seconds',flush=True)
            view=Bridge(options.server,fixture);view.session=b.session
            async def put(name,text):
                local=out/name;local.write_text(text)
                await b.call('amiga_push_file',{'local_path':str(local),'amiga_path':fixture+'/'+name})
            await put('agent-profile','tiny');await put('main.c','/* RELEASE_TINY_FIXTURE */\nint main(void){return 0;}\n')
            results={}
            for i,prompt in enumerate(['/docs search','/read main.c','Hello']):
                await put('task.txt',prompt)
                await put('launch','FailAt 21\nStack 262144\nTermic:TermicAgent --agent --project '+fixture+' >'+fixture+'/tiny-'+str(i)+'.log\nEcho DONE >'+fixture+'/tiny-'+str(i)+'.done\n')
                await b.shell('Run >NIL: <NIL: Execute '+fixture+'/launch')
                for _ in range(180):
                    if await view.read('tiny-'+str(i)+'.done'):break
                    await asyncio.sleep(.5)
                else:raise TimeoutError('Tiny did not finish')
                result=await view.read('.result');log=await view.read('tiny-'+str(i)+'.log')
                assert result and result.strip()=='0',(prompt,result,log)
                if i==0:assert 'Offline guide:' in log,log
                if i==1:assert 'RELEASE_TINY_FIXTURE' in log,log
                results[prompt]='PASS';print('Tiny',prompt,': PASS',flush=True)
            windows=await b.call('amiga_list_screen_windows',{});assert 'Termic Amiga '+version in windows
            await b.shell(program+'/ChromeProbe front')
            for direction in ('down','up'):await b.call('amiga_input_key',{'rawkey':'0x5f','direction':direction})
            for _ in range(20):
                windows=await b.call('amiga_list_screen_windows',{})
                if 'User Guide (MUI 5)' in windows:break
                await asyncio.sleep(.5)
            else:raise AssertionError('Guide did not open')
            await capture_png(b.session,out/'guide.png','Termic: User Guide (MUI 5)')
            for direction in ('down','up'):await b.call('amiga_input_key',{'rawkey':'0x45','direction':direction})
            assert 'TermicJob.' not in await b.call('amiga_list_ports',{})
            run.passed={'version':version,'tiny':results,'guide':True,'checksum_bytes':size,'crc32':f'{crc:08x}',
                        'gateway_pings':ping_count,'maximum_ping_seconds':max_ping,'fixture':fixture}
            print(json.dumps(run.passed,indent=2))

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);add_bridge_arguments(p)
    p.add_argument('--output',type=Path,required=True)
    asyncio.run(main(p.parse_args()))
