"""Use synthetic logins and an in-process local-model response."""
import json
import tempfile
import unittest
from pathlib import Path
from unittest.mock import AsyncMock,patch

from test_codex_relay import FakeBridge, job
from codex_relay import validate_job, job_workspace
from host_accounts import local_chat, route_for, Usage
from cli_relay import clean_env


class HostAccountTests(unittest.IsolatedAsyncioTestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        (self.root/'accounts.json').write_text(json.dumps(
            {'office':'codex','plain':'ollama','studio':'lmstudio','review':'claude'}))

    def test_unknown_alias_cannot_fall_back_to_shared_login(self):
        for label in ('office','missing','../','UPPER','review'):
            with self.assertRaises(ValueError):
                route_for(self.root,job()|dict(route=label))
        for bad in ['../codex','',None,'a'*32]:
            with self.assertRaises(ValueError):
                validate_job(job()|dict(route=bad))
        home=self.root/'accounts/office/codex'
        home.mkdir(parents=True)
        (home/'auth.json').write_text('{}')
        self.assertEqual(route_for(self.root,job()|dict(route='office')),('codex',home.parent))
        self.assertEqual(route_for(self.root,job()),('codex',self.root))
        self.assertEqual(clean_env('claude', self.root/'accounts/review')['CLAUDE_CONFIG_DIR'],
                         str(self.root/'accounts/review/claude'))

    def test_chat_workspaces(self):
        task=job()|dict(protocol=3,profile='dev',workspace='Work:Demo')
        self.assertNotEqual(job_workspace(self.root,task),job_workspace(self.root,task|dict(chat=2)))
        self.assertEqual(job_workspace(self.root,task),job_workspace(self.root,task|dict(chat=1)))
        for bad in [False,0,5,'3']:
            with self.assertRaises(ValueError):
                validate_job(task|dict(chat=bad))

    def test_usage_only_reports_measurements(self):
        usage=Usage()
        self.assertEqual(usage.fields(),{})
        usage.observe(dict(method='thread/tokenUsage/updated',params=dict(tokenUsage=dict(
            last=dict(totalTokens=901),total=dict(totalTokens=12345),modelContextWindow=2048))))
        usage.observe(dict(method='account/rateLimits/updated',params=dict(
            rateLimits=dict(primary=dict(usedPercent=10),secondary=dict(usedPercent=201)))))
        self.assertEqual(usage.fields(),{'usage':'Context 901/2048, Primary 10% used'})

    async def test_local_accounts_preserve_only_routed_history(self):
        for alias in ('plain','studio'):
            task=job()|dict(route=alias,model='fixture')
            for invalid in [dict(images=['one']),dict(effort='low'),dict(model='')]:
                with self.assertRaises(ValueError):
                    route_for(self.root,task|invalid)
            provider,folder=route_for(self.root,task)
            reply=AsyncMock(return_value=('Answer',dict(prompt_tokens=90,completion_tokens=7)))
            with patch('host_accounts.local_reply',reply):
                bridge=FakeBridge()
                self.assertTrue(await local_chat(bridge,task,folder,provider))
                self.assertEqual(bridge.frames[-1]['usage'],'90 in / 7 out')
                self.assertFalse(any(f['kind']=='tool' for f in bridge.frames))
                thread=bridge.frames[-2]['thread']
                self.assertTrue(await local_chat(FakeBridge(),task|dict(thread=thread),folder,provider))
                self.assertEqual(reply.await_args.args[2][-2]['content'],'Answer')
                self.assertFalse(await local_chat(FakeBridge(),task|dict(thread=thread,chat=2),folder,provider))
                self.assertEqual(reply.await_count,2)

    async def test_local_http_uses_loopback_and_refuses_redirects(self):
        import asyncio
        import httpx
        from host_accounts import LOCAL, local_reply
        seen = []

        async def respond(reader, writer):
            headers = (await reader.readuntil(b'\r\n\r\n')).decode().splitlines()
            size = next(int(h.split(':')[1]) for h in headers if h.lower().startswith('content-length:'))
            seen.append((headers[0], json.loads(await reader.readexactly(size))))
            if len(seen) == 1:
                body = b'{"choices":[{"message":{"content":"hello"}}],"usage":"unknown"}'
                writer.write(b'HTTP/1.1 200 OK\r\nContent-Length: %d\r\n\r\n' % len(body) + body)
            else:
                writer.write(b'HTTP/1.1 307 Temporary Redirect\r\nLocation: /other\r\nContent-Length: 0\r\n\r\n')
            await writer.drain()
            writer.close()
            await writer.wait_closed()

        server = await asyncio.start_server(respond, '127.0.0.1', 0)
        port = server.sockets[0].getsockname()[1]
        messages = [dict(role='user', content='Hi')]
        async with server:
            with patch.dict(LOCAL, ollama=port, lmstudio=port):
                self.assertEqual(await local_reply('ollama','tiny',messages), ('hello',{}))
                with self.assertRaises(httpx.HTTPStatusError):
                    await local_reply('lmstudio','tiny',messages)
        self.assertEqual(len(seen), 2)
        self.assertEqual(seen[0][0], 'POST /v1/chat/completions HTTP/1.1')
        self.assertEqual(seen[0][1]['messages'], messages)
        self.assertFalse(seen[0][1]['stream'])

    def test_missing_measurements_do_not_abort_an_answer(self):
        usage = Usage()
        usage.observe(dict(method='thread/tokenUsage/updated', params={'tokenUsage':{'last':1}}))
        usage.observe(dict(method='account/rateLimits/updated', params={'rateLimits':{'primary':'n/a'}}))
        usage.observe(dict(type='result', usage=[]))
        self.assertEqual(usage.fields(), {})

    async def test_dispatch_uses_separate_login_and_workspace_per_account(self):
        import asyncio
        from types import SimpleNamespace
        from codex_relay import dispatch_job
        aliases = ['office', 'second']
        (self.root/'accounts.json').write_text(json.dumps(dict.fromkeys(aliases, 'codex')))
        for name in aliases:
            home = self.root/'accounts'/name/'codex'
            home.mkdir(parents=True)
            (home/'auth.json').write_text(json.dumps({'test':name}))
        args = SimpleNamespace(state_dir=self.root, codex='fixture')
        seen = {}

        async def run(bridge, task, executable, home, work):
            await asyncio.sleep(0)
            identity = json.loads((home/'auth.json').read_text())['test']
            self.assertEqual(task['route'], identity)
            seen[identity] = work
            return True

        with patch('codex_relay.run_job', run):
            tasks = [validate_job(dict(job(), protocol=3, route=alias, profile='coder',
                                      workspace='Work:Demo', chat=2)) for alias in aliases]
            results = await asyncio.gather(*(dispatch_job(FakeBridge(), task, args) for task in tasks))
        self.assertEqual(results, [True, True])
        self.assertNotEqual(seen['office'], seen['second'])
        self.assertFalse((self.root/'codex').exists())
