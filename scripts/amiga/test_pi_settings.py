"""Settings sync exercises with no network, user settings or hardware."""
import importlib.util
import json
from pathlib import Path
import subprocess
import tempfile
import unittest

spec = importlib.util.spec_from_file_location('settings_worker', Path(__file__).resolve().parents[1]/'pi/worker.py')
pi = importlib.util.module_from_spec(spec)
spec.loader.exec_module(pi)


class SettingsTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.worker = pi.Worker(self.root/'shared',self.root/'private')
        self.args = dict(operation='publish',profile='office',scope='layout',base='',
                         data='1 1 0 1 1 22 65 23 100 100')

    def command(self, **changes):
        job = dict(action='settings',options=dict(self.args,**changes),files={},
                   protocol=1,id='12345678-00000000-0001',workspace='Work:Private')
        return json.loads(self.worker.execute(pi.request(job)))

    def test_no_clobber_and_retry(self):
        first = self.command()
        self.assertEqual(self.command(),first)
        updated = '1 0 0 1 1 22 65 23 100 100'
        second = self.command(base=first['revision'],data=updated)
        self.assertNotEqual(first['revision'],second['revision'])
        with self.assertRaisesRegex(ValueError,'changed'):
            self.command(base=first['revision'])
        self.worker = pi.Worker(self.worker.shared,self.worker.state)
        self.assertEqual(second,self.command(operation='fetch',data=None))
        repo = self.worker.state/'ui-settings.git'
        self.assertFalse(subprocess.check_output(['git','remote'],cwd=repo))
        self.assertEqual(subprocess.check_output(['git','rev-list','--count',second['revision']],cwd=repo),b'2\n')
        self.assertNotIn('Private',str(second))

    def test_scopes_and_profiles(self):
        self.command()
        with self.assertRaisesRegex(ValueError,'No saved'):
            self.command(operation='fetch',data=None,profile='home')
        self.command(profile='home')
        keys = dict(version=1,bindings={k:[255,0] for k in pi.SYNC_BINDINGS})
        self.command(scope='keys',data=keys)
        self.assertEqual(self.command(scope='keys',operation='fetch',data=None)['data'],keys)
        self.assertEqual(self.command(operation='fetch',data=None)['data'],self.args['data'])

    def test_refuse_foreign_data(self):
        for change in [dict(profile='../x'),dict(scope='api-key'),dict(base='HEAD'),dict(data='secret'),
                       dict(data='1 1 0 1 1 22 65 23 100 65536'),dict(operation='fetch'),
                       dict(scope='keys',data=dict(version=1,bindings={},secret='test')),
                       dict(scope='keys',data=dict(version=1,bindings={k:[1,9] for k in pi.SYNC_BINDINGS}))]:
            with self.subTest(change=change), self.assertRaises(ValueError):
                self.command(**change)
        self.assertFalse((self.worker.state/'ui-settings.git').exists())
