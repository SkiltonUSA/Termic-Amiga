"""Studio313, Dominic Skilton — 17 December 2026. AGPL-3.0-or-later.
Resolve operator-approved logins on the host. Keep local inference on loopback.
"""
import asyncio
import hashlib
import json
import os
from pathlib import Path
import re
import uuid

LOCAL = {'ollama': 11434, 'lmstudio': 1234}


def route_for(state, job):
    """Amiga requests may select an alias, never a URL, key or filesystem path."""
    alias = job.get('route', '')
    provider = job.get('provider', 'codex')
    if not alias:
        return provider, state
    if not isinstance(alias, str) or not re.fullmatch('[a-z0-9_-]{1,31}', alias):
        raise ValueError('Invalid account alias')
    routes = json.loads((state / 'accounts.json').read_text(encoding='utf-8'))
    kind = routes.get(alias)
    if kind not in (*LOCAL, 'claude', 'codex', 'cursor') or (kind not in LOCAL and kind != provider):
        raise ValueError('Account missing or provider mismatch')
    directory = state / 'accounts' / alias
    if kind in LOCAL:
        if not job.get('model') or any(job.get(k) for k in ('fork_session','advice','images','effort')):
            raise ValueError('Local chat needs a model and default text settings')
        directory.mkdir(parents=True, exist_ok=True, mode=0o700)
    elif not (directory / kind).is_dir() or (kind=='codex' and not (directory/'codex/auth.json').is_file()):
        raise ValueError('Sign in to this account on the proxy first')
    return kind, directory


def object_or_empty(value):
    return value if isinstance(value, dict) else {}


class Usage:
    """Display provider measurements only. Cumulative usage is not context occupancy."""
    def __init__(self):
        self.context = self.primary = self.secondary = self.tokens = None

    @staticmethod
    def number(n):
        return type(n) is int and 0 <= n < 10**12

    def observe(self, event):
        params = object_or_empty(event.get('params'))
        method = event.get('method')
        if method == 'thread/tokenUsage/updated':
            usage = object_or_empty(params.get('tokenUsage'))
            last = (object_or_empty(usage.get('last'))).get('totalTokens')
            size = usage.get('modelContextWindow')
            if self.number(last) and self.number(size) and size:
                self.context = (last, size)
        elif method == 'account/rateLimits/updated':
            data = object_or_empty(params.get('rateLimits'))
            for name in ('primary','secondary'):
                used = (object_or_empty(data.get(name))).get('usedPercent')
                if type(used) in (int,float) and 0 <= used <= 100:
                    setattr(self, name, used)
        elif event.get('type') == 'result':
            usage = object_or_empty(event.get('usage'))
            a, b = usage.get('input_tokens'), usage.get('output_tokens')
            if self.number(a) and self.number(b):
                self.tokens = a, b

    def fields(self):
        parts = []
        if self.context:
            parts.append('Context %d/%d' % self.context)
        if self.tokens:
            parts.append('%d in / %d out' % self.tokens)
        if self.primary is not None:
            parts.append('Primary %g%% used' % self.primary)
        if self.secondary is not None:
            parts.append('Secondary %g%% used' % self.secondary)
        return {'usage':', '.join(parts)} if parts else {}


async def local_reply(provider, model, messages):
    import httpx
    # Neither the model nor the request can redirect project data to another host.
    url = 'http://127.0.0.1:%d/v1/chat/completions' % LOCAL[provider]
    async with httpx.AsyncClient(trust_env=False, follow_redirects=False, timeout=180) as client:
        async with client.stream('POST', url, json=dict(model=model, messages=messages,
                                                       stream=False, max_tokens=4096)) as reply:
            reply.raise_for_status()
            data = bytearray()
            async for chunk in reply.aiter_bytes():
                data.extend(chunk)
                if len(data)>512*1024:
                    raise ValueError('Local response too large')
    obj = json.loads(data)
    text = obj['choices'][0]['message']['content']
    if not isinstance(text,str) or not text.strip() or len(text.encode())>65536:
        raise ValueError('Invalid local response')
    return text, object_or_empty(obj.get('usage'))


async def local_chat(bridge, job, state, provider):
    from codex_relay import Mailbox, heartbeat_loop, drain_heartbeat
    box, stop = Mailbox(bridge, job), asyncio.Event()
    heartbeat = request = None
    status, usage = 'failed', Usage()
    try:
        await box.send('ping', route_control=True)
        await box.text('[%s local chat. Text only, no tools.]\n' % provider)
        thread = job['thread'] or uuid.uuid4().hex
        identity = [provider, job['model'], job.get('workspace'),job.get('profile'),job.get('chat',1),thread]
        digest = hashlib.sha256(json.dumps(identity).encode()).hexdigest()
        path = state/(digest+'.json')
        history = json.loads(path.read_text('utf-8')) if job['thread'] else []
        user = dict(role='user',content=job['prompt'])
        messages = [dict(role='system',content='Text advice only. You have no file or tool access.\n'+
                         job['instructions']+'\n'+'\n'.join(g['text'] for g in job['guidance'])),*history,user]
        heartbeat = asyncio.create_task(heartbeat_loop(box,stop))
        request = asyncio.create_task(local_reply(provider, job['model'], messages))
        done,_ = await asyncio.wait([request,heartbeat],timeout=240,return_when=asyncio.FIRST_COMPLETED)
        if heartbeat in done:
            await heartbeat
        if request not in done:
            raise TimeoutError('Local model timeout')
        text, counts = await request
        usage.observe(dict(type='result',usage=dict(input_tokens=counts.get('prompt_tokens'),
                                                     output_tokens=counts.get('completion_tokens'))))
        await box.text(text+'\n')
        history.extend([user,dict(role='assistant',content=text)])
        temp = state/(uuid.uuid4().hex+'.tmp')
        with os.fdopen(os.open(temp,os.O_CREAT|os.O_EXCL|os.O_WRONLY,0o600),'w',encoding='utf-8') as f:
            json.dump(history[-12:],f)
        temp.replace(path)
        await box.send('session',thread=thread)
        status = 'completed'
    except Exception:
        if not box.broken:
            await box.text('[Local chat failed. Check the local server and model, or start a new conversation.]\n')
    finally:
        if request:
            request.cancel()
            await asyncio.gather(request,return_exceptions=True)
        await drain_heartbeat(heartbeat,stop,box)
        if not box.broken:
            await box.send('done',status=status,**usage.fields())
            await bridge.remove(*(job['id']+s for s in ('.in','.out','.r0','.r1','.stopped')))
    return status=='completed'
