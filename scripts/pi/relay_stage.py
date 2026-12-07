#!/usr/bin/python3
"""Forced SSH command: bounded binary staging in one private client directory.

One JSON line describes an operation; put/get then stream exactly size bytes.
No caller-supplied paths or commands are executed. This is not an Amiga tool.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import stat
import sys
import tempfile

MAX_BYTES = 128 * 1024 * 1024
MAX_FILES = 128


def reply(output, value):
    output.write(json.dumps(value).encode('ascii') + b'\n')
    output.flush()


def regular(path):
    fd = os.open(path, os.O_RDONLY | os.O_NOFOLLOW)
    if not stat.S_ISREG(os.fstat(fd).st_mode):
        os.close(fd)
        raise ValueError('Not a regular staging file')
    return os.fdopen(fd, 'rb')


def serve(root, source, output):
    root = Path(root).absolute()
    if root.is_symlink():
        raise ValueError('Staging root must not be a symlink')
    root.mkdir(parents=True, exist_ok=True, mode=0o700)
    if root.stat().st_uid != os.getuid() or root.stat().st_mode & 0o077:
        raise ValueError('Staging root must be private and owned by this user')
    header = source.readline(4097)
    if len(header) > 4096 or not header.endswith(b'\n'):
        raise ValueError('Invalid staging header')
    request = json.loads(header)
    operation = request.get('op')
    if operation == 'gateway_info':
        from gateway_advertise import identity
        reply(output, {'ok': True, 'gateway': identity(Path.home()/'.local/state/termic-relay/discovery.json')})
        return
    if operation == 'hold':
        reply(output, {'ok': True, 'protocol': 1})
        source.read(1)  # SSH forwarding remains available until the client exits.
        return
    identifier = request.get('id', '')
    if not isinstance(identifier, str) or not re.fullmatch(r'[0-9a-f]{32}', identifier):
        raise ValueError('Invalid staging identifier')
    path = root / (identifier + '.bin')
    if operation in ('put', 'allocate'):
        if sum(1 for _ in root.iterdir()) >= MAX_FILES:
            raise ValueError('Staging is full; inspect retained transfers')
        # Reserve the name without following or replacing existing files.
        fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW, 0o600)
        os.close(fd)
        if operation == 'allocate':
            reply(output, {'ok': True, 'path': str(path)})
            return
        temporary = None
        try:
            size, expected = request.get('size'), request.get('sha256', '')
            if type(size) is not int or not 0 <= size <= MAX_BYTES:
                raise ValueError('Invalid upload size')
            if not isinstance(expected, str) or not re.fullmatch(r'[0-9a-f]{64}', expected):
                raise ValueError('Invalid upload checksum')
            fd, name = tempfile.mkstemp(dir=root, prefix='.upload-')
            temporary = Path(name)
            digest = hashlib.sha256()
            with os.fdopen(fd, 'wb') as file:
                remaining = size
                while remaining:
                    data = source.read(min(65536, remaining))
                    if not data:
                        raise ValueError('Incomplete upload')
                    remaining -= len(data)
                    digest.update(data)
                    file.write(data)
                file.flush()
                os.fsync(file.fileno())
            if digest.hexdigest() != expected:
                raise ValueError('Upload checksum mismatch')
            temporary.replace(path)
            temporary = None
            reply(output, {'ok': True, 'path': str(path), 'size': size, 'sha256': expected})
        except BaseException:
            path.unlink(missing_ok=True)
            raise
        finally:
            if temporary:
                temporary.unlink(missing_ok=True)
    elif operation == 'get':
        with regular(path) as file:
            size = os.fstat(file.fileno()).st_size
            if size > MAX_BYTES:
                raise ValueError('Download exceeds staging limit')
            digest = hashlib.sha256()
            while data := file.read(65536):
                digest.update(data)
            file.seek(0)
            reply(output, {'ok': True, 'size': size, 'sha256': digest.hexdigest()})
            remaining = size
            while remaining:
                data = file.read(min(65536, remaining))
                if not data:
                    raise ValueError('Staging file changed during download')
                output.write(data)
                remaining -= len(data)
            output.flush()
    elif operation == 'remove':
        path.unlink(missing_ok=True)  # Unlinks a symlink itself; never follows it.
        reply(output, {'ok': True})
    else:
        raise ValueError('Unknown staging operation')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', required=True, type=Path)
    args = parser.parse_args()
    try:
        serve(args.root, sys.stdin.buffer, sys.stdout.buffer)
    except Exception as error:
        reply(sys.stdout.buffer, {'ok': False, 'error': str(error)})
        return 1
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
