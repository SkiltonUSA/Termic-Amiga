#!/usr/bin/env python3
"""Check source/bundled adapter startup without SSH, Pi hardware or credentials."""
import argparse
import json
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.request


def free_ports():
    # Hold both sockets until both distinct ephemeral ports have been selected.
    with socket.socket() as first, socket.socket() as second:
        first.bind(('127.0.0.1',0));second.bind(('127.0.0.1',0))
        return first.getsockname()[1],second.getsockname()[1]


def request(port, *, host=None, origin=None, path='/health'):
    headers={}
    if host:headers['Host']=host
    if origin:headers['Origin']=origin
    req=urllib.request.Request(f'http://127.0.0.1:{port}'+path,headers=headers)
    try:
        reply=urllib.request.urlopen(req,timeout=2)
    except urllib.error.HTTPError as error:
        reply=error
    with reply:return reply.status,json.load(reply)


def check(command):
    with tempfile.TemporaryDirectory(prefix='termic-adapter-check-') as tmp:
        root=Path(tmp);port,tunnel=free_ports()
        config=root/'ssh.conf';config.write_text('Host termic-pi\n  HostName 192.0.2.1\n')
        log=root/'adapter.log'
        # A deliberately absent executable proves offline startup/retry handling.
        # It cannot contact an SSH server or read the user's real credentials.
        args=[*command,'--pi-adapter','--ssh-config',str(config),
              '--ssh',str(root/'no-such-ssh'), '--log',str(log),
              '--port',str(port),'--tunnel-port',str(tunnel)]
        with (root/'launcher.log').open('wb') as output:
            process=subprocess.Popen(args,stdout=output,stderr=subprocess.STDOUT)
            try:
                end=time.monotonic()+45
                while time.monotonic()<end:
                    if process.poll() is not None:
                        raise RuntimeError('Adapter exited before becoming ready: '+
                            (log.read_text(errors='replace') if log.exists() else (root/'launcher.log').read_text(errors='replace')))
                    try:
                        status,result=request(port)
                        if status==503 and result.get('relay_ready') is False:break
                    except (OSError,ValueError):pass
                    time.sleep(.1)
                else:raise RuntimeError('Adapter startup deadline expired')
                assert request(port,host='example.org')[0]==403
                assert request(port,origin='https://example.org')[0]==403
                assert request(port,path='/mcp')[0]==503
                assert process.poll() is None
                return {'adapter_started':True,'offline_status':True,'host_origin_checks':True,
                        'hardware_used':False}
            finally:
                if process.poll() is None:process.terminate()
                try:process.wait(timeout=10)
                except subprocess.TimeoutExpired:process.kill();process.wait(timeout=10)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary',nargs='?',type=Path)
    parser.add_argument('--source',action='store_true')
    args=parser.parse_args()
    if args.source==bool(args.binary):parser.error('Choose --source or a bundled binary')
    command=[sys.executable,str(Path(__file__).with_name('app.py'))] if args.source else [str(args.binary.resolve())]
    print(json.dumps(check(command)))
