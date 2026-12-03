"""Operator recovery must never release someone else's work or retry jobs."""
import asyncio
import json
from pathlib import Path
import tempfile
import unittest
from bridge_client import DEFAULT_BRIDGE, FileLease
from proxy_recovery import recover, RecoveryError, explain
from test_bridge_recovery import Gateway, reply

class RecoveryTests(unittest.IsolatedAsyncioTestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(); self.addCleanup(self.tmp.cleanup)
        self.path = Path(self.tmp.name)/'bridge-reservation.json'
        self.gateway = Gateway(); self.session = self.gateway.transport()
    async def own(self):
        data = await self.session.call_tool('amiga_bridge_reserve', {'label':'fixture'})
        token = json.loads(data.content[0].text)['token']
        self.path.write_text(json.dumps({'url':DEFAULT_BRIDGE,'token':token}))
    async def run_action(self, action='inspect', confirmed=False):
        return await recover(self.session, DEFAULT_BRIDGE, self.path, action, confirmed, timeout=.05)
    def names(self): return [name for name,_ in self.gateway.calls]
    def test_grouped_operator_error_keeps_guidance_without_transport_payload(self):
        error=ExceptionGroup('secret protocol', [RecoveryError('Another client owns the gateway.'), ValueError('private token')])
        message=explain(error)
        self.assertIn('Another client owns',message);self.assertNotIn('secret',message);self.assertNotIn('private token',message)

    async def test_inspection_is_read_only_and_hides_token(self):
        await self.own(); lease=FileLease(self.path); lease.acquire()
        try: result=await self.run_action()
        finally: lease.release()
        self.assertEqual(self.names(),['amiga_bridge_reserve','amiga_bridge_status'])
        self.assertNotIn(self.gateway.token,json.dumps(result))
    async def test_idle_release(self):
        await self.own();result=await self.run_action('release')
        self.assertFalse(self.path.exists()); self.assertIsNone(self.gateway.token)
        self.assertIn('No task',result['note']);self.assertNotIn('amiga_run_script',self.names())
    async def test_foreign_owner_with_no_file_or_wrong_token(self):
        await self.own(); self.path.unlink()
        for saved in (None, {'url':DEFAULT_BRIDGE,'token':'wrong'}):
            if saved:self.path.write_text(json.dumps(saved))
            for action in ('release','enable'):
                with self.assertRaises(ConnectionError): await self.run_action(action,True)
                self.assertIsNotNone(self.gateway.token)
        self.assertNotIn('amiga_bridge_enable',self.names());self.assertNotIn('amiga_bridge_release',self.names())
    async def test_paused_and_missing_confirmation(self):
        await self.own();self.gateway.enabled=False
        for action in ('release','enable'):
            with self.assertRaises(ConnectionError):await self.run_action(action)
        self.assertTrue(self.path.exists());self.assertNotIn('amiga_bridge_enable',self.names())
    async def test_enable_only_with_explicit_inspection_and_valid_owner(self):
        await self.own();self.gateway.enabled=False
        original=self.session.call_tool
        async def call(name,args):
            if name=='amiga_bridge_enable':
                self.gateway.enabled=True;self.gateway.calls.append((name,args));return reply({})
            return await original(name,args)
        self.session.call_tool=call
        result=await self.run_action('enable',True)
        self.assertTrue(result['enabled']);self.assertTrue(self.path.exists())
        self.assertNotIn('amiga_bridge_release',self.names())
    async def test_active_queue_ports_and_file_lease_block_release(self):
        await self.own()
        for field,value in [('active','transfer'),('queued',1),('ports','TermicJob.fixture'),('ports','TermicCodexRelay')]:
            old=getattr(self.gateway,field);setattr(self.gateway,field,value)
            with self.assertRaises(ConnectionError):await self.run_action('release')
            setattr(self.gateway,field,old);self.assertTrue(self.path.exists())
        lease=FileLease(self.path);lease.acquire()
        try:
            with self.assertRaises(ConnectionError):await self.run_action('release')
        finally:lease.release()
        self.assertNotIn('amiga_bridge_release',self.names())
    async def test_timeout_and_failed_ports_retain_file(self):
        await self.own(); self.gateway.hang='amiga_list_ports'
        with self.assertRaises(TimeoutError):await self.run_action('release')
        self.gateway.hang=None;self.gateway.error='amiga_list_ports'
        with self.assertRaises(ConnectionError):await self.run_action('release')
        self.assertTrue(self.path.exists());self.assertNotIn('amiga_bridge_release',self.names())
    async def test_stale_file_only_removed_after_authoritative_idle_status(self):
        await self.own();self.gateway.token=None
        await self.run_action('release');self.assertFalse(self.path.exists())
        self.assertNotIn('amiga_bridge_release',self.names())
    async def test_other_endpoint_preserved(self):
        await self.own();self.path.write_text(json.dumps({'url':'http://example.invalid/mcp','token':'fixture'}))
        with self.assertRaises(ConnectionError):await self.run_action('release')
        self.assertTrue(self.path.exists());self.assertNotIn('amiga_bridge_resume',self.names())
