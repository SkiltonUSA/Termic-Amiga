"""Exercise real MCP SDK OAuth routes; no Amiga connection or host credentials."""
import base64
import hashlib
from pathlib import Path
import sys
import tempfile
import unittest
from urllib.parse import urlsplit, parse_qs

import httpx
from starlette.applications import Starlette
from starlette.responses import JSONResponse
from starlette.routing import Route

sys.path.insert(0, str(Path(__file__).parents[1]/'pi'))
from mcp_access import AccessStore, RESOURCE
from mcp_authorization import protect_gateway


class AuthorizationTests(unittest.IsolatedAsyncioTestCase):
    async def test_computer_pairing_utility_and_decline(self):
        sys.path.insert(0, str(Path(__file__).parents[1]/'proxy'))
        from pair_pi import pair
        from pi_credentials import private_read
        destination = Path(self.temp.name)/'computer.json'
        messages = []
        def approve(message):
            messages.append(message)
            if 'compare code' in message:
                pending = self.store.pending()[-1]
                self.assertIn(pending['code'], message)
                self.store.approve(pending['id'], ['amiga:read'], accepted=True,
                                   display_code=pending['code'])
        await pair(RESOURCE.removesuffix('/mcp'), destination, 'Fixture computer',
                   notify=approve, transport=httpx.ASGITransport(app=self.app), timeout=10)
        saved = private_read(destination)
        self.assertEqual(self.store.token(saved['access_token'])['scopes'], ['amiga:read'])
        self.assertNotIn(saved['access_token'], ''.join(messages))
        with self.assertRaisesRegex(ValueError, 'already exists'):
            await pair(RESOURCE.removesuffix('/mcp'), destination, 'Fixture computer')
        refused = Path(self.temp.name)/'refused.json'
        def decline(message):
            if 'compare code' in message:
                pending = self.store.pending()[-1]
                self.store.approve(pending['id'], [], accepted=False)
        with self.assertRaisesRegex(ValueError, 'declined'):
            await pair(RESOURCE.removesuffix('/mcp'), refused, 'Declined fixture',
                       notify=decline, transport=httpx.ASGITransport(app=self.app), timeout=10)
        self.assertFalse(refused.exists())

    async def asyncSetUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.store = AccessStore(Path(self.temp.name)/'private')
        self.calls = []
        self.serial = 0
        async def mcp(request):
            body = await request.json() if request.method == 'POST' else {}
            self.calls.append(body)
            headers = {}
            if body.get('method') == 'initialize':
                self.serial += 1
                headers['mcp-session-id'] = 'fixture-'+str(self.serial)
            return JSONResponse({'jsonrpc': '2.0', 'id': body.get('id'), 'result': {}}, headers=headers)
        gateway = Starlette(routes=[Route('/mcp', mcp, methods=['POST', 'DELETE'])])
        self.app = protect_gateway(gateway, self.store)
        self.http = httpx.AsyncClient(transport=httpx.ASGITransport(app=self.app), base_url='http://127.0.0.1:55110')
        self.addAsyncCleanup(self.http.aclose)
        self.verifier = 'fixture-'+'v'*50
        self.challenge = base64.urlsafe_b64encode(hashlib.sha256(self.verifier.encode()).digest()).rstrip(b'=').decode()

    async def begin(self, scopes='amiga:read amiga:control', redirect='http://127.0.0.1:12345/callback'):
        response = await self.http.post('/register', json={'client_name': 'Example native MCP client',
            'redirect_uris': [redirect], 'token_endpoint_auth_method': 'none',
            'grant_types': ['authorization_code', 'refresh_token'], 'response_types': ['code'], 'scope': scopes})
        self.assertEqual(response.status_code, 201, response.text)
        client = response.json()['client_id']
        params = {'response_type': 'code', 'client_id': client, 'redirect_uri': redirect,
                  'code_challenge': self.challenge, 'code_challenge_method': 'S256',
                  'resource': RESOURCE, 'scope': scopes, 'state': 'fixture-state'}
        response = await self.http.get('/authorize', params=params)
        self.assertEqual(response.status_code, 302, response.text)
        return client, response.headers['location']

    async def grant(self, scopes='amiga:read amiga:control'):
        client, location = await self.begin(scopes)
        pending = self.store.pending()[-1]
        response = await self.http.get(location)
        self.assertEqual(response.status_code, 200)
        self.assertIn(pending['code'], response.text)
        self.store.approve(pending['id'], scopes.split(), accepted=True)
        response = await self.http.get(location)
        self.assertEqual(response.status_code, 302)
        query = parse_qs(urlsplit(response.headers['location']).query)
        self.assertEqual(query['state'], ['fixture-state'])
        return client, query['code'][0]

    async def exchange(self, client, code, verifier=None):
        return await self.http.post('/token', data={'grant_type': 'authorization_code',
            'client_id': client, 'code': code, 'code_verifier': verifier or self.verifier,
            'redirect_uri': 'http://127.0.0.1:12345/callback', 'resource': RESOURCE})

    async def test_metadata_missing_token_and_untrusted_registration(self):
        response = await self.http.post('/mcp', json={'method': 'initialize'})
        self.assertEqual(response.status_code, 401)
        response = await self.http.get('/.well-known/oauth-protected-resource/mcp')
        self.assertEqual(response.status_code, 200, response.text)
        self.assertEqual(response.json()['resource'], RESOURCE)
        client, location = await self.begin()
        self.assertFalse(self.store.clients()[0]['enabled'])
        self.assertEqual(self.calls, [])
        response = await self.http.get(location)
        self.assertNotIn('authorization_code', response.text)

    async def test_pkce_consumption_and_revoke_existing_session(self):
        client, code = await self.grant()
        wrong = await self.exchange(client, code, 'w'*60)
        self.assertEqual(wrong.status_code, 400, wrong.text)
        response = await self.exchange(client, code)
        self.assertEqual(response.status_code, 200, response.text)
        token = response.json()['access_token']
        reused = await self.exchange(client, code)
        self.assertEqual(reused.status_code, 400)
        headers = {'Authorization': 'Bearer '+token}
        response = await self.http.post('/mcp', json={'id': 1, 'method': 'initialize'}, headers=headers)
        self.assertEqual(response.status_code, 200, response.text)
        headers['mcp-session-id'] = response.headers['mcp-session-id']
        self.store.revoke(client)
        response = await self.http.post('/mcp', json={'id': 2, 'method': 'tools/list'}, headers=headers)
        self.assertEqual(response.status_code, 401)
        self.assertEqual(len(self.calls), 1)
        foreign = await self.http.delete('/mcp', headers=dict(headers, Authorization='Bearer unrelated'))
        self.assertEqual(foreign.status_code, 401)
        closed = await self.http.delete('/mcp', headers=headers)
        self.assertEqual(closed.status_code, 200)
        self.assertEqual(len(self.app.state.paired_gateway.sessions), 0)

    async def test_read_only_tools_and_session_identity(self):
        client, code = await self.grant('amiga:read')
        token = (await self.exchange(client, code)).json()['access_token']
        headers = {'Authorization': 'Bearer '+token}
        response = await self.http.post('/mcp', json={'id': 1, 'method': 'initialize'}, headers=headers)
        headers['mcp-session-id'] = response.headers['mcp-session-id']
        response = await self.http.post('/mcp', json={'id': 2, 'method': 'tools/call', 'params': {'name': 'amiga_list_tasks'}}, headers=headers)
        self.assertEqual(response.status_code, 200)
        response = await self.http.post('/mcp', json={'id': 3, 'method': 'tools/call', 'params': {'name': 'amiga_shell'}}, headers=headers)
        self.assertEqual(response.status_code, 403)
        other, code = await self.grant()
        other_token = (await self.exchange(other, code)).json()['access_token']
        headers['Authorization'] = 'Bearer '+other_token
        response = await self.http.post('/mcp', json={'id': 4, 'method': 'tools/list'}, headers=headers)
        self.assertEqual(response.status_code, 403)
        self.assertEqual(len(self.calls), 2)
        headers.pop('mcp-session-id')
        response = await self.http.post('/mcp', json=[{'method': 'tools/call', 'params': {'name': 'amiga_shell'}}], headers=headers)
        self.assertEqual(response.status_code, 400)
        self.assertEqual(len(self.calls), 2)

    async def test_adapter_oauth_routes_and_explicit_token(self):
        sys.path.insert(0, str(Path(__file__).parents[1]/'proxy'))
        from pi_adapter import create_app
        class UnusedCredential:
            async def bearer(self, *args):
                raise AssertionError('Explicit client token must override computer credentials')
        adapter = create_app('http://127.0.0.1:55111', None,
            transport=httpx.ASGITransport(app=self.app), credential=UnusedCredential())
        original = self.http
        async with adapter.router.lifespan_context(adapter), httpx.AsyncClient(
            transport=httpx.ASGITransport(app=adapter), base_url='http://127.0.0.1:55110') as client:
            self.http = client
            try:
                identity, code = await self.grant('amiga:read')
                token = (await self.exchange(identity, code)).json()['access_token']
                response = await client.post('/mcp', json={'method': 'initialize'},
                    headers={'Authorization': 'Bearer '+token})
                self.assertEqual(response.status_code, 200)
                session = response.headers['mcp-session-id']
                self.store.revoke(identity)
                response = await client.post('/mcp', json={'method': 'tools/list'},
                    headers={'Authorization': 'Bearer '+token, 'mcp-session-id': session})
                self.assertEqual(response.status_code, 401)
                self.assertIn('resource_metadata', response.headers['www-authenticate'])
                self.assertEqual(response.headers['cache-control'], 'no-store')
            finally:
                self.http = original

    async def test_health_redaction_and_no_alternate_gateway_route(self):
        response = await self.http.get('/health')
        self.assertEqual(response.json()['authentication'], 'oauth-pkce')
        self.assertNotIn('reservation', response.json())
        for path in ('/mcp/', '/private', '/api/status'):
            response = await self.http.post(path, json={'method': 'initialize'})
            self.assertEqual(response.status_code, 404)
        self.assertEqual(self.calls, [])

    async def test_redirect_and_browser_origin_refused(self):
        response = await self.http.post('/register', json={'client_name': 'Example',
            'redirect_uris': ['https://example.invalid/callback'], 'token_endpoint_auth_method': 'none'})
        self.assertEqual(response.status_code, 400)
        client, code = await self.grant()
        token = (await self.exchange(client, code)).json()['access_token']
        response = await self.http.post('/mcp', json={'method': 'tools/list'},
            headers={'Authorization': 'Bearer '+token, 'Origin': 'http://127.0.0.1:55110'})
        self.assertEqual(response.status_code, 403)
        self.assertEqual(self.calls, [])


if __name__ == '__main__':
    unittest.main()
