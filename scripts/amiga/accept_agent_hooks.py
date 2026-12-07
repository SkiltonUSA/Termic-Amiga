"""Execute synthetic native lifecycle hooks without a cloud call or user edits."""
import argparse,asyncio,json,time
from pathlib import Path
from bridge_client import AcceptanceRun,DEFAULT_BRIDGE
from codex_relay import Bridge
async def main(args):
 out=args.output.resolve();out.mkdir(parents=True,exist_ok=True)
 stage='SD032G:Termic-Amiga/Program/Acceptance/hooks-'+str(int(time.time()))
 (out/'stage.json').write_text(json.dumps({'stage':stage}))
 async with AcceptanceRun(out,DEFAULT_BRIDGE,resume=(out/'bridge-recovery.json').exists()) as run:
  async with Bridge(DEFAULT_BRIDGE,stage,reservation_path=run.path) as b:
   b.session.operation_timeout=180
   await b.shell('MakeDir '+stage)
   await b.call('amiga_push_file',{'local_path':str(args.fixture.resolve()),'amiga_path':stage+'/HooksCheck'})
   await b.verify_file('HooksCheck',args.fixture.read_bytes())
   await b.shell('Stack 262144\nRun >NIL: <NIL: '+stage+'/HooksCheck '+stage+' >'+stage+'/hooks.log')
   for _ in range(120):
    result=await b.read('hooks.result')
    if result:
     await b.call('amiga_pull_file',{'amiga_path':stage+'/hooks.log','local_path':str(out/'hooks.log')})
     print(result,flush=True)
     if result.strip()!='PASS line=0':raise RuntimeError('Native hook acceptance failed')
     run.passed={'stage':stage,'arexx_before_after':True,'before_failure_blocks_agent':True,
                 'changed_after_refused':True,'readonly_skips_hooks':True,'cloud_calls':False};return
    await asyncio.sleep(.5)
   raise TimeoutError('Hook fixture receipt missing')
if __name__=='__main__':
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('--fixture',type=Path,required=True);p.add_argument('--output',type=Path,required=True)
 asyncio.run(main(p.parse_args()))
