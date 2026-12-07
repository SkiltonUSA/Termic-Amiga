#!/usr/bin/env python3
"""Publish only gateway identity and its SSH/Tailscale route through Avahi.

No MCP listener or hardware connection is created. Run as the normal Pi user.
"""
import argparse
import asyncio
import signal
import sys
import ipaddress
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import uuid

SERVICE = '_termic-amiga._tcp'


def validate(value):
    if not isinstance(value, dict) or value.get('v') != 1 or value.get('transport') != 'ssh-tailscale':
        raise ValueError('Unsupported gateway identity')
    if not re.fullmatch('[0-9a-f]{32}', value.get('id', '')):
        raise ValueError('Invalid gateway identity')
    name = value.get('name', '')
    if not isinstance(name, str) or not 1 <= len(name.encode('utf-8')) <= 63 or any(ord(c)<32 or ord(c)==127 for c in name):
        raise ValueError('Use a short printable gateway name')
    tail = ipaddress.IPv4Address(value.get('tail', ''))
    if tail not in ipaddress.ip_network('100.64.0.0/10'):
        raise ValueError('Use the Pi Tailscale IPv4 address')
    return {key: value[key] for key in ('v', 'id', 'name', 'transport', 'tail')}


def identity(path):
    path = Path(path)
    if path.is_symlink() or path.stat().st_size > 4096:
        raise ValueError('Invalid gateway identity file')
    return validate(json.loads(path.read_text()))


def prepare(path, name, tail):
    path = Path(path)
    if path.exists() or path.is_symlink():
        current = identity(path)
        if current['name'] != name or current['tail'] != tail:
            raise ValueError('Existing identity preserved; inspect before changing its route')
        return current
    value = validate({'v':1, 'id':uuid.uuid4().hex, 'name':name, 'tail':tail, 'transport':'ssh-tailscale'})
    path.parent.mkdir(parents=True, exist_ok=True, mode=0o700)
    descriptor = os.open(path, os.O_WRONLY|os.O_CREAT|os.O_EXCL, 0o600)
    with os.fdopen(descriptor, 'w') as output: json.dump(value, output)
    return value


def command(value, executable='avahi-publish-service'):
    value = validate(value)
    return [executable, '--no-fail', value['name'], SERVICE, '22', 'v=1',
            'id='+value['id'], 'transport=ssh-tailscale', 'tail='+value['tail']]


WHEEL='dbus_next-0.2.3-py3-none-any.whl'
WHEEL_SHA256='58948f9aff9db08316734c0be2a120f6dc502124d9642f55e90ac82ffb16a18b'


async def publish(value, status, bus_factory=None):
    if bus_factory is None:
        wheel=Path(__file__).with_name('discovery-libs')/WHEEL
        if not wheel.is_file():raise ValueError('Install the checksum-verified discovery dependency first')
        import hashlib
        if hashlib.sha256(wheel.read_bytes()).hexdigest()!=WHEEL_SHA256:raise ValueError('Discovery dependency checksum mismatch')
        sys.path.insert(0,str(wheel))
        from dbus_next.aio import MessageBus
        from dbus_next import BusType
        bus_factory=lambda:MessageBus(bus_type=BusType.SYSTEM)
    from dbus_next import Message,MessageType
    stopping=asyncio.Event();loop=asyncio.get_running_loop()
    for sig in (signal.SIGTERM,signal.SIGINT):loop.add_signal_handler(sig,stopping.set)
    bus=await bus_factory().connect();group=None
    async def call(path,interface,member,signature='',body=None):
        reply=await asyncio.wait_for(bus.call(Message(destination='org.freedesktop.Avahi',path=path,
            interface=interface,member=member,signature=signature,body=body or [])),10)
        if reply.message_type==MessageType.ERROR:raise RuntimeError('Avahi rejected '+member)
        return reply.body
    try:
        group=(await call('/','org.freedesktop.Avahi.Server','EntryGroupNew'))[0]
        iface='org.freedesktop.Avahi.EntryGroup'
        label=value['name']
        while len(label.encode('utf-8'))>53:label=label[:-1]
        label+=' ['+value['id'][:6]+']'
        # Avahi's documented AddService: interface, protocol (IPv4), flags,
        # name, type, domain, host, SSH port, TXT byte arrays.
        await call(group,iface,'AddService','iiussssqaay',[-1,0,0,label,SERVICE,'','',22,
            [part.encode('ascii') for part in command(value)[5:]]])
        await call(group,iface,'Commit')
        for _ in range(20):
            state=(await call(group,iface,'GetState'))[0]
            if state==2:break
            if state in (3,4):raise RuntimeError('Avahi name collision or publication failure')
            await asyncio.sleep(.5)
        else:raise TimeoutError('Avahi did not establish the advertisement')
        status.write_text(json.dumps({'published':True,'id':value['id'],'service':label+'.'+SERVICE+'.local.'}))
        while not stopping.is_set():
            try:await asyncio.wait_for(stopping.wait(),10)
            except TimeoutError:pass
            if (await call(group,iface,'GetState'))[0]!=2:raise RuntimeError('Avahi advertisement was lost')
    finally:
        status.unlink(missing_ok=True)
        if group:
            try:await call(group,'org.freedesktop.Avahi.EntryGroup','Free')
            except Exception:pass
        bus.disconnect()


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--identity',required=True,type=Path)
    args=parser.parse_args()
    asyncio.run(publish(identity(args.identity),args.identity.with_name('discovery-status.json')))


if __name__=='__main__':main()
