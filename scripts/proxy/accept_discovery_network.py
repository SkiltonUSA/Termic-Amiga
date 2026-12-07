"""Real local multicast discovery with a synthetic, non-connectable gateway."""
import asyncio
import json
from pathlib import Path
import sys
from zeroconf import ServiceInfo, IPVersion
from zeroconf.asyncio import AsyncZeroconf
from gateway_discovery import discover,SERVICE

async def main(out):
    out.mkdir(parents=True,exist_ok=True)
    zc=AsyncZeroconf(ip_version=IPVersion.V4Only)
    info=ServiceInfo(SERVICE,'Fixture Amiga.'+SERVICE,port=22,
        properties={'v':'1','id':'f'*32,'transport':'ssh-tailscale','tail':'100.64.0.99'},
        server='termic-fixture.local.',parsed_addresses=['192.0.2.99'],host_ttl=5,other_ttl=5)
    try:
        await zc.async_register_service(info)
        rows=await discover(4)
        assert any(row['id']=='f'*32 for row in rows), 'Multicast fixture not discovered'
        await zc.async_unregister_service(info)
        rows=await discover(4)
        assert not any(row['id']=='f'*32 for row in rows), 'Withdrawn fixture remains'
    finally:await zc.async_close()
    (out/'passed.json').write_text(json.dumps({'real_multicast':True,'discovery':True,'withdrawal':True}))
    print('Multicast advertisement discovery and withdrawal passed.')

if __name__=='__main__':asyncio.run(main(Path(sys.argv[1])))
