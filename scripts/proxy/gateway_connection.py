"""Verify discovery through the owner's existing pinned SSH transport, then pair."""
import asyncio
from contextlib import asynccontextmanager
import ipaddress
import os
from pathlib import Path
import re
import socket
import sys
import httpx
from pi_transport import Staging, Tunnel, ssh_command
from pi_credentials import RESOURCE
from pair_pi import pair


def setup_directory():
    if sys.platform == 'win32':
        return Path(os.environ.get('LOCALAPPDATA', Path.home()/'AppData/Local'))/'Termic-Amiga/PiRelay'
    return Path.home()/'Library/Application Support/Termic-Amiga/PiRelay'


def validated_identity(value):
    if not isinstance(value, dict) or value.get('v') != 1 or value.get('transport') != 'ssh-tailscale':
        raise ValueError('Update the Pi gateway discovery helper first.')
    if not isinstance(value.get('id'), str) or not re.fullmatch('[0-9a-f]{32}', value['id']):
        raise ValueError('Invalid gateway identity.')
    name = value.get('name')
    if not isinstance(name, str) or not 1 <= len(name.encode('utf-8')) <= 63 or any(ord(c)<32 or ord(c)==127 for c in name):
        raise ValueError('Invalid gateway name.')
    if ipaddress.IPv4Address(value.get('tail', '')) not in ipaddress.ip_network('100.64.0.0/10'):
        raise ValueError('Invalid gateway Tailscale route.')
    return dict(value, source='Saved connection', addresses=[])


async def trusted_gateway(config):
    config = Path(config)
    if not config.is_file():
        raise ValueError('Set up this computer\'s verified Pi SSH connection first. Discovery does not install SSH keys.')
    command = ssh_command(config)
    stage = Staging(command[:-1]+['-o','ClearAllForwardings=yes',command[-1],'stage'], timeout=30)
    return validated_identity(await stage.gateway_info())


def match(selected, trusted):
    if selected['id'] != trusted['id'] or selected['tail'] != trusted['tail']:
        raise ValueError('This gateway does not match the verified Pi connection. No pairing request was sent.')


class LocalTunnelTransport(httpx.AsyncBaseTransport):
    """Keep the canonical OAuth resource while using a private SSH forward."""
    def __init__(self, port):
        self.port = port
        self.inner = httpx.AsyncHTTPTransport()
    async def handle_async_request(self, request):
        if request.url.scheme != 'http' or request.url.host != '127.0.0.1' or request.url.port != 55110:
            raise ValueError('Pairing attempted to leave the local gateway.')
        request.url = request.url.copy_with(port=self.port)
        request.headers['host'] = '127.0.0.1:55110'
        return await self.inner.handle_async_request(request)
    async def aclose(self): await self.inner.aclose()


@asynccontextmanager
async def connection(config):
    # Reserve a candidate ephemeral port; OpenSSH fails closed if it is taken
    # between close and bind. No requests run until its hold handshake succeeds.
    with socket.socket() as listener:
        listener.bind(('127.0.0.1',0)); port=listener.getsockname()[1]
    tunnel=Tunnel(ssh_command(config),port)
    task=asyncio.create_task(tunnel.run());transport=None
    try:
        await asyncio.wait_for(tunnel.ready.wait(),45)
        transport=LocalTunnelTransport(port)
        yield transport
    finally:
        if transport:await transport.aclose()
        task.cancel();await asyncio.gather(task,return_exceptions=True)


async def pair_gateway(selected, config, name, scopes, *, notify, on_code):
    trusted=await trusted_gateway(config)
    match(selected,trusted)
    destination=Path(config).parent/'computer-access.json'
    if destination.exists():
        raise ValueError('This computer already has a saved grant. It was preserved. Revoke it on the Amiga before setting up a replacement.')
    async with connection(config) as transport:
        return await pair(RESOURCE.removesuffix('/mcp'), destination,name,
            scopes=scopes,transport=transport,notify=notify,on_code=on_code)
