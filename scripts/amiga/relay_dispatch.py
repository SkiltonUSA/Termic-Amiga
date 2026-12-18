# Termic Amiga - host task dispatcher
# Amiga adaptation: Studio313, Dominic Skilton
# Documentation date: 2026-12-07
# - Schedule provider jobs within the configured concurrency limit.
# - Persist job claims so reconnects do not replay consumed work.
# Licence: GNU AGPL v3 or later (AGPL-3.0-or-later); see LICENSE.
# Original Termic and dependency credits remain in README.md and their notices.
"""Bounded host dispatch with durable, non-replayable job claims.

Hardware I/O still uses one reserved Bridge. Parallelism is in provider work;
the bridge serializes individual transport operations and mailbox publication.
"""
import asyncio
import json
import os
from pathlib import Path


# Durable claims precede launch, so reconnecting cannot silently repeat work.
# Reboots may refresh the desktop; they must not refresh our memory of a job.
class Claims:
    def __init__(self, state):
        self.root = Path(state) / 'claims'
        self.root.mkdir(parents=True, exist_ok=True, mode=0o700)

    def claim(self, ident):
        # Caller validates the job ID. O_EXCL and fsync precede every launch.
        from codex_relay import ID
        if not ID.fullmatch(ident):
            raise ValueError('Invalid relay claim')
        path = self.root / (ident + '.json')
        try:
            fd = os.open(path, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600)
        except FileExistsError:
            return False
        with os.fdopen(fd, 'w') as file:
            json.dump({'id': ident, 'state': 'claimed'}, file)
            file.flush()
            os.fsync(file.fileno())
        return True

    def finish(self, ident, state):
        path = self.root / (ident + '.json')
        temp = path.with_suffix('.tmp')
        with temp.open('w') as file:
            json.dump({'id': ident, 'state': state}, file)
            file.flush()
            os.fsync(file.fileno())
        temp.replace(path)


class Dispatcher:
    def __init__(self, state, limit, execute):
        if type(limit) is not int or not 1 <= limit <= 4:
            raise ValueError('Host worker limit must be 1–4')
        self.claims = Claims(state)
        self.limit, self.execute = limit, execute
        self.active = {}
        self.results = []

    def submit(self, job):
        ident = job['id']
        if ident in self.active or len(self.active) >= self.limit:
            return False
        if not self.claims.claim(ident):
            return False
        self.active[ident] = asyncio.create_task(self.execute(job))
        return True

    async def reap(self):
        for ident, task in list(self.active.items()):
            if not task.done():
                continue
            del self.active[ident]
            try:
                ok = await task
            except BaseException:
                self.claims.finish(ident, 'interrupted')
                raise
            self.claims.finish(ident, 'completed' if ok else 'failed')
            self.results.append(bool(ok))

    async def close(self):
        tasks = list(self.active.items())
        for _, task in tasks:
            task.cancel()
        await asyncio.gather(*(task for _, task in tasks), return_exceptions=True)
        for ident, _ in tasks:
            self.claims.finish(ident, 'interrupted')
        self.active.clear()


async def requests(bridge):
    """Read each named request once under the shared mailbox transaction lock."""
    from codex_relay import ID, validate_job
    async with bridge.lock:
        entries = await bridge.entries()
        names = sorted(name for name in entries if name.endswith(('.req', '.acc')) and ID.fullmatch(name[:-4]))
        if 'request.json' in entries:
            names.insert(0, 'request.json')  # Older native workers remain supported.
        jobs = []
        for name in names:
            raw = await bridge.read_file(name, entries)
            job = validate_job(json.loads(raw))
            if name != 'request.json' and (job['protocol'] != 3 or name[:-4] != job['id']):
                raise ValueError('Relay request filename/identity mismatch')
            if name.endswith('.acc') != bool(job.get('route')):
                raise ValueError('Named accounts require a dedicated mailbox')
            jobs.append(job)
        return jobs


async def advertise(bridge, slots):
    """Preserve a fresh previous record across the two DOS renames.

    These are capability records only; no job or mailbox is replaced/replayed.
    Native readers fall back to host.prev during publication, with the same
    30-second freshness bound. A graceful stop removes both records.
    """
    if type(slots) is not int or not 1 <= slots <= 4:
        raise ValueError('Host worker limit must be 1 to 4')
    await bridge.remove('host.next')
    await bridge.write('host.next', {'protocol': 3, 'slots': slots})
    current, previous, pending = (bridge.path(name) for name in ('host.json','host.prev','host.next'))
    await bridge.shell('If EXISTS '+current+'\n'
                       ' If EXISTS '+previous+'\n  Delete '+previous+'\n EndIf\n'
                       ' Rename '+current+' '+previous+'\nEndIf\n'
                       'Rename '+pending+' '+current)
    await bridge.verify_file('host.json', json.dumps({'protocol':3,'slots':slots},separators=(',',':')).encode())
