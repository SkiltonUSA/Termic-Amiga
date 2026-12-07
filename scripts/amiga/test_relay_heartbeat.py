import asyncio
from types import SimpleNamespace
import unittest
from codex_relay import heartbeat_loop, drain_heartbeat


class HeartbeatTests(unittest.IsolatedAsyncioTestCase):
    async def test_shutdown_finishes_published_ping_before_done(self):
        published, reply = asyncio.Event(), asyncio.Event()
        frames = []
        async def send(kind):
            frames.append(kind)
            published.set()
            await reply.wait()
            frames.append('ack')
        mailbox = SimpleNamespace(send=send, broken=False)
        stop = asyncio.Event()
        heartbeat = asyncio.create_task(heartbeat_loop(mailbox, stop, .001))
        await published.wait()
        draining = asyncio.create_task(drain_heartbeat(heartbeat, stop, mailbox))
        await asyncio.sleep(0)
        self.assertFalse(draining.done())
        reply.set()
        await draining
        frames.append('done')
        self.assertEqual(frames, ['ping', 'ack', 'done'])
        self.assertFalse(mailbox.broken)

    async def test_failed_ping_prevents_another_terminal_frame(self):
        async def send(kind): raise ConnectionError('Lost publication acknowledgement')
        mailbox = SimpleNamespace(send=send, broken=False)
        stop = asyncio.Event()
        heartbeat = asyncio.create_task(heartbeat_loop(mailbox, stop, .001))
        await asyncio.gather(heartbeat, return_exceptions=True)
        await drain_heartbeat(heartbeat, stop, mailbox)
        self.assertTrue(mailbox.broken)


if __name__ == '__main__': unittest.main()
