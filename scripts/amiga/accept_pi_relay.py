#!/usr/bin/env python3
"""Run on the Pi or a host adapter after an exclusive backend cutover.

Uses the shared gateway; does not open an additional AmigaBridge TCP connection.
Output must be private local storage, because it also holds reservation recovery.
"""
import argparse
import asyncio
from contextlib import AsyncExitStack
import hashlib
import json
from pathlib import Path
import uuid

from mcp.client.streamable_http import streamablehttp_client
from bridge_client import AcceptanceRun, ClientSession, DEFAULT_BRIDGE, bridge_endpoint, text, failed_tool_reply


async def check(output, server=DEFAULT_BRIDGE):
    server = bridge_endpoint(server)
    output.mkdir(parents=True, exist_ok=True, mode=0o700)
    async with AcceptanceRun(output, server) as run, AsyncExitStack() as stack:
        sessions = []
        for index in range(2):
            read, write, _ = await stack.enter_async_context(streamablehttp_client(server))
            client = await stack.enter_async_context(ClientSession(
                read, write, bridge_url=server,
                reservation_path=run.path if index == 0 else output / 'unused-token.json'))
            await client.initialize()
            sessions.append(client)
        owner, other = sessions
        # The operator has stopped the previous backend before this test.
        await owner.control('amiga_bridge_enable', {'confirmed_idle': True})
        replies = await asyncio.gather(*(s.call_tool('amiga_ping', {}) for s in sessions))
        assert all(not failed_tool_reply(r) and 'Amiga alive' in text(r) for r in replies)
        await owner.acquire()
        rejected = await other.session.call_tool('amiga_ping', {})
        assert rejected.isError and 'reserved' in text(rejected).lower()
        async def call(name, arguments):
            reply = await owner.call_tool(name, arguments)
            if failed_tool_reply(reply):
                raise RuntimeError(name + ': ' + text(reply))
            return text(reply)
        # Both strings previously triggered the gateway's substring-based pause.
        command = await call('amiga_run_script', {
            'script': 'Echo "TERMIC_RELAY_OK timeout"', 'timeout': 10})
        assert 'TERMIC_RELAY_OK timeout' in command
        assert (await owner.control('amiga_bridge_status', {}))['enabled']
        payload = b'Termic relay acceptance: timeout is file data.\n' + bytes(range(256))
        source, received = output / 'source.bin', output / 'received.bin'
        source.write_bytes(payload)
        target = 'T:TermicRelay-' + uuid.uuid4().hex[:12] + '.bin'
        # Record the owned temporary file before the first write so an operator
        # can inspect and clean it after a lost response without replaying writes.
        (output / 'transfer.json').write_text(json.dumps({
            'amiga_path': target, 'sha256': hashlib.sha256(payload).hexdigest(),
            'bytes': len(payload)}, indent=2))
        pushed = await call('amiga_push_file', {'local_path': str(source.resolve()), 'amiga_path': target})
        assert 'CRC32 verified' in pushed
        await call('amiga_pull_file', {'amiga_path': target, 'local_path': str(received.resolve())})
        assert received.read_bytes() == payload
        await call('amiga_read_file', {'path': target, 'offset': 0, 'size': len(payload)})
        assert (await owner.control('amiga_bridge_status', {}))['enabled']
        await call('amiga_run_script', {'script': 'Delete ' + target, 'timeout': 10})
        run.passed = {'two_clients': True, 'reservation_isolation': True,
                      'cli': True, 'payload_keywords_do_not_pause': True,
                      'file_roundtrip_sha256': hashlib.sha256(payload).hexdigest(),
                      'test_file_removed': True}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--server', default=DEFAULT_BRIDGE, help='Gateway or host adapter MCP URL')
    args = parser.parse_args()
    asyncio.run(check(args.output, args.server))
