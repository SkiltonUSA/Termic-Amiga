import unittest
from pathlib import Path
from unittest.mock import AsyncMock
from codex_relay import codex_session,validate_job
from cli_relay import command_for
from test_codex_relay import job

class SessionFork(unittest.IsolatedAsyncioTestCase):
    async def test_codex_pins_source_and_preserves_tool_limits(self):
        data=job();data.update(thread='abcd-1234',fork_session=True)
        validate_job(data)
        server=type('Server',(),{})();server.rpc=AsyncMock(return_value={'thread':{'id':'cafe-5678'}})
        config={'approvalPolicy':'never','sandbox':'read-only','developerInstructions':'Only Amiga tools'}
        response=await codex_session(server,data,config)
        self.assertNotEqual(response['thread']['id'],data['thread'])
        server.rpc.assert_awaited_once_with('thread/fork',{**config,'threadId':'abcd-1234','excludeTurns':True})
        server.rpc=AsyncMock(return_value={'thread':{'id':'abcd-1234'}})
        with self.assertRaisesRegex(ValueError,'separate conversation'):await codex_session(server,data,config)
        data['fork_session']=False
        await codex_session(server,data,config)
        self.assertEqual(server.rpc.call_args.args[0],'thread/resume')

    async def test_claude_fork_requires_resume_and_rejects_unsupported_provider(self):
        data=job();data.update(protocol=2,provider='claude',thread='abcd-1234',fork_session=True)
        validate_job(data)
        command=command_for('claude','claude',data,Path('/fixture'),Path('/fixture/mcp.json'))
        self.assertIn('--fork-session',command);self.assertIn('--resume',command)
        data['thread']=''
        self.assertNotIn('--fork-session',command_for('claude','claude',data,Path('/fixture'),Path('/fixture/mcp.json')))
        for provider,value in [('cursor',True),('codex','yes'),('claude',1)]:
            data.update(provider=provider,fork_session=value)
            with self.assertRaises(ValueError):validate_job(data)
