"""Real Pi Git/native Amiga source round trip in an isolated disposable fixture.

No GitHub writes. Production Termic stays open. Requires updated Pi worker.
"""
import argparse
import asyncio
import json
from pathlib import Path
import time
from bridge_client import AcceptanceRun, DEFAULT_BRIDGE
from codex_relay import Bridge


async def main(args):
    output=args.output.resolve();output.mkdir(parents=True,exist_ok=True)
    stamp=str(int(time.time()))
    stage='SD032G:Termic-Amiga/Program/Acceptance/pi-xfer-'+stamp
    (output/'stage.json').write_text(json.dumps({'stage':stage}))
    options={'action':'pull','repository':'example/fixture','branch':'termic/test',
             'base':'main','title':'Amiga round trip','body':''}
    async with AcceptanceRun(output,DEFAULT_BRIDGE,resume=(output/'bridge-recovery.json').exists()) as run:
        async with Bridge(DEFAULT_BRIDGE,stage,reservation_path=run.path) as b:
            async def put(name,data,root=stage):
                local=output/name
                local.write_bytes(data.encode('latin1') if isinstance(data,str) else data)
                await b.call('amiga_push_file',{'local_path':str(local),'amiga_path':root+'/'+name})
            await b.shell('MakeDir '+stage)
            await put('TermicAgent',args.worker.read_bytes())
            where=await b.shell('CD '+stage+'\nCD')
            identities=[line.strip() for line in where.splitlines() if ':' in line and line.strip().endswith('/pi-xfer-'+stamp)]
            if len(identities)!=1:raise RuntimeError('Cannot resolve isolated fixture identity')
            setup=Bridge(DEFAULT_BRIDGE,'PI0:Termic/Setup');setup.session=b.session
            seed='xfer-'+stamp
            async def pi_script(code):
                await put(seed+'.py',code,setup.root)
                await put(seed+'.run','CD '+setup.root+'\nPi python3 '+seed+'.py >T:TermicXfer.log\nEndCLI\n',setup.root)
                await b.shell('If EXISTS '+setup.root+'/'+seed+'.json\n Delete '+setup.root+'/'+seed+'.json\nEndIf\nNewShell "CON:20/30/640/160/Termic transfer fixture/CLOSE" FROM '+setup.root+'/'+seed+'.run')
                for _ in range(120):
                    raw=await setup.read(seed+'.json')
                    if raw:
                        result=json.loads(raw)
                        if result['status']!='completed':raise RuntimeError(result)
                        return result
                    await asyncio.sleep(.5)
                raise TimeoutError('Pi fixture setup did not finish')
            prelude='''import hashlib,json,subprocess
from pathlib import Path
identity=IDENTITY
root=Path.home()/'.local/state/termic-pi/projects'/hashlib.sha256(identity.casefold().encode()).hexdigest()[:24]
repo=root/'git'
def git(*args):
 p=subprocess.run(['git','-c','core.hooksPath=/dev/null','-C',str(repo),*args],capture_output=True,text=True,timeout=60)
 if p.returncode:raise RuntimeError(p.stderr[-2000:])
 return p.stdout.strip()
'''.replace('IDENTITY',repr(identities[0]))
            async def on_pi(body):
                code=prelude+'try:\n'+''.join(' '+line+'\n' for line in body.splitlines())+" result={'status':'completed'}\nexcept Exception as e:result={'status':'failed','error':str(e)}\nPath("+repr(seed+'.json')+").write_text(json.dumps(result))\n"
                return await pi_script(code)
            await on_pi('''if repo.exists():raise ValueError('Existing fixture preserved')
repo.mkdir(parents=True)
git('init','-b','termic/test')
git('config','user.name','Termic acceptance')
git('config','user.email','fixture@example.invalid')
(repo/'main.c').write_bytes(b'/* caf\\xe9 */\\n')
(repo/'src').mkdir();(repo/'src/helper.py').write_bytes(b'print("Pi source")\\n')
git('add','.');git('commit','-m','Synthetic initial sources')
git('remote','add','origin','https://github.com/example/fixture.git')
git('update-ref','refs/remotes/origin/main','HEAD')''')
            nested=Bridge(DEFAULT_BRIDGE,stage+'/src');nested.session=b.session
            records=[]
            async def operation(action,expected,rc=0):
                await put('.host-git-request',json.dumps(dict(options,action=action)))
                await b.shell('If EXISTS '+stage+'/.result\n Delete '+stage+'/.result\nEndIf\nStack 262144\nRun >NIL: <NIL: '+stage+'/TermicAgent --host-git --project '+stage+' >'+stage+'/job.log')
                for _ in range(240):
                    receipt=await b.read('.result')
                    if receipt is not None and '.busy' not in await b.entries_once():
                        local=output/(str(len(records))+'.log')
                        await b.call('amiga_pull_file',{'amiga_path':stage+'/job.log','local_path':str(local)})
                        log=local.read_bytes().decode('latin1');print(action,receipt,log,flush=True)
                        if int(receipt)!=rc or expected not in log:raise RuntimeError('Transfer acceptance failed: '+action)
                        records.append({'action':action,'exit':int(receipt),'log':log});return
                    await asyncio.sleep(.5)
                raise TimeoutError('Native worker receipt missing')
            await operation('pull','Pi sources imported')
            await b.verify_file('main.c',b'/* caf\xe9 */\n')
            await nested.verify_file('helper.py',b'print("Pi source")\n')
            await put('main.c','/* Amiga edit */\n')
            await operation('sync','termic/test')
            await on_pi('''assert (repo/'main.c').read_bytes()==b'/* Amiga edit */\\n'
(repo/'main.c').write_bytes(b'/* New Pi edit */\\n')
(repo/'src/helper.py').unlink()
git('add','-A');git('commit','-m','Pi edit and deletion')''')
            await put('main.c','/* Conflicting Amiga edit */\n')
            await operation('pull','Amiga source conflict: main.c',20)
            await b.verify_file('main.c',b'/* Conflicting Amiga edit */\n')
            await nested.verify_file('helper.py',b'print("Pi source")\n')
            await operation('sync','Pi source changed since last sync',20)
            await put('main.c','/* Amiga edit */\n')
            await operation('pull','Pi sources imported')
            await b.verify_file('main.c',b'/* New Pi edit */\n')
            await nested.verify_file('helper.py.bak',b'print("Pi source")\n')
            if await nested.read('helper.py') is not None:raise AssertionError('Deleted source remains')
            await operation('sync','termic/test')
            run.passed={'fixture':stage,'operations':records,'latin1':True,'conflicts_both_directions':True,
                        'deletion_backup':True,'github_writes':False,'production_window_preserved':True}


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--worker',type=Path,required=True)
    parser.add_argument('--output',type=Path,required=True)
    asyncio.run(main(parser.parse_args()))
