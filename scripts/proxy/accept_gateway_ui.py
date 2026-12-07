"""Written Qt pairing flow against real OAuth routes and synthetic owner records."""
import asyncio
import json
from pathlib import Path
import sys
import tempfile
import time
sys.path.insert(0,str(Path(__file__).parents[1]/'amiga'))
sys.path.insert(0,str(Path(__file__).parents[1]/'pi'))
from PySide6.QtWidgets import QApplication
from PySide6.QtTest import QTest
import httpx
from starlette.applications import Starlette
from starlette.responses import JSONResponse
from starlette.routing import Route
from mcp_access import AccessStore,RESOURCE
from mcp_authorization import protect_gateway
from pi_credentials import private_read
from pair_pi import pair
from gateway_dialog import GatewayDialog


def main(output):
    output.mkdir(parents=True,exist_ok=True)
    app=QApplication.instance() or QApplication([])
    def until(condition):
        deadline=time.monotonic()+15
        while not condition():
            app.processEvents()
            if time.monotonic()>deadline:raise AssertionError('UI condition timed out')
            QTest.qWait(10)
        app.processEvents()
    with tempfile.TemporaryDirectory() as tmp:
        root=Path(tmp);store=AccessStore(root/'owner');destination=root/'computer-access.json'
        async def mcp(request):return JSONResponse({'jsonrpc':'2.0','id':1,'result':{}})
        backend=protect_gateway(Starlette(routes=[Route('/mcp',mcp,methods=['POST'])]),store)
        row={'id':'a'*32,'name':'Fixture Amiga','tail':'100.64.0.10','addresses':['192.0.2.10'],'source':'LAN'}
        async def scanner():return [dict(row)]
        async def verifier(config):return dict(row,source='Saved connection',addresses=[])
        async def pairer(selected,config,name,scopes,**kw):
            return await pair(RESOURCE.removesuffix('/mcp'),destination,name,scopes=scopes,
                transport=httpx.ASGITransport(app=backend),**kw)
        dialog=GatewayDialog(config=root/'ssh.conf',scanner=scanner,verifier=verifier,pairer=pairer)
        dialog.show()
        try:
            dialog.find.click();until(lambda:dialog.work is None)
            assert dialog.list.count()==1 and 'LAN and saved connection' in dialog.list.item(0).text()
            dialog.name.setText('Fixture laptop');dialog.pair.click();until(lambda:len(dialog.code.text())==8)
            assert 'compare code' in dialog.status.text()
            pending=store.pending()[-1];assert pending['code']==dialog.code.text()
            assert dialog.find.isEnabled() is False and dialog.cancel.isEnabled()
            assert dialog.grab().save(str(output/'pairing.png'))
            store.approve(pending['id'],['amiga:read'],accepted=True,display_code=pending['code'])
            until(lambda:dialog.work is None)
            assert dialog.status.text().startswith('Paired.'),dialog.status.text()
            saved=private_read(destination);assert store.token(saved['access_token'])['scopes']==['amiga:read']
            # Re-pair preserves the original grant.
            original=destination.read_bytes();dialog.pair.click();until(lambda:dialog.work is None)
            assert 'already exists' in dialog.status.text();assert destination.read_bytes()==original
            store.revoke(saved['client_id']);destination.unlink()
            # Decline grants nothing.
            dialog.pair.click();until(lambda:bool(dialog.code.text()))
            pending=store.pending()[-1];store.approve(pending['id'],[],accepted=False)
            until(lambda:dialog.work is None)
            assert 'declined' in dialog.status.text() and not destination.exists()
            # Cancel leaves no local grant and the dialog can be closed safely.
            dialog.pair.click();until(lambda:bool(dialog.code.text()));dialog.cancel.click()
            until(lambda:dialog.work is None);assert 'Cancelled' in dialog.status.text() and not destination.exists()
            dialog.pair.click();until(lambda:bool(dialog.code.text()));dialog.close()
            until(lambda:dialog.work is None and not dialog.isVisible())
        finally:
            dialog.cancel_work();until(lambda:dialog.work is None);dialog.close()
        # Offline/no-result state keeps the pairing button disabled.
        async def empty():return []
        async def offline(config):raise ConnectionError('offline')
        dialog=GatewayDialog(config=root/'ssh.conf',scanner=empty,verifier=offline,pairer=pairer)
        dialog.show();dialog.find.click();until(lambda:dialog.work is None)
        assert dialog.list.count()==0 and not dialog.pair.isEnabled()
        assert 'unavailable' in dialog.status.text();dialog.close()
    (output/'passed.json').write_text(json.dumps({'discovery_merge':True,'pair_code':True,'approval':True,
        'read_only':True,'existing_grant_preserved':True,'decline':True,'cancel':True,'close_during_pair':True,'offline':True}))
    print('Qt discovery and pairing flow passed.')

if __name__=='__main__':main(Path(sys.argv[1]))
