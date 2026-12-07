import asyncio
import hashlib
import importlib.util
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import AsyncMock, patch

ROOT=Path(__file__).resolve().parents[1]/'pi'
def module(name):
    spec=importlib.util.spec_from_file_location(name,ROOT/(name+'.py'))
    value=importlib.util.module_from_spec(spec);spec.loader.exec_module(value);return value
installer=module('install_relay');service=module('relay_service')


class InstallerTests(unittest.TestCase):
    def test_manifest_rejects_modified_missing_and_traversal_files(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp).resolve();(root/'file').write_bytes(b'fixture')
            valid={'files':{'file':hashlib.sha256(b'fixture').hexdigest()}}
            self.assertEqual(installer.verified_files(root,valid),valid['files'])
            for name,checksum in (('file','0'*64),('../file','0'*64),('/file','0'*64),('missing','0'*64)):
                with self.assertRaises(ValueError):installer.verified_files(root,{'files':{name:checksum}})
            (root/'link').symlink_to(root/'file')
            with self.assertRaises(ValueError):installer.verified_files(root,{'files':{'link':valid['files']['file']}})

    def test_unit_runs_pair_and_never_enables_gateway_automatically(self):
        value=installer.unit(Path('/home/alice/venv/bin/python'),Path('/home/alice/program'),Path('/home/alice/state'),'192.0.2.2')
        self.assertIn('relay_service.py',value)
        self.assertIn('"--paired"',value)
        self.assertIn('KillMode=mixed',value)
        self.assertIn('Restart=on-failure',value)
        self.assertIn('StandardOutput=append:/home/alice/state/service.log\n',value)
        self.assertNotIn('amiga_bridge_enable',value)
        self.assertNotIn('ExecStopPost',value)
        self.assertEqual(installer.quote('/home/alice/a $b%'), '"/home/alice/a $$b%%"')
        with self.assertRaises(ValueError):installer.quote('bad\npath')

    def test_fresh_install_requires_verified_pairing_sources(self):
        files = {'program/'+name: 'fixture-hash' for name in installer.PAIRING_FILES}
        installer.paired_bundle(files)
        for name in installer.PAIRING_FILES:
            incomplete = dict(files)
            del incomplete['program/'+name]
            with self.assertRaisesRegex(ValueError, 'incomplete'):
                installer.paired_bundle(incomplete)


class SupervisorTests(unittest.IsolatedAsyncioTestCase):
    async def test_stop_reaps_a_real_child(self):
        child=await asyncio.create_subprocess_exec(sys.executable,'-c','import time;time.sleep(30)')
        await service.stop(child)
        self.assertIsNotNone(child.returncode)

    async def test_failed_child_stops_gateway_before_backend(self):
        class Child:
            def __init__(self,code):self.code=code;self.returncode=None;self.done=asyncio.Event()
            async def wait(self):
                if self.code is None:await self.done.wait()
                return self.code or 0
        backend,gateway=Child(1),Child(None)
        stopped=[]
        async def stop(child):stopped.append(child);child.done.set()
        loop=asyncio.get_running_loop()
        with patch.object(loop,'add_signal_handler'), \
             patch.object(service,'ready',new=AsyncMock()), \
             patch.object(service,'stop',side_effect=stop), \
             patch.object(service.asyncio,'create_subprocess_exec',side_effect=[backend,gateway]):
            with self.assertRaisesRegex(RuntimeError,'child exited'):
                await service.serve(Path('/program'),Path('/state'),'192.0.2.2')
        self.assertEqual(stopped,[gateway,backend])

    async def test_backend_failure_does_not_start_gateway(self):
        backend=object()
        loop=asyncio.get_running_loop()
        with patch.object(loop,'add_signal_handler'), \
             patch.object(service,'ready',new=AsyncMock(side_effect=RuntimeError('startup failed'))), \
             patch.object(service,'stop',new=AsyncMock()) as stop, \
             patch.object(service.asyncio,'create_subprocess_exec',new=AsyncMock(return_value=backend)) as start:
            with self.assertRaisesRegex(RuntimeError,'startup failed'):
                await service.serve(Path('/program'),Path('/state'),'192.0.2.2')
        self.assertEqual(start.call_count,1)
        self.assertEqual([c.args[0] for c in stop.call_args_list],[None,backend])


if __name__=='__main__':unittest.main()
