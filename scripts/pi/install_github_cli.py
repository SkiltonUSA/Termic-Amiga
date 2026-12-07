#!/usr/bin/env python3
"""Install a pinned, checksum-verified GitHub CLI for the Pi login user.

No sudo or authentication transfer. Run gh auth login interactively afterwards.
"""
import argparse
import hashlib
import io
import json
import os
from pathlib import Path
import platform
import subprocess
import tarfile
import tempfile
import urllib.request

VERSION = '2.106.1'
SHA256 = {
    'armv6': '7a6ab1c03577e75601258d8f6ee9a1c48643f01d37330aab48412259fa75be5d',
    'arm64': 'b661012cb007e5bb27ddc95946c1a4280d266f93af0c99cae7623b7480b72024',
}
MAX_ARCHIVE = 32 * 1024 * 1024


def architecture(machine):
    if machine in ('armv6l', 'armv7l', 'armv8l'):
        return 'armv6'
    if machine in ('aarch64', 'arm64'):
        return 'arm64'
    raise ValueError('Unsupported Pi architecture: ' + machine)


def payload(raw, arch):
    if len(raw) > MAX_ARCHIVE or hashlib.sha256(raw).hexdigest() != SHA256[arch]:
        raise ValueError('GitHub CLI archive checksum mismatch')
    prefix = 'gh_%s_linux_%s/' % (VERSION, arch)
    result = {}
    # Read named regular members only. Never extract paths or links from tar.
    with tarfile.open(fileobj=io.BytesIO(raw), mode='r:gz') as archive:
        for name in ('bin/gh', 'LICENSE'):
            entry = archive.getmember(prefix + name)
            if not entry.isfile() or entry.size > 64 * 1024 * 1024:
                raise ValueError('Invalid GitHub CLI archive member')
            result[name] = archive.extractfile(entry).read()
    return result


def write(path, data, mode):
    path.parent.mkdir(parents=True, exist_ok=True)
    fd, temporary = tempfile.mkstemp(dir=str(path.parent))
    try:
        with os.fdopen(fd, 'wb') as stream:
            stream.write(data)
            stream.flush()
            os.fsync(stream.fileno())
            os.fchmod(stream.fileno(), mode)
        os.replace(temporary, str(path))
    finally:
        if os.path.exists(temporary):
            os.unlink(temporary)


def install():
    if platform.system() != 'Linux' or os.getuid() == 0:
        raise ValueError('Run as the normal Pi Linux user')
    arch = architecture(platform.machine())
    destination = Path.home() / '.local/bin/gh'
    license_path = Path.home() / '.local/share/termic-pi/github-cli/LICENSE'
    if destination.exists() or destination.is_symlink():
        raise ValueError('Existing ~/.local/bin/gh preserved; inspect it before updating')
    url = 'https://github.com/cli/cli/releases/download/v%s/gh_%s_linux_%s.tar.gz' % (VERSION, VERSION, arch)
    with urllib.request.urlopen(url, timeout=120) as response:
        raw = response.read(MAX_ARCHIVE + 1)
    files = payload(raw, arch)
    write(license_path, files['LICENSE'], 0o644)
    write(destination, files['bin/gh'], 0o755)
    checked = subprocess.run([str(destination), '--version'], check=True,
                             stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=30)
    return {'status': 'completed', 'path': str(destination), 'architecture': arch,
            'version': checked.stdout.decode().splitlines()[0], 'sha256': SHA256[arch],
            'authentication': 'not configured; run ~/.local/bin/gh auth login on the Pi'}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--receipt', required=True, type=Path)
    args = parser.parse_args()
    try:
        result = install()
    except Exception as error:
        result = {'status': 'failed', 'error': str(error)}
    args.receipt.write_text(json.dumps(result, indent=2))
    print(json.dumps(result, indent=2))
    return int(result['status'] != 'completed')


if __name__ == '__main__':
    raise SystemExit(main())
