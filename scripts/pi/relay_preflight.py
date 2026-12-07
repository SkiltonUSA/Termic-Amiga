#!/usr/bin/env python3
"""Inspect a Pi/A314 relay without opening an AmigaBridge connection.

This does not enable interfaces, install packages, restart services or change
routes. A successful ping proves IP connectivity, not MCP readiness.
"""
import argparse
import ipaddress
import json
import platform
import shlex
import subprocess
from pathlib import Path


def command(args, timeout=15):
    try:
        result = subprocess.run(args, stdin=subprocess.DEVNULL,
                                capture_output=True, text=True, timeout=timeout)
        return {'exit': result.returncode, 'output': result.stdout[-8000:],
                'error': result.stderr[-2000:]}
    except subprocess.TimeoutExpired:
        return {'exit': None, 'error': 'timeout'}
    except OSError as error:
        return {'exit': None, 'error': str(error)}


def ethernet_python(config):
    """Use the configured service interpreter, not the login Python."""
    matches = []
    for line in config.splitlines():
        words = shlex.split(line, comments=True)
        if words and words[0] == 'ethernet':
            if len(words) != 3 or not Path(words[1]).is_absolute():
                raise ValueError('Unsupported ethernet service configuration')
            matches.append(words[1])
    if len(matches) != 1:
        raise ValueError('Expected exactly one ethernet service')
    return matches[0]


def inspect(amiga, config, python):
    address = ipaddress.IPv4Address(amiga)
    if address.is_unspecified or address.is_multicast or address.is_loopback:
        raise ValueError('Use the Amiga interface IPv4 address')
    result = {'machine': platform.machine(), 'python': platform.python_version(),
              'amiga': str(address), 'mcp_verified': False}
    try:
        interpreter = ethernet_python(config.read_text())
        result['a314_pytun'] = command([interpreter, '-c', 'import pytun; print("available")'])
    except (OSError, ValueError) as error:
        result['a314_pytun'] = {'exit': None, 'error': str(error)}
    result['link'] = command(['ip', '-j', 'address', 'show', 'tap0'])
    result['ping'] = command(['ping', '-n', '-I', 'tap0', '-c', '3', '-W', '2', str(address)])
    result['worker'] = command(['systemctl', '--user', 'is-active', 'termic-pi'])
    # Execute native imports: finding an ARM wheel does not prove CPU compatibility.
    result['gateway_imports'] = command([str(python), '-c',
        'import mcp, httpx, starlette, uvicorn, pydantic_core; print("available")'], timeout=45)
    result['ip_link_verified'] = result['ping'].get('exit') == 0
    result['status'] = 'ready_for_gateway_test' if (
        result['ip_link_verified'] and result['a314_pytun'].get('exit') == 0
        and result['gateway_imports'].get('exit') == 0) else 'prerequisites_missing'
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--amiga', required=True, help='Amiga A314 interface IPv4')
    parser.add_argument('--config', type=Path, default=Path('/etc/opt/a314/a314d.conf'))
    parser.add_argument('--python', type=Path, required=True, help='Candidate gateway venv Python')
    parser.add_argument('--receipt', type=Path, required=True)
    args = parser.parse_args()
    result = inspect(args.amiga, args.config, args.python)
    args.receipt.write_text(json.dumps(result, indent=2) + '\n')
    print(result['status'])
    return 0 if result['status'] == 'ready_for_gateway_test' else 1


if __name__ == '__main__':
    raise SystemExit(main())
