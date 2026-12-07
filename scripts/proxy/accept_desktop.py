"""Drive the packaged Start/Stop/restart/close flow against a synthetic MCP bridge."""
import json
from pathlib import Path
import socket
import shutil
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.request

if len(sys.argv) > 1 and sys.argv[1] == '--server':
    from mcp.server.fastmcp import FastMCP
    mcp = FastMCP('Amiga-MCP', host='127.0.0.1', port=int(sys.argv[2]))
    import zlib
    enabled = False
    files = {}
    reserved = False
    @mcp.tool()
    def amiga_bridge_status() -> str:
        return json.dumps({'enabled':enabled or not (Path(sys.argv[3])/'proxy.stop').exists(),'active':None,'queued':0,'reservation':{'label':'desktop fixture'} if reserved else None})
    @mcp.tool()
    def amiga_bridge_enable(confirmed_idle: bool) -> str:
        global enabled
        if not confirmed_idle:raise ValueError('Confirm inspection')
        enabled=True;return '{}'
    @mcp.tool()
    def amiga_bridge_reserve(label: str) -> str:
        global reserved
        reserved=True
        return json.dumps({'token':'synthetic-desktop-token'})
    @mcp.tool()
    def amiga_bridge_resume(token: str) -> str:
        assert token=='synthetic-desktop-token'
        return '{}'
    @mcp.tool()
    def amiga_bridge_release(token: str,confirmed_idle: bool) -> str:
        global reserved
        assert token=='synthetic-desktop-token' and confirmed_idle
        reserved=False
        return '{}'
    @mcp.tool()
    def amiga_list_ports() -> str:return 'No Termic workers'
    @mcp.tool()
    def amiga_run_script(script: str,timeout: int=10) -> str:
        if 'Rename Termic:Relay/host.next Termic:Relay/host.json' in script:
            current,previous,pending=('Termic:Relay/'+n for n in ('host.json','host.prev','host.next'))
            if current in files:
                files.pop(previous,None);files[previous]=files.pop(current)
            files[current]=files.pop(pending)
            return '[OK]'
        if 'Delete ' in script:files.pop(script.split('Delete ',1)[1],None)
        return '[OK]'
    @mcp.tool()
    def amiga_write_file(path: str,offset: int,hex_data: str) -> str:
        assert path=='Termic:Relay/host.next.tmp'
        files[path]=files.get(path,b'')[:offset]+bytes.fromhex(hex_data)
        return 'Write command sent'
    @mcp.tool()
    def amiga_checksum(path: str) -> str:
        raw=files[path]
        return f'File: {path}\nCRC32: {zlib.crc32(raw):08X}\nSize: {len(raw)} bytes'
    @mcp.tool()
    def amiga_rename(old_path: str,new_path: str) -> str:
        assert new_path=='Termic:Relay/host.next'
        files[new_path]=files.pop(old_path)
        return f'Renamed: {old_path} -> {new_path}'
    @mcp.tool()
    def amiga_list_dir(path: str) -> str:
        if (Path(sys.argv[3]) / 'test-bridge-down').exists():
            raise ConnectionError('Synthetic Amiga disconnect')
        if not files:return 'Empty directory: '+path
        return f'Directory: {path} ({len(files)} entries)\n'+'\n'.join(
            f'  FILE {p.rsplit("/",1)[-1]:30s} {len(raw):>8}  ' for p,raw in files.items())
    mcp.run(transport='streamable-http')
else:
    binary = str(Path(sys.argv[1]).resolve())
    with tempfile.TemporaryDirectory(prefix='termic-ui-') as temp:
        state = Path(temp)
        (state/'test-bridge-down').touch()
        with socket.socket() as s:
            s.bind(('127.0.0.1', 0)); port = s.getsockname()[1]
        server = subprocess.Popen([sys.executable, __file__, '--server', str(port), temp],
                                  stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            url = f'http://127.0.0.1:{port}/mcp'
            for _ in range(100):
                try:
                    urllib.request.urlopen(url, timeout=.2); break
                except urllib.error.HTTPError: break
                except urllib.error.URLError: time.sleep(.1)
            else: raise RuntimeError('Fixture bridge did not start')
            (state/'proxy.json').write_text(json.dumps({'bridge':url, 'autostart':False}))
            try:
                subprocess.run([binary, '--ui-test', temp], check=True, timeout=50)
            except Exception:
                if len(sys.argv)>2:
                    dest=Path(sys.argv[2]);dest.mkdir(parents=True,exist_ok=True)
                    if (state/'proxy.log').exists():shutil.copy2(state/'proxy.log',dest/'failed-proxy.log')
                raise
            evidence = json.loads((state/'ui-passed.json').read_text())
            assert all(evidence[k] for k in ('start','stop','restart','close','startup_retry','disconnect_retry','recovery'))
            if len(sys.argv)>2:
                dest=Path(sys.argv[2]);dest.mkdir(parents=True,exist_ok=True)
                shutil.copy2(state/'recovery.png',dest/'proxy-recovery.png')
                shutil.copy2(state/'ui-passed.json',dest/'proxy-ui-passed.json')
            print('Packaged recovery, reconnect, Start, Stop, restart and window-close passed.')
        finally:
            server.terminate()
            try: server.wait(timeout=5)
            except subprocess.TimeoutExpired: server.kill(); server.wait()
