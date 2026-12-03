#!/usr/bin/env python3
"""Stream a large Amiga file in a worker, keeping the shared gateway responsive.

Requires the 0.2.3 native worker and TermicCheck. Jobs and recovery evidence are
retained for inspection. A timeout never kills a process or clears its lock.
"""
import argparse
import asyncio
import json
from pathlib import Path
import re
import tempfile
import time
import uuid
from bridge_client import AcceptanceRun, add_bridge_arguments
from codex_relay import Bridge


def amiga_path(value):
    if not isinstance(value,str) or not re.fullmatch(r'[A-Za-z0-9_ .:/-]{1,300}',value) or not ':' in value:
        raise ValueError('Use an absolute Amiga path without shell metacharacters')
    return value


def decode_result(text,path):
    match=re.fullmatch(r'([0-9a-fA-F]{8}) ([0-9]+) '+re.escape(path)+r'\n',text or '')
    if not match or int(match[2])>0xffffffff:
        raise ValueError('Incomplete or mismatched checksum receipt')
    return int(match[1],16),int(match[2])


async def checksum_remote(bridge,path,job,*,timeout=300,resume=False,checker='Termic:TermicCheck'):
    path=amiga_path(path);job=amiga_path(job);checker=amiga_path(checker)
    if timeout<=0:raise ValueError('Timeout must be positive')
    view=Bridge(bridge.url,job);view.session=bridge.session
    if not resume:
        # The caller supplies a fresh unique directory and records it before
        # launching. Never repeat a launch after an uncertain acknowledgement.
        await bridge.shell('MakeDir "'+job+'"')
        with tempfile.TemporaryDirectory() as directory:
            for name,text in {
                'command.txt':f'"{checker}" --checksum "{path}"\n',
                'launch':f'FailAt 21\nStack 262144\nTermic:TermicAgent --shell --project "{job}" >"{job}/worker.log"\nEcho DONE >"{job}/done"\n',
            }.items():
                local=Path(directory)/name;local.write_text(text,encoding='ascii')
                await bridge.call('amiga_push_file',{'local_path':str(local),'amiga_path':job+'/'+name})
        await bridge.shell('Run >NIL: <NIL: Execute "'+job+'/launch"')
    deadline=time.monotonic()+timeout
    while time.monotonic()<deadline:
        values=await view.read_many('done','.result')
        if values['done']:
            if (values['.result'] or '').strip()!='0':
                raise RuntimeError('Checksum worker failed; inspect '+job+'/worker.log')
            return decode_result(await view.read('.command.log'),path)
        await asyncio.sleep(.5)
    raise TimeoutError('Checksum worker outcome is uncertain; inspect '+job+' and resume with the saved recovery file')


async def main(options):
    amiga_path(options.path);amiga_path(options.parent)
    out=options.output.resolve();out.mkdir(parents=True,exist_ok=True)
    evidence=out/'checksum-job.json'
    if options.resume:
        job=json.loads(evidence.read_text())
        if job['path']!=options.path:raise ValueError('Recovery file belongs to a different target file')
    else:
        if evidence.exists():raise ValueError('Use a new output directory or --resume for the recorded job')
        job={'path':options.path,'job':options.parent.rstrip('/')+'/checksum-'+uuid.uuid4().hex[:12]}
    async with AcceptanceRun(out,options.server,options.reservation_file,resume=options.resume) as run:
        evidence.write_text(json.dumps(job,indent=2))
        async with Bridge(options.server,reservation_path=run.path) as bridge:
            if not options.resume:
                await bridge.shell('If NOT EXISTS "'+options.parent+'"\n MakeDir "'+options.parent+'"\nEndIf')
            crc,size=await checksum_remote(bridge,job['path'],job['job'],timeout=options.timeout,resume=options.resume)
            run.passed={**job,'crc32':f'{crc:08x}','bytes':size}
            print(json.dumps(run.passed,indent=2))


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);add_bridge_arguments(p)
    p.add_argument('path');p.add_argument('--parent',default='Termic:Acceptance')
    p.add_argument('--output',type=Path,required=True);p.add_argument('--timeout',type=float,default=300)
    p.add_argument('--resume',action='store_true')
    asyncio.run(main(p.parse_args()))
