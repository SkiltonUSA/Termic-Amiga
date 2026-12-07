"""OpenSSH transport and checksum-verified staging for Mac and Windows hosts."""
import asyncio
from contextlib import asynccontextmanager
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import re
import tempfile
import subprocess

MAX_BYTES = 128 * 1024 * 1024


def subprocess_options():
    return {'creationflags': subprocess.CREATE_NO_WINDOW} if os.name == 'nt' else {}


def ssh_command(config_file, ssh='ssh'):
    return [ssh, '-F', str(config_file), '-o', 'BatchMode=yes', 'termic-pi']


def ssh_config(host, user, identity, known_hosts):
    import ipaddress
    address = ipaddress.ip_address(host)
    if address not in ipaddress.ip_network('100.64.0.0/10'):
        raise ValueError('Use the Pi Tailscale IPv4 address')
    if not re.fullmatch(r'[a-zA-Z0-9_][a-zA-Z0-9_.-]*', user):
        raise ValueError('Invalid Pi login name')
    def quote(path):
        value = Path(path).absolute().as_posix()
        if any(c in value for c in '\r\n"'):
            raise ValueError('Unsupported SSH file path')
        return '"' + value.replace('%', '%%') + '"'
    return (f'Host termic-pi\n  HostName {address}\n  User {user}\n'
            f'  IdentityFile {quote(identity)}\n  UserKnownHostsFile {quote(known_hosts)}\n'
            '  IdentitiesOnly yes\n  StrictHostKeyChecking yes\n  BatchMode yes\n'
            '  PasswordAuthentication no\n  KbdInteractiveAuthentication no\n'
            '  ConnectTimeout 10\n  ServerAliveInterval 15\n  ServerAliveCountMax 3\n'
            '  LogLevel ERROR\n')


async def header(stream):
    line = await stream.readline()
    if len(line) > 4096 or not line.endswith(b'\n'):
        raise RuntimeError('Missing or oversized Pi staging response')
    value = json.loads(line)
    if not isinstance(value, dict) or value.get('ok') is not True:
        raise RuntimeError('Pi staging rejected the operation')
    return value


def remote_path(response):
    path = response.get('path')
    if not isinstance(path, str) or not PurePosixPath(path).is_absolute() or '\n' in path:
        raise RuntimeError('Invalid Pi staging path')
    return path


class Staging:
    def __init__(self, command, *, timeout=180):
        self.command = command
        self.timeout = timeout
        self.capacity = asyncio.Semaphore(2)

    @asynccontextmanager
    async def process(self, request):
        async with self.capacity, asyncio.timeout(self.timeout):
            process = await asyncio.create_subprocess_exec(*self.command,
                stdin=asyncio.subprocess.PIPE, stdout=asyncio.subprocess.PIPE,
                stderr=asyncio.subprocess.PIPE, limit=8192, **subprocess_options())
            try:
                process.stdin.write(json.dumps(request).encode('ascii') + b'\n')
                await process.stdin.drain()
                yield process
            finally:
                process.stdin.close()
                if process.returncode is None:
                    process.kill()
                await process.wait()

    async def finish(self, process):
        response = await header(process.stdout)
        if await process.wait():
            raise RuntimeError('SSH staging process failed')
        return response

    async def gateway_info(self):
        async with self.process({'op': 'gateway_info'}) as process:
            return (await self.finish(process))['gateway']

    async def allocate(self, identifier):
        async with self.process({'op': 'allocate', 'id': identifier}) as process:
            return remote_path(await self.finish(process))

    async def remove(self, identifier):
        async with self.process({'op': 'remove', 'id': identifier}) as process:
            await self.finish(process)

    async def put(self, identifier, path):
        path = Path(path)
        if not path.is_absolute() or not path.is_file():
            raise ValueError('Upload requires an absolute local file path')
        def digest():
            with path.open('rb') as file:
                size = os.fstat(file.fileno()).st_size
                if size > MAX_BYTES:
                    raise ValueError('File exceeds relay staging limit')
                return size, hashlib.file_digest(file, 'sha256').hexdigest()
        size, checksum = await asyncio.to_thread(digest)
        async with self.process({'op': 'put', 'id': identifier, 'size': size, 'sha256': checksum}) as process:
            with path.open('rb') as file:
                remaining = size
                while remaining:
                    data = file.read(min(65536, remaining))
                    if not data:
                        raise RuntimeError('Local upload file changed')
                    remaining -= len(data)
                    process.stdin.write(data)
                    await process.stdin.drain()
                if file.read(1):
                    raise RuntimeError('Local upload file changed')
            response = await self.finish(process)
            if response.get('sha256') != checksum or response.get('size') != size:
                raise RuntimeError('Pi upload checksum mismatch')
            return remote_path(response)

    async def get(self, identifier, destination):
        destination = Path(destination)
        if not destination.is_absolute():
            raise ValueError('Download requires an absolute local destination')
        temporary = None
        async with self.process({'op': 'get', 'id': identifier}) as process:
            response = await header(process.stdout)
            size, checksum = response.get('size'), response.get('sha256', '')
            if type(size) is not int or not 0 <= size <= MAX_BYTES or not re.fullmatch(r'[0-9a-f]{64}', checksum):
                raise RuntimeError('Invalid Pi download metadata')
            destination.parent.mkdir(parents=True, exist_ok=True)
            fd, name = tempfile.mkstemp(dir=destination.parent, prefix='.termic-download-')
            temporary = Path(name)
            try:
                digest = hashlib.sha256()
                with os.fdopen(fd, 'wb') as file:
                    remaining = size
                    while remaining:
                        data = await process.stdout.read(min(65536, remaining))
                        if not data:
                            raise RuntimeError('Incomplete Pi download')
                        remaining -= len(data)
                        digest.update(data)
                        file.write(data)
                    file.flush()
                    await asyncio.to_thread(os.fsync, file.fileno())
                if await process.stdout.read(1) or await process.wait() or digest.hexdigest() != checksum:
                    raise RuntimeError('Pi download checksum or length mismatch')
                os.replace(temporary, destination)
                temporary = None
            finally:
                if temporary:
                    temporary.unlink(missing_ok=True)


class Tunnel:
    """Reconnect only the SSH transport. Never resubmit an MCP request."""
    def __init__(self, command, port):
        self.command = command[:-1] + ['-o', 'ExitOnForwardFailure=yes', '-T',
            '-L', f'127.0.0.1:{port}:127.0.0.1:55110', command[-1], 'stage']
        self.ready = asyncio.Event()
        self.process = None
        self.reason = 'Connecting to Pi'

    async def run(self):
        delay = 1
        try:
            while True:
                self.ready.clear()
                try:
                    self.process = await asyncio.create_subprocess_exec(*self.command,
                        stdin=asyncio.subprocess.PIPE, stdout=asyncio.subprocess.PIPE,
                        stderr=asyncio.subprocess.PIPE, limit=8192, **subprocess_options())
                    self.process.stdin.write(b'{"op":"hold"}\n')
                    await self.process.stdin.drain()
                    response = await asyncio.wait_for(header(self.process.stdout), 45)
                    if response.get('protocol') != 1:
                        raise RuntimeError('Unsupported Pi staging protocol')
                    self.ready.set()
                    self.reason = 'Connected to Pi'
                    delay = 1
                    await self.process.wait()
                except (OSError, ValueError, RuntimeError, TimeoutError, ConnectionError):
                    self.reason = 'Pi connection unavailable; check Tailscale and SSH setup'
                finally:
                    self.ready.clear()
                    if self.process and self.process.returncode is None:
                        self.process.kill()
                        await self.process.wait()
                await asyncio.sleep(delay)
                delay = min(15, delay * 2)
        finally:
            self.ready.clear()
            if self.process and self.process.returncode is None:
                self.process.kill()
                await self.process.wait()
