"""Real staging subprocesses and HTTP messages; no Amiga or SSH server needed."""
import asyncio
import hashlib
import importlib.util
import io
import json
import os
from pathlib import Path, PurePosixPath
import sys
import tempfile
import unittest
from unittest.mock import patch

import httpx

SCRIPTS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(SCRIPTS / 'proxy'))
from pi_transport import Staging, ssh_config
from pi_adapter import create_app

spec = importlib.util.spec_from_file_location('relay_stage', SCRIPTS / 'pi/relay_stage.py')
stage = importlib.util.module_from_spec(spec)
spec.loader.exec_module(stage)


class StageProtocolTests(unittest.TestCase):
    @unittest.skipUnless(os.name=='posix','Pi filesystem permission checks require POSIX')
    def test_bad_upload_removes_partial_files(self):
        with tempfile.TemporaryDirectory() as tmp:
            for data, checksum in ((b'short', hashlib.sha256(b'longer').hexdigest()),
                                   (b'wrong!', hashlib.sha256(b'right!').hexdigest())):
                request = {'op':'put', 'id':'a'*32, 'size':6, 'sha256':checksum}
                with self.assertRaises(ValueError):
                    stage.serve(Path(tmp), io.BytesIO(json.dumps(request).encode()+b'\n'+data), io.BytesIO())
                self.assertEqual(list(Path(tmp).iterdir()), [])

    @unittest.skipUnless(os.name=='posix','Pi filesystem permission checks require POSIX')
    def test_traversal_and_symlink_are_refused(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp)/'stage'; root.mkdir(mode=0o700)
            secret=Path(tmp)/'secret'; secret.write_text('fixture')
            (root/('a'*32+'.bin')).symlink_to(secret)
            for identifier in ('../secret', 'a'*32):
                with self.assertRaises((ValueError,OSError)):
                    stage.serve(root,io.BytesIO(json.dumps({'op':'get','id':identifier}).encode()+b'\n'),io.BytesIO())
            self.assertEqual(secret.read_text(),'fixture')

    def test_ssh_config_quotes_paths_and_refuses_injected_options(self):
        value=ssh_config('100.64.0.2','alice',Path('/tmp/fixture dir/key'),Path('/tmp/fixture dir/hosts'))
        self.assertIn('StrictHostKeyChecking yes',value)
        self.assertIn('"'+Path('/tmp/fixture dir/key').absolute().as_posix()+'"',value)
        for host,user in (('127.0.0.1','alice'),('100.64.0.2','alice\nProxyCommand bad')):
            with self.assertRaises(ValueError):ssh_config(host,user,Path('/tmp/key'),Path('/tmp/hosts'))


class StagingTests(unittest.IsolatedAsyncioTestCase):
    async def asyncSetUp(self):
        self.tmp=tempfile.TemporaryDirectory();self.root=Path(self.tmp.name)
        self.remote=self.root/'remote';self.remote.mkdir(mode=0o700)
        if os.name=='nt':
            self.staging=Staging([sys.executable,str(SCRIPTS/'amiga/fixtures/pi_stage.py'),str(self.remote)])
        else:
            self.staging=Staging([sys.executable,str(SCRIPTS/'pi/relay_stage.py'),'--root',str(self.remote)])

    async def asyncTearDown(self):
        self.tmp.cleanup()

    async def test_binary_roundtrip_and_cleanup(self):
        source=self.root/'source with spaces'; source.write_bytes(bytes(range(256))*600)
        remote=await self.staging.put('a'*32,source)
        self.assertEqual(PurePosixPath(remote).name,'a'*32+'.bin')
        self.assertEqual((self.remote/PurePosixPath(remote).name).read_bytes(),source.read_bytes())
        destination=self.root/'output';destination.write_bytes(b'old')
        await self.staging.get('a'*32,destination)
        self.assertEqual(destination.read_bytes(),source.read_bytes())
        await self.staging.remove('a'*32)
        self.assertFalse((self.remote/PurePosixPath(remote).name).exists())

    async def test_portable_peer_uses_posix_paths_and_binary_pipes(self):
        peer=Staging([sys.executable,str(SCRIPTS/'amiga/fixtures/pi_stage.py'),str(self.remote)])
        source=self.root/'portable input';source.write_bytes(b'fixture\x00\xff\r\n')
        remote=await peer.put('b'*32,source)
        self.assertEqual(remote,'/fixture/'+'b'*32+'.bin')
        target=self.root/'portable output'
        await peer.get('b'*32,target)
        self.assertEqual(target.read_bytes(),source.read_bytes())
        await peer.remove('b'*32)
        self.assertEqual(await peer.allocate('c'*32),'/fixture/'+'c'*32+'.bin')
        await peer.remove('c'*32)
        self.assertEqual(list(self.remote.iterdir()),[])

    async def test_bad_checksum_preserves_existing_destination(self):
        destination=self.root/'output'; destination.write_bytes(b'keep me')
        code='import sys; sys.stdin.readline(); sys.stdout.buffer.write('+repr(
            json.dumps({'ok':True,'size':3,'sha256':'0'*64}).encode()+b'\nBAD')+'); sys.stdout.flush()'
        bad=Staging([sys.executable,'-c',code])
        with self.assertRaisesRegex(RuntimeError,'checksum'):
            await bad.get('a'*32,destination)
        self.assertEqual(destination.read_bytes(),b'keep me')
        self.assertEqual(list(self.root.glob('.termic-download-*')),[])

    async def test_disconnected_staging_does_not_replace_destination(self):
        destination=self.root/'output';destination.write_bytes(b'original')
        bad=Staging([sys.executable,'-c','import sys;sys.stdin.readline()'])
        with self.assertRaises(RuntimeError):await bad.get('a'*32,destination)
        self.assertEqual(destination.read_bytes(),b'original')

    async def test_adapter_preserves_sessions_and_maps_local_paths(self):
        received=[];payload=b'binary\x00\xff test'
        async def upstream(request):
            message=json.loads(request.content);args=message['params']['arguments']
            self.assertTrue(PurePosixPath(args['local_path']).is_absolute())
            path=self.remote/PurePosixPath(args['local_path']).name
            received.append((message['id'],request.headers['mcp-session-id']))
            if message['params']['name']=='amiga_push_file':
                self.assertEqual(path.read_bytes(),payload);verb='Transferred'
            else:path.write_bytes(payload);verb='Downloaded'
            return httpx.Response(200,json={'jsonrpc':'2.0','id':message['id'],'result':{
                'content':[{'type':'text','text':f'{verb} {len(payload)} bytes in 0.1s (1 B/s), 1 chunks, CRC32 verified'}]}},
                headers={'mcp-session-id':request.headers['mcp-session-id']})
        app=create_app('http://127.0.0.1:55111',self.staging,transport=httpx.MockTransport(upstream))
        source=self.root/'local upload';source.write_bytes(payload)
        destination=self.root/'local download'
        async with app.router.lifespan_context(app),httpx.AsyncClient(transport=httpx.ASGITransport(app),base_url='http://127.0.0.1') as client:
            for identifier,session,name,path in ((1,'client-a','amiga_push_file',source),(2,'client-b','amiga_pull_file',destination)):
                reply=await client.post('/mcp',headers={'mcp-session-id':session},json={
                    'jsonrpc':'2.0','id':identifier,'method':'tools/call',
                    'params':{'name':name,'arguments':{'local_path':str(path),'amiga_path':'T:fixture'}}})
                self.assertEqual(reply.json()['id'],identifier)
                self.assertFalse(reply.json()['result'].get('isError',False))
                self.assertEqual(reply.headers['mcp-session-id'],session)
        self.assertEqual(received,[(1,'client-a'),(2,'client-b')])
        self.assertEqual(destination.read_bytes(),payload)
        self.assertEqual(list(self.remote.iterdir()),[])

    async def test_uncertain_request_is_not_replayed_and_keeps_staging(self):
        calls=[]
        async def upstream(request):
            calls.append(request)
            raise httpx.ReadTimeout('synthetic connection loss')
        app=create_app('http://127.0.0.1:55111',self.staging,transport=httpx.MockTransport(upstream))
        source=self.root/'input';source.write_bytes(b'fixture')
        async with app.router.lifespan_context(app),httpx.AsyncClient(transport=httpx.ASGITransport(app),base_url='http://127.0.0.1') as client:
            reply=await client.post('/mcp',json={'jsonrpc':'2.0','id':9,'method':'tools/call',
                'params':{'name':'amiga_push_file','arguments':{'local_path':str(source),'amiga_path':'T:fixture'}}})
            self.assertTrue(reply.json()['result']['isError'])
        self.assertEqual(len(calls),1)
        self.assertEqual(len(list(self.remote.iterdir())),1)

    async def test_malformed_parameters_never_reach_the_gateway(self):
        calls=[]
        def upstream(request):
            calls.append(request)
            return httpx.Response(500)
        app=create_app('http://127.0.0.1:55111',self.staging,transport=httpx.MockTransport(upstream))
        async with app.router.lifespan_context(app),httpx.AsyncClient(transport=httpx.ASGITransport(app),base_url='http://127.0.0.1') as client:
            for params in (None, [], 'invalid'):
                reply=await client.post('/mcp',json={'jsonrpc':'2.0','id':1,'method':'tools/call','params':params})
                self.assertEqual(reply.json()['error']['code'],-32602)
        self.assertEqual(calls,[])

    async def test_sse_headers_arrive_before_stream_finishes_and_stream_is_closed(self):
        released=asyncio.Event();started=asyncio.Event();closed=[];sent=[]
        class Notifications(httpx.AsyncByteStream):
            async def __aiter__(self):
                yield b'event: message\ndata: fixture\n\n'
                await released.wait()
            async def aclose(self):closed.append(True)
        def upstream(request):
            return httpx.Response(200,headers={'content-type':'text/event-stream','mcp-session-id':'fixture'},stream=Notifications())
        app=create_app('http://127.0.0.1:55111',self.staging,transport=httpx.MockTransport(upstream))
        async def send(message):
            sent.append(message)
            if message['type']=='http.response.start':started.set()
        async def receive():return {'type':'http.request','body':b'','more_body':False}
        scope={'type':'http','asgi':{'version':'3.0','spec_version':'2.4'},'method':'GET',
            'path':'/mcp','raw_path':b'/mcp','query_string':b'','scheme':'http',
            'server':('127.0.0.1',80),'client':('127.0.0.1',1234),'headers':[(b'host',b'127.0.0.1')]}
        async with app.router.lifespan_context(app):
            task=asyncio.create_task(app(scope,receive,send))
            try:
                await asyncio.wait_for(started.wait(),2)
                self.assertFalse(task.done())
                self.assertIn((b'mcp-session-id',b'fixture'),sent[0]['headers'])
            finally:
                released.set()
                await task
        self.assertEqual(closed,[True])
        self.assertIn(b'data: fixture',b''.join(m.get('body',b'') for m in sent))

    async def test_unverified_pull_preserves_local_file_and_rejects_web_origin(self):
        calls=[]
        async def upstream(request):
            calls.append(request)
            return httpx.Response(200,json={'jsonrpc':'2.0','id':1,'result':{'content':[{'type':'text','text':'CRC mismatch'}]}})
        app=create_app('http://127.0.0.1:55111',self.staging,transport=httpx.MockTransport(upstream))
        destination=self.root/'output';destination.write_bytes(b'original')
        message={'jsonrpc':'2.0','id':1,'method':'tools/call','params':{'name':'amiga_pull_file',
            'arguments':{'local_path':str(destination),'amiga_path':'T:fixture'}}}
        async with app.router.lifespan_context(app),httpx.AsyncClient(transport=httpx.ASGITransport(app),base_url='http://127.0.0.1') as client:
            reply=await client.post('/mcp',json=message,headers={'origin':'https://example.com'})
            self.assertEqual(reply.status_code,403);self.assertEqual(calls,[])
            reply=await client.post('/mcp',json=message)
            self.assertTrue(reply.json()['result']['isError'])
        self.assertEqual(destination.read_bytes(),b'original')


if __name__=='__main__':unittest.main()
