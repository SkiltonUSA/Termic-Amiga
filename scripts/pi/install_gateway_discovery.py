#!/usr/bin/env python3
"""Install a separate user-owned Bonjour publisher; keep the gateway running."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import time
from gateway_advertise import prepare,WHEEL,WHEEL_SHA256

FILES=('gateway_advertise.py','relay_stage.py')


def unit(python, program, state):
    def quote(value):
        value=str(value)
        if any(c in value for c in '\r\n\0'):raise ValueError('Invalid unit path')
        return '"'+value.replace('\\','\\\\').replace('"','\\"').replace('%','%%').replace('$','$$')+'"'
    return ('[Unit]\nDescription=Termic Amiga Bonjour discovery\n'
        '[Service]\nType=simple\nUMask=0077\nExecStart='+ ' '.join(quote(v) for v in
        (python,program/'gateway_advertise.py','--identity',state/'discovery.json'))+
        '\nRestart=on-failure\nRestartSec=15\nTimeoutStopSec=10\n'
        '[Install]\nWantedBy=default.target\n')


def install(source, name, tail):
    if sys.platform!='linux' or os.getuid()==0:raise ValueError('Run as the normal Pi user')
    active=subprocess.run(['systemctl','is-active','avahi-daemon'],capture_output=True,text=True,timeout=10)
    if active.returncode:raise ValueError('Enable avahi-daemon on the Pi first; no existing service was changed.')
    environment=dict(os.environ)
    runtime=Path('/run/user')/str(os.getuid())
    if not runtime.is_dir() or runtime.stat().st_uid!=os.getuid():raise ValueError('Pi user service manager is unavailable')
    environment['XDG_RUNTIME_DIR']=str(runtime)
    environment['DBUS_SESSION_BUS_ADDRESS']='unix:path='+str(runtime/'bus')
    home=Path.home();program=home/'.local/lib/termic-relay';state=home/'.local/state/termic-relay'
    if not (program/'relay_stage.py').is_file():raise ValueError('Install the paired Pi relay first')
    source=Path(source)
    for name_ in FILES:
        if not (source/name_).is_file():raise ValueError('Missing discovery source')
    wheel=source/WHEEL
    if not wheel.is_file() or hashlib.sha256(wheel.read_bytes()).hexdigest()!=WHEEL_SHA256:
        raise ValueError('Missing or modified dbus-next wheel')
    value=prepare(state/'discovery.json',name,tail)
    target=home/'.config/systemd/user/termic-amiga-discovery.service'
    backup=state/('discovery-backup-'+str(time.time_ns()));backup.mkdir(mode=0o700)
    for name_ in FILES:
        destination=program/name_
        if destination.exists():shutil.copy2(destination,backup/name_)
        pending=program/(name_+'.discovery-new');shutil.copyfile(source/name_,pending);pending.chmod(0o755 if name_=='relay_stage.py' else 0o644);pending.replace(destination)
    libraries=program/'discovery-libs';libraries.mkdir(exist_ok=True)
    shutil.copyfile(wheel,libraries/WHEEL)
    target.parent.mkdir(parents=True,exist_ok=True)
    if target.exists():shutil.copy2(target,backup/target.name)
    target.write_text(unit(Path(sys.executable),program,state))
    subprocess.run(['systemctl','--user','daemon-reload'],check=True,timeout=30,env=environment)
    subprocess.run(['systemctl','--user','enable',target.name],check=True,timeout=30,env=environment)
    status=state/'discovery-status.json';status.unlink(missing_ok=True)
    subprocess.run(['systemctl','--user','restart',target.name],check=True,timeout=30,env=environment)
    until=time.monotonic()+30
    while time.monotonic()<until:
        if status.exists() and json.loads(status.read_text()).get('id')==value['id']:break
        time.sleep(.5)
    else:raise TimeoutError('Publisher did not confirm its Avahi advertisement')
    subprocess.run(['systemctl','--user','is-active','--quiet',target.name],check=True,timeout=10,env=environment)
    return {'installed':True,'id':value['id'],'backup':str(backup),'gateway_restarted':False}


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source',type=Path,required=True);parser.add_argument('--name',default='Termic Amiga')
    parser.add_argument('--tail',required=True);parser.add_argument('--receipt',type=Path,required=True)
    args=parser.parse_args()
    try:result=install(args.source,args.name,args.tail)
    except Exception as error:result={'installed':False,'error':str(error)}
    args.receipt.write_text(json.dumps(result))
    raise SystemExit(0 if result['installed'] else 1)
