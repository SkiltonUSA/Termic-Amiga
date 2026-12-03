import unittest
from unittest.mock import AsyncMock,patch
from checksum_remote import amiga_path,decode_result,checksum_remote

class ChecksumTests(unittest.IsolatedAsyncioTestCase):
    def test_paths_and_receipts(self):
        self.assertEqual(amiga_path('Work:Some files/archive.lha'),'Work:Some files/archive.lha')
        for path in ('relative','Work:bad*file','Work:x"\nDelete SYS:', 'Work:x\n'):
            with self.assertRaises(ValueError):amiga_path(path)
        self.assertEqual(decode_result('cbf43926 9 Work:file\n','Work:file'),(0xcbf43926,9))
        for text in ('cbf43926 9 Work:other\n','cbf43926 9 Work:file','cbf43926 4294967296 Work:file\n'):
            with self.assertRaises(ValueError):decode_result(text,'Work:file')

    async def test_background_poll_and_resume(self):
        bridge=AsyncMock();bridge.url='http://localhost:55110/mcp'
        view=AsyncMock();view.read_many.side_effect=[{'done':None,'.result':None},{'done':'DONE\n','.result':'0'}]
        view.read.return_value='cbf43926 9 Work:file\n'
        with patch('checksum_remote.Bridge',return_value=view),patch('checksum_remote.asyncio.sleep',new=AsyncMock()):
            self.assertEqual(await checksum_remote(bridge,'Work:file','Termic:Acceptance/test'),(0xcbf43926,9))
        self.assertEqual(bridge.shell.await_count,2)
        self.assertEqual([c.args[0] for c in bridge.call.await_args_list],['amiga_push_file','amiga_push_file'])
        bridge.reset_mock();view.read_many.side_effect=None;view.read_many.return_value={'done':'DONE\n','.result':'0'}
        with patch('checksum_remote.Bridge',return_value=view):
            await checksum_remote(bridge,'Work:file','Termic:Acceptance/test',resume=True)
        bridge.shell.assert_not_awaited();bridge.call.assert_not_awaited()

    async def test_failure_and_timeout_do_not_kill_or_release(self):
        bridge=AsyncMock();bridge.url='http://localhost:55110/mcp';view=AsyncMock()
        view.read_many.return_value={'done':'DONE\n','.result':'20'}
        with patch('checksum_remote.Bridge',return_value=view):
            with self.assertRaises(RuntimeError):await checksum_remote(bridge,'Work:file','Termic:test',resume=True)
        with patch('checksum_remote.Bridge',return_value=view),patch('checksum_remote.time.monotonic',side_effect=[0,2]):
            with self.assertRaises(TimeoutError):await checksum_remote(bridge,'Work:file','Termic:test',timeout=1,resume=True)
        bridge.shell.assert_not_awaited();bridge.release_if_idle.assert_not_awaited()
