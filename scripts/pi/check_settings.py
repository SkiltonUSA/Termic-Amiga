"""Serve four synthetic settings jobs with the installed worker in a private test queue."""
import json
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path.home()/'.local/lib/termic-pi'))
from worker import Worker, atomic


class FixtureWorker(Worker):
    def execute(self, value):
        if (value['action'] != 'settings' or value['options']['profile'] != 'work'
                or value['workspace'] != 'TermicUI' or value['files']):
            raise ValueError('Expected a settings fixture')
        return super().execute(value)


def exercise(folder):
    with tempfile.TemporaryDirectory(prefix='termic-ui-') as tmp:
        worker = FixtureWorker(folder/'isolated',Path(tmp))
        deadline = time.monotonic()+210
        results = []
        while time.monotonic()<deadline and len(results)<4:
            if worker.tick():
                results = list(worker.jobs.glob('*.res'))
            time.sleep(.25)
        if len(results)!=4 or not all(json.loads(p.read_text())['status']=='completed' for p in results):
            raise RuntimeError('Check isolated queue receipts')
        return {'completed':4}


if __name__=='__main__':
    folder = Path.cwd()
    if not folder.name.startswith('ui-check-') or (folder/'isolated').exists():
        raise SystemExit('Run in a new test drawer only')
    atomic(folder/'done.json',exercise(folder))
