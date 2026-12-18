import asyncio
import json
from pathlib import Path
import tempfile
import unittest

from codex_relay import Bridge, job_workspace, validate_job
from relay_dispatch import Claims, Dispatcher, requests, advertise
from test_bridge_mailbox import Session
from test_codex_relay import job


def parallel_job(number):
    value = job()
    value.update(protocol=3, id=f'12345678-{number:08x}-1234', workspace=f'DH0:Projects/Task{number}', profile='codex')
    return value


class DispatchTests(unittest.IsolatedAsyncioTestCase):
    async def test_capability_replacement_preserves_current_or_previous_at_every_step(self):
        from types import SimpleNamespace
        class DosSession(Session):
            def __init__(self, stop):
                super().__init__(); self.stop=stop; self.steps=0
            async def call_tool(self,name,args):
                if name!='amiga_run_script' or 'Rename ' not in args['script']:
                    return await super().call_tool(name,args)
                conditions=[True]
                for line in args['script'].splitlines():
                    words=line.split()
                    if not words or words[0]=='FailAt':continue
                    if words[:2]==['If','EXISTS']:
                        conditions.append(conditions[-1] and words[2] in self.files);continue
                    if words[0]=='EndIf':conditions.pop();continue
                    if not conditions[-1]:continue
                    if self.steps==self.stop:raise ConnectionError('Interrupted publication')
                    if words[0]=='Delete':self.files.pop(words[1])
                    elif words[0]=='Rename':
                        assert words[2] not in self.files
                        self.files[words[2]]=self.files.pop(words[1])
                    else:raise AssertionError(line)
                    self.steps+=1
                    assert any(p.endswith(('/host.json','/host.prev')) for p in self.files)
                return SimpleNamespace(isError=False,content=[SimpleNamespace(text='[OK]')])
        for missing_current in (False,True):
            for interruption in range(4):
                bridge=Bridge('', 'DH0:Fixture/Relay');session=bridge.session=DosSession(interruption)
                session.files[bridge.path('host.prev')]=b'{"protocol":3,"slots":2}'
                if not missing_current:session.files[bridge.path('host.json')]=b'{"protocol":3,"slots":2}'
                try:await advertise(bridge,4)
                except ConnectionError:pass
                usable=[raw for path,raw in session.files.items() if path.endswith(('/host.json','/host.prev'))]
                self.assertTrue(usable)
                self.assertTrue(all(json.loads(raw)['slots'] in (2,4) for raw in usable))

    async def test_overlap_capacity_failure_isolation_and_persistent_no_replay(self):
        with tempfile.TemporaryDirectory() as directory:
            entered = []; release = asyncio.Event()
            async def execute(value):
                entered.append(value['id'])
                await release.wait()
                return value['id'] != parallel_job(1)['id']
            dispatch = Dispatcher(Path(directory), 2, execute)
            self.assertTrue(dispatch.submit(parallel_job(1)))
            self.assertTrue(dispatch.submit(parallel_job(2)))
            self.assertFalse(dispatch.submit(parallel_job(3)))
            await asyncio.sleep(0)
            self.assertEqual(len(entered), 2)
            release.set(); await asyncio.sleep(0); await dispatch.reap()
            self.assertEqual(dispatch.results, [False, True])
            resumed = Dispatcher(Path(directory), 2, execute)
            self.assertFalse(resumed.submit(parallel_job(1)))
            self.assertFalse(resumed.submit(parallel_job(2)))
            self.assertTrue(resumed.submit(parallel_job(3)))
            await asyncio.sleep(0); await resumed.reap()
            self.assertEqual(resumed.results, [True])

    async def test_cancel_drains_jobs_and_keeps_uncertain_claims(self):
        with tempfile.TemporaryDirectory() as directory:
            stopped = []
            async def execute(value):
                try: await asyncio.Event().wait()
                finally: stopped.append(value['id'])
            dispatch = Dispatcher(Path(directory), 4, execute)
            for n in range(4): self.assertTrue(dispatch.submit(parallel_job(n)))
            await asyncio.sleep(0); await dispatch.close()
            self.assertEqual(len(stopped), 4)
            for n in range(4):
                self.assertFalse(Claims(directory).claim(parallel_job(n)['id']))
                self.assertEqual(json.loads((Path(directory)/'claims'/(parallel_job(n)['id']+'.json')).read_text())['state'], 'interrupted')

    async def test_requests_keep_legacy_and_independent_ids_and_reject_mismatch(self):
        bridge = Bridge('', 'DH0:Fixture/Relay'); bridge.session = Session()
        values = [job(), parallel_job(1), parallel_job(2)]
        names = ['request.json', values[1]['id']+'.req', values[2]['id']+'.req']
        for name, value in zip(names, values):
            bridge.session.files[bridge.path(name)] = json.dumps(value).encode()
        found = await requests(bridge)
        self.assertEqual({v['id'] for v in found}, {v['id'] for v in values})
        bridge.session.files[bridge.path(names[1])] = json.dumps(values[2]).encode()
        with self.assertRaises(ValueError): await requests(bridge)

    async def test_named_request_never_uses_default_mailbox(self):
        bridge = Bridge('', 'DH0:Fixture/Relay')
        bridge.session = Session()
        task = dict(parallel_job(1), route='studio')
        for suffix, value in [('.req', task), ('.acc', parallel_job(1)), ('.acc', task)]:
            bridge.session.files = {bridge.path(task['id'] + suffix): json.dumps(value).encode()}
            if value.get('route') and suffix == '.acc':
                self.assertEqual(await requests(bridge), [task])
            else:
                with self.assertRaises(ValueError):
                    await requests(bridge)

    def test_workspace_identity_is_stable_and_profile_scoped(self):
        with tempfile.TemporaryDirectory() as directory:
            first = parallel_job(1); second = parallel_job(2)
            a = job_workspace(Path(directory), first)
            self.assertNotEqual(a, job_workspace(Path(directory), second))
            first['id'] = second['id']; first['thread'] = 'abcdef'
            self.assertEqual(a, job_workspace(Path(directory), first))
            first['profile'] = 'claude'
            self.assertNotEqual(a, job_workspace(Path(directory), first))
            self.assertEqual(a.parent, Path(directory))

    def test_invalid_protocol_identity_and_limits(self):
        validate_job(parallel_job(1))
        for field, value in [('workspace', ''), ('workspace', 'x'*384), ('profile', ''), ('profile', 'x\0y')]:
            data = parallel_job(1); data[field] = value
            with self.assertRaises(ValueError): validate_job(data)
        with tempfile.TemporaryDirectory() as directory:
            for limit in (0, 5, True):
                with self.assertRaises(ValueError): Dispatcher(directory, limit, None)
            with self.assertRaises(ValueError): Claims(directory).claim('../outside')
