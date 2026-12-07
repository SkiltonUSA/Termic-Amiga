#!/usr/bin/env python3
"""The existing multi-client gateway with owner-approved MCP authentication.

Uses the upstream instance lock, backend, reservation state and queue unchanged.
Never launch beside the legacy gateway for the same backend.
"""
import argparse
from pathlib import Path
import uvicorn
from amiga_mcp.__main__ import instance_lock
from amiga_mcp.backend import DevBench
from amiga_mcp.server import create_app
from mcp_access import AccessStore
from mcp_authorization import protect_gateway


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--state', required=True, type=Path)
    parser.add_argument('--access-state', required=True, type=Path)
    args = parser.parse_args()
    backend_url = 'http://127.0.0.1:55010/mcp'
    with instance_lock(backend_url):
        gateway = create_app(DevBench(backend_url), args.state, capacity=32,
                             queue_timeout=30, max_sessions=64)
        app = protect_gateway(gateway, AccessStore(args.access_state))
        # Authorization codes/tickets are query parameters: do not log URLs.
        uvicorn.run(app, host='127.0.0.1', port=55110, log_level='info', access_log=False)


if __name__ == '__main__':
    main()
