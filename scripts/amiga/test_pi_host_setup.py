import importlib.util
from pathlib import Path
import plistlib
import sys
import tempfile
import unittest
from unittest.mock import patch
import xml.etree.ElementTree as ET

ROOT=Path(__file__).resolve().parents[1]/'proxy'
sys.path.insert(0,str(ROOT))
import setup_pi_adapter as setup


class HostSetupTests(unittest.TestCase):
    def test_key_allows_only_gateway_forwarding_and_forced_staging(self):
        value=setup.authorized_key('ssh-ed25519 AAAATEST fixture','100.64.0.3',
            '/home/alice/relay program','/home/alice/relay state')
        self.assertIn('restrict,port-forwarding,permitopen="127.0.0.1:55110"',value)
        self.assertIn('permitlisten="127.0.0.1:55110"',value)
        self.assertIn('command="\'/home/alice/relay program/relay_stage.py\' --root \'/home/alice/relay state\'"',value)
        self.assertNotIn('55010',value)
        for address in ('192.0.2.1','::1'):
            with self.assertRaises(ValueError):
                setup.authorized_key('ssh-ed25519 AAAA',address,'/program','/stage')

    def test_startup_definitions_preserve_quoted_paths_without_a_shell(self):
        args=['/Applications/Fixture App/bin/python','/tmp/a b/adapter.py','--ssh-config','/tmp/a b/ssh.conf']
        mac=plistlib.loads(setup.mac_startup(args,Path('/tmp/a b')))
        self.assertEqual(mac['ProgramArguments'],args)
        self.assertTrue(mac['KeepAlive'])
        command=['C:\\Fixture App\\Proxy.exe','--pi-adapter','--ssh-config','C:\\Alice\\relay & tools\\ssh.conf']
        root=ET.fromstring(setup.windows_startup(command,'MACHINE\\alice'))
        ns={'t':'http://schemas.microsoft.com/windows/2004/02/mit/task'}
        self.assertEqual(root.find('.//t:Command',ns).text,command[0])
        self.assertEqual(root.find('.//t:Arguments',ns).text,
            '--pi-adapter --ssh-config "C:\\Alice\\relay & tools\\ssh.conf"')
        self.assertEqual(root.find('.//t:LogonType',ns).text,'InteractiveToken')
        self.assertEqual(root.find('.//t:ExecutionTimeLimit',ns).text,'PT0S')

    def test_existing_setup_is_never_overwritten(self):
        with tempfile.TemporaryDirectory() as tmp, patch.object(setup.subprocess,'run') as run:
            root=Path(tmp);(root/'identity').write_text('preserve')
            with self.assertRaisesRegex(ValueError,'preserved'):
                setup.prepare(root,'100.64.0.2','alice',root/'hosts','100.64.0.3','/home/alice',['/python'],platform='darwin')
            run.assert_not_called()
            self.assertEqual((root/'identity').read_text(),'preserve')


if __name__=='__main__':unittest.main()
