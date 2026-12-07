"""Retrying a physical fixture acknowledgement must not republish its mailbox."""
import unittest
from accept_navigation import acknowledge

class Mailbox:
    def __init__(self, initial=None):
        self.files = initial or {}
        self.writes = []
    async def read(self, name):
        return self.files.get(name)
    async def write(self, name, value):
        if name in self.files:
            raise ConnectionError('Previous relay request has not been consumed')
        self.files[name] = value
        self.writes.append(name)

class NavigationAcceptanceTests(unittest.IsolatedAsyncioTestCase):
    async def test_repeated_poll_only_acknowledges_once(self):
        bridge = Mailbox()
        for _ in range(3):
            await acknowledge(bridge, 'collapsed')
        self.assertEqual(bridge.writes, ['collapsed.next'])

    async def test_resume_preserves_existing_acknowledgements(self):
        bridge = Mailbox({'pointer.next': 'next'})
        await acknowledge(bridge, 'pointer')
        await acknowledge(bridge, 'keyboard')
        self.assertEqual(bridge.writes, ['keyboard.next'])
        self.assertEqual(bridge.files['pointer.next'], 'next')

    async def test_unknown_phase_never_writes(self):
        bridge = Mailbox()
        with self.assertRaises(ValueError):
            await acknowledge(bridge, '../escape')
        self.assertFalse(bridge.writes)
