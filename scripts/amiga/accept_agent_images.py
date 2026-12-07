"""Real provider image + fork turn through an isolated native Amiga relay.

Uses synthetic images, private fixture profiles/mailboxes and normal host login.
No credentials or production profiles are copied to the Amiga.
"""
import argparse,asyncio,json,shutil,time,struct,zlib
from pathlib import Path
from bridge_client import AcceptanceRun,DEFAULT_BRIDGE
from codex_relay import Bridge,prepare_home,run_job,validate_job
from cli_relay import run_cli_job


def fixture_png():
 def chunk(kind,data):return struct.pack('>I',len(data))+kind+data+struct.pack('>I',zlib.crc32(kind+data))
 return b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',2,2,8,2,0,0,0))+chunk(b'IDAT',zlib.compress(b'\0\xff\0\0\0\xff\0'*2))+chunk(b'IEND',b'')


def profiles(provider, advice=False):
 def row(ident,kind):
  return dict(id=ident,name='Synthetic '+ident,model='',command='',args='',yolo='',resume_args='',env='',
              kind=kind,visible=1,readonly=1,resume=1,steps=4,tokens=512,usage=1,fork=int(kind in (5,6)),advice=int(advice and kind in (5,6)))
 return {'version':1,'next_id':1,'profiles':[row('openai',0),row('shell',2),row('fixture',5 if provider=='codex' else 6)]}


async def main(args):
 out=args.output.resolve();out.mkdir(parents=True,exist_ok=True)
 stage='SD032G:Termic-Amiga/Program/Acceptance/images-'+str(int(time.time()))
 (out/'stage.json').write_text(json.dumps({'stage':stage}))
 async with AcceptanceRun(out,DEFAULT_BRIDGE,resume=(out/'bridge-recovery.json').exists()) as run:
  async with Bridge(DEFAULT_BRIDGE,stage,reservation_path=run.path) as b:
   b.session.operation_timeout=180
   ports=await b.call('amiga_list_ports',{})
   if any(name in ports for name in ('TermicHostSlot.','TermicCodexRelay')):raise RuntimeError('Wait for active host agents before this fixture')
   await b.shell('MakeDir '+stage+'\nMakeDir '+stage+'/Config\nMakeDir '+stage+'/.attachments\nMakeDir '+stage+'/Relay')
   async def put(name,data):
    local=out/(name.rsplit('/',1)[-1]);local.write_bytes(data.encode('latin1') if isinstance(data,str) else data)
    await b.call('amiga_push_file',{'local_path':str(local),'amiga_path':stage+'/'+name})
   await put('RelayCheck',args.worker.read_bytes())
   await put('Config/agents.json',json.dumps(profiles(args.provider,args.advice)))
   await put('agent-profile','fixture')
   await put('.attachments/image-0001.png',fixture_png())
   await put('.agent-images.json','["image-0001.png"]')
   relay=Bridge(DEFAULT_BRIDGE,stage+'/Relay');relay.session=b.session
   records=[];sessions=[]
   for index in range(1 if args.advice else 2):
    await put('task.txt',('First call consult_agent exactly once to ask what 6+7 equals, providing only that arithmetic as context. Then identify the two colors in the image. Reply with the number and color names.' if args.advice else 'Name the two colors in this attached image. Reply only with those color names. Do not use tools.'))
    await b.shell('If EXISTS '+stage+'/.result\n Delete '+stage+'/.result\nEndIf\nStack 262144\nRun >NIL: <NIL: '+stage+'/RelayCheck --agent --project '+stage+' >'+stage+'/job.log')
    for _ in range(120):
     request=await relay.read('request.json')
     if request:break
     result=await b.read('.result')
     if result:raise RuntimeError('Native relay failed before request: '+str(await b.read('job.log')))
     await asyncio.sleep(.5)
    else:raise TimeoutError('Native image request missing')
    job=validate_job(json.loads(request));assert len(job['images'])==1 and job['protocol']==3
    assert job['fork_session']==bool(index)
    private=out/'private';private.mkdir(exist_ok=True,mode=0o700)
    if args.provider=='codex':
     home,work=prepare_home(private,Path.home()/'.codex')
     success=await run_job(relay,job,shutil.which('codex'),home.resolve(),work.resolve())
    else:success=await run_cli_job(relay,job,shutil.which('claude'),private)
    if not success:raise RuntimeError('Provider image/fork turn failed')
    for _ in range(60):
     result=await b.read('.result')
     if result is not None and '.busy' not in await b.entries_once():break
     await asyncio.sleep(.5)
    else:raise TimeoutError('Native completion missing')
    assert int(result)==0
    session=await b.read('session-fixture.txt' if args.provider=='codex' else 'session-6-fixture.txt')
    if not session:raise AssertionError('Session was not saved')
    sessions.append(session)
    transcript=await b.read('transcript.txt');assert 'red' in transcript.lower() and 'green' in transcript.lower(),transcript
    if args.advice:assert '[Second opinion returned]' in transcript and '13' in transcript,transcript
    records.append({'turn':index+1,'fork':bool(index),'success':True,'image_colors_verified':True})
    print(args.provider,'image/fork turn',index+1,'passed',flush=True)
   if not args.advice:assert sessions[0]!=sessions[1],'Fork reused original session'
   run.passed={'stage':stage,'provider':args.provider,'turns':records,'separate_sessions':len(sessions)==2,'second_opinion':args.advice,'credentials_on_host':True}
if __name__=='__main__':
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('--worker',type=Path,required=True);p.add_argument('--output',type=Path,required=True)
 p.add_argument('--advice',action='store_true')
 p.add_argument('--provider',choices=['codex','claude'],default='codex')
 asyncio.run(main(p.parse_args()))
