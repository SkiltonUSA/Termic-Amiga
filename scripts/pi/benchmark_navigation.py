#!/usr/bin/env python3
"""Time an isolated synthetic A314 worker snapshot without touching the running service."""
import argparse
import platform
from pathlib import Path
import statistics
import tempfile
import time
import json

from worker import Worker, atomic, request


def measure():
    files = {f'unit{i}.c': ''.join(f'int item_{i}_{j}(void) {{ return {j}; }}\n'
                                   for j in range(32)) for i in range(48)}
    result = dict(machine=platform.machine(), files=len(files),
                  source_bytes=sum(map(len, files.values())), symbols=48*32)
    with tempfile.TemporaryDirectory(prefix='termic-nav-') as folder:
        runner = Worker(Path(folder)/'shared', Path(folder)/'state')

        def run(key, action, options, expected, count=1):
            samples = []
            job = {'protocol': 1, 'id': '12345678-12345678-1234', 'workspace': 'Work:Benchmark',
                   'action': action, 'options': options, 'files': files if action == 'index' else {}}
            request(job)
            for _ in range(count):
                start = time.perf_counter()
                response = runner.execute(job)
                samples.append((time.perf_counter() - start)*1000)
                if expected not in response:
                    raise RuntimeError('Unexpected ' + key + ' result')
            result[key+'_ms'] = round(statistics.median(samples), 2)

        run('initial', 'index', {}, '48 changed.')
        run('unchanged', 'index', {}, '0 changed.', 5)
        files['unit3.c'] += 'int use(void) { return item_47_31(); }\n'
        run('one_edit', 'index', {}, '1 changed.')
        run('definition', 'navigate', {'mode':'definition','query':'item_47_31'}, 'unit47.c:32:5:', 5)
        run('references', 'navigate', {'mode':'references','query':'item_47_31'}, 'unit3.c:33:', 5)
    return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--receipt', type=Path)
    args = parser.parse_args()
    try:
        report = dict(measure(), status='completed')
    except Exception as exc:
        report = dict(status='failed', reason=str(exc))
    if args.receipt:
        atomic(args.receipt, report)
    print(json.dumps(report))
    raise SystemExit(report['status'] != 'completed')
