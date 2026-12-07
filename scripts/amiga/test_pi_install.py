import importlib.util
import json
from pathlib import Path
import tempfile
import unittest
from types import SimpleNamespace
from unittest.mock import patch

spec=importlib.util.spec_from_file_location('pi_install',Path(__file__).resolve().parents[1]/'pi/install.py')
installer=importlib.util.module_from_spec(spec);spec.loader.exec_module(installer)


class InstallTests(unittest.TestCase):
    def test_systemd_quoting_and_no_network_listener(self):
        unit=installer.unit('/usr/bin/python3','/home/test/a b/worker.py','/media/Pi $x%/Termic','/home/test/state')
        self.assertIn('"/media/Pi $$x%%/Termic"',unit)
        self.assertIn('KillMode=control-group',unit)
        self.assertIn('Environment=PATH=%h/.local/bin:/usr/local/bin:/usr/bin:/bin',unit)
        self.assertNotIn('ListenStream',unit)
        with self.assertRaises(ValueError):installer.quote('bad\npath')
    def test_install_backup_and_boot_order(self):
        with tempfile.TemporaryDirectory() as directory:
            home=Path(directory);shared=home/'shared';shared.mkdir()
            code=home/'.local/lib/termic-pi/worker.py';code.parent.mkdir(parents=True);code.write_bytes(b'old version')
            calls=[]
            with patch.object(Path,'home',return_value=home),patch.object(installer.os,'getuid',return_value=1000),patch.object(installer.subprocess,'run',side_effect=lambda args,**kwargs:(calls.append(args) or SimpleNamespace(returncode=0,stdout=b'yes\n'))):
                result=installer.install(shared,True)
            self.assertTrue(result['boot_enabled'])
            self.assertEqual(code.with_suffix('.py.bak').read_bytes(),b'old version')
            self.assertIn(b'class Worker',code.read_bytes())
            self.assertEqual(calls[2],['systemctl','--user','show-environment'])
            self.assertEqual(calls[0],['sudo','-n','loginctl','enable-linger','1000'])
    def test_active_job_is_not_interrupted(self):
        with tempfile.TemporaryDirectory() as directory:
            shared=Path(directory);(shared/'jobs').mkdir()
            (shared/'jobs/ready.json').write_text(json.dumps({'job':'active'}))
            with patch.object(installer.os,'getuid',return_value=1000),patch.object(installer.subprocess,'run') as run:
                with self.assertRaisesRegex(ValueError,'active'):installer.install(shared)
                run.assert_not_called()
    def test_root_is_refused(self):
        with patch.object(installer.os,'getuid',return_value=0),self.assertRaisesRegex(ValueError,'not root'):
            installer.install(Path('/tmp'))
