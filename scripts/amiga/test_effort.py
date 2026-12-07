"""Provider effort validation and model-advertised Codex capabilities."""
import unittest
from pathlib import Path
from unittest.mock import AsyncMock
from codex_relay import codex_effort, validate_job
from cli_relay import command_for, job_env
from test_codex_relay import job

class EffortTests(unittest.IsolatedAsyncioTestCase):
    async def test_capabilities_paginate_and_refuse_unsupported(self):
        server=type('Server',(),{})()
        server.rpc=AsyncMock(side_effect=[{'data':[], 'nextCursor':'next'}, {'data':[
            {'model':'fixture-model','defaultReasoningEffort':'medium',
             'supportedReasoningEfforts':[{'reasoningEffort':'medium'},{'reasoningEffort':'high'}]}]}])
        self.assertEqual(await codex_effort(server,'fixture-model','high'),'high')
        self.assertEqual(server.rpc.call_args.args[1]['cursor'],'next')
        server.rpc=AsyncMock(return_value={'data':[{'model':'fixture-model',
            'defaultReasoningEffort':'medium','supportedReasoningEfforts':[{'reasoningEffort':'medium'}]}]})
        self.assertEqual(await codex_effort(server,'fixture-model',''),'medium')
        with self.assertRaisesRegex(ValueError,'does not advertise'):
            await codex_effort(server,'fixture-model','ultra')
        with self.assertRaisesRegex(ValueError,'Cannot verify'):
            await codex_effort(server,'unknown','high')

    async def test_claude_mapping_and_no_unsupported_provider_silence(self):
        for effort in ('low','medium','high','xhigh','max'):
            data=job();data.update(provider='claude',protocol=2,effort=effort,thread='abcd-1234')
            validate_job(data)
            command=command_for('claude','claude',data,Path('/fixture'),Path('/fixture/mcp.json'))
            self.assertEqual(command[command.index('--effort')+1],effort)
            self.assertIn('--resume',command)
            self.assertEqual(job_env('claude',Path('/fixture'),data)['CLAUDE_CODE_EFFORT_LEVEL'],effort)
        data['effort']='';self.assertNotIn('--effort',command_for('claude','claude',data,Path('/fixture'),Path('/fixture/mcp.json')))
        self.assertEqual(job_env('claude',Path('/fixture'),data)['CLAUDE_CODE_EFFORT_LEVEL'],'auto')
        for provider,effort in [('claude','ultra'),('cursor','high'),('codex','bogus'),('codex',None),('codex',1)]:
            data=job();data.update(provider=provider,protocol=2,effort=effort)
            with self.assertRaises(ValueError):validate_job(data)
