# Studio313, Dominic Skilton - 2026-12-08
# - Verify native scheduling and Pi review with isolated test data.
# - Preserve recovery evidence instead of replaying uncertain work.
# Licence: AGPL-3.0-or-later; see LICENSE.
"""The native fixture must be launched as a Shell script, not JSON text."""
import unittest
from unittest.mock import AsyncMock
from accept_schedule import write_launch

class LaunchTests(unittest.IsolatedAsyncioTestCase):
    async def test_script_contains_real_lines_and_is_verified_before_launch(self):
        bridge = AsyncMock()
        stage = 'Projects:Fixture/Acceptance/schedule'
        await write_launch(bridge, stage)
        name, args = bridge.call.call_args.args
        self.assertEqual(name, 'amiga_write_file')
        raw = bytes.fromhex(args['hex_data'])
        self.assertEqual(args['path'], stage + '/launch')
        self.assertEqual(args['offset'], 0)
        self.assertEqual(raw.decode().splitlines(), [
            'Stack 262144', stage + '/ScheduleCheck ' + stage])
        bridge.verify_file.assert_awaited_once_with('launch', raw)

    async def test_client_uses_private_requests_without_replaying_creates(self):
        import json
        import tempfile
        from pathlib import Path
        from accept_schedule import check_schedule_client
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            bridge = AsyncMock()
            bridge.entries.return_value = {'client.done': 8}
            def response():
                body = json.dumps(dict(id='3',status='paused'))
                return json.dumps(dict(result=dict(isError=False,content=[dict(text=body)])))
            bridge.read_many.return_value = {'created.json':response(),'paused.json':response(),
                'enabled.json':json.dumps(dict(id='3',status='enabled')),
                'active.json':'[{"enabled":true,"due_local":"2090-01-02 09:15"}]',
                'state.json':'[{"enabled":false,"due_local":"2090-01-02 09:15","runs":0,"repeat":"daily"}]',
                'drafted.json':json.dumps(dict(id='4',status='paused'))}
            stage='Work:Fixture/Acceptance/schedule'
            await check_schedule_client(bridge,stage,root)
            self.assertEqual(bridge.write.await_args_list[0].args[1]['params']['name'],'schedule_create')
            self.assertEqual(bridge.call.await_args_list[-1].args[0],'amiga_launch')
            script=bridge.verify_file.await_args.args[1].decode('ascii')
            self.assertIn('ScheduleClient --request create.json --reply created.json',script)
            self.assertIn('Echo >client.done finished',script)
            (root/'client-pass').unlink()
            await check_schedule_client(bridge,stage,root)
            self.assertEqual(bridge.call.await_count,2)
            self.assertEqual(bridge.write.await_count,3)

    async def test_resume_waits_after_close_without_sending_it_twice(self):
        import hashlib
        import json
        from pathlib import Path
        import tempfile
        from types import SimpleNamespace
        from unittest.mock import patch
        from accept_schedule import main
        from bridge_client import DEFAULT_BRIDGE
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            fixture, probe = root / 'fixture', root / 'probe'
            fixture.write_bytes(b'fixture'); probe.write_bytes(b'probe')
            (root / 'fixture.json').write_text(json.dumps({'stage': 'Projects:Fixture/Acceptance/schedule',
                'sha256': {'ScheduleCheck': hashlib.sha256(b'fixture').hexdigest(),
                           'ChromeProbe': hashlib.sha256(b'probe').hexdigest()}}))
            (root / 'launch-attempt').touch(); (root / 'schedule.png').write_bytes(b'existing capture')
            (root / 'console-ports.json').write_text('[]')
            # AcceptanceRun needs the saved non-secret recovery pointer for resume.
            (root / 'bridge-recovery.json').write_text(json.dumps({
                'url': DEFAULT_BRIDGE, 'reservation_file': str(root / 'recovery.json')}))
            bridge = AsyncMock(); bridge.session = SimpleNamespace()
            bridge.__aenter__.return_value = bridge
            bridge.read_many.side_effect = [
                {'window.ready': 'READY', 'window.result': None, 'progress.txt': None, 'window.close': None},
                {'window.ready': 'READY', 'window.result': None, 'progress.txt': None, 'window.close': 'close'},
                {'window.ready': 'READY', 'window.result': 'PASS line=0 closed=1', 'progress.txt': None, 'window.close': 'close'}]
            bridge.call.return_value = 'Public Message Ports (0):'
            args = SimpleNamespace(output=root, fixture=fixture, probe=probe, resume=True,
                                   server=DEFAULT_BRIDGE, kind='schedule')
            with patch('accept_schedule.Bridge', return_value=bridge), patch('accept_schedule.asyncio.sleep', new=AsyncMock()):
                await main(args)
            bridge.write.assert_awaited_once_with('window.close', 'close')
            self.assertTrue(json.loads((root / 'passed.json').read_text())['native_assertions'])
