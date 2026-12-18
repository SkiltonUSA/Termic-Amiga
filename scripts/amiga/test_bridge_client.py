"""Synthetic reservation and endpoint migration checks, with no hardware calls."""
import asyncio
import contextlib
import io
import json
import os
from pathlib import Path
import sys
import tempfile
from types import SimpleNamespace as NS
import unittest
from unittest.mock import patch
from bridge_client import ClientSession, DEFAULT_BRIDGE, capture_png, reservation_directory, failed_tool_reply


class ReservationDirectoryTests(unittest.TestCase):
    def test_linux_uses_private_state_and_rejects_relative_xdg_path(self):
        # sys.platform selects the branch; pathlib still uses the real host's
        # path flavour. A drive-less POSIX fixture is not absolute on Windows.
        home = Path.cwd() / 'fixture-home'
        with patch('sys.platform', 'linux'), patch.object(Path, 'home', return_value=home):
            with patch.dict(os.environ, {'XDG_STATE_HOME': str(home / 'state')}):
                self.assertEqual(reservation_directory(), home / 'state/Termic-Amiga/bridge-reservations')
            for invalid in ('', 'relative'):
                with patch.dict(os.environ, {'XDG_STATE_HOME': invalid}):
                    self.assertEqual(reservation_directory(), home / '.local/state/Termic-Amiga/bridge-reservations')

    def test_mac_and_windows_keep_existing_locations(self):
        with patch('sys.platform', 'darwin'), patch.object(Path, 'home', return_value=Path('/Users/alice')):
            self.assertEqual(reservation_directory(), Path('/Users/alice/Library/Application Support/Termic-Amiga/bridge-reservations'))
        with patch('sys.platform', 'win32'), patch.dict(os.environ, {'LOCALAPPDATA': '/local/appdata'}):
            self.assertEqual(reservation_directory(), Path('/local/appdata/Termic-Amiga/bridge-reservations'))


def reply(value, error=False):
    return NS(isError=error, content=[NS(text=json.dumps(value) if isinstance(value, dict) else value)])


class Backend:
    def __init__(self):
        self.calls = []
        self.name = 'Amiga-MCP'
        self.state = dict(enabled=True, active=None, queued=0, reservation=None)
        self.ports = ''
        self.closed = False
        self.failed = None

    async def __aenter__(self): return self
    async def __aexit__(self, *args): self.closed = True
    async def initialize(self): return NS(serverInfo=NS(name=self.name))
    async def call_tool(self, name, args=None, **kwargs):
        self.calls.append((name, args))
        if name == self.failed: return reply('synthetic failure', True)
        if name == 'amiga_bridge_status': return reply(self.state)
        if name == 'amiga_bridge_reserve':
            if self.state['reservation']: return reply('already reserved', True)
            self.state['reservation'] = {'label': 'test'}
            return reply({'token': 'synthetic-token'})
        if name == 'amiga_bridge_resume':
            return reply({}, args['token'] != 'synthetic-token')
        if name == 'amiga_bridge_release':
            self.state['reservation'] = None
            return reply({})
        if name == 'amiga_list_ports': return reply(self.ports)
        return reply('ok')


class ToolReplyTests(unittest.TestCase):
    def test_transport_error_markers_share_one_policy(self):
        for body in ('ERROR: failed', 'Error: failed', '[ERROR] failed',
                     'ERR|READFILE|failed', 'Timeout waiting for reply',
                     '[STILL RUNNING] command', 'Cannot read remote file',
                     '[OK]\nError: script failed'):
            with self.subTest(body=body):
                self.assertTrue(failed_tool_reply(reply(body)))
        self.assertTrue(failed_tool_reply(reply('opaque failure', error=True)))

    def test_file_contents_are_not_transport_errors(self):
        from test_bridge_mailbox import dump
        for body in ('[STILL RUNNING]', 'ERROR:', 'Error:', 'Timeout', 'ERR|'):
            with self.subTest(body=body):
                self.assertFalse(failed_tool_reply(reply(dump(body.encode(), 0))))
        self.assertFalse(failed_tool_reply(reply('Task output mentions [STILL RUNNING] as text')))


class ReservationTests(unittest.IsolatedAsyncioTestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.path = Path(self.temp.name) / 'reservation.json'
        self.backend = Backend()
        self.mock = patch('mcp.ClientSession', return_value=self.backend)
        self.mock.start(); self.addCleanup(self.mock.stop)

    def session(self): return ClientSession(None, None, reservation_path=self.path)

    async def test_idle_reads_do_not_reserve(self):
        async with self.session() as session:
            await session.initialize()
            await session.call_tool('amiga_list_dir', {'path': 'T:'})
        self.assertFalse(self.path.exists())
        self.assertEqual([c[0] for c in self.backend.calls], ['amiga_list_dir'])

    async def test_write_reserves_once_and_normal_exit_releases(self):
        async with self.session() as session:
            await session.initialize()
            await asyncio.gather(session.call_tool('amiga_write_file', {}), session.call_tool('amiga_checksum', {}))
            self.assertEqual(json.loads(self.path.read_text())['token'], 'synthetic-token')
            if os.name != 'nt': self.assertEqual(self.path.stat().st_mode & 0o777, 0o600)
        names = [c[0] for c in self.backend.calls]
        self.assertEqual(names.count('amiga_bridge_reserve'), 1)
        self.assertEqual(names[-1], 'amiga_bridge_release')
        self.assertFalse(self.path.exists())

    async def test_recovered_checksum_error_does_not_strand_reservation(self):
        from codex_relay import Bridge
        original = self.backend.call_tool
        replies = iter(('Error: T:fixture-unrelated-reader',
                        'File: Termic:Relay/message\nCRC32: 352441C2\nSize: 3 bytes'))
        async def checksum(name, args=None, **kwargs):
            result = await original(name, args, **kwargs)
            return reply(next(replies)) if name == 'amiga_checksum' else result
        self.backend.call_tool = checksum
        async with self.session() as session:
            await session.initialize()
            await session.call_tool('amiga_write_file', {})
            bridge = Bridge(DEFAULT_BRIDGE)
            bridge.session = session
            await bridge.verify_file('message', b'abc')
        self.assertFalse(self.path.exists())
        self.assertFalse(session.uncertain)
        self.assertEqual([name for name, _ in self.backend.calls].count('amiga_checksum'), 2)

    async def test_queued_call_waits_for_session_before_starting_deadline(self):
        from codex_relay import Bridge
        async with self.session() as session:
            await session.initialize()
            session.operation_timeout = .02
            bridge = Bridge(DEFAULT_BRIDGE)
            bridge.session = session
            await session.lock.acquire()
            task = asyncio.create_task(bridge.call('amiga_ping', {}))
            try:
                # A prior transfer may occupy the session longer than this
                # request's operation budget plus the former outer margin.
                await asyncio.sleep(5.1)
                self.assertEqual(self.backend.calls, [])
                session.lock.release()
                self.assertEqual(await task, 'ok')
            finally:
                if session.lock.locked():
                    session.lock.release()
                await asyncio.gather(task, return_exceptions=True)

    async def test_bridge_still_times_out_an_inflight_request_once(self):
        from codex_relay import Bridge
        original = self.backend.call_tool
        async def blocked(name, args=None, **kwargs):
            await original(name, args, **kwargs)
            await asyncio.Event().wait()
        self.backend.call_tool = blocked
        with self.assertRaises(TimeoutError):
            async with self.session() as session:
                await session.initialize()
                session.operation_timeout = .01
                bridge = Bridge(DEFAULT_BRIDGE)
                bridge.session = session
                await bridge.call('amiga_ping', {})
        self.assertEqual([name for name, _ in self.backend.calls], ['amiga_ping'])
        self.assertTrue(session.uncertain)
        self.assertTrue(self.backend.closed)

    async def test_plain_exit_checks_idle_once(self):
        async with self.session() as session:
            await session.initialize()
            await session.call_tool('amiga_write_file', {})
        self.assertEqual([name for name, _ in self.backend.calls], [
            'amiga_bridge_reserve', 'amiga_write_file',
            'amiga_bridge_status', 'amiga_list_ports', 'amiga_bridge_release'])
        self.assertFalse(self.path.exists())

    async def test_reading_error_markers_does_not_strand_reservation(self):
        from test_bridge_mailbox import dump
        original = self.backend.call_tool
        async def read(name, args=None, **kwargs):
            if name == 'amiga_read_file':
                return reply(dump(b'[STILL RUNNING]', 0))
            return await original(name, args, **kwargs)
        self.backend.call_tool = read
        async with self.session() as session:
            await session.initialize()
            await session.call_tool('amiga_write_file', {})
            await session.call_tool('amiga_read_file', {'path': 'T:fixture'})
        self.assertFalse(self.path.exists())
        self.assertIsNone(self.backend.state['reservation'])

    async def test_uncertain_exit_retains_and_next_session_resumes(self):
        session = self.session()
        await session.__aenter__(); await session.initialize()
        await session.call_tool('amiga_write_file', {})
        output = io.StringIO()
        with contextlib.redirect_stderr(output):
            await session.__aexit__(TimeoutError, TimeoutError(), None)
        self.assertTrue(self.path.exists())
        self.assertNotIn('synthetic-token', output.getvalue())
        self.assertTrue(self.backend.closed)
        async with self.session() as second:
            await second.initialize()
            self.assertEqual(second.token, 'synthetic-token')
        self.assertIn('amiga_bridge_resume', [c[0] for c in self.backend.calls])
        self.assertFalse(self.path.exists())

    async def test_busy_disabled_and_workers_retain_lease(self):
        session = self.session(); await session.initialize()
        await session.call_tool('amiga_write_file', {})
        for field, value in [('enabled', False), ('active', {'tool': 'test'}), ('queued', 1)]:
            old = self.backend.state[field]; self.backend.state[field] = value
            self.assertFalse(await session.release_if_idle())
            self.backend.state[field] = old
        self.backend.ports = 'TermicJob.fixture'
        self.assertFalse(await session.release_if_idle())
        self.backend.ports = ''
        self.backend.failed = 'amiga_list_ports'
        self.assertFalse(await session.release_if_idle())
        self.assertTrue(self.path.exists())
        self.assertNotIn('amiga_bridge_enable', [c[0] for c in self.backend.calls])
        self.backend.failed = None
        self.assertTrue(await session.release_if_idle())

    async def test_other_owner_blocks_write_without_resume_or_release(self):
        self.backend.state['reservation'] = {'label': 'other client'}
        session = self.session(); await session.initialize()
        with self.assertRaises(ConnectionError): await session.call_tool('amiga_write_file', {})
        self.assertEqual([c[0] for c in self.backend.calls], ['amiga_bridge_reserve'])
        self.assertFalse(self.path.exists())

    async def test_wrong_recovery_token_and_endpoint_fail_closed(self):
        self.backend.state['reservation'] = {'label': 'other client'}
        self.path.write_text(json.dumps({'url': DEFAULT_BRIDGE, 'token': 'wrong'}))
        with self.assertRaises(ConnectionError): await self.session().initialize()
        self.assertTrue(self.path.exists())
        self.path.write_text(json.dumps({'url': 'http://localhost:12345/mcp', 'token': 'synthetic-token'}))
        with self.assertRaises(ConnectionError): await self.session().initialize()
        self.assertNotIn('amiga_bridge_release', [c[0] for c in self.backend.calls])

    async def test_direct_backend_is_rejected_without_hardware_calls(self):
        self.backend.name = 'fixture-mailbox'
        with self.assertRaisesRegex(ConnectionError, 'reservation gateway'):
            async with self.session() as session:
                await session.initialize()
        self.assertEqual(self.backend.calls, [])

    async def test_screenshot_rejects_incomplete_transfer(self):
        from unittest.mock import AsyncMock
        session = NS(call_tool=AsyncMock(return_value=reply('Screenshot saved: /tmp/fixture.png (20x30, RLE, 29 rows received)')))
        with self.assertRaises(RuntimeError): await capture_png(session, self.path, 'Fixture')
        self.assertFalse(self.path.exists())


class ConfigTests(unittest.TestCase):
    def test_old_local_endpoint_migrates_custom_endpoint_preserved(self):
        sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'proxy'))
        import app
        with tempfile.TemporaryDirectory() as temp:
            state = Path(temp)
            for url, expected in [('http://127.0.0.1:55010/mcp', DEFAULT_BRIDGE),
                                  ('http://localhost:55010/mcp/', DEFAULT_BRIDGE),
                                  ('http://localhost:12345/mcp', 'http://localhost:12345/mcp')]:
                (state/'proxy.json').write_text(json.dumps({'bridge': url, 'autostart': False, 'claude': 'fixture-claude'}))
                actual = app.read_config(state)
                self.assertEqual(actual['bridge'], expected)
                self.assertFalse(actual['autostart'])
                self.assertEqual(actual['claude'], 'fixture-claude')


class StdioIdleTests(unittest.IsolatedAsyncioTestCase):
    def test_connector_pins_a_safe_profile(self):
        import argparse
        from mcp_bridge import native_command
        self.assertEqual(native_command('default'), 'Termic:TermicMCP')
        self.assertEqual(native_command('Work-2'), 'Termic:TermicMCP --profile work-2')
        for invalid in ('', '../work', '2nd', 'work --stdio', 'x'*21, 'work\n', 'münchen'):
            with self.assertRaises(argparse.ArgumentTypeError):
                native_command(invalid)

    async def test_waiting_client_releases_after_async_job_finishes(self):
        import mcp_bridge
        from unittest.mock import AsyncMock
        ready = asyncio.Event()
        calls = []
        async def read(*args):
            await ready.wait()
            return b'fixture request\n'
        async def release():
            calls.append(True)
            ready.set()
            return True
        bridge = NS(release_if_idle=release)
        with patch('asyncio.to_thread', new=read):
            self.assertEqual(await mcp_bridge.read_request(bridge), b'fixture request\n')
        self.assertEqual(len(calls), 1)

    async def test_failed_idle_check_keeps_stdin_and_does_not_leak_details(self):
        import mcp_bridge
        ready = asyncio.Event()
        async def read(*args):
            await ready.wait()
            return b''
        async def release():
            ready.set()
            raise ConnectionError('synthetic-private-detail')
        output = io.StringIO()
        with patch('asyncio.to_thread', new=read), contextlib.redirect_stderr(output):
            self.assertEqual(await mcp_bridge.read_request(NS(release_if_idle=release)), b'')
        self.assertNotIn('synthetic-private-detail', output.getvalue())
