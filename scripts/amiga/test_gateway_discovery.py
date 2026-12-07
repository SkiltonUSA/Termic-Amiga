"""Discovery hints, trusted identity matching and private pairing persistence."""
import asyncio
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from types import SimpleNamespace
from unittest.mock import AsyncMock, patch
sys.path.insert(0,str(Path(__file__).parents[1]/'proxy'))
sys.path.insert(0,str(Path(__file__).parents[1]/'pi'))
import gateway_advertise as advertise
import gateway_discovery as discovery
import gateway_connection as connection
from pi_credentials import private_write
from install_gateway_discovery import unit


def identity():return {'v':1,'id':'a'*32,'name':'Fixture Amiga','tail':'100.64.0.10','transport':'ssh-tailscale'}


class DiscoveryTests(unittest.IsolatedAsyncioTestCase):
    def test_publish_and_parse_no_credentials_or_hardware_port(self):
        value=identity();cmd=advertise.command(value)
        self.assertEqual(cmd[3:5],['_termic-amiga._tcp','22'])
        self.assertNotIn('55110',' '.join(cmd))
        props={part.split('=',1)[0].encode():part.split('=',1)[1].encode() for part in cmd[5:]}
        info=SimpleNamespace(properties=props,port=22,name='Fixture Amiga.'+discovery.SERVICE,
            parsed_addresses=lambda:['192.0.2.10','127.0.0.1'])
        row=discovery.record(info);self.assertEqual(row['id'],value['id']);self.assertEqual(row['addresses'],['192.0.2.10'])
        for key,bad in [(b'transport',b'http'),(b'id',b'../../auth'),(b'tail',b'127.0.0.1')]:
            old=props[key];props[key]=bad
            with self.assertRaises(ValueError):discovery.record(info)
            props[key]=old
        info.name='Bad\nname.'+discovery.SERVICE
        with self.assertRaises(ValueError):discovery.record(info)

    def test_identity_persists_and_rejects_route_change(self):
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp)/'discovery.json'
            first=advertise.prepare(path,'Fixture Amiga','100.64.0.10')
            self.assertEqual(advertise.prepare(path,'Fixture Amiga','100.64.0.10'),first)
            with self.assertRaises(ValueError):advertise.prepare(path,'Fixture Amiga','100.64.0.11')
            self.assertEqual(advertise.identity(path),first)
            text=unit('/usr/bin/python3',Path('/home/alice/program'),Path('/home/alice/state'))
            self.assertNotIn('relay_service',text);self.assertNotIn('55110',text)
            self.assertIn('Restart=on-failure',text)

    async def test_avahi_dbus_publish_and_withdraw(self):
        callbacks=[];calls=[]
        class Message:
            def __init__(self,**kwargs):self.__dict__.update(kwargs)
        class Bus:
            async def connect(self):return self
            async def call(self,message):
                calls.append(message)
                body=['/fixture/group'] if message.member=='EntryGroupNew' else [2] if message.member=='GetState' else []
                return SimpleNamespace(message_type='reply',body=body)
            def disconnect(self):self.closed=True
        bus=Bus()
        class Status:
            def write_text(self,value):
                self.value=json.loads(value);callbacks[0]()
            def unlink(self,**kwargs):self.removed=True
        status=Status();loop=asyncio.get_running_loop()
        module=SimpleNamespace(Message=Message,MessageType=SimpleNamespace(ERROR='error'))
        with patch.dict(sys.modules,{'dbus_next':module}),patch.object(loop,'add_signal_handler',side_effect=lambda sig,fn:callbacks.append(fn)):
            await advertise.publish(identity(),status,bus_factory=lambda:bus)
        added=next(message for message in calls if message.member=='AddService')
        self.assertEqual(added.signature,'iiussssqaay');self.assertEqual(added.body[7],22)
        self.assertEqual(added.body[8][0],b'v=1')
        self.assertTrue(status.value['published'] and status.removed and bus.closed)
        self.assertEqual(calls[-1].member,'Free')

    async def test_untrusted_advertisement_cannot_start_pairing(self):
        selected=identity();selected['id']='b'*32
        with patch.object(connection,'trusted_gateway',AsyncMock(return_value=identity())),patch.object(connection,'pair',AsyncMock()) as pair:
            with self.assertRaisesRegex(ValueError,'does not match'):
                await connection.pair_gateway(selected,Path('/fixture/ssh.conf'),'Fixture','amiga:read',notify=lambda _:None,on_code=lambda _:None)
            pair.assert_not_called()

    async def test_existing_grant_preserved_and_transport_cannot_leave_loopback(self):
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp)/'computer-access.json';path.write_text('existing')
            with patch.object(connection,'trusted_gateway',AsyncMock(return_value=identity())):
                with self.assertRaisesRegex(ValueError,'already has'):
                    await connection.pair_gateway(identity(),Path(tmp)/'ssh.conf','Fixture','amiga:read',notify=lambda _:None,on_code=lambda _:None)
            self.assertEqual(path.read_text(),'existing')
            with self.assertRaises(FileExistsError):private_write(path,{'fixture':True},exclusive=True)
            self.assertEqual(path.read_text(),'existing')
        import httpx
        transport=connection.LocalTunnelTransport(12345)
        try:
            with self.assertRaises(ValueError):await transport.handle_async_request(httpx.Request('GET','http://example.com/token'))
        finally:await transport.aclose()

    async def test_pair_cancel_leaves_no_credential(self):
        from pair_pi import pair
        import httpx
        with tempfile.TemporaryDirectory() as tmp:
            destination=Path(tmp)/'grant.json';code=asyncio.Event()
            def reply(request):
                if request.url.path=='/register':return httpx.Response(201,json={'client_id':'fixture'})
                if request.url.path=='/authorize':return httpx.Response(302,headers={'location':'http://127.0.0.1:55110/pair?ticket=fixture'})
                return httpx.Response(200,text='<strong>12345678</strong>')
            task=asyncio.create_task(pair('http://127.0.0.1:55110',destination,'Fixture',
                transport=httpx.MockTransport(reply),notify=lambda _:None,on_code=lambda _:code.set()))
            await asyncio.wait_for(code.wait(),2);task.cancel()
            with self.assertRaises(asyncio.CancelledError):await task
            self.assertFalse(destination.exists())

if __name__=='__main__':unittest.main()
