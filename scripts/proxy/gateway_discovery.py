"""Termic DNS-SD discovery. Advertisements are hints, never trust anchors."""
import asyncio
import ipaddress
import re

SERVICE = '_termic-amiga._tcp.local.'


def record(info):
    props = info.properties
    def field(key):
        value = props.get(key.encode(), b'')
        if not isinstance(value, bytes) or len(value) > 128:
            raise ValueError('Invalid discovery record')
        return value.decode('ascii')
    identifier = field('id')
    if field('v') != '1' or field('transport') != 'ssh-tailscale' or not re.fullmatch('[0-9a-f]{32}', identifier):
        raise ValueError('Unsupported discovery record')
    tail = ipaddress.IPv4Address(field('tail'))
    if tail not in ipaddress.ip_network('100.64.0.0/10') or info.port != 22:
        raise ValueError('Unsupported gateway route')
    name = info.name.removesuffix('.'+SERVICE)
    if not 1 <= len(name) <= 63 or any(ord(c) < 32 or ord(c) == 127 for c in name):
        raise ValueError('Invalid gateway name')
    addresses = []
    for raw in info.parsed_addresses():
        address = ipaddress.ip_address(raw)
        if not address.is_loopback and not address.is_unspecified and not address.is_multicast:
            addresses.append(str(address))
    return {'id': identifier, 'name': name, 'tail': str(tail), 'addresses': addresses[:8], 'source': 'LAN'}


async def discover(seconds=6):
    from zeroconf import ServiceStateChange, IPVersion
    from zeroconf.asyncio import AsyncZeroconf, AsyncServiceBrowser
    zc = AsyncZeroconf(ip_version=IPVersion.V4Only)
    rows, tasks, generation = {}, set(), {}
    capacity = asyncio.Semaphore(8)
    async def resolve(name, version):
        async with capacity:
            info = await zc.async_get_service_info(SERVICE, name, timeout=1800)
            if info and generation.get(name) == version:
                try: rows[name] = record(info)
                except (ValueError, UnicodeError): rows.pop(name, None)
    def changed(zeroconf, service_type, name, state_change):
        if name not in generation and len(generation) >= 64:
            return
        generation[name] = generation.get(name, 0)+1
        if state_change == ServiceStateChange.Removed:
            rows.pop(name, None)
        elif len(tasks) < 64:
            task = asyncio.create_task(resolve(name, generation[name]))
            tasks.add(task); task.add_done_callback(tasks.discard)
    browser = AsyncServiceBrowser(zc.zeroconf, SERVICE, handlers=[changed])
    try:
        await asyncio.sleep(seconds)
        return sorted(rows.values(), key=lambda row: (row['name'], row['id']))
    finally:
        await browser.async_cancel()
        for task in tasks: task.cancel()
        await asyncio.gather(*tasks, return_exceptions=True)
        await zc.async_close()
