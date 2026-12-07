#!/usr/bin/env python3
"""End-to-end SSH pairing approved/revoked by the real MUI owner controls.

Only a uniquely named read-only test client is changed. Production grants and
profiles are preserved. Temporary tokens stay outside the repository.
"""
import argparse
import asyncio
import json
from pathlib import Path
import shutil
import sys
import tempfile
import time
sys.path.insert(0,str(Path(__file__).parents[1]/'proxy'))
import httpx
from bridge_client import AcceptanceRun,DEFAULT_BRIDGE
from codex_relay import Bridge
from gateway_connection import trusted_gateway,pair_gateway,connection
from pi_credentials import private_read,RESOURCE

async def main(args):
    out=args.output.resolve();out.mkdir(parents=True,exist_ok=True)
    if (out/'manifest.json').exists():raise ValueError('Use a new acceptance output; inspect previous run before retrying')
    suffix=str(int(time.time()));stage='SD032G:Termic-Amiga/Program/Acceptance/gateway-pair-'+suffix
    name='Termic discovery acceptance '+suffix
    (out/'manifest.json').write_text(json.dumps({'stage':stage,'client_name':name}))
    selected=await trusted_gateway(args.ssh_config)
    async with AcceptanceRun(out,DEFAULT_BRIDGE) as run:
        async with Bridge(DEFAULT_BRIDGE,stage,reservation_path=run.path) as bridge:
            bridge.session.operation_timeout=180
            ports=await bridge.call('amiga_list_ports',{})
            assert 'TermicCLI.' not in ports and 'TermicJob.' not in ports,'An existing worker remains active'
            await bridge.shell('MakeDir '+stage)
            for name_,path in [('GatewayPairCheck',args.fixture),('TermicCLI',args.worker)]:
                print('Staging '+name_,flush=True)
                await bridge.call('amiga_push_file',{'local_path':str(path.resolve()),'amiga_path':stage+'/'+name_})
                await bridge.verify_file(name_,path.read_bytes())
            launch=out/'launch';launch.write_text('Stack 262144\n'+stage+'/GatewayPairCheck '+stage+'/TermicCLI '+args.owner+' '+stage+' "'+name+'"\n')
            await bridge.call('amiga_push_file',{'local_path':str(launch),'amiga_path':stage+'/launch'})
            await bridge.shell('Protect '+stage+'/GatewayPairCheck +e\nProtect '+stage+'/TermicCLI +e')
            print(await bridge.call('amiga_launch',{'command':'Execute '+stage+'/launch'}),flush=True)
            async def wait_file(path):
                for _ in range(90):
                    result=await bridge.read('window.result')
                    if result and result.strip()!='PASS line=0 closed=1':raise AssertionError(result)
                    value=await bridge.read(path)
                    if value:return value
                    await asyncio.sleep(1)
                raise TimeoutError('Pairing fixture did not produce '+path)
            with tempfile.TemporaryDirectory(prefix='termic-pair-') as temp:
                config=Path(temp)/'ssh.conf';shutil.copyfile(args.ssh_config,config);config.chmod(0o600)
                pending=[]
                async def publish_code(value):
                    path=out/'expected-code';path.write_text(value)
                    await bridge.call('amiga_push_file',{'local_path':str(path),'amiga_path':stage+'/expected-code'})
                    print('Comparison code delivered to the isolated MUI fixture.',flush=True)
                def code(value):pending.append(asyncio.create_task(publish_code(value)))
                pairing=asyncio.create_task(pair_gateway(selected,config,name,'amiga:read',notify=lambda _:None,on_code=code))
                try:
                    while not pairing.done():
                        await asyncio.wait([pairing],timeout=2)
                        for operation in pending:
                            if operation.done():operation.result()
                        result=await bridge.read('window.result')
                        if result and result.startswith('FAIL'):raise AssertionError(result)
                    await pairing
                    await asyncio.gather(*pending)
                finally:
                    pairing.cancel()
                    for operation in pending:operation.cancel()
                    await asyncio.gather(pairing,*pending,return_exceptions=True)
                await wait_file('window.approved')
                saved=private_read(Path(temp)/'computer-access.json')
                async with connection(config) as transport:
                    async with httpx.AsyncClient(transport=transport,timeout=30) as client:
                        headers={'Authorization':'Bearer '+saved['access_token'], 'Accept':'application/json, text/event-stream'}
                        response=await client.post(RESOURCE,headers=headers,json={'jsonrpc':'2.0','id':1,'method':'initialize','params':{'protocolVersion':'2025-11-25','capabilities':{},'clientInfo':{'name':'fixture','version':'1'}}})
                        assert response.status_code==200,'Approved grant rejected'
                        headers['Mcp-Session-Id']=response.headers['mcp-session-id']
                        await client.post(RESOURCE,headers=headers,json={'jsonrpc':'2.0','method':'notifications/initialized'})
                        response=await client.post(RESOURCE,headers=headers,json={'jsonrpc':'2.0','id':2,'method':'tools/list','params':{}})
                        assert response.status_code==200
                        response=await client.post(RESOURCE,headers=headers,json={'jsonrpc':'2.0','id':3,'method':'tools/call','params':{'name':'fixture_forbidden_control','arguments':{}}})
                        assert response.status_code==403,'Read-only grant allowed control'
                        await bridge.write('window.revoke','revoke');await wait_file('window.revoked')
                        response=await client.post(RESOURCE,headers=headers,json={'jsonrpc':'2.0','id':4,'method':'tools/list','params':{}})
                        assert response.status_code==401,'Revoked grant accepted'
                        await client.delete(RESOURCE,headers=headers)
                await bridge.write('window.close','close')
                assert (await wait_file('window.result')).strip()=='PASS line=0 closed=1'
            ports=await bridge.call('amiga_list_ports',{});assert 'TermicCLI.' not in ports
            run.passed={'trusted_identity':True,'real_ssh_pairing':True,'mui_code_match':True,'mui_approval':True,
                'read_only':True,'revoke_existing_session':True,'own_client_forgotten':True,'shutdown':True}
            print('Real gateway pairing, MUI approval and revocation passed.',flush=True)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for key in ('output','ssh-config','fixture','worker'):p.add_argument('--'+key,type=Path,required=True)
    p.add_argument('--owner',required=True,help='Absolute Pi path to installed mcp_admin.py')
    asyncio.run(main(p.parse_args()))
