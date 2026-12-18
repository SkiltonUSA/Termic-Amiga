"""Physical Pi/A314 candidate acceptance: status, index and Latin-1 search.

Run from the repository root after mounting PI0:. Uses a temporary Pi worker
and a new synthetic Amiga task; never replaces production Termic binaries.
Use --service to test the installed service. --github-check additionally
checks authenticated GitHub access without changing a repository. No AI calls.
"""
import argparse,asyncio,json,sys,time
from pathlib import Path
sys.path.insert(0,'scripts/amiga')
from bridge_client import AcceptanceRun,DEFAULT_BRIDGE
from codex_relay import Bridge
async def main(args):
 if args.ndk_check and not args.service:
  raise ValueError('The NDK check needs the installed Pi service')
 if (args.github_check and not args.service) or (args.expect_github_unavailable and not args.github_check):
  raise ValueError('GitHub checks require --service; an expected refusal also requires --github-check')
 out=args.output.resolve();out.mkdir(parents=True,exist_ok=True)
 fixture=args.project_root.rstrip('/')+'/pi-check-'+str(int(time.time()))
 async with AcceptanceRun(out,DEFAULT_BRIDGE,resume=(out/'bridge-recovery.json').exists()) as run:
  async with Bridge(DEFAULT_BRIDGE,fixture,reservation_path=run.path) as b:
   queue=Bridge(DEFAULT_BRIDGE,'PI0:Termic/jobs');queue.session=b.session
   ready=await queue.read('ready.json')
   if ready and not args.service:
    raise RuntimeError('Use --service when the persistent Pi worker is active')
   if args.service and not ready:
    raise RuntimeError('Start the Pi service before --service acceptance')
   if args.ndk_check and not json.loads(ready).get('ndk'):
    raise RuntimeError('Install the Pi NDK headers and updated worker before --ndk-check')
   await b.shell('MakeDir '+fixture)
   async def put(local,remote):
    await b.call('amiga_push_file',{'local_path':str(Path(local).resolve()),'amiga_path':remote})
   await put(args.worker,fixture+'/TermicAgent')
   if not args.service:
    await put('scripts/pi/worker.py','PI0:Termic/worker_test.py')
    (out/'pi_check.py').write_text("import time\nfrom pathlib import Path\nfrom worker_test import Worker\nw=Worker(Path.cwd(),Path.home()/'.local/state/termic-amiga/acceptance'/str(int(time.time())))\nend=time.monotonic()+100\ncount=0\ntry:\n while time.monotonic()<end:\n  if w.tick():\n   count+=1\n   if count==3: break\n  time.sleep(.25)\nfinally:\n (w.jobs/'ready.json').unlink(missing_ok=True)\n")
    (out/'launch').write_text('CD PI0:Termic\nPi python3 pi_check.py >T:TermicPiCheck.log\nEndCLI\n')
    (out/'request').write_text('{"action":"status","options":{}}')
    await put(out/'pi_check.py','PI0:Termic/pi_check.py');await put(out/'launch','PI0:Termic/launch')
    await b.shell('NewShell "CON:20/30/640/160/Termic Pi test/CLOSE" FROM PI0:Termic/launch')
   queue=Bridge(DEFAULT_BRIDGE,'PI0:Termic/jobs');queue.session=b.session
   for _ in range(40):
    ready=await queue.read('ready.json')
    if ready:break
    await asyncio.sleep(.5)
   else:raise RuntimeError('Pi did not publish readiness')
   records=[]
   (out/'main.c').write_bytes('/* café: PI_INDEX_FIXTURE */\nint main(void) { return 0; }\n'.encode('latin1'))
   if args.ndk_check:
    with (out/'main.c').open('ab') as stream:
     stream.write(b'#ifdef USE_NDK\n#include <exec/types.h>\nULONG answer;\n#endif\n')
    (out/'termic-clang.txt').write_text('-DUSE_NDK=1\n-std=c99\n')
    await put(out/'termic-clang.txt',fixture+'/termic-clang.txt')
   await put(out/'main.c',fixture+'/main.c')
   operations=[('status',{},'Pi/A314 worker ready'),('index',{},'Indexed'),('search',{'query':'PI_INDEX_FIXTURE'},'café')]
   if args.ndk_check:
    operations.append(('index-search',{'mode':'clangd','query':'main.c:5:2'},'Amiga NDK exec/types.h'))
   if args.github_check:
    operations.append(('github-check',{},'GitHub verification failed' if args.expect_github_unavailable else 'GitHub authenticated request succeeded'))
   for action,options,expected in operations:
    (out/'request').write_text(json.dumps({'action':action,'options':options}))
    await put(out/'request',fixture+'/.pi-request')
    await b.shell('If EXISTS '+fixture+'/.result\n Delete '+fixture+'/.result\nEndIf')
    await b.shell('Stack 262144\nRun >NIL: <NIL: '+fixture+'/TermicAgent --pi-job --project '+fixture+' >'+fixture+'/job.log')
    for _ in range(80):
     receipt=await b.read('.result')
     if receipt is not None:
      await b.call('amiga_pull_file',{'amiga_path':fixture+'/job.log','local_path':str((out/(action+'.log')).resolve())})
      log=(out/(action+'.log')).read_bytes().decode('latin1');print(action,receipt,log,flush=True)
      expected_exit=20 if action=='github-check' and args.expect_github_unavailable else 0
      assert int(receipt)==expected_exit and expected in log,(action,receipt,log)
      records.append({'action':action,'exit':int(receipt),'log':log});break
     await asyncio.sleep(.5)
    else:raise RuntimeError('Pi native receipt missing; preserve fixture')
   run.passed={'fixture':fixture,'results':records,'github_check_tested':args.github_check,
               'github_authenticated':args.github_check and not args.expect_github_unavailable}
if __name__=='__main__':
 parser=argparse.ArgumentParser(description=__doc__)
 parser.add_argument('--service',action='store_true',help='Use the installed Pi service without starting a test worker')
 parser.add_argument('--ndk-check',action='store_true',help='Look up ULONG with task compiler flags and private Pi NDK headers')
 parser.add_argument('--github-check',action='store_true',help='Also verify read-only authenticated GitHub access on the Pi')
 parser.add_argument('--expect-github-unavailable',action='store_true',help='Verify a failed login/network check is reported with exit 20, instead of claiming authenticated success')
 parser.add_argument('--worker',type=Path,required=True)
 parser.add_argument('--project-root',default='TMGIT:Projects',help='Existing Amiga drawer for isolated fixtures; use a mounted drawer after a reboot')
 parser.add_argument('--output',type=Path,required=True)
 asyncio.run(main(parser.parse_args()))
