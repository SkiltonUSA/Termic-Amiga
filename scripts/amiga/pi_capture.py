"""Retrieve a gateway screenshot through the Pi's restricted host staging.

Only an observed DevBench temporary image is accepted. The existing Amiga
Pi command copies it into allocated staging; the SSH key remains restricted.
"""
import asyncio
from pathlib import Path
import re
import sys
import uuid


def copy_command(source, destination):
    if not re.fullmatch(r'/tmp/amiga_screenshot_[A-Za-z0-9_-]+\.(png|ppm)', source):
        raise ValueError('Expected a DevBench temporary screenshot path')
    if not re.fullmatch(r'/[A-Za-z0-9/_.-]+', destination):
        raise ValueError('Unsupported Pi staging path')
    return 'CD RAM:\nPi cp '+source+' '+destination+' >T:TermicCapture.log\nEndCLI\n'


async def retrieve(bridge, stage, source, target, ssh_config):
    # Reject unexpected backend paths before any SSH or Amiga operation.
    copy_command(source, '/validation')
    sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'proxy'))
    from pi_transport import Staging, ssh_command
    transport = Staging(ssh_command(ssh_config))
    identifier = uuid.uuid4().hex
    remote = await transport.allocate(identifier)
    script = target.parent / '.capture-fetch'
    try:
        script.write_text(copy_command(source, remote), encoding='ascii')
        await bridge.call('amiga_push_file', {
            'local_path': str(script.resolve()), 'amiga_path': stage+'/capture-fetch'})
        await bridge.shell('NewShell "CON:20/30/500/100/Termic evidence transfer/CLOSE" FROM '+stage+'/capture-fetch')
        await asyncio.sleep(8)
        await transport.get(identifier, target.resolve())
        if target.stat().st_size < 100:
            raise RuntimeError('Screenshot copy failed; inspect T:TermicCapture.log')
    finally:
        script.unlink(missing_ok=True)
        await transport.remove(identifier)
