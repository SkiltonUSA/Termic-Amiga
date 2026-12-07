"""Portable test peer for the host transport, not a deployable Pi service.

The actual Pi helper's ownership and symlink checks are tested on POSIX.
This peer lets Windows exercise binary pipes and atomic host downloads while
keeping remote protocol paths POSIX, as they are on the real Pi.
"""
import hashlib
import json
from pathlib import Path
import re
import sys

root=Path(sys.argv[1])
request=json.loads(sys.stdin.buffer.readline())
identifier=request['id']
assert re.fullmatch('[0-9a-f]{32}',identifier)
path=root/(identifier+'.bin')
def reply(value):
    sys.stdout.buffer.write(json.dumps(value).encode()+b'\n')
    sys.stdout.buffer.flush()
operation=request['op']
if operation=='allocate':
    with path.open('xb'):pass
    reply({'ok':True,'path':'/fixture/'+path.name})
elif operation=='put':
    data=sys.stdin.buffer.read(request['size'])
    assert len(data)==request['size']
    digest=hashlib.sha256(data).hexdigest()
    assert digest==request['sha256']
    with path.open('xb') as file:file.write(data)
    reply({'ok':True,'path':'/fixture/'+path.name,'size':len(data),'sha256':digest})
elif operation=='get':
    data=path.read_bytes()
    reply({'ok':True,'size':len(data),'sha256':hashlib.sha256(data).hexdigest()})
    sys.stdout.buffer.write(data);sys.stdout.buffer.flush()
elif operation=='remove':
    path.unlink(missing_ok=True);reply({'ok':True})
else:raise ValueError('Unexpected test operation')
