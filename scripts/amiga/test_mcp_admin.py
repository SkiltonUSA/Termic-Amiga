"""Owner protocol: approvals, scope limits, stale codes, revocation and framing."""
import io
import json
from pathlib import Path
import sys
import tempfile
import unittest
sys.path.insert(0, str(Path(__file__).parents[1]/'pi'))
from mcp_access import AccessStore, RESOURCE
from mcp_admin import dispatch, serve, MAX_LINE


class OwnerTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.store = AccessStore(Path(self.temp.name)/'state')
        self.store.register('example', {'client_name': 'Example client', 'client_secret': 'not-for-amiga'})
        self.ticket = self.store.request('example', {'resource': RESOURCE, 'code_challenge': 'a'*43,
            'scopes': ['amiga:read', 'amiga:control']})
        self.pending = self.store.pending()[0]

    def approve(self, **changes):
        return dispatch(self.store, dict({'id': 1, 'action': 'approve', 'request': self.pending['id'],
            'code': self.pending['code'], 'scopes': ['amiga:read']}, **changes))

    def test_list_approve_revoke_and_forget(self):
        result = dispatch(self.store, {'id': 1, 'action': 'list'})
        self.assertNotIn('not-for-amiga', json.dumps(result))
        self.assertFalse(result['clients'][0]['enabled'])
        result = self.approve()
        self.assertEqual(result['pending'], [])
        self.assertEqual(result['clients'][0]['scopes'], ['amiga:read'])
        token = self.store.exchange(self.store.pairing(self.ticket)['authorization_code'], 'example')['access_token']
        result = dispatch(self.store, {'id': 2, 'action': 'revoke', 'client': 'example'})
        self.assertFalse(result['clients'][0]['enabled'])
        self.assertIsNone(self.store.token(token))
        result = dispatch(self.store, {'id': 3, 'action': 'forget', 'client': 'example'})
        self.assertEqual(result['clients'], [])
        self.assertIsNone(self.store.pairing(self.ticket))

    def test_changed_code_escalation_and_denial(self):
        with self.assertRaises(ValueError):
            self.approve(code='wrong')
        with self.assertRaises(ValueError):
            self.approve(scopes=['root'])
        self.assertFalse(self.store.clients()[0]['enabled'])
        dispatch(self.store, {'id': 2, 'action': 'deny', 'request': self.pending['id']})
        with self.assertRaises(ValueError):
            self.approve()

    def test_frame_recovery_and_no_secret_fields(self):
        source = io.StringIO('bad json\n'+json.dumps({'id': 2, 'action': 'list'})+'\n')
        output = io.StringIO()
        serve(self.store, 'a'*24, source, output)
        lines = output.getvalue().splitlines()
        self.assertEqual(len(lines), 3)
        frames = [json.loads(line.removeprefix('@TERM_ACCESS '+'a'*24+' ')) for line in lines]
        self.assertFalse(frames[1]['ok'])
        self.assertTrue(frames[2]['ok'])
        self.assertNotIn('not-for-amiga', output.getvalue())
        for request in ({'id': True, 'action': 'list'}, {'id': 2, 'action': 'shell'}, {'id': 3, 'action': 'list', 'path': '/etc'}):
            with self.assertRaises(ValueError):
                dispatch(self.store, request)

    def test_overlong_input_closes_without_processing_suffix(self):
        output = io.StringIO()
        serve(self.store, 'b'*24, io.StringIO('x'*(MAX_LINE+2)+'\n'+json.dumps({'id': 1, 'action': 'list'})+'\n'), output)
        self.assertEqual(len(output.getvalue().splitlines()), 2)
        with self.assertRaises(ValueError):
            serve(self.store, 'bad', io.StringIO(), output)


if __name__ == '__main__':
    unittest.main()
