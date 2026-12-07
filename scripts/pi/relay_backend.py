#!/usr/bin/env python3
"""Loopback-only, hardware-only DevBench launcher for the Pi relay.

Stop the previous backend's Amiga connection before starting this process.
The Amiga-MCP gateway, not this backend, is the client-facing service.
"""
import argparse
from contextlib import contextmanager
import fcntl
import ipaddress
import logging
from pathlib import Path
from types import SimpleNamespace


@contextmanager
def ownership(path):
    path.parent.mkdir(parents=True, exist_ok=True, mode=0o700)
    with path.open('a') as lock:
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError:
            raise RuntimeError('Another Pi relay backend owns this target') from None
        yield


def create_backend(address, state, port):
    from amiga_devbench import server
    from amiga_devbench.config import DevBenchConfig
    state.mkdir(parents=True, exist_ok=True, mode=0o700)
    config = DevBenchConfig(
        project_root=str(state.resolve()), deploy_dir=str((state / 'staging').resolve()),
        serial_mode='tcp', serial_host=address, serial_port=2345,
        server_port=port, gdb_port=port + 2, simulator=False,
        emulator_auto_start=False, fsuae_rpc_enabled='off',
        crash_handler_auto_enable=False, llm_enabled=False,
    )
    app = server.create_app(SimpleNamespace(simulator=False), config)
    server._deployer._force_bridge = True
    return app


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--amiga', required=True, type=ipaddress.IPv4Address)
    parser.add_argument('--state', required=True, type=Path)
    parser.add_argument('--port', type=int, default=55010)
    args = parser.parse_args()
    if not 1024 <= args.port <= 65533 or args.port in (55108, 55110):
        parser.error('Backend/GDB ports must be unprivileged and distinct from gateway 55110')
    if args.amiga.is_unspecified or args.amiga.is_multicast or args.amiga.is_loopback:
        parser.error('Use the Amiga interface address')
    import uvicorn
    logging.basicConfig(level=logging.INFO)
    lock = Path.home() / '.local/state/termic-relay' / (str(args.amiga) + '.lock')
    with ownership(lock):
        app = create_backend(str(args.amiga), args.state, args.port)
        # Do not use upstream run(): it kills a machine-global PID and binds
        # on every interface. All backend HTTP and GDB access stays local.
        uvicorn.run(app, host='127.0.0.1', port=args.port, log_level='info')


if __name__ == '__main__':
    main()
