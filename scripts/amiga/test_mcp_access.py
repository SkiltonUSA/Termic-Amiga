"""Real SQLite persistence, competing exchanges and revocation; no live clients."""
from concurrent.futures import ThreadPoolExecutor
import importlib.util
import json
from pathlib import Path
import tempfile
import unittest

SPEC = importlib.util.spec_from_file_location('mcp_access', Path(__file__).parents[1]/'pi/mcp_access.py')
module = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(module)


class AccessTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.now = 1000000
        self.store = module.AccessStore(Path(self.temp.name)/'private', clock=lambda: self.now)
        self.store.register('fixture-client', {'client_name': 'Example MCP client', 'client_id': 'fixture-client'})
        self.params = {'scopes': ['amiga:read', 'amiga:control'], 'code_challenge': 'a'*43,
                       'resource': module.RESOURCE, 'redirect_uri': 'http://127.0.0.1:12345/callback',
                       'redirect_uri_provided_explicitly': True, 'state': 'fixture-state'}

    def approved(self, grant=None):
        ticket = self.store.request('fixture-client', self.params)
        self.store.approve(self.store.pending()[0]['id'], grant or self.params['scopes'], accepted=True)
        return self.store.pairing(ticket)['authorization_code']

    def test_discovery_is_not_access(self):
        ticket = self.store.request('fixture-client', self.params)
        self.assertFalse(self.store.clients()[0]['enabled'])
        self.assertEqual(self.store.pairing(ticket)['state'], 'pending')
        self.assertNotIn('authorization_code', self.store.pairing(ticket))
        self.assertEqual(self.store.pending()[0]['name'], 'Example MCP client')
        self.assertIsNone(self.store.token('unknown-secret'))

    def test_approval_persistence_and_read_only_scope(self):
        code = self.approved(['amiga:read'])
        again = module.AccessStore(self.store.root, clock=lambda: self.now)
        self.assertEqual(again.authorization(code, 'fixture-client')['scopes'], ['amiga:read'])
        self.assertIsNone(again.authorization(code, 'different-client'))
        tokens = again.exchange(code, 'fixture-client')
        access = again.token(tokens['access_token'])
        self.assertEqual(access['scopes'], ['amiga:read'])
        self.assertEqual(access['resource'], module.RESOURCE)
        self.assertNotIn(tokens['access_token'].encode(), self.store.path.read_bytes())
        self.assertNotIn(tokens['refresh_token'].encode(), self.store.path.read_bytes())
        self.assertEqual(self.store.path.stat().st_mode & 0o777, 0o600)

    def test_atomic_authorization_code_consumption(self):
        code = self.approved()
        def exchange(_):
            try:
                return bool(self.store.exchange(code, 'fixture-client'))
            except ValueError:
                return False
        with ThreadPoolExecutor(max_workers=2) as pool:
            self.assertEqual(sorted(pool.map(exchange, range(2))), [False, True])
        self.assertIsNone(self.store.authorization(code, 'fixture-client'))

    def test_refresh_rotation_and_no_scope_escalation(self):
        tokens = self.store.exchange(self.approved(['amiga:read']), 'fixture-client')
        with self.assertRaises(ValueError):
            self.store.rotate(tokens['refresh_token'], 'fixture-client', ['amiga:control'])
        new = self.store.rotate(tokens['refresh_token'], 'fixture-client', ['amiga:read'])
        self.assertIsNone(self.store.token(tokens['refresh_token'], 'refresh'))
        self.assertIsNotNone(self.store.token(new['refresh_token'], 'refresh'))
        with self.assertRaises(ValueError):
            self.store.rotate(tokens['refresh_token'], 'fixture-client', ['amiga:read'])

    def test_revoke_live_tokens_and_pending_authorization(self):
        tokens = self.store.exchange(self.approved(), 'fixture-client')
        pending = self.store.request('fixture-client', self.params)
        self.store.revoke('fixture-client')
        self.assertIsNone(self.store.token(tokens['access_token']))
        self.assertIsNone(self.store.token(tokens['refresh_token'], 'refresh'))
        self.assertEqual(self.store.pairing(pending)['state'], 'denied')
        self.assertFalse(self.store.clients()[0]['enabled'])
        self.store.exchange(self.approved(), 'fixture-client')
        self.assertIsNone(self.store.token(tokens['access_token']))

    def test_expiry_and_refusal_do_not_grant(self):
        ticket = self.store.request('fixture-client', self.params)
        request_id = self.store.pending()[0]['id']
        self.now += 301
        self.assertIsNone(self.store.pairing(ticket))
        with self.assertRaises(ValueError):
            self.store.approve(request_id, ['amiga:read'], accepted=True)
        ticket = self.store.request('fixture-client', self.params)
        self.store.approve(self.store.pending()[0]['id'], [], accepted=False)
        self.assertEqual(self.store.pairing(ticket)['state'], 'denied')
        self.assertFalse(self.store.clients()[0]['enabled'])

    def test_audience_pkce_and_metadata_validation(self):
        for changed in ({'resource': 'http://example.invalid/mcp'}, {'code_challenge': ''}, {'scopes': ['admin']}):
            with self.assertRaises(ValueError):
                self.store.request('fixture-client', dict(self.params, **changed))
        for data in ({'client_name': '\x1bP[injected]'}, {'client_id': 'different'}):
            with self.assertRaises(ValueError):
                self.store.register('other', data)
        ticket = self.store.request('fixture-client', dict(self.params, scopes=['amiga:read']))
        with self.assertRaises(ValueError):
            self.store.approve(self.store.pending()[0]['id'], ['amiga:control'], accepted=True)
        self.assertEqual(self.store.pairing(ticket)['state'], 'pending')

    def test_private_state_and_expired_access(self):
        tokens = self.store.exchange(self.approved(), 'fixture-client')
        self.now += 3601
        self.assertIsNone(self.store.token(tokens['access_token']))
        self.assertIsNotNone(self.store.token(tokens['refresh_token'], 'refresh'))
        shared = Path(self.temp.name)/'shared'
        shared.mkdir(mode=0o755)
        with self.assertRaises(ValueError):
            module.AccessStore(shared)


if __name__ == '__main__':
    unittest.main()
