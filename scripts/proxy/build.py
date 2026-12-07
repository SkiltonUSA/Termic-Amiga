#!/usr/bin/env python3
"""Build on the target OS: macOS .app or Windows portable application folder."""
import argparse
from pathlib import Path
import plistlib
import subprocess
import sys
if sys.version_info[:2] != (3, 14):
    raise SystemExit('Build the proxy with Python 3.14, matching CI. Other frozen runtimes are not validated.')
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--signing-identity', help='macOS Developer ID Application name or fingerprint; otherwise ad-hoc')
args = parser.parse_args()
if args.signing_identity and sys.platform != 'darwin':
    raise SystemExit('--signing-identity requires macOS')
root = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(root / 'scripts/amiga'))
from release_policy import check_tree
command = [sys.executable, '-m', 'PyInstaller', '--noconfirm', '--clean', '--onedir',
    '--name', 'Termic AI Proxy', '--paths', str(root / 'scripts/amiga'),
    '--copy-metadata', 'PySide6-Essentials', '--copy-metadata', 'shiboken6', '--copy-metadata', 'mcp', '--copy-metadata', 'zeroconf', '--copy-metadata', 'ifaddr',
    '--hidden-import', 'cli_relay', '--hidden-import', 'git_service', '--hidden-import', 'relay_mcp', '--hidden-import', 'relay_dispatch', '--hidden-import', 'image_payload', '--hidden-import', 'agent_advice', '--collect-submodules', 'zeroconf',
    '--hidden-import', 'mcp.client.streamable_http', '--hidden-import', 'mcp.server.stdio', '--distpath', str(root / 'dist/proxy'),
    '--collect-submodules', 'uvicorn',
    '--workpath', str(root / '.context/proxy-build'), '--specpath', str(root / '.context')]
if args.signing_identity:
    command += ['--codesign-identity', args.signing_identity]
if sys.platform == 'darwin':
    command += ['--windowed', '--osx-bundle-identifier', 'com.skiltonusa.termic.ai-proxy']
else:
    command += ['--windowed']
command += [str(root / 'scripts/proxy/app.py')]
subprocess.run(command, check=True, cwd=root)

if sys.platform == 'darwin':
    bundle = root / 'dist/proxy/Termic AI Proxy.app'
    info = bundle / 'Contents/Info.plist'
    data = plistlib.loads(info.read_bytes())
    data['CFBundleShortVersionString'] = '0.2.5'
    data['CFBundleVersion'] = '0.2.5'
    info.write_bytes(plistlib.dumps(data))
    from PyInstaller.utils.osx import sign_binary
    sign_binary(str(bundle), identity=args.signing_identity, deep=True)
    subprocess.run(['codesign', '--verify', '--deep', '--strict', str(bundle)], check=True)

check_tree(root / "dist/proxy")
