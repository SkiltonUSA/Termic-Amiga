"""Real HTTP/MCP sessions through the pinned upstream queue, simulated hardware.

Set TERMIC_GATEWAY_SOURCE to the Amiga-MCP source checkout (its src directory).
Never opens DevBench or an Amiga socket.
"""
import asyncio
from contextlib import AsyncExitStack, asynccontextmanager
import json
import os
from pathlib import Path
import socket
import sys
import tempfile
import unittest
import httpx
from mcp import ClientSession
from mcp.client.streamable_http import streamable_http_client
from mcp.types import Tool, ToolAnnotations, CallToolResult, TextContent
import uvicorn
sys.path.insert(0, str(Path(__file__).parents[1]/'pi'))
from mcp_access import AccessStore, digest
from mcp_authorization import protect_gateway
SOURCE=os.environ.get('TERMIC_GATEWAY_SOURCE')
if SOURCE:
    sys.path.insert(0, SOURCE)
    from amiga_mcp.server import create_app


class SimulatedHardware:
    def __init__(self):
        self.tools=[Tool(name=name,description=name,inputSchema={'type':'object'},
            annotations=ToolAnnotations(readOnlyHint=name=='amiga_list_tasks')) for name in ('amiga_list_tasks','amiga_shell')]
        self.calls=[];self.active=0;self.peak=0
    @asynccontextmanager
    async def open(self):
        yield
    async def call(self,name,arguments):
        self.calls.append(name);self.active+=1;self.peak=max(self.peak,self.active)
        try:
            await asyncio.sleep(.01)
            return CallToolResult(content=[TextContent(type='text',text='fixture result')],isError=False)
        finally:
            self.active-=1


@unittest.skipUnless(SOURCE, 'Set TERMIC_GATEWAY_SOURCE to the pinned gateway src directory')
class PairedGatewayTests(unittest.IsolatedAsyncioTestCase):
    async def test_authenticated_multiclient_queue_and_revocation(self):
        sock=socket.socket();sock.bind(('127.0.0.1',0));base='http://127.0.0.1:'+str(sock.getsockname()[1])
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);store=AccessStore(root/'access',resource=base+'/mcp')
            def grant(identity, scopes):
                store.register(identity,{'client_name':identity})
                ticket=store.request(identity,{'resource':store.resource,'code_challenge':'a'*43,'scopes':scopes})
                store.approve(digest(ticket),scopes,accepted=True)
                return store.exchange(store.pairing(ticket)['authorization_code'],identity)['access_token']
            full=grant('fixture-computer',['amiga:read','amiga:control'])
            reader=grant('fixture-reader',['amiga:read'])
            hardware=SimulatedHardware();gateway=create_app(hardware,root/'reservation.json')
            paired=protect_gateway(gateway,store)
            server=uvicorn.Server(uvicorn.Config(paired,log_level='error',access_log=False))
            task=asyncio.create_task(server.serve(sockets=[sock]))
            try:
                async with asyncio.timeout(10):
                    while not server.started:
                        if task.done():await task
                        await asyncio.sleep(.01)
                async with AsyncExitStack() as stack:
                    clients=[];sessions=[]
                    for token in (full,full,reader):
                        http=await stack.enter_async_context(httpx.AsyncClient(headers={'Authorization':'Bearer '+token}))
                        read,write,session=await stack.enter_async_context(streamable_http_client(base+'/mcp',http_client=http))
                        client=await stack.enter_async_context(ClientSession(read,write));await client.initialize()
                        clients.append(client);sessions.append(session)
                    self.assertEqual(hardware.calls,[])
                    self.assertFalse((await clients[0].call_tool('amiga_bridge_enable',{'confirmed_idle':True})).isError)
                    replies=await asyncio.gather(*[clients[i%3].call_tool('amiga_list_tasks',{}) for i in range(12)])
                    self.assertTrue(all(not reply.isError for reply in replies));self.assertEqual(hardware.peak,1)
                    lease=await clients[0].call_tool('amiga_bridge_reserve',{'label':'synthetic acceptance'})
                    reservation=json.loads(lease.content[0].text)['token']
                    self.assertFalse((await clients[0].call_tool('amiga_shell',{})).isError)
                    self.assertTrue((await clients[1].call_tool('amiga_shell',{})).isError)
                    self.assertFalse((await clients[0].call_tool('amiga_bridge_release',{'token':reservation,'confirmed_idle':True})).isError)
                    async with httpx.AsyncClient() as http:
                        headers={'Authorization':'Bearer '+reader,'mcp-session-id':sessions[2]()}
                        denied=await http.post(base+'/mcp',headers=headers,json={'jsonrpc':'2.0','id':9001,'method':'tools/call','params':{'name':'amiga_shell','arguments':{}}})
                        self.assertEqual(denied.status_code,403)
                        before=len(hardware.calls);store.revoke('fixture-reader')
                        denied=await http.post(base+'/mcp',headers=headers,json={'jsonrpc':'2.0','id':9002,'method':'tools/list'})
                        self.assertEqual(denied.status_code,401);self.assertEqual(len(hardware.calls),before)
                self.assertEqual(len(paired.state.paired_gateway.sessions),0)
            finally:
                server.should_exit=True;await asyncio.wait_for(task,10);sock.close()


if __name__=='__main__':unittest.main()
