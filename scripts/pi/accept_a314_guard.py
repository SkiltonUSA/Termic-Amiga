#!/usr/bin/env python3
"""Test the guard in disposable Linux user/network namespaces, without sudo.

No host firewall or network interface is changed. The peer lives in another
disposable network namespace, so the test exercises non-loopback input too.
"""
import argparse
import json
import os
from pathlib import Path
import socket
import subprocess
import sys

PEER = '''import json,socket,subprocess,sys
print('ready',flush=True)
assert sys.stdin.readline().strip()=='configure'
for args in [('addr','add','192.0.2.2/30','dev','guard1'),('link','set','guard1','up')]:
 subprocess.run(['ip',*args],check=True,capture_output=True)
print('configured',flush=True)
for line in sys.stdin:
 if line.strip()=='stop':break
 result={}
 for port in (7110,7111):
  try:
   with socket.create_connection(('192.0.2.1',port),timeout=2):result[str(port)]='connected'
  except ConnectionRefusedError:result[str(port)]='refused'
  except OSError as error:result[str(port)]=type(error).__name__
 print(json.dumps(result),flush=True)
'''


def inside(outer_net, outer_user):
    if (os.geteuid()!=0 or os.readlink('/proc/self/ns/net')==outer_net or
            os.readlink('/proc/self/ns/user')==outer_user):
        raise RuntimeError('Refusing to test outside disposable user AND network namespaces')
    import a314_guard as guard
    def ip(*args):subprocess.run(['ip',*args],check=True,capture_output=True,timeout=5)
    ip('link','set','lo','up')
    ip('link','add','guard0','type','veth','peer','name','guard1')
    peer=subprocess.Popen(['unshare','--net',sys.executable,'-u','-c',PEER],
        stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
    listeners=[]
    try:
        assert peer.stdout.readline().strip()=='ready'
        ip('link','set','guard1','netns',str(peer.pid))
        ip('addr','add','192.0.2.1/30','dev','guard0');ip('link','set','guard0','up')
        for port in (7110,7111):
            listener=socket.socket();listener.bind(('0.0.0.0',port));listener.listen(16);listeners.append(listener)
        peer.stdin.write('configure\n');peer.stdin.flush()
        assert peer.stdout.readline().strip()=='configured'
        def probe():
            peer.stdin.write('probe\n');peer.stdin.flush()
            return json.loads(peer.stdout.readline())
        assert probe()=={'7110':'connected','7111':'connected'}
        guard.apply()
        blocked={'7110':'refused','7111':'connected'}
        assert probe()==blocked
        with socket.create_connection(('127.0.0.1',7110),timeout=2):pass
        guard.apply()
        assert probe()==blocked
        print(json.dumps({'isolated_namespaces':True,'baseline_connected':True,
            'non_loopback_control_refused':True,'other_port_unchanged':True,
            'loopback_allowed':True,'repeat_apply':True,'host_firewall_changed':False}))
    finally:
        peer.terminate()
        try:peer.wait(timeout=5)
        except subprocess.TimeoutExpired:peer.kill();peer.wait(timeout=5)
        for listener in listeners:listener.close()


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--inside',nargs=2,metavar=('OUTER_NET','OUTER_USER'))
    args=parser.parse_args()
    if not sys.platform.startswith('linux'):
        parser.error('Run on Linux with unprivileged user namespaces, nft and ip available')
    if args.inside:
        inside(*args.inside)
        return
    # The wrapper must never install rules in its own namespace, even as root.
    namespaces=[os.readlink('/proc/self/ns/'+name) for name in ('net','user')]
    subprocess.run(['unshare','--user','--map-root-user','--net',sys.executable,
        str(Path(__file__).resolve()),'--inside',*namespaces],check=True,timeout=40)


if __name__=='__main__':main()
