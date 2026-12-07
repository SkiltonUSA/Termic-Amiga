"""Explicit gateway recovery for the desktop proxy. Never replay a task."""
import asyncio
import json
from pathlib import Path
from bridge_client import FileLease, bridge_endpoint, text, failed_tool_reply


class RecoveryError(ConnectionError):
    """Operator guidance that is safe to display without transport payloads."""


def explain(error):
    if isinstance(error, BaseExceptionGroup):
        return '\n'.join(dict.fromkeys(explain(item) for item in error.exceptions))
    if isinstance(error, RecoveryError): return str(error)
    return type(error).__name__ + ': recovery did not complete; reservation retained.'


async def recover(session, url, path, action='inspect', confirmed=False, timeout=15):
    """Use an already-initialized raw MCP session; callers own its lifetime.

    Inspection is read-only, even while the proxy runs. Mutations take the
    same file lease as the relay and authenticate only its saved reservation.
    """
    if action not in ('inspect', 'enable', 'release'):
        raise ValueError('Unknown recovery action')
    url = bridge_endpoint(url); path = Path(path)
    async def call(name, args):
        reply = await asyncio.wait_for(session.call_tool(name, args), timeout)
        if failed_tool_reply(reply):
            raise RecoveryError('Gateway refused ' + name + '. Reservation file preserved.')
        return reply
    async def control(name, args):
        result = json.loads(text(await call(name, args)))
        if not isinstance(result, dict): raise RecoveryError('Invalid gateway control response')
        return result
    async def status():
        state = await control('amiga_bridge_status', {})
        if type(state.get('enabled')) is not bool or 'active' not in state or 'queued' not in state or 'reservation' not in state:
            raise RecoveryError('Incomplete gateway status')
        return state
    def report(state, note):
        # No raw token file or arbitrary gateway fields enter UI/log output.
        reservation = state.get('reservation') or {}
        return {'enabled': state['enabled'], 'active': state['active'], 'queued': state['queued'],
                'reservation': str(reservation.get('label', 'Reserved'))[:120] if reservation else None,
                'reason': str(state.get('blocked_reason', ''))[:300],
                'saved_reservation': path.is_file(), 'note': note}
    if action == 'inspect':
        return report(await status(), 'Inspection does not resume, enable, release or replay anything.')
    lease = FileLease(path)
    try: lease.acquire()
    except ConnectionError:
        raise RecoveryError('Another proxy process is using this reservation. Stop it before recovery.') from None
    try:
        state = await status()
        if state['active'] or state['queued']:
            raise RecoveryError('Gateway has active or queued operations. Wait and inspect again.')
        saved = json.loads(path.read_text()) if path.exists() else None
        if saved and (saved.get('url') != url or not isinstance(saved.get('token'), str) or not saved['token']):
            raise RecoveryError('Saved reservation is invalid or belongs to another endpoint. File preserved.')
        if action == 'enable' and not confirmed:
            raise RecoveryError('Inspect Workbench and confirm no requester or command is pending first.')
        if state['reservation']:
            if not saved:
                raise RecoveryError('Another client owns the gateway. Its reservation has been left alone.')
            await control('amiga_bridge_resume', {'token': saved['token']})
        if action == 'enable':
            if not state['enabled']:
                await control('amiga_bridge_enable', {'confirmed_idle': True})
            return report(await status(), 'Gateway enabled. Inspect workers before releasing your reservation.')
        if not state['enabled']:
            raise RecoveryError('Gateway is paused. Inspect Workbench before explicitly enabling it.')
        if state['reservation']:
            ports = text(await call('amiga_list_ports', {}))
            if 'TermicJob.' in ports or 'TermicCodexRelay' in ports or 'TermicHostSlot.' in ports:
                raise RecoveryError('An Amiga worker or relay is still registered. Reservation retained.')
            # Gateway release itself atomically checks active/queued operations.
            await control('amiga_bridge_release', {'token': saved['token'], 'confirmed_idle': True})
        if saved: path.unlink()
        return report(await status(), 'Idle reservation released. No task has been restarted.')
    finally:
        lease.release()


async def run(url, path, action='inspect', confirmed=False):
    from mcp import ClientSession
    from mcp.client.streamable_http import streamablehttp_client
    async with streamablehttp_client(bridge_endpoint(url)) as (read, write, _):
        async with ClientSession(read, write) as session:
            info = await asyncio.wait_for(session.initialize(), 15)
            if getattr(getattr(info, 'serverInfo', None), 'name', '') != 'Amiga-MCP':
                raise RecoveryError('Use the multi-client Amiga-MCP gateway on port 55110.')
            return await recover(session, url, path, action, confirmed)
