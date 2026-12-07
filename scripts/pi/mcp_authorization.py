"""MCP SDK OAuth/PKCE routes with approval performed by the local Amiga owner.

This wraps the existing single gateway; it neither opens an Amiga connection
nor creates a second hardware queue. Transport remains loopback over SSH.
"""
import asyncio
from contextlib import asynccontextmanager
from collections import OrderedDict
import html
import hashlib
import hmac
import json
from urllib.parse import urlencode, urlsplit

from mcp.server.auth.provider import (OAuthAuthorizationServerProvider, AuthorizationCode,
    AccessToken, RefreshToken, AuthorizeError, RegistrationError, TokenError)
from mcp.server.auth.routes import create_auth_routes, create_protected_resource_routes
from mcp.server.auth.settings import ClientRegistrationOptions, RevocationOptions
from mcp.shared.auth import OAuthClientInformationFull, OAuthToken
from pydantic import AnyHttpUrl
from starlette.applications import Starlette
from starlette.responses import HTMLResponse, JSONResponse, RedirectResponse
from starlette.routing import Route, Mount

from mcp_access import AccessStore, SCOPES

# Explicit read operations only. A name or a caller-supplied readOnlyHint never
# grants permission to execute a tool, shell command, debugger or input event.
READ_TOOLS = frozenset({'amiga_bridge_status', 'amiga_ping', 'amiga_capabilities',
    'amiga_list_tasks', 'amiga_list_clients', 'amiga_sysinfo', 'amiga_arexx_ports',
    'amiga_list_ports', 'amiga_list_dir', 'amiga_read_file', 'amiga_screenshot',
    'amiga_logs', 'amiga_list_screen_windows'})
MAX_REQUEST = 2*1024*1024


class Provider(OAuthAuthorizationServerProvider):
    def __init__(self, store):
        self.store = store
        self.issuer = store.resource.removesuffix('/mcp')

    async def get_client(self, client_id):
        row = await asyncio.to_thread(self.store.client, client_id)
        return OAuthClientInformationFull.model_validate(row) if row else None

    async def register_client(self, client_info):
        # Native MCP clients use a loopback callback and PKCE. Never retrieve a
        # URL from registration metadata or accept an arbitrary redirect host.
        if client_info.token_endpoint_auth_method != 'none':
            raise RegistrationError('invalid_client_metadata', 'Use public-client PKCE authentication')
        for uri in client_info.redirect_uris or []:
            value = urlsplit(str(uri))
            if value.scheme != 'http' or value.hostname not in ('127.0.0.1', '[::1]', '::1') or not value.port or value.username or value.password or value.fragment:
                raise RegistrationError('invalid_redirect_uri', 'Use a loopback callback with an explicit port')
        try:
            await asyncio.to_thread(self.store.register, client_info.client_id, client_info.model_dump(mode='json'))
        except ValueError as error:
            raise RegistrationError('invalid_client_metadata', str(error)) from error

    async def authorize(self, client, params):
        values = params.model_dump(mode='json')
        values['scopes'] = values['scopes'] or ['amiga:read']
        values['resource'] = values['resource'] or self.store.resource
        try:
            ticket = await asyncio.to_thread(self.store.request, client.client_id, values)
        except ValueError as error:
            raise AuthorizeError('invalid_request', str(error)) from error
        return self.issuer+'/pair?'+urlencode({'ticket': ticket})

    async def load_authorization_code(self, client, authorization_code):
        try:
            data = await asyncio.to_thread(self.store.authorization, authorization_code, client.client_id)
        except ValueError:
            return None
        return AuthorizationCode.model_validate(data) if data else None

    async def exchange_authorization_code(self, client, authorization_code):
        # The SDK token handler validates S256 PKCE, client and redirect URI
        # before calling this method. The transaction then consumes the code.
        try:
            data = await asyncio.to_thread(self.store.exchange, authorization_code.code, client.client_id)
            return OAuthToken.model_validate(data)
        except ValueError as error:
            raise TokenError('invalid_grant', str(error)) from error

    async def load_refresh_token(self, client, refresh_token):
        try:
            data = await asyncio.to_thread(self.store.token, refresh_token, 'refresh')
        except ValueError:
            return None
        return RefreshToken.model_validate(data) if data and data['client_id'] == client.client_id else None

    async def exchange_refresh_token(self, client, refresh_token, scopes):
        try:
            data = await asyncio.to_thread(self.store.rotate, refresh_token.token, client.client_id, scopes)
            return OAuthToken.model_validate(data)
        except ValueError as error:
            raise TokenError('invalid_grant', str(error)) from error

    async def load_access_token(self, token):
        try:
            data = await asyncio.to_thread(self.store.token, token)
        except ValueError:
            return None
        return AccessToken.model_validate(data) if data else None

    async def revoke_token(self, token):
        await asyncio.to_thread(self.store.revoke, token.client_id)


class PairedGateway:
    """Authenticate every HTTP request and bind MCP sessions to their client."""
    def __init__(self, gateway, provider):
        self.gateway, self.provider = gateway, provider
        self.sessions = OrderedDict()

    async def reject(self, scope, receive, send, code, message):
        metadata = self.provider.issuer+'/.well-known/oauth-protected-resource/mcp'
        await JSONResponse({'error': message}, status_code=code, headers={
            'WWW-Authenticate': 'Bearer resource_metadata="'+metadata+'"',
            'Cache-Control': 'no-store'})(scope, receive, send)

    async def __call__(self, scope, receive, send):
        if scope['type'] != 'http':
            return await self.gateway(scope, receive, send)
        if scope['path'] != '/mcp':
            # Never pass an alternate path through to an unprotected gateway.
            return await JSONResponse({'error': 'Unknown endpoint'}, status_code=404)(scope, receive, send)
        headers = {k.lower(): v for k, v in scope['headers']}
        if b'origin' in headers:
            return await self.reject(scope, receive, send, 403, 'Browser origins cannot call Amiga tools')
        value = headers.get(b'authorization', b'').decode('latin1')
        raw_token = value[7:] if value.startswith('Bearer ') else ''
        token = await self.provider.load_access_token(raw_token) if raw_token else None
        identifier = headers.get(b'mcp-session-id')
        binding = self.sessions.get(identifier)
        token_digest = hashlib.sha256(raw_token.encode('utf-8')).hexdigest()
        if not token or token.resource != self.provider.store.resource:
            # Revocation blocks tools immediately, but the former owner can
            # still close its exact session. Otherwise revoked SDK clients
            # leak sessions because their automatic DELETE receives a 401.
            if scope['method'] == 'DELETE' and binding and raw_token and hmac.compare_digest(binding[1], token_digest):
                async def closed(event):
                    if event['type'] == 'http.response.start' and (200 <= event['status'] < 300 or event['status'] == 404):
                        self.sessions.pop(identifier, None)
                    await send(event)
                return await self.gateway(scope, receive, closed)
            return await self.reject(scope, receive, send, 401, 'Pair this client in Termic Agent access')
        if identifier and (not binding or binding[0] != token.client_id):
            return await self.reject(scope, receive, send, 403, 'MCP session belongs to another client')
        if identifier:
            self.sessions[identifier] = (token.client_id, token_digest)
        body = bytearray()
        try:
            async with asyncio.timeout(10):
                while True:
                    part = await receive()
                    if part['type'] == 'http.disconnect':
                        return
                    body.extend(part.get('body', b''))
                    if len(body) > MAX_REQUEST:
                        return await self.reject(scope, receive, send, 413, 'MCP request too large')
                    if not part.get('more_body'):
                        break
        except TimeoutError:
            return await self.reject(scope, receive, send, 408, 'MCP request body deadline exceeded')
        # A request held open while its permission was revoked must not be
        # admitted to the hardware queue after the final body bytes arrive.
        token = await self.provider.load_access_token(value[7:])
        if not token:
            return await self.reject(scope, receive, send, 401, 'Access was revoked or expired')
        try:
            message = json.loads(body) if body else {}
        except (ValueError, UnicodeError):
            message = {}
        if not isinstance(message, dict):
            return await self.reject(scope, receive, send, 400, 'MCP batches are not supported')
        if message.get('method') == 'tools/call':
            params = message.get('params')
            name = params.get('name') if isinstance(params, dict) else None
            if not isinstance(name, str):
                return await self.reject(scope, receive, send, 400, 'Invalid tool name')
            required = 'amiga:read' if name in READ_TOOLS else 'amiga:control'
            if required not in token.scopes:
                return await self.reject(scope, receive, send, 403, 'This tool requires '+required)
        async def replay():
            nonlocal body
            if body is not None:
                result = {'type': 'http.request', 'body': bytes(body), 'more_body': False}
                body = None
                return result
            return await receive()
        async def response(event):
            if event['type'] == 'http.response.start' and 200 <= event['status'] < 300:
                for key, value in event.get('headers', []):
                    if key.lower() == b'mcp-session-id':
                        self.sessions[value] = (token.client_id, token_digest)
                        self.sessions.move_to_end(value)
                        while len(self.sessions) > 256:
                            self.sessions.popitem(last=False)
                if scope['method'] == 'DELETE' and identifier:
                    self.sessions.pop(identifier, None)
            await send(event)
        await self.gateway(scope, replay, response)


def protect_gateway(gateway, store):
    provider = Provider(store)
    protected = PairedGateway(gateway, provider)
    issuer = AnyHttpUrl(provider.issuer)

    async def pairing(request):
        try:
            pending = await asyncio.to_thread(store.pairing, request.query_params.get('ticket', ''))
        except ValueError:
            pending = None
        headers = {'Cache-Control': 'no-store', 'Referrer-Policy': 'no-referrer',
                   'Content-Security-Policy': "default-src 'none'; frame-ancestors 'none'"}
        if not pending:
            return HTMLResponse('Pairing expired. Start again from your MCP client.', status_code=410, headers=headers)
        if pending['state'] == 'approved':
            params = pending['params']
            uri = params['redirect_uri']
            query = {'code': pending['authorization_code']}
            if params.get('state') is not None:
                query['state'] = params['state']
            return RedirectResponse(uri+('&' if urlsplit(uri).query else '?')+urlencode(query), status_code=302, headers=headers)
        if pending['state'] == 'denied':
            return HTMLResponse('Access was declined or revoked in Termic.', status_code=403, headers=headers)
        client = await asyncio.to_thread(store.client, pending['client_id'])
        name = html.escape((client or {}).get('client_name', 'Unnamed client'))
        return HTMLResponse('<!doctype html><meta charset="utf-8"><meta http-equiv="refresh" content="2">'
                            '<title>Pair with Termic Amiga</title><h1>Approve on your Amiga</h1>'
                            '<p>In Termic, open Settings → Agent access. Select '+name+'.</p>'
                            '<p>Compare this code before approving: <strong>'+pending['code']+'</strong>.</p>'
                            '<p>Client names are unverified. This request expires after five minutes.</p>', headers=headers)

    async def health(request):
        # Useful without credentials during recovery, but never expose lease
        # labels, owners or tokens through the public health endpoint.
        status = gateway.state.gateway.status() if hasattr(gateway.state, 'gateway') else {}
        return JSONResponse({'authentication': 'oauth-pkce', 'resource': store.resource,
            'enabled': bool(status.get('enabled')), 'active': bool(status.get('active')),
            'queued': status.get('queued', 0), 'reserved': bool(status.get('reservation'))},
            headers={'Cache-Control': 'no-store'})

    @asynccontextmanager
    async def lifespan(app):
        async with gateway.router.lifespan_context(gateway):
            yield

    routes = create_auth_routes(provider, issuer, client_registration_options=ClientRegistrationOptions(
        enabled=True, valid_scopes=sorted(SCOPES), default_scopes=['amiga:read']),
        revocation_options=RevocationOptions(enabled=True))
    routes += create_protected_resource_routes(AnyHttpUrl(store.resource), [issuer],
        scopes_supported=sorted(SCOPES), resource_name='Termic Amiga paired access')
    app = Starlette(routes=routes+[Route('/pair', pairing), Route('/health', health), Mount('/', app=protected)], lifespan=lifespan)
    app.state.access_store = store
    app.state.paired_gateway = protected
    return app
