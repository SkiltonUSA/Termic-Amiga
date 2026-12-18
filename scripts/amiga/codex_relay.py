#!/usr/bin/env python3
# Termic Amiga - host agent relay
# Amiga adaptation: Studio313, Dominic Skilton
# Documentation date: 2026-12-07
# - Connect host coding agents to the bounded Amiga mailbox.
# - Coordinate provider sessions, verified transfers and task completion.
# Licence: GNU AGPL v3 or later (AGPL-3.0-or-later); see LICENSE.
# Original Termic and dependency credits remain in README.md and their notices.
"""Termic Amiga -> existing DevBench MCP -> local Codex app-server.

No network listener. Credentials and Codex history stay on the Mac. Only the
native worker's bounded tools are exposed; the model cannot call the bridge.
"""
import argparse
import asyncio
import hashlib
from contextlib import AsyncExitStack
import json
import os
from pathlib import Path
import re
import shutil
import sys
import tempfile
import time
import unicodedata
import zlib
from host_process import executable_command, process_options
from bridge_client import FileLease, failed_tool_reply, text as reply_text

ID = re.compile(r'[0-9a-f]{8}-[0-9a-f]{8}-[0-9a-f]{4}\Z')
THREAD = re.compile(r'[0-9a-fA-F-]{1,64}\Z')
TOOLS = {'list_sources', 'read_source', 'read_file', 'write_source', 'write_file', 'build', 'system_info', 'run_arexx', 'run_python', 'run_program'}
WRITE = {'write_source', 'write_file', 'build', 'run_arexx', 'run_python', 'run_program'}
MAX_JSON = 65536


def validate_job(job):
    if not isinstance(job, dict) or job.get('protocol') not in (1, 2, 3) or not ID.fullmatch(job.get('id', '')):
        raise ValueError('Unsupported relay request')
    provider = job.get('provider', 'codex')
    if provider not in ('codex', 'claude', 'cursor', 'git') or (job['protocol'] == 1 and provider != 'codex'):
        raise ValueError('Unsupported relay provider')
    if type(job.get('chat',1)) is not int or not 1<=job.get('chat',1)<=4:
        raise ValueError('Invalid conversation slot')
    if 'route' in job and (provider=='git' or not isinstance(job['route'],str) or not re.fullmatch('[a-z0-9_-]{1,31}',job['route'])):
        raise ValueError('Invalid proxy account')
    if type(job.get('fork_session', False)) is not bool or (job.get('fork_session') and provider not in ('codex', 'claude')):
        raise ValueError('Session fork is supported only by Codex and Claude')
    if type(job.get('advice', False)) is not bool or (job.get('advice') and provider not in ('codex', 'claude')):
        raise ValueError('Read-only advice requires Codex or Claude')
    effort = job.get('effort', '')
    if not isinstance(effort, str) or effort not in ('', 'low', 'medium', 'high', 'xhigh', 'max', 'ultra'):
        raise ValueError('Invalid reasoning effort')
    if effort and (provider not in ('codex', 'claude') or (provider == 'claude' and effort == 'ultra')):
        raise ValueError('This provider does not support the selected effort')
    for key, limit in [('prompt', 8192), ('instructions', 8192), ('model', 127), ('thread', 64)]:
        value = job.get(key)
        if not isinstance(value, str) or len(value.encode('utf-8')) > limit or '\0' in value:
            raise ValueError('Invalid relay request field')
    if not job['prompt'].strip() or (job['thread'] and not THREAD.fullmatch(job['thread'])):
        raise ValueError('Invalid prompt or conversation identifier')
    if type(job.get('readonly')) is not bool or type(job.get('limit')) is not int or not 1 <= job['limit'] <= (129 if provider=='git' else 32):
        raise ValueError('Invalid relay access limits')
    if type(job.get('reply_slots', False)) is not bool:
        raise ValueError('Invalid reply capability')
    if job['protocol'] == 3:
        for key, limit in [('workspace', 383), ('profile', 63)]:
            value = job.get(key)
            if not isinstance(value, str) or not value or len(value.encode()) > limit or any(ord(c) < 32 for c in value):
                raise ValueError('Invalid relay workspace identity')
    if provider=='git':
        if not job['readonly']:raise ValueError('Git service only reads Amiga sources')
        from git_service import request
        request(job['prompt'])
    from image_payload import validate_images
    validate_images(job)
    guides = job.get('guidance')
    if not isinstance(guides, list) or len(guides) > 2:
        raise ValueError('Invalid project guidance')
    for guide in guides:
        if guide.get('path') not in ('AGENTS.md', '.agents/skills/termic/SKILL.md') or not isinstance(guide.get('text'), str) or len(guide['text'].encode('utf-8')) > 8192:
            raise ValueError('Invalid project guidance')
    # Tool descriptions/schema come from our code, never an untrusted mailbox.
    return job


def dynamic_tools(readonly, advice=False):
    def spec(name, description, fields):
        return {'type': 'function', 'name': name, 'description': description,
                'inputSchema': {'type': 'object', 'properties': {x: {'type': 'string'} for x in fields},
                                'required': fields, 'additionalProperties': False}}
    all_tools = [spec('list_sources', 'List C/H, Rust, Cargo manifests, Python, ARexx, text and Markdown files in the selected Amiga task.', []),
                 spec('read_source', 'Read main.c from the Amiga task.', []),
                 spec('read_file', 'Read a task C/H, Rust, Cargo manifests, Python, ARexx, text or Markdown file or named project guidance.', ['path']),
                 spec('write_source', 'Replace main.c, preserving a backup. Maximum 32 KiB.', ['source']),
                 spec('write_file', 'Save a task C/H, Rust, Cargo manifests, Python, ARexx, text or Markdown file with a backup. Maximum 32 KiB.', ['path', 'source']),
                 spec('build', 'Build Cargo.toml on Pi Linux or native sources on Amiga. Returns output and exit code.', []),
                 spec('system_info', 'Read live Amiga hardware, OS and runtime information.', []),
                 spec('run_arexx', 'Execute a saved workspace .rexx or .rx script. Waits for exit; returns output and exit code.', ['path']),
                 spec('run_python', 'Execute a saved workspace .py file with MicroPython. Waits for exit; returns output and exit code.', ['path']),
                 spec('run_program', 'Run Pi Cargo or Amiga Program after a successful build in this turn. Waits for exit; returns output and exit code.', [])]
    if advice:
        from agent_advice import SPEC
        all_tools.append(SPEC)
    return [t for t in all_tools if not readonly or t['name'] not in WRITE]


def display_text(text):
    # Classic TextEditor transcript is plain text, not UTF-8 or terminal escapes.
    text = text.replace('\u2014', '-').replace('\u2013', '-').replace('\u2019', "'")
    text = unicodedata.normalize('NFKD', text).encode('ascii', 'replace').decode('ascii')
    return ''.join(c for c in text if c in '\n\t' or 32 <= ord(c) < 127)


def decode_hex_dump(text, offset):
    data = bytearray()
    for line in text.splitlines():
        match = re.fullmatch(r'([0-9a-fA-F]{8})  ([0-9a-fA-F ]{47})   .*', line)
        if not match or int(match[1], 16) != offset + len(data):
            raise ConnectionError('Invalid bridge file data')
        try:
            block = bytes.fromhex(match[2])
        except ValueError:
            raise ConnectionError('Invalid bridge file bytes') from None
        if not 1 <= len(block) <= 16: raise ConnectionError('Invalid bridge file block')
        data.extend(block)
    if not data: raise ConnectionError('Empty bridge file reply')
    return bytes(data)


def decode_checksum(text, path):
    match = re.fullmatch(r'File: ' + re.escape(path) +
                         r'\nCRC32: ([0-9a-fA-F]{8})\nSize: ([0-9]+) bytes', text)
    if not match:
        raise ConnectionError('Invalid bridge checksum reply')
    return int(match[1], 16), int(match[2])


class PublicationUncertain(ConnectionError):
    """Rename was attempted once; only a matching worker reply proves delivery."""


def default_state():
    if sys.platform == 'win32':
        return Path(os.environ.get('LOCALAPPDATA', str(Path.home() / 'AppData/Local'))) / 'Termic-Amiga/relay'
    return Path.home() / 'Library/Application Support/Termic-Amiga/relay'


class RelayLock:
    def __init__(self, state):
        self.lease = FileLease(state / 'relay')
        try:
            self.lease.acquire()
        except ConnectionError:
            raise RuntimeError('Another AI proxy is running. Stop it before starting this one.') from None

    def close(self):
        self.lease.release()


class Bridge:
    def __init__(self, url, root='Termic:Relay', reservation_path=None):
        if not re.fullmatch(r'[A-Za-z0-9:_/-]+', root):
            raise ValueError('Invalid Amiga relay drawer')
        self.url, self.root = url, root.rstrip('/')
        self.reservation_path = reservation_path
        self.stack = AsyncExitStack()
        self.lock = asyncio.Lock()

    async def __aenter__(self):
        from bridge_client import ClientSession
        from mcp.client.streamable_http import streamablehttp_client
        try:
            read, write, _ = await self.stack.enter_async_context(streamablehttp_client(self.url))
            self.session = await self.stack.enter_async_context(ClientSession(read, write, bridge_url=self.url, reservation_path=self.reservation_path))
            await self.session.initialize()
            return self
        except BaseException:
            # __aexit__ is not called when __aenter__ fails. Close partially
            # entered MCP task groups in this same task before reconnecting.
            await self.stack.__aexit__(*sys.exc_info())
            raise

    async def __aexit__(self, *args):
        await self.stack.__aexit__(*args)

    async def release_if_idle(self):
        return await self.session.release_if_idle()

    def path(self, name):
        if not re.fullmatch(r'[a-zA-Z0-9.-]+', name):
            raise ValueError('Invalid mailbox filename')
        return self.root + '/' + name

    async def call(self, name, args):
        # The session owns each RPC deadline after acquiring its queue lock.
        r = await self.session.call_tool(name, args)
        if failed_tool_reply(r):
            raise ConnectionError('Amiga bridge operation failed: ' + name)
        return reply_text(r)

    async def shell(self, script):
        return await self.call('amiga_run_script', {'script': 'FailAt 10\n' + script, 'timeout': 10})

    async def read(self, name):
        return (await self.read_many(name))[name]

    async def read_many(self, *names):
        for name in names: self.path(name)
        async with self.lock:
            # DevBench broadcasts some uncorrelated file errors to concurrent
            # clients. Only read-only operations may be retried. Never infer
            # absence from a shell capture path or an unreadable-file response.
            for attempt in range(3):
                try:
                    entries = await self.entries_once()
                    return {name: await self.read_file(name, entries) for name in names}
                except (ConnectionError, TimeoutError):
                    if attempt == 2: raise
                    await asyncio.sleep(.25)

    async def entries(self):
        for attempt in range(3):
            try:
                return await self.entries_once()
            except (ConnectionError, TimeoutError):
                if attempt == 2: raise
                await asyncio.sleep(.25)

    async def entries_once(self):
        text = await self.call('amiga_list_dir', {'path': self.root})
        if text == 'Empty directory: ' + self.root:
            return {}
        lines = text.splitlines()
        header = re.fullmatch(re.escape('Directory: ' + self.root) + r' \((\d+) entries\)', lines[0]) if lines else None
        if not header or int(header[1]) != len(lines)-1:
            raise ConnectionError('Invalid relay directory reply')
        entries = {}
        for line in lines[1:]:
            entry = re.fullmatch(r'  (FILE|DIR ) (.+?) +(\d+|-)  .*', line)
            if not entry or entry[2].casefold() in entries:
                raise ConnectionError('Invalid relay directory entry')
            entries[entry[2].casefold()] = int(entry[3]) if entry[1] == 'FILE' and entry[3].isdigit() else None
        return entries

    async def read_file(self, name, entries):
        remote = self.path(name)
        if name.casefold() not in entries:
            return None
        size = entries[name.casefold()]
        if size is None:
            raise ConnectionError('Relay message is not a file')
        if size > MAX_JSON:
            raise ValueError('Relay message too large')
        raw = bytearray()
        while len(raw) < size:
            count = min(1024, size-len(raw))
            block = await self.call('amiga_read_file', {'path': remote, 'offset': len(raw), 'size': count})
            chunk = decode_hex_dump(block, len(raw))
            if len(chunk) != count:
                raise ConnectionError('Incomplete relay file reply')
            raw.extend(chunk)
        # READFILE's formatted reply carries offsets but no filename. Verify
        # the assembled bytes against a checksum explicitly naming this file.
        # A replaced file or a misrouted same-offset chunk must be read again.
        await self.verify_file(name, raw)
        return raw.decode('utf-8')

    async def verify_file(self, name, raw):
        remote = self.path(name)
        expected = zlib.crc32(raw), len(raw)
        for attempt in range(3):
            try:
                check = await self.call('amiga_checksum', {'path': remote})
                actual = decode_checksum(check, remote)
                break
            except (ConnectionError, TimeoutError):
                if attempt == 2: raise
                await asyncio.sleep(.25)
        if actual != expected:
            raise ConnectionError('Relay file checksum mismatch')

    async def remove_locked(self, name, entries):
        remote = self.path(name)
        if name.casefold() not in entries:
            return entries
        try:
            await self.shell(f'Delete {remote}')
        except (ConnectionError, TimeoutError):
            # Do not repeat a mutation after a missing acknowledgement.
            # A fresh, validated directory listing can prove it completed.
            pass
        entries = await self.entries()
        if name.casefold() in entries:
            raise ConnectionError('Relay file removal was not confirmed')
        return entries

    async def write(self, name, value, *, stopped=None, previous=None):
        raw = json.dumps(value, ensure_ascii=True, separators=(',', ':')).encode()
        if len(raw) > MAX_JSON:
            raise ValueError('Relay message too large')
        async with self.lock:
            remote = self.path(name)
            if stopped: self.path(stopped)
            if previous: self.path(previous)
            entries = await self.entries()
            if stopped and stopped.casefold() in entries:
                raise ConnectionError('Amiga task stopped')
            if name.casefold() in entries:
                raise ConnectionError('Previous relay request has not been consumed')
            if previous:
                entries = await self.remove_locked(previous, entries)
            await self.remove_locked(name + '.tmp', entries)
            for offset in range(0, len(raw), 1024):
                chunk = raw[offset:offset+1024]
                try:
                    await self.call('amiga_write_file', {'path': remote + '.tmp', 'offset': offset,
                                                        'hex_data': chunk.hex()})
                except (ConnectionError, TimeoutError):
                    # Confirm exactly the prefix sent so far, without sending
                    # that chunk again or publishing an incomplete request.
                    await self.verify_file(name + '.tmp', raw[:offset+len(chunk)])
            # WRITEFILE is sent once. A concurrent reader's unrelated ERR can
            # interrupt CHECKSUM, so repeat only this read-only verification.
            await self.verify_file(name + '.tmp', raw)
            entries = await self.entries()
            if stopped and stopped.casefold() in entries:
                raise ConnectionError('Amiga task stopped')
            if name.casefold() in entries:
                raise ConnectionError('Previous relay request has not been consumed')
            try:
                renamed = await self.call('amiga_rename', {'old_path':remote+'.tmp', 'new_path':remote})
            except (ConnectionError, TimeoutError) as error:
                raise PublicationUncertain('Relay publication acknowledgement was lost') from error
            if renamed != f'Renamed: {remote}.tmp -> {remote}':
                raise PublicationUncertain('Relay publication was not acknowledged')

    async def remove(self, *names):
        for name in names: self.path(name)
        async with self.lock:
            entries = await self.entries()
            for name in names:
                entries = await self.remove_locked(name, entries)


# Ordered publication: sequence numbers distinguish fresh replies from old mail.
# Deja vu belongs in the comments, not in a second execution of a build command.
class Mailbox:
    def __init__(self, bridge, job):
        self.bridge, self.job = bridge, job
        self.seq = 0
        self.broken = False
        self.lock = asyncio.Lock()

    async def send(self, kind, **fields):
        async with self.lock:
            if self.broken:
                raise ConnectionError('Relay mailbox is disconnected')
            try:
                return await self.exchange(kind, fields)
            except (TimeoutError, ConnectionError, json.JSONDecodeError):
                self.broken = True
                raise

    async def exchange(self, kind, fields):
        ident = self.job['id']
        self.seq += 1
        # A submission shares one listing for Stop, pending input and stale
        # files. Publication still requires a fresh listing after upload.
        frame = {'id': ident, 'seq': self.seq, 'kind': kind, **fields}
        if self.job.get('reply_slots', False):
            # The worker deletes the previous slot only after this next input
            # arrives. We never poll a file while it is being replaced.
            frame['reply_slot'] = self.seq & 1
            response_name = ident + '.r' + str(self.seq & 1)
        else:
            response_name = ident + '.out'
        stopped_name = ident + '.stopped'
        try:
            await self.bridge.write(ident + '.in', frame, stopped=stopped_name,
                                    previous=None if self.job.get('reply_slots', False) else response_name)
        except PublicationUncertain:
            # The worker may already have consumed the input and started a
            # build. Poll its ID/sequence-matched reply; never rename/resend.
            pass
        # A native compiler can take several minutes on a 68k machine. Keep
        # ordinary calls bounded, but do not abandon a healthy larger build.
        timeout = 900 if kind == 'tool' and fields.get('name') == 'build' else 180 if kind == 'tool' else 45
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            replies = await self.bridge.read_many(response_name, stopped_name)
            raw = replies[response_name]
            if raw:
                reply = json.loads(raw)
                if reply.get('id') == ident and reply.get('seq') == self.seq:
                    if not reply.get('ok'):
                        raise RuntimeError('Amiga rejected operation or tool-call limit reached')
                    return reply.get('text', '')
            if replies[stopped_name] is not None:
                raise ConnectionError('Amiga task stopped')
            await asyncio.sleep(.25)
        raise TimeoutError('Amiga relay did not acknowledge the message')

    async def text(self, text):
        plain = display_text(text)
        for offset in range(0, len(plain), 4096):
            await self.send('text', text=plain[offset:offset + 4096])


async def heartbeat_loop(mailbox, stop, interval=10):
    while not stop.is_set():
        try:
            await asyncio.wait_for(stop.wait(), interval)
        except TimeoutError:
            await mailbox.send('ping')


async def drain_heartbeat(task, stop, mailbox):
    # Cancelling an exchange after assigning its sequence can leave a gap.
    # Let an in-flight ping finish before publishing the terminal frame.
    stop.set()
    if task:
        try:
            await asyncio.wait_for(task, 60)
        except (Exception, asyncio.CancelledError):
            mailbox.broken = True


class LiveText:
    """Coalesce provider deltas without blocking their event readers on Amiga IO.

    One bounded buffer, one writer, and explicit barriers before tools/done.
    Never retry an uncertain mailbox delivery (that could duplicate text).
    """
    def __init__(self, mailbox, interval=.2):
        self.mailbox, self.interval = mailbox, interval
        self.pending = ''
        self.total = 0
        self.lock = asyncio.Lock()
        self.changed = asyncio.Event()
        self.task = asyncio.create_task(self.run())

    def add(self, text):
        if self.task.done():
            self.task.result()
        if not isinstance(text, str):
            raise ValueError('Invalid streamed text')
        if self.total + len(text) > 262144:
            raise ValueError('Streamed response exceeds transcript limit')
        self.total += len(text)
        self.pending += text
        if text:
            self.changed.set()

    async def flush(self):
        async with self.lock:
            text, self.pending = self.pending, ''
            self.changed.clear()
            if text:
                await self.mailbox.text(text)

    async def run(self):
        while True:
            await self.changed.wait()
            await asyncio.sleep(self.interval)
            await self.flush()

    async def finish(self):
        if self.task.done():
            self.task.result()
        await self.flush()
        if self.task.done():
            self.task.result()

    async def close(self):
        self.task.cancel()
        await asyncio.gather(self.task, return_exceptions=True)


class MessageText:
    """Reconcile final Codex messages with already displayed deltas by item ID."""
    def __init__(self, live):
        self.live, self.items, self.completed = live, {}, set()

    def delta(self, ident, text):
        if not ident or ident in self.completed:
            return
        self.live.add(text)
        self.items[ident] = self.items.get(ident, '') + text

    def complete(self, ident, text):
        if ident in self.completed:
            return
        previous = self.items.pop(ident, '')
        if not text.startswith(previous):
            raise ValueError('Completed message differs from streamed text')
        self.live.add(text[len(previous):] + '\n')
        self.completed.add(ident)


class Codex:
    def __init__(self, executable, home, work):
        self.executable, self.home, self.work = executable, home, work
        self.pending, self.events, self.next_id = {}, asyncio.Queue(), 0
        self.proc = self.reader = None

    async def start(self):
        # Isolate MCP, plugins and project configuration from the user's normal Codex.
        env = {k: v for k, v in os.environ.items()
               if not k.startswith(('CODEX_', 'OPENAI_'))}
        env['CODEX_HOME'] = str(self.home)
        flags = ['shell_tool', 'multi_agent', 'apps', 'browser_use', 'computer_use', 'skill_search']
        command = executable_command(self.executable) + ['app-server', '--listen', 'stdio://']
        for flag in flags:
            command += ['--disable', flag]
        command += ['-c', 'web_search="disabled"', '-c', 'features.skip_host_skill_discovery=true']
        self.proc = await asyncio.create_subprocess_exec(*command, cwd=self.work, env=env,
            stdin=asyncio.subprocess.PIPE, stdout=asyncio.subprocess.PIPE,
            stderr=asyncio.subprocess.DEVNULL, limit=4 * 1024 * 1024, **process_options())
        self.reader = asyncio.create_task(self.read_loop())
        await self.rpc('initialize', {'clientInfo': {'name': 'termic_amiga', 'version': '0.1.0'},
                                      'capabilities': {'experimentalApi': True}})
        await self.send({'method': 'initialized'})
        account = await self.rpc('account/read', {'refreshToken': False})
        if not account.get('account') or account['account'].get('type') != 'chatgpt':
            raise RuntimeError('Sign in with ChatGPT on the Mac before starting the relay')

    async def send(self, obj):
        self.proc.stdin.write((json.dumps(obj) + '\n').encode())
        await self.proc.stdin.drain()

    async def rpc(self, method, params):
        self.next_id += 1
        ident = self.next_id
        future = asyncio.get_running_loop().create_future()
        self.pending[ident] = future
        try:
            await self.send({'id': ident, 'method': method, 'params': params})
            return await asyncio.wait_for(future, 60)
        finally:
            self.pending.pop(ident, None)

    async def read_loop(self):
        try:
            while raw := await self.proc.stdout.readline():
                event = json.loads(raw)
                if 'method' not in event and event.get('id') in self.pending:
                    future = self.pending[event['id']]
                    if not future.done():
                        if 'error' in event:
                            future.set_exception(RuntimeError('Codex rejected request: ' + str(event['error'].get('code'))))
                        else:
                            future.set_result(event.get('result', {}))
                else:
                    await self.events.put(event)
        finally:
            for f in self.pending.values():
                if not f.done():
                    f.set_exception(RuntimeError('Codex app-server disconnected'))
            await self.events.put({'method': '_disconnected'})

    async def close(self):
        if self.proc and self.proc.returncode is None:
            self.proc.terminate()
            try:
                await asyncio.wait_for(self.proc.wait(), 5)
            except asyncio.TimeoutError:
                self.proc.kill()
                await self.proc.wait()
        if self.reader:
            await self.reader


def prepare_home(state, auth_home):
    state.mkdir(parents=True, exist_ok=True, mode=0o700)
    home, work = state / 'codex', state / 'workspace'
    home.mkdir(exist_ok=True, mode=0o700)
    work.mkdir(exist_ok=True, mode=0o700)
    auth = auth_home / 'auth.json'
    target = home / 'auth.json'
    if not target.exists():
        if not auth.is_file():
            raise RuntimeError('Run codex login on the Mac first; no file-based sign-in was found')
        try:
            target.symlink_to(auth.resolve())
        except OSError:
            if os.name != 'nt': raise
            shutil.copyfile(auth, target)
            target.chmod(0o600)
    if os.name == 'nt' and target.exists() and not target.is_symlink() and auth.is_file() and auth.stat().st_mtime > target.stat().st_mtime:
        shutil.copyfile(auth, target)
    return home, work


class EffortUnavailable(ValueError):
    """Safe, user-facing explanation generated by local capability validation."""


async def codex_effort(codex, model, requested):
    """Use advertised model capabilities; never silently downgrade a choice."""
    cursor = None
    for _ in range(20):
        page = await codex.rpc('model/list', {'limit': 100, **({'cursor': cursor} if cursor else {})})
        for row in page.get('data', []):
            if model in (row.get('model'), row.get('id')):
                effort = requested or row.get('defaultReasoningEffort')
                supported = [v.get('reasoningEffort') for v in row.get('supportedReasoningEfforts', [])]
                if effort and effort in supported:
                    return effort
                raise EffortUnavailable('Codex model does not advertise effort '+(requested or 'Default')+'. Choose another effort or model.')
        next_cursor = page.get('nextCursor')
        if not next_cursor or next_cursor == cursor:break
        cursor = next_cursor
    raise EffortUnavailable('Cannot verify effort for the selected Codex model. Update the proxy/CLI or choose another model.')


async def codex_session(codex, job, config):
    method = 'thread/fork' if job.get('fork_session') else 'thread/resume'
    response = await codex.rpc(method, {**config, 'threadId': job['thread'], 'excludeTurns': True})
    if job.get('fork_session') and response.get('thread', {}).get('id') == job['thread']:
        raise ValueError('Codex did not create a separate conversation; turn not started')
    return response


# Provider turn: translate events and tool results while heartbeat and cleanup
# remain part of the same job lifetime. The model thinks; we keep the receipts.
async def run_job(bridge, job, executable, home, work):
    mailbox = Mailbox(bridge, job)
    from host_accounts import Usage
    usage = Usage()
    codex = Codex(executable, home, work)
    thread = turn = None
    heartbeat = None
    heartbeat_stop = asyncio.Event()
    status = 'failed'
    calls = 0
    live = LiveText(mailbox)
    messages = MessageText(live)
    image_dir=tempfile.TemporaryDirectory(prefix="termic-images-")
    from agent_advice import Advice, NAME, guarded
    advice = Advice(job, executable, home=home, work=work)
    try:
        await mailbox.send('ping', route_control=True, effort_control=True, session_control=True, image_control=True, advice_control=True)
        await mailbox.text('[Connecting to Codex on Mac...]\n')
        await codex.start()
        print("Codex connected using ChatGPT sign-in.", flush=True)
        heartbeat = asyncio.create_task(heartbeat_loop(mailbox, heartbeat_stop))
        config = {'cwd': str(work), 'approvalPolicy': 'never', 'sandbox': 'read-only',
                  'developerInstructions': job['instructions'] + '\nUse only the supplied Amiga tools. '
                  'There is no local project, shell, browser or subagent access. Use run_arexx, run_python, or build then run_program when the task requests execution. '
                  'When available, consult_agent requests a text-only second opinion; it cannot execute or inspect files. '
                  'Use ASCII C89/ARexx for Amiga projects. If Cargo.toml exists, use Rust for Pi Linux; build and run_program route over A314 to offline Cargo. Do not attempt to install tools or obtain credentials.'}
        if job['model']:
            config['model'] = job['model']
        if job['thread']:
            response = await codex_session(codex,job,config)
        else:
            response = await codex.rpc('thread/start', {**config, 'environments': [],
                                                       'dynamicTools': dynamic_tools(job['readonly'], job.get('advice', False))})
        thread = response['thread']['id']
        from image_payload import fetch_images,codex_images_supported
        images=[]
        if job.get('images'):
            await codex_images_supported(codex,response.get('model') or job['model'])
            await mailbox.text('[Loading selected task images...]\n')
            images=await fetch_images(bridge,job,image_dir.name)
        effort = job.get('effort', '')
        # Resumption may retain an earlier turn override. Default explicitly
        # restores the advertised model default instead of retaining that value.
        if effort or job['thread']:
            effort = await codex_effort(codex, response.get('model') or job['model'], effort)
        if effort:
            await mailbox.text('[Codex effort: '+effort+']\n')
        await mailbox.send('session', thread=thread)
        prompt = ''.join(f"Current project guidance ({g['path']}):\n{g['text']}\n\n" for g in job['guidance'])
        prompt += 'Current user task:\n' + job['prompt']
        started = await codex.rpc('turn/start', {'threadId': thread, 'environments': [],
            'input': [{'type': 'text', 'text': prompt}]+[{'type':'localImage','path':str(path.resolve())} for _,path in images], **({'effort': effort} if effort else {})})
        turn = started['turn']['id']
        deadline = time.monotonic() + 1500
        while time.monotonic() < deadline:
            get_event = asyncio.create_task(codex.events.get())
            finished, _ = await asyncio.wait([get_event, heartbeat, live.task], timeout=min(15, max(.1, deadline-time.monotonic())), return_when=asyncio.FIRST_COMPLETED)
            if not finished:
                get_event.cancel()
                await asyncio.gather(get_event, return_exceptions=True)
                continue
            if live.task in finished:
                get_event.cancel()
                await asyncio.gather(get_event, return_exceptions=True)
                await live.task
            if heartbeat in finished:
                get_event.cancel()
                await asyncio.gather(get_event, return_exceptions=True)
                await heartbeat
            event = await get_event
            usage.observe(event)
            method, params = event.get('method'), event.get('params', {})
            if method == '_disconnected':
                raise RuntimeError('Codex disconnected')
            if 'id' in event and method:
                if method == 'item/tool/call':
                    name = params.get('tool')
                    calls += 1
                    if params.get('threadId') != thread or name not in (TOOLS | ({NAME} if job.get('advice') else set())) or (job['readonly'] and name in WRITE) or calls > job['limit']:
                        result, ok = 'Tool unavailable or task tool-call limit reached.', False
                    elif name == NAME:
                        await live.finish()
                        await mailbox.text('\n[Read-only second opinion: supplied text only]\n')
                        try:
                            result = await guarded(advice(params.get('arguments', {})), heartbeat, live.task)
                            ok = True
                        except (ValueError, RuntimeError, TimeoutError) as error:
                            result, ok = 'Second opinion unavailable: ' + type(error).__name__, False
                        await mailbox.text('[Second opinion returned]\n')
                    else:
                        print('Amiga tool: ' + name, flush=True)
                        await live.finish()
                        await mailbox.text('\n[Amiga: ' + name + ']\n')
                        result = await mailbox.send('tool', name=name, arguments=params.get('arguments', {}))
                        await mailbox.text('[Amiga tool returned: ' + name + ']\n')
                        ok = True
                    await codex.send({'id': event['id'], 'result': {
                        'contentItems': [{'type': 'inputText', 'text': result}], 'success': ok}})
                    if calls > job['limit']:
                        raise RuntimeError('Task tool-call limit reached')
                else:
                    # Never silently approve extra host permissions or command execution.
                    await codex.send({'id': event['id'], 'error': {'code': -32601,
                                      'message': 'This client supports only bounded Amiga tool calls.'}})
            elif method == 'item/agentMessage/delta' and params.get('threadId') == thread and params.get('turnId') == turn:
                messages.delta(params.get('itemId'), params.get('delta', ''))
            elif method == 'item/completed' and params.get('threadId') == thread and params.get('turnId') == turn and params.get('item', {}).get('type') == 'agentMessage':
                item = params['item']
                messages.complete(item.get('id'), item.get('text', ''))
            elif method == 'turn/completed' and params.get('turn', {}).get('id') == turn:
                await live.finish()
                status = params['turn']['status']
                if status != 'completed':
                    await mailbox.text('[Codex turn failed or interrupted. Check Mac login, model access and usage limits.]\n')
                break
        else:
            raise TimeoutError('Codex turn exceeded the 25-minute limit')
    except (Exception, asyncio.CancelledError) as error:
        if thread and turn:
            try:
                await codex.rpc('turn/interrupt', {'threadId': thread, 'turnId': turn})
            except Exception:
                pass
        try:
            await live.finish()
            detail = str(error) if isinstance(error, EffortUnavailable) else type(error).__name__ + '. Check the Mac relay, sign-in and bridge.'
            await mailbox.text('[Relay stopped: ' + detail + ']\n')
        except Exception:
            pass
        print('Relay task stopped: ' + type(error).__name__, flush=True)
        if isinstance(error, asyncio.CancelledError):
            raise
    finally:
        await live.close()
        await drain_heartbeat(heartbeat, heartbeat_stop, mailbox)
        await codex.close()
        image_dir.cleanup()
        try:
            await mailbox.send('done', status=status if status in ('completed', 'failed', 'interrupted') else 'failed', **usage.fields())
            await bridge.remove(*(job['id'] + suffix for suffix in ('.in', '.out', '.r0', '.r1', '.stopped')))
        except Exception:
            status = 'failed'
    return status == 'completed' and not mailbox.broken


async def dispatch_job(bridge, job, args):
    provider = job.get('provider', 'codex')
    if provider=='git':
        from git_service import run_git_job
        return await run_git_job(bridge,job,args.state_dir)
    from host_accounts import LOCAL, local_chat, route_for
    provider,state = route_for(args.state_dir,job)
    if provider in LOCAL:
        return await local_chat(bridge,job,state,provider)
    if provider == 'codex':
        home, work = prepare_home(state, state/'codex' if job.get('route') else args.auth_home)
        work = job_workspace(work, job)
        return await run_job(bridge, job, args.codex, home, work)
    from cli_relay import run_cli_job
    return await run_cli_job(bridge, job, getattr(args, provider), state)


def job_workspace(root, job):
    # Stable across turns, different for every native workspace/profile pair.
    # Never interpret the Amiga path as a path on the host.
    if job.get('protocol') == 3:
        key = job['workspace'].casefold() + '\0' + job['profile'].casefold()
        if job.get('chat',1)!=1:
            key += '\0chat' + str(job['chat'])
        root = root / hashlib.sha256(key.encode()).hexdigest()[:32]
    root.mkdir(parents=True, exist_ok=True, mode=0o700)
    return root


def connection_failure(error):
    """Classify transport failures without exposing server response bodies."""
    from anyio import BrokenResourceError, ClosedResourceError, EndOfStream
    from httpx import TransportError, HTTPStatusError
    from mcp.shared.exceptions import McpError
    if isinstance(error, BaseExceptionGroup):
        leaves = [e for e in error.exceptions if not isinstance(e, asyncio.CancelledError)]
        return bool(leaves) and all(connection_failure(e) for e in leaves)
    if isinstance(error, HTTPStatusError):
        return error.response.status_code in (404, 408, 429) or error.response.status_code >= 500
    if isinstance(error, McpError):
        return error.error.code in (-32000, -32001, 408)  # closed session / request timeout
    return isinstance(error, (ConnectionError, TimeoutError, TransportError,
                              BrokenResourceError, ClosedResourceError, EndOfStream))


def connection_reason(error):
    if isinstance(error, BaseExceptionGroup):
        reasons = [connection_reason(e) for e in error.exceptions if not isinstance(e, asyncio.CancelledError)]
        return ', '.join(dict.fromkeys(reasons)) or 'connection closed'
    name = type(error).__name__
    if isinstance(error, TimeoutError) or 'Timeout' in name: return 'bridge timed out'
    if name == 'ConnectError': return 'cannot reach the bridge'
    if name == 'HTTPStatusError': return 'bridge HTTP status ' + str(error.response.status_code)
    if name == 'ConnectionError': return 'Amiga bridge operation failed'
    return 'MCP connection closed (' + name + ')'


async def serve(args):
    # A lost connection must never reset the consumed job ID and replay an
    # edit/build whose acknowledgement may have been lost.
    from relay_dispatch import Dispatcher, requests, advertise
    retry_delay = 2
    while True:
        try:
            async with Bridge(args.bridge, args.relay_drawer, args.state_dir / 'bridge-reservation.json') as bridge:
                connected = False
                await bridge.shell('If NOT EXISTS ' + bridge.root + '\n MakeDir ' + bridge.root + '\nEndIf')
                async def execute(job):
                    print('Processing ' + job.get('provider', 'codex') + ' task.', flush=True)
                    try:
                        ok = await dispatch_job(bridge, job, args)
                    except Exception as error:
                        if connection_failure(error): raise
                        print('Provider unavailable: ' + type(error).__name__, flush=True)
                        box = Mailbox(bridge, job)
                        if job.get('route'):
                            await box.send('ping', route_control=True, effort_control=True,
                                           session_control=True, image_control=True, advice_control=True)
                        await box.text('[Host agent unavailable. Open AI Proxy and check sign-in.]\n')
                        await box.send('done', status='failed')
                        ok = False
                    print('Task completed.' if ok else 'Task failed or stopped.', flush=True)
                    return ok
                dispatch = Dispatcher(args.state_dir, args.parallel, execute)
                advertised = 0
                try:
                    while True:
                        await dispatch.reap()
                        if args.once and dispatch.results:
                            return 0 if dispatch.results[0] else 1
                        if time.monotonic() >= advertised:
                            await advertise(bridge, args.parallel)
                            advertised = time.monotonic() + 10
                        for job in await requests(bridge):
                            dispatch.submit(job)
                            if args.once and dispatch.active:
                                break
                        if not connected:
                            print('AI proxy ready for Codex, Claude and Cursor. Stop closes the connection.', flush=True)
                            connected = True
                            retry_delay = 2
                        if not dispatch.active:
                            await bridge.release_if_idle()
                        await asyncio.sleep(.5)
                finally:
                    await dispatch.close()
                    if not bridge.session.uncertain:
                        await bridge.remove('host.json','host.prev','host.next')
        except Exception as error:
            if not connection_failure(error): raise
            print('Bridge unavailable: ' + connection_reason(error) +
                  '. Reconnecting in ' + str(retry_delay) + ' seconds. Interrupted tasks will not be replayed.', flush=True)
            if args.once: return 1
            await asyncio.sleep(retry_delay)
            retry_delay = min(retry_delay * 2, 30)


async def main(args):
    lock = RelayLock(args.state_dir)
    try:
        if args.check:
            if args.check != 'codex':
                from cli_relay import check_login
                await check_login(args.check, getattr(args, args.check), args.state_dir)
            else:
                home, work = prepare_home(args.state_dir, args.auth_home)
                codex = Codex(args.codex, home, work)
                try: await codex.start()
                finally: await codex.close()
            print(args.check.title() + ' saved login detected. No model request or credential transfer.', flush=True)
            return
        return await serve(args)
    finally:
        lock.close()


def parser():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--bridge', default='http://127.0.0.1:55110/mcp')
    p.add_argument('--relay-drawer', default='Termic:Relay')
    p.add_argument('--codex', default=shutil.which('codex') or 'codex')
    p.add_argument('--claude', default=shutil.which('claude') or 'claude')
    p.add_argument('--cursor', default=shutil.which('cursor-agent') or shutil.which('agent') or 'cursor-agent')
    p.add_argument('--state-dir', type=Path, default=default_state())
    p.add_argument('--auth-home', type=Path, default=Path(os.environ.get('CODEX_HOME', str(Path.home() / '.codex'))))
    p.add_argument('--once', action='store_true', help='Exit after one task')
    p.add_argument('--parallel', type=int, choices=range(1, 5), default=4, help='Maximum simultaneous host jobs (1–4)')
    p.add_argument('--check', nargs='?', const='codex', choices=['codex', 'claude', 'cursor'], help='Check host sign-in without running a model')
    return p

if __name__ == '__main__':
    try:
        sys.exit(asyncio.run(main(parser().parse_args())))
    except KeyboardInterrupt:
        print('Mac relay stopped.')
    except Exception as error:
        print('Relay error: ' + str(error), file=sys.stderr)
        sys.exit(1)
