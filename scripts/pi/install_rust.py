#!/usr/bin/env python3
"""Install a pinned minimal ARMv6 Rust toolchain as the Pi login user.

No sudo, shell profile changes, system packages, or shared A314 credentials.
An interrupted rustup install can be rerun with the same pinned toolchain.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import shutil
import subprocess
import tempfile
import urllib.request

HOST = 'arm-unknown-linux-gnueabihf'
TOOLCHAIN = '1.85.1'
BOOTSTRAP = 'https://static.rust-lang.org/rustup/archive/1.29.3/' + HOST + '/rustup-init'
SHA256 = '56319bf0c965276fac4c5be99241782d03b647cc79af8934ba9afda0351288cc'


def install():
    if os.getuid() == 0 or platform.system() != 'Linux' or platform.machine() != 'armv6l':
        raise ValueError('Run as the ARMv6 Pi login user, not root')
    if not shutil.which('cc'):
        raise ValueError('A C linker (cc) is required on the Pi')
    # Dedicated homes keep the optional toolchain separate from a user's Rust.
    root = Path.home() / '.local/share/termic-rust'
    root.mkdir(parents=True, exist_ok=True, mode=0o700)
    if shutil.disk_usage(root).free < 1500 * 1024 * 1024:
        raise ValueError('At least 1.5 GiB free space is required')
    env = dict(os.environ, CARGO_HOME=str(root / 'cargo'), RUSTUP_HOME=str(root / 'rustup'),
               RUSTUP_IO_THREADS='1', RUSTUP_CONCURRENT_DOWNLOADS='1',
               RUSTUP_UNPACK_RAM='220200960')
    with tempfile.TemporaryDirectory(prefix='install-', dir=str(root)) as temp:
        bootstrap = Path(temp) / 'rustup-init'
        digest = hashlib.sha256()
        print('Downloading verified ARMv6 rustup bootstrap...', flush=True)
        with urllib.request.urlopen(BOOTSTRAP, timeout=90) as source, bootstrap.open('wb') as output:
            while True:
                block = source.read(65536)
                if not block:
                    break
                digest.update(block)
                output.write(block)
                if output.tell() > 32 * 1024 * 1024:
                    raise ValueError('Bootstrap exceeds size limit')
        if digest.hexdigest() != SHA256:
            raise ValueError('Rustup bootstrap checksum mismatch')
        bootstrap.chmod(0o700)
        subprocess.run([str(bootstrap), '-y', '--no-modify-path', '--profile', 'minimal',
                        '--default-host', HOST, '--default-toolchain', TOOLCHAIN],
                       env=env, check=True, timeout=5400)
    versions = {}
    for name in ('rustc', 'cargo'):
        versions[name] = subprocess.check_output(
            [str(root / 'cargo/bin' / name), '--version'], env=env, timeout=90).decode().strip()
    verify_toolchain(root, env)
    return dict(status='completed', host=HOST, toolchain=TOOLCHAIN, compile_run_test=True, **versions)


def verify_toolchain(root, env):
    # --version alone missed an upstream compiler SIGILL on the actual Pi Zero.
    # Only advertise success after this CPU compiles, executes and tests Rust.
    env = dict(env, CARGO_BUILD_JOBS='1', CARGO_INCREMENTAL='0',
               CARGO_PROFILE_DEV_DEBUG='0', CARGO_PROFILE_TEST_DEBUG='0')
    with tempfile.TemporaryDirectory(prefix='check-', dir=str(root)) as directory:
        project = Path(directory)
        (project/'Cargo.toml').write_text('[package]\nname="termic_check"\nversion="0.1.0"\nedition="2021"\n')
        (project/'src').mkdir()
        (project/'src/main.rs').write_text('fn main() { println!("TERMIC_RUST_READY"); }\n#[test] fn check() { assert_eq!(2 + 2, 4); }\n')
        cargo = str(root/'cargo/bin/cargo')
        for operation in ('run', 'test'):
            result = subprocess.run([cargo, operation, '--offline', '--quiet', '-j', '1'],
                                    cwd=project, env=env, stdout=subprocess.PIPE,
                                    stderr=subprocess.STDOUT, timeout=1800)
            output = result.stdout.decode('utf8', 'replace')
            if result.returncode or (operation == 'run' and 'TERMIC_RUST_READY' not in output):
                raise RuntimeError('Rust compiler self-test failed: ' + output[-4096:])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--receipt', type=Path, required=True)
    args = parser.parse_args()
    try:
        result = install()
    except Exception as error:
        result = {'status': 'failed', 'error': str(error)}
    temporary = args.receipt.with_suffix('.tmp')
    temporary.write_text(json.dumps(result, indent=2))
    os.replace(str(temporary), str(args.receipt))
    print(json.dumps(result, indent=2), flush=True)
    return 0 if result['status'] == 'completed' else 1


if __name__ == '__main__':
    raise SystemExit(main())
