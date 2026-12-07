#!/usr/bin/env python3
"""Local MCP adapter: preserve Pi sessions/reservations and stage host files.

There is only one hardware queue, on the Pi. This HTTP adapter never retries
an MCP request and never changes its session ID or reservation token.
"""
import argparse
import asyncio
from contextlib import asynccontextmanager
import json
import logging
from pathlib import Path
import re
from urllib.parse import urlsplit
import uuid

import httpx
from starlette.applications import Starlette
from starlette.responses import JSONResponse, Response, StreamingResponse
from starlette.background import BackgroundTask
from starlette.routing import Route

from pi_transport import Staging, Tunnel, ssh_command

HEADERS = ('content-type', 'accept', 'mcp-session-id', 'mcp-protocol-version', 'last-event-id', 'authorization')
RESPONSE_HEADERS = ('content-type', 'mcp-session-id', 'mcp-protocol-version', 'allow', 'www-authenticate', 'location', 'cache-control', 'referrer-policy', 'content-security-policy')
MAX_REQUEST = 2 * 1024 * 1024


def tool_error(identifier, message):
    return {'jsonrpc': '2.0', 'id': identifier, 'result': {
        'isError': True, 'content': [{'type': 'text', 'text': message}]}}


def verified_transfer(reply, verb):
    result = reply.get('result', {})
    if result.get('isError'):
        return False
    return any(re.fullmatch(verb + r' [0-9]+ bytes in [^\n]+, CRC32 verified', block.get('text', ''))
               for block in result.get('content', []) if block.get('type') == 'text')


def local_request(request):
    host = request.headers.get('host', '').split(':', 1)[0].lower()
    if host not in ('127.0.0.1', 'localhost'):
        return False
    origin = request.headers.get('origin')
    return not origin


def create_app(upstream, staging, *, tunnel=None, transport=None, credential=None):
    parsed = urlsplit(upstream)
    if parsed.scheme != 'http' or parsed.hostname != '127.0.0.1' or parsed.path not in ('', '/'):
        raise ValueError('Use the loopback SSH tunnel endpoint')

    @asynccontextmanager
    async def lifespan(app):
        async with httpx.AsyncClient(timeout=httpx.Timeout(10, read=600), transport=transport) as client:
            app.state.client = client
            task = asyncio.create_task(tunnel.run()) if tunnel else None
            try:
                yield
            finally:
                if task:
                    task.cancel()
                    await asyncio.gather(task, return_exceptions=True)

    async def proxy(request):
        if not local_request(request):
            return JSONResponse({'error': 'Local clients only'}, status_code=403)
        if tunnel and not tunnel.ready.is_set():
            return JSONResponse({'error': tunnel.reason, 'relay_ready': False}, status_code=503)
        headers = {name: request.headers[name] for name in HEADERS if name in request.headers}
        if request.url.path == '/mcp' and 'authorization' not in headers and credential:
            try:
                headers['authorization'] = await credential.bearer(request.app.state.client, upstream)
            except (OSError, ValueError, httpx.HTTPError):
                return JSONResponse({'error': 'Computer authorization unavailable. Pair the adapter again.'},
                    status_code=401, headers={'WWW-Authenticate': 'Bearer resource_metadata="http://127.0.0.1:55110/.well-known/oauth-protected-resource/mcp"'})
        data = bytearray()
        async for chunk in request.stream():
            data.extend(chunk)
            if len(data) > MAX_REQUEST:
                return JSONResponse({'error': 'Request is too large'}, status_code=413)
        body = bytes(data)
        message = None
        transfer = None
        if request.method == 'POST' and request.url.path == '/mcp':
            try:
                message = json.loads(body)
            except (ValueError, UnicodeDecodeError):
                pass
            if isinstance(message, dict) and message.get('method') == 'tools/call':
                params = message.get('params', {})
                if not isinstance(params, dict):
                    return JSONResponse({'jsonrpc': '2.0', 'id': message.get('id'),
                        'error': {'code': -32602, 'message': 'Tool parameters must be an object'}})
                name = params.get('name')
                if name in ('amiga_push_file', 'amiga_pull_file'):
                    identifier = uuid.uuid4().hex
                    try:
                        arguments = params['arguments']
                        local_path = Path(arguments['local_path'])
                        if not local_path.is_absolute():
                            raise ValueError('File transfers require absolute local paths')
                        if name == 'amiga_push_file':
                            remote = await staging.put(identifier, local_path)
                        else:
                            if local_path.exists() and not local_path.is_file():
                                raise ValueError('Download destination is not a file')
                            remote = await staging.allocate(identifier)
                        transfer = (name, identifier, local_path)
                        arguments['local_path'] = remote
                        body = json.dumps(message).encode('utf-8')
                    except (OSError, ValueError, RuntimeError, TimeoutError, KeyError, TypeError):
                        logging.exception('Local staging preparation failed for transfer %s', identifier)
                        return JSONResponse(tool_error(message.get('id'),
                            'Local file staging failed before the Amiga request was sent. '
                            'Check the file path and Pi connection. Transfer ID: ' + identifier))
        try:
            # One request only: no transport retry even after a disconnect.
            if request.method == 'GET' and request.url.path == '/mcp':
                # MCP notifications use a long-lived SSE stream. Forward headers
                # immediately instead of buffering the stream until it closes.
                outgoing = request.app.state.client.build_request('GET', upstream.rstrip('/')+'/mcp', headers=headers)
                stream = await request.app.state.client.send(outgoing, stream=True)
                return StreamingResponse(stream.aiter_bytes(), status_code=stream.status_code,
                    headers={name: stream.headers[name] for name in RESPONSE_HEADERS if name in stream.headers},
                    background=BackgroundTask(stream.aclose))
            result = await request.app.state.client.request(request.method,
                upstream.rstrip('/') + request.url.path + ('?'+request.url.query if request.url.query else ''), content=body, headers=headers)
        except httpx.HTTPError:
            if isinstance(message, dict) and message.get('method') == 'tools/call':
                suffix = ' Retained transfer ID: ' + transfer[1] if transfer else ''
                return JSONResponse(tool_error(message.get('id'),
                    'Pi connection failed after submission; the operation may have run. '
                    'Inspect the gateway before retrying.' + suffix))
            return JSONResponse({'error': 'Pi gateway unavailable'}, status_code=502)
        response_headers = {name: result.headers[name] for name in RESPONSE_HEADERS if name in result.headers}
        if transfer and result.status_code == 200:
            name, identifier, local_path = transfer
            try:
                reply = result.json()
                verb = 'Transferred' if name == 'amiga_push_file' else 'Downloaded'
                if not verified_transfer(reply, verb):
                    # An error/uncertain outcome must retain staging for inspection.
                    if reply.get('result', {}).get('isError'):
                        return Response(result.content, status_code=result.status_code, headers=response_headers)
                    return JSONResponse(tool_error(message.get('id'),
                        'Pi did not confirm a checksum-verified transfer. No local download '
                        'was published. Inspect the gateway before retrying. Retained transfer ID: '
                        + identifier), headers=response_headers)
                if name == 'amiga_pull_file':
                    await staging.get(identifier, local_path)
            except (ValueError, OSError, RuntimeError, TimeoutError, TypeError):
                logging.exception('Local verification failed for transfer %s', identifier)
                return JSONResponse(tool_error(message.get('id'),
                    'The Amiga transfer finished, but the local file could not be verified. '
                    'Existing local contents were preserved. Do not repeat writes blindly. '
                    'Retained transfer ID: ' + identifier), headers=response_headers)
            try:
                await staging.remove(identifier)
            except (OSError, ValueError, RuntimeError, TimeoutError):
                # Do not turn a completed hardware write into a retryable failure.
                logging.warning('Verified transfer %s retained for staging cleanup', identifier)
        if request.url.path == '/health' and result.status_code == 200:
            health = result.json()
            health.update(relay_ready=True, file_staging=True, relay_transport='ssh')
            return JSONResponse(health)
        return Response(result.content, status_code=result.status_code, headers=response_headers)

    return Starlette(routes=[Route('/mcp', proxy, methods=['GET', 'POST', 'DELETE']),
                             Route('/health', proxy, methods=['GET']),
                             Route('/.well-known/oauth-protected-resource/mcp', proxy),
                             Route('/.well-known/oauth-authorization-server', proxy),
                             Route('/authorize', proxy), Route('/pair', proxy),
                             Route('/register', proxy, methods=['POST']),
                             Route('/token', proxy, methods=['POST']),
                             Route('/revoke', proxy, methods=['POST'])], lifespan=lifespan)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--ssh-config', required=True, type=Path)
    parser.add_argument('--ssh', default='ssh')
    parser.add_argument('--port', type=int, default=55110)
    parser.add_argument('--tunnel-port', type=int, default=55111)
    parser.add_argument('--log', type=Path)
    parser.add_argument('--credential-file', type=Path)
    args = parser.parse_args()
    if not all(1024 <= port <= 65535 for port in (args.port, args.tunnel_port)) or args.port == args.tunnel_port:
        parser.error('Use two different unprivileged local ports')
    command = ssh_command(args.ssh_config, args.ssh)
    staging = Staging(command[:-1] + ['-o', 'ClearAllForwardings=yes', command[-1], 'stage'])
    from pi_credentials import ComputerCredential
    credential_path = args.credential_file or args.ssh_config.parent/'computer-access.json'
    if credential_path.exists() and args.port != 55110:
        parser.error('Paired MCP resource uses local port 55110')
    app = create_app(f'http://127.0.0.1:{args.tunnel_port}', staging,
                     tunnel=Tunnel(command, args.tunnel_port),
                     credential=ComputerCredential(credential_path))
    import uvicorn
    if args.log:
        from contextlib import redirect_stdout, redirect_stderr
        with args.log.open('a', buffering=1, encoding='utf-8') as output:
            with redirect_stdout(output), redirect_stderr(output):
                uvicorn.run(app, host='127.0.0.1', port=args.port, log_level='info', access_log=False)
    else:
        uvicorn.run(app, host='127.0.0.1', port=args.port, log_level='info', access_log=False)


if __name__ == '__main__':
    main()
