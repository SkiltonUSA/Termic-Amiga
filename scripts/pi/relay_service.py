#!/usr/bin/env python3
"""Supervise one backend/gateway pair; restart as a pair, always paused."""
import argparse
import asyncio
import json
import os
from pathlib import Path
import signal
import sys
import urllib.request


async def ready(process, stopping, timeout=240):
    def probe():
        with urllib.request.urlopen('http://127.0.0.1:55010/api/status', timeout=2) as response:
            return isinstance(json.load(response), dict)
    end = asyncio.get_running_loop().time() + timeout
    while asyncio.get_running_loop().time() < end:
        if stopping.is_set():
            raise asyncio.CancelledError()
        if process.returncode is not None:
            raise RuntimeError('Relay backend exited before becoming ready')
        try:
            if await asyncio.to_thread(probe):
                return
        except (OSError, ValueError):
            pass
        await asyncio.sleep(1)
    raise RuntimeError('Relay backend startup deadline expired')


async def stop(process):
    if process and process.returncode is None:
        process.terminate()
        try:
            await asyncio.wait_for(process.wait(), 15)
        except TimeoutError:
            process.kill()
            await process.wait()


async def serve(program, state, amiga, paired=False):
    stopping = asyncio.Event()
    loop = asyncio.get_running_loop()
    for number in (signal.SIGTERM, signal.SIGINT):
        loop.add_signal_handler(number, stopping.set)
    environment = dict(os.environ, PYTHONPATH=str(program/'backend') + ':' + str(program/'gateway/src'))
    backend = gateway = None
    tasks = []
    try:
        backend = await asyncio.create_subprocess_exec(sys.executable, str(program/'relay_backend.py'),
            '--amiga', amiga, '--state', str(state/'backend'), env=environment)
        await ready(backend, stopping)
        command = [sys.executable, str(program/'paired_gateway.py'), '--access-state', str(state/'access')] if paired else [sys.executable, '-m', 'amiga_mcp']
        gateway = await asyncio.create_subprocess_exec(*command,
            '--state', str(state/'reservation.json'), env=environment)
        tasks = [asyncio.create_task(backend.wait()), asyncio.create_task(gateway.wait()),
                 asyncio.create_task(stopping.wait())]
        await asyncio.wait(tasks, return_when=asyncio.FIRST_COMPLETED)
        if not stopping.is_set():
            raise RuntimeError('Relay child exited; restarting the pair requires a fresh paused gateway')
    except asyncio.CancelledError:
        if not stopping.is_set():
            raise
    finally:
        # Close the gateway's persistent MCP session before stopping its backend.
        await stop(gateway)
        await stop(backend)
        for task in tasks:
            task.cancel()
        await asyncio.gather(*tasks, return_exceptions=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--program', type=Path, required=True)
    parser.add_argument('--state', type=Path, required=True)
    parser.add_argument('--amiga', required=True)
    parser.add_argument('--paired', action='store_true', help='Require owner-approved OAuth clients')
    args = parser.parse_args()
    asyncio.run(serve(args.program, args.state, args.amiga, args.paired))
