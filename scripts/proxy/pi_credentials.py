"""Private computer grant for the local adapter; explicit client tokens win.

Refreshes before submission, never retries an Amiga request after a 401 or
network failure. One adapter owns this credential file.
"""
import asyncio
import json
import math
import os
from pathlib import Path
import stat
import tempfile
import time

RESOURCE = 'http://127.0.0.1:55110/mcp'


def private_read(path):
    path = Path(path)
    if path.is_symlink():
        raise ValueError('Credential file must not be a symbolic link')
    info = path.stat()
    if not stat.S_ISREG(info.st_mode) or info.st_size > 16384:
        raise ValueError('Invalid credential file')
    if os.name == 'posix' and (info.st_uid != os.getuid() or info.st_mode & 0o077):
        raise ValueError('Credential file must belong to this user and be private')
    value = json.loads(path.read_text())
    if not isinstance(value, dict) or value.get('resource') != RESOURCE:
        raise ValueError('Credential belongs to a different MCP resource')
    for name in ('client_id', 'access_token', 'refresh_token'):
        token = value.get(name)
        if not isinstance(token, str) or not 1 <= len(token) <= 4096 or any(ord(c)<33 or ord(c)>126 for c in token):
            raise ValueError('Invalid credential contents')
    if type(value.get('expires_at')) not in (int, float) or not math.isfinite(value['expires_at']):
        raise ValueError('Invalid credential expiry')
    return value


def private_write(path, value, *, exclusive=False):
    path = Path(path)
    if path.is_symlink():
        raise ValueError('Credential path must not be a symbolic link')
    path.parent.mkdir(parents=True, exist_ok=True)
    fd, temporary = tempfile.mkstemp(prefix='.pair-', dir=path.parent)
    try:
        with os.fdopen(fd, 'w') as stream:
            json.dump(value, stream)
            stream.flush()
            os.fsync(stream.fileno())
        if exclusive:
            os.link(temporary, path)  # Publish without replacing a concurrent grant.
        else:
            os.replace(temporary, path)
    finally:
        if os.path.exists(temporary):
            os.unlink(temporary)


def token_record(client_id, response, *, clock=time.time):
    for key in ('access_token', 'refresh_token'):
        if not isinstance(response.get(key), str) or not 1 <= len(response[key]) <= 4096 or any(ord(c)<33 or ord(c)>126 for c in response[key]):
            raise ValueError('Invalid token reply')
    if response.get('token_type', '').lower() != 'bearer' or type(response.get('expires_in')) is not int or not 1 <= response['expires_in'] <= 86400:
        raise ValueError('Invalid token expiry or type')
    return dict(resource=RESOURCE, client_id=client_id, access_token=response['access_token'],
                refresh_token=response['refresh_token'], expires_at=clock()+response['expires_in'])


class ComputerCredential:
    def __init__(self, path, *, clock=time.time):
        self.path = Path(path)
        self.clock = clock
        self.lock = asyncio.Lock()
        self.failed = False

    async def bearer(self, client, upstream):
        async with self.lock:
            if self.failed:
                raise ValueError('Computer authorization needs pairing again')
            value = await asyncio.to_thread(private_read, self.path)
            if value.get('refresh_uncertain'):
                self.failed = True
                raise ValueError('Inspect or pair again after an uncertain refresh')
            if value['expires_at'] <= self.clock()+30:
                # Mark uncertain first: a disconnect after rotation may have
                # consumed the refresh token. Never automatically replay it.
                self.failed = True
                await asyncio.to_thread(private_write, self.path, dict(value, refresh_uncertain=True))
                response = await client.post(upstream.rstrip('/')+'/token', data={
                    'grant_type': 'refresh_token', 'client_id': value['client_id'],
                    'refresh_token': value['refresh_token'], 'resource': RESOURCE})
                if response.status_code != 200:
                    raise ValueError('Computer access expired or was revoked; pair again')
                value = token_record(value['client_id'], response.json(), clock=self.clock)
                await asyncio.to_thread(private_write, self.path, value)
                self.failed = False
            return 'Bearer '+value['access_token']
