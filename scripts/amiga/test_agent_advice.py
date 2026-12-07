import asyncio
from pathlib import Path
import unittest
from unittest.mock import AsyncMock, patch

from agent_advice import Advice, NAME, guarded, prompt
from cli_relay import ToolServer, command_for
from codex_relay import dynamic_tools, validate_job
from test_codex_relay import job


class AdviceTests(unittest.IsolatedAsyncioTestCase):
    async def test_opt_in_bounds_and_two_consultation_limit(self):
        data = job()
        advice = Advice(data, 'codex')
        args = {'task': 'Review this C89 fragment', 'context': 'int x = 1;'}
        advice.codex = AsyncMock(return_value='No change needed')
        with self.assertRaises(ValueError): await advice(args)
        self.assertNotIn(NAME, [t['name'] for t in dynamic_tools(True)])
        data['advice'] = True
        validate_job(data)
        self.assertIn(NAME, [t['name'] for t in dynamic_tools(True, True)])
        for _ in range(2): self.assertEqual(await advice(args), 'No change needed')
        with self.assertRaises(ValueError): await advice(args)
        self.assertEqual(advice.codex.await_count, 2)
        for invalid in ({'task': '', 'context': ''}, {'task': 'x', 'context': 'x'*8193},
                        {'task': 'x', 'context': '', 'path': '/private'}, {'task': 'x', 'context': '\0'}):
            with self.assertRaises(ValueError): prompt(invalid)
        data.update(protocol=2, provider='cursor')
        with self.assertRaises(ValueError): validate_job(data)

    async def test_parent_stop_cancels_child(self):
        started, stopped = asyncio.Event(), asyncio.Event()
        async def child():
            try:
                started.set()
                await asyncio.Event().wait()
            finally: stopped.set()
        async def failure():
            await started.wait()
            raise ConnectionError('Amiga stopped')
        monitor = asyncio.create_task(failure())
        with self.assertRaisesRegex(ConnectionError, 'Amiga stopped'):
            await guarded(child(), monitor)
        self.assertTrue(stopped.is_set())

    async def test_claude_consultation_stays_on_host_and_counts_towards_budget(self):
        data = job(); data.update(provider='claude', protocol=2, advice=True, limit=1)
        mailbox = AsyncMock()
        server = ToolServer(mailbox, data)
        server.advice = AsyncMock(return_value='Review only')
        request = {'token': server.token, 'op': 'call', 'name': NAME,
                   'arguments': {'task': 'Review', 'context': 'code'}}
        self.assertEqual(await server.dispatch(request), 'Review only')
        mailbox.send.assert_not_awaited()
        with self.assertRaises(ValueError): await server.dispatch(request)
        self.assertEqual(server.advice.await_count, 1)
        command = command_for('claude', 'claude', data, Path('/tmp'), Path('/tmp/mcp.json'))
        self.assertIn('mcp__amiga__consult_agent', command[command.index('--allowedTools')+1])

    async def test_codex_child_has_no_tools_and_archives_only_its_thread(self):
        data = job(); data.update(advice=True)
        fake = AsyncMock()
        fake.rpc.side_effect = [{'thread': {'id': 'aaaa'}}, {'turn': {'id': 'bbbb'}}, {}, {}]
        fake.events.get.side_effect = [
            {'id': 7, 'method': 'item/tool/call', 'params': {'tool': 'read_file'}},
            {'method': 'item/completed', 'params': {'threadId': 'aaaa', 'turnId': 'bbbb',
                'item': {'type': 'agentMessage', 'text': 'Review complete'}}},
            {'method': 'turn/completed', 'params': {'turn': {'id': 'bbbb', 'status': 'completed'}}}]
        with patch('codex_relay.Codex', return_value=fake):
            answer = await Advice(data, 'codex', home=Path('/private'), work=Path('/empty'))(
                {'task': 'Review', 'context': ''})
        self.assertEqual(answer, 'Review complete')
        config = fake.rpc.call_args_list[0].args[1]
        self.assertEqual(config['dynamicTools'], [])
        self.assertEqual(config['approvalPolicy'], 'never')
        fake.send.assert_awaited_once()
        self.assertIn('error', fake.send.call_args.args[0])
        self.assertEqual(fake.rpc.call_args_list[-1].args, ('thread/archive', {'threadId': 'aaaa'}))
        fake.close.assert_awaited_once()


if __name__ == '__main__': unittest.main()
