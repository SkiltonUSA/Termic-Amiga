import asyncio
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
import httpx
sys.path.insert(0, str(Path(__file__).parents[1]/'proxy'))
from pi_credentials import ComputerCredential, private_read, private_write, token_record


class CredentialTests(unittest.IsolatedAsyncioTestCase):
    async def asyncSetUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.path = Path(self.temp.name)/'computer.json'
        self.now = 1000
        value = token_record('example', {'access_token': 'old-access', 'refresh_token': 'old-refresh',
            'token_type': 'Bearer', 'expires_in': 3600}, clock=lambda: self.now-3600)
        private_write(self.path, value)

    async def test_refresh_serialization_and_private_persistence(self):
        calls = []
        async def reply(request):
            calls.append(request)
            await asyncio.sleep(.01)
            return httpx.Response(200, json={'access_token': 'new-access', 'refresh_token': 'new-refresh',
                'token_type': 'Bearer', 'expires_in': 3600})
        credential = ComputerCredential(self.path, clock=lambda: self.now)
        async with httpx.AsyncClient(transport=httpx.MockTransport(reply)) as client:
            results = await asyncio.gather(*[credential.bearer(client, 'http://127.0.0.1:55111') for _ in range(4)])
        self.assertEqual(results, ['Bearer new-access']*4)
        self.assertEqual(len(calls), 1)
        self.assertEqual(private_read(self.path)['refresh_token'], 'new-refresh')
        if os.name == 'posix':
            self.assertEqual(self.path.stat().st_mode & 0o777, 0o600)

    async def test_uncertain_refresh_is_never_replayed(self):
        calls = []
        def reply(request):
            calls.append(request)
            raise httpx.ReadTimeout('fixture disconnect')
        credential = ComputerCredential(self.path, clock=lambda: self.now)
        async with httpx.AsyncClient(transport=httpx.MockTransport(reply)) as client:
            with self.assertRaises(httpx.HTTPError):
                await credential.bearer(client, 'http://127.0.0.1:55111')
            with self.assertRaises(ValueError):
                await credential.bearer(client, 'http://127.0.0.1:55111')
        self.assertEqual(len(calls), 1)
        restarted = ComputerCredential(self.path, clock=lambda: self.now)
        async with httpx.AsyncClient(transport=httpx.MockTransport(reply)) as client:
            with self.assertRaises(ValueError):
                await restarted.bearer(client, 'http://127.0.0.1:55111')
        self.assertEqual(len(calls), 1)

    async def test_reject_shared_file_and_wrong_audience(self):
        if os.name == 'posix':
            self.path.chmod(0o644)
            with self.assertRaises(ValueError):
                private_read(self.path)
            self.path.chmod(0o600)
        value = private_read(self.path)
        value['resource'] = 'http://example.invalid/mcp'
        private_write(self.path, value)
        with self.assertRaises(ValueError):
            private_read(self.path)


if __name__ == '__main__':
    unittest.main()
