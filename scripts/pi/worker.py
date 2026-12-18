#!/usr/bin/env python3
# Termic Amiga - Pi/A314 worker
# Amiga adaptation: Studio313, Dominic Skilton
# Documentation date: 2026-12-07
# - Run Git, search, downloads and build jobs on the Raspberry Pi.
# - Exchange durable job requests and results through the A314 shared drive.
# Licence: GNU AGPL v3 or later (AGPL-3.0-or-later); see LICENSE.
# Original Termic and dependency credits remain in README.md and their notices.
"""Termic Pi worker: private A314 shared-drive queue, no network listener.

Python 3.7+, standard library only. Git/gh execute on the Pi as its ordinary
user. One job at a time suits a Pi Zero; durable claims prevent crash replay.
"""
import argparse
from collections import OrderedDict
from contextlib import closing
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import re
import shutil
import signal
import sqlite3
import stat
import subprocess
import tarfile
import tempfile
import time
import urllib.parse
import urllib.request
import zipfile

ID = re.compile(r'[0-9a-f]{8}-[0-9a-f]{8}-[0-9a-f]{4}')
MAX_REQUEST = 2 * 1024 * 1024
MAX_DOWNLOAD = 64 * 1024 * 1024
MAX_EXPANDED = 128 * 1024 * 1024
MAX_FILES = 2048
LIVE_MODES = ('git-status', 'git-python')
NDK = Path.home()/'.local/share/termic-pi/ndk'
GIT_ACTIONS = ('status', 'branches', 'create', 'checkout', 'diff', 'fetch',
               'merge-base', 'abort-merge', 'remotes', 'sync', 'pr', 'pull', 'push', 'merge-pr', 'set-upstream', 'prepare', 'changes', 'history', 'compare',
               'stage', 'unstage', 'stage-hunk', 'unstage-hunk', 'commit-staged',
               'conflicts', 'resolve-ours', 'resolve-theirs', 'issues', 'pulls', 'issue', 'pull-review')


# A lightweight outline for a Pi Zero. These are lexical hints, not an LSP.
SYMBOL_RULES = {
    '.py': re.compile(r'^\s*(?:async\s+)?(?:class|def)\s+([a-zA-Z_]\w*)'),
    '.rs': re.compile(r'^\s*(?:pub(?:\([^)]*\))?\s+)?(?:(?:unsafe|async|const)\s+)*(?:fn|struct|enum|trait|mod|type|const|static)\s+([a-zA-Z_]\w*)'),
    '.rexx': re.compile(r'^\s*([a-zA-Z_]\w*)\s*:'),
}
SYMBOL_RULES['.rx'] = SYMBOL_RULES['.rexx']
C_NAME = re.compile(r'([a-zA-Z_]\w*)\s*$')
C_TAG = re.compile(r'^\s*(?:#\s*define\s+|(?:typedef\s+)?(?:enum|struct|union)\s+)([a-zA-Z_]\w*)')
IDENTIFIER = re.compile(r'[A-Za-z_][A-Za-z_0-9]{0,78}')


def outline(path, body):
    """Yield name, one-based location and a bounded preview for each declaration."""
    suffix = Path(path).suffix.lower()
    rule = SYMBOL_RULES.get(suffix)
    if not rule and suffix not in ('.c', '.h'):
        return
    for line, text in enumerate(body.splitlines(), 1):
        if rule:
            found = rule.match(text)
        else:
            found = C_TAG.match(text)
            if not found:
                prefix, sep, _ = text.partition('(')
                if not sep or len(prefix) > 256 or any(x in prefix for x in '=;/{}"'):
                    continue
                found = C_NAME.search(prefix)
                if not found or not prefix[:found.start()].strip() or prefix.lstrip().startswith(('return ', 'if ', 'while ', 'for ')):
                    continue
        if found and IDENTIFIER.fullmatch(found[1]):
            yield found[1], line, found.start(1)+1, text.strip()[:160]


def sync_directory(path):
    fd = os.open(str(path), os.O_RDONLY)
    try:
        os.fsync(fd)
    finally:
        os.close(fd)


# Publish complete queue records only after their bytes reach storage.
# Half a JSON document is a puzzle, not a job request.
def atomic(path, value):
    data = json.dumps(value, ensure_ascii=True).encode('ascii')
    pending = path.with_suffix('.tmp')
    with open(pending, 'wb') as stream:
        stream.write(data)
        stream.flush()
        os.fsync(stream.fileno())
    os.replace(str(pending), str(path))
    sync_directory(path.parent)


def clang_binary():
    system = shutil.which('clangd')
    private = Path.home()/'.local/lib/termic-clangd/clangd'
    return system or (str(private) if private.is_file() and os.access(private,os.X_OK) else None)


def clang_target(query):
    if not isinstance(query, str):
        raise ValueError('Expected a C filename')
    fields = query.split(':')
    if len(fields) not in (1,3) or relative(fields[0]).suffix not in ('.c','.h'):
        raise ValueError('Enter file.c or file.c:line:column for the definition')
    if len(fields) == 1:
        return fields[0], None
    if not all(re.fullmatch('[1-9][0-9]{0,4}', x) for x in fields[1:]):
        raise ValueError('Line and column start at 1')
    return fields[0], dict(line=int(fields[1])-1,character=int(fields[2])-1)


def clang_settings(text, ndk):
    """Only project includes, simple defines and the C standard, never driver options."""
    flags = ['-xc', '-std=c99', '-I.']
    for raw in text.splitlines():
        line = raw.strip()
        if not line or line.startswith('#'):
            continue
        if re.fullmatch(r'-std=c(?:89|90|99|11|17)', line):
            flags[1] = line
        elif re.fullmatch(r'-D[A-Za-z_][A-Za-z_0-9]*(?:=[A-Za-z_0-9]+)?', line):
            flags.append(line)
        elif line.startswith('-I') and line[2:] and relative(line[2:]).parts:
            flags.append(line)
        else:
            raise ValueError('termic-clang.txt supports -Irelative/path, -DNAME=value and -std=c99 style options')
        if len(flags)>35 or len(line)>180:
            raise ValueError('Keep termic-clang.txt to 32 short options')
    if ndk:
        flags.extend(['-D__AMIGA__=1', '-isystem', str(ndk)])
    return '\n'.join(flags)+'\n'


def read_tracked_python(repo, name):
    """Read bounded regular files relative to the checkout. Never follow a link."""
    parts = relative(name).parts
    directory = os.O_RDONLY | os.O_NOFOLLOW | os.O_DIRECTORY
    parent = os.open(repo, directory)
    try:
        for part in parts[:-1]:
            child = os.open(part, directory, dir_fd=parent)
            os.close(parent)
            parent = child
        fd = os.open(parts[-1], os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK, dir_fd=parent)
        try:
            if not stat.S_ISREG(os.fstat(fd).st_mode):
                raise ValueError('Not a regular file')
            with os.fdopen(fd, 'rb', closefd=False) as handle:
                data = handle.read(32769)
            if len(data)>32768:
                raise ValueError('File exceeds 32 KiB')
            return data.decode('utf-8-sig')
        finally:
            os.close(fd)
    finally:
        os.close(parent)


def symbol_request(root, path, body, position=None):
    """A synchronous LSP exchange, one requested C file, no persistent daemon."""
    document = {'uri': (root / path).as_uri()}
    requests = [
        ('initialize', 1, dict(processId=None, rootUri=root.as_uri(), capabilities={})),
        ('initialized', None, {}),
        ('textDocument/didOpen', None, dict(textDocument=dict(document, languageId='c', version=1, text=body))),
        ('textDocument/documentSymbol', 2, dict(textDocument=document)) if position is None else
        ('textDocument/definition', 2, dict(textDocument=document, position=position)),
        ('shutdown', 3, None),
        ('exit', None, None),
    ]
    for method, ident, params in requests:
        message = dict(jsonrpc='2.0', method=method, params=params)
        if ident is not None:
            message['id'] = ident
        data = json.dumps(message).encode()
        yield b'Content-Length: %d\r\n\r\n' % len(data) + data


def symbol_report(raw, path, targets=None, ndk=None):
    while raw:
        header, separator, raw = raw.partition(b'\r\n\r\n')
        length = re.search(br'(?im)^Content-Length: (\d+)', header)
        if not separator or not length or int(length[1]) > len(raw):
            raise ValueError('Truncated clangd reply')
        size = int(length[1])
        reply = json.loads(raw[:size])
        raw = raw[size:]
        if reply.get('id') != 2:
            continue
        if 'error' in reply:
            raise ValueError('clangd could not parse this file. Try Outline.')
        rows = []
        if targets is not None:
            locations = reply.get('result') or []
            for loc in ([locations] if isinstance(locations,dict) else locations)[:100]:
                # Never return system headers or host filesystem paths to the client.
                name = targets.get(loc['uri'])
                if not name and ndk and loc['uri'].startswith(ndk.as_uri() + '/'):
                    header = urllib.parse.unquote(loc['uri'][len(ndk.as_uri())+1:])
                    if re.fullmatch(r'[A-Za-z0-9_./-]+[.]h', header) and '..' not in header.split('/'):
                        pos = loc['range']['start']
                        rows.append('Amiga NDK %s (line %d, column %d)' % (header, pos['line']+1, pos['character']+1))
                if name:
                    pos = loc['range']['start']
                    rows.append('%s:%d:%d: definition' % (name,pos['line']+1,pos['character']+1))
            return '\n'.join(rows or ['No definition in the indexed C sources.']) + '\n'
        for symbol in (reply['result'] or [])[:100]:
            position = symbol['location']['range']['start']
            label = ''.join(c if c.isprintable() else ' ' for c in symbol['name'])[:160]
            rows.append('%s:%d:%d: %s' % (path, position['line']+1, position['character']+1, label))
        if len(reply.get('result') or []) > 100:
            rows.append('First 100 symbols shown.')
        return '\n'.join(rows or ['No clangd symbols in this file.']) + '\n'
    raise ValueError('Missing clangd symbol reply')


def relative(name):
    if not isinstance(name, str) or not re.fullmatch(r'[A-Za-z0-9_./-]{1,180}', name):
        raise ValueError('Invalid relative path')
    parts = PurePosixPath(name)
    if parts.is_absolute() or str(parts) != name or any(p.startswith('.') for p in parts.parts):
        raise ValueError('Hidden, parent and absolute paths are not supported')
    if any(len(p) > 30 for p in parts.parts):
        raise ValueError('Path exceeds the classic Amiga 30-character component limit')
    return parts


def inside(root, name):
    path = root / relative(name)
    # Refuse symlinks even when their current destination happens to be inside.
    parent = path
    while parent != root:
        if parent.is_symlink():
            raise ValueError('Symbolic links are not supported')
        parent = parent.parent
    return path


def sources(value):
    if not isinstance(value, dict) or len(value) > 128:
        raise ValueError('At most 128 source files per snapshot')
    folded = set()
    for name, data in value.items():
        path = relative(name)
        if len(path.name) > 26 or len(path.parts) > 7 or any(p.lower() in ('tasks', 'program') for p in path.parts):
            raise ValueError('Path cannot be safely edited on the Amiga')
        if path.name.lower() in ('agents.md', 'claude.md'):
            raise ValueError('Workspace instructions are managed separately')
        if path.suffix not in ('.c', '.h', '.py', '.rx', '.rexx', '.txt', '.md', '.rs', '.toml') and name != 'Cargo.lock':
            raise ValueError('Unsupported source file')
        if re.fullmatch(r's[0-9]-[a-f0-9]{16}\.txt', path.name.lower()):
            raise ValueError('Internal session key is not a source file')
        if path.name.lower() in ('task.txt', 'state.txt', 'name.txt', 'command.txt', 'commit.txt',
                                  'branch.txt', 'build-command.txt', 'session.txt', 'transcript.txt', 'last-prompt.txt') or path.name.lower().startswith(('session-', 'usage-')):
            raise ValueError('Internal task state is not a source file')
        if name.lower() in folded:
            raise ValueError('Case-colliding paths')
        folded.add(name.lower())
        if not isinstance(data, str) or '\0' in data or len(data.encode('latin1')) > 32768:
            raise ValueError('Invalid source contents')
    return value


def branch(value):
    if not isinstance(value, str) or not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9_./-]{0,79}', value):
        raise ValueError('Invalid branch')
    if any(p in value for p in ('..', '//', '/.')) or value.endswith(('/', '.', '.lock')):
        raise ValueError('Invalid branch')
    return value


def review_text(operation, raw, rows=None):
    """Format GitHub data on the Pi. Keep MUI control codes out of the log."""
    def clean(value, limit, multiline=False):
        text = str(value or '').replace('\r\n', '\n')
        text = re.sub(r'[^ -~\n]' if multiline else r'[^ -~]', '?', text)
        return text if len(text) <= limit else text[:limit-3] + '...'

    if rows is not None:
        label = 'issues' if operation == 'issues' else 'pull requests'
        if not rows:
            return 'No open %s.\n' % label
        return 'Open %s (up to 40)\n%s\n' % (label, '\n'.join(row['label'] for row in rows))

    item = json.loads(raw)
    lines = ['#%d  %s  [%s]' % (item['number'], clean(item['title'], 180), clean(item['state'], 24)),
             clean(item.get('url'), 320)]
    labels = [clean(label['name'], 40) for label in item.get('labels', [])[:12]]
    if labels:
        lines.append('Labels: ' + ', '.join(labels))
    if operation == 'pull-review':
        lines.append('%s -> %s  |  %s  |  %s' % (
            clean(item.get('headRefName'), 80), clean(item.get('baseRefName'), 80),
            clean(item.get('mergeable'), 28) or 'Merge status unknown',
            clean(item.get('reviewDecision'), 28) or 'No review decision'))
        checks = item.get('statusCheckRollup') or []
        lines.append('Checks: %d' % len(checks))
        for check in checks[:30]:
            name = check.get('name') or check.get('context') or 'Check'
            status = check.get('conclusion') or check.get('state') or check.get('status') or 'Unknown'
            lines.append('  %s  %s' % (clean(status, 30), clean(name, 100)))
        if len(checks) > 30:
            lines.append('  ... %d more on GitHub' % (len(checks) - 30))
    lines.extend(['', clean(item.get('body'), 4096, True) or '(No description)'])
    for key, heading in [('reviews', 'Reviews'), ('comments', 'Comments')]:
        entries = item.get(key) or []
        if not entries:
            continue
        lines.append('\n%s (latest %d of %d returned)' % (heading, min(len(entries), 8), len(entries)))
        for entry in entries[-8:]:
            author = (entry.get('author') or {}).get('login') or 'unknown'
            lines.append('@%s  %s' % (clean(author, 48), clean(entry.get('state'), 32)))
            if entry.get('body'):
                lines.append(clean(entry['body'], 768, True))
    return '\n'.join(lines) + '\n'


def dashboard_checks(checks):
    """Combine CheckRun and StatusContext values, keeping unknown distinct from success."""
    if not isinstance(checks, list) or not checks:
        return 'No checks'
    states = set()
    for check in checks:
        if not isinstance(check, dict):
            return 'Unknown'
        result = check.get('conclusion') or check.get('state') or check.get('status')
        if result in ('FAILURE', 'ERROR', 'TIMED_OUT', 'CANCELLED', 'ACTION_REQUIRED', 'STARTUP_FAILURE', 'STALE'):
            return 'Failed'
        if result in ('QUEUED', 'IN_PROGRESS', 'PENDING', 'WAITING', 'REQUESTED', 'EXPECTED'):
            states.add('Pending')
        elif result == 'SUCCESS':
            states.add('Passed')
        elif result not in ('NEUTRAL', 'SKIPPED'):
            states.add('Unknown')
    return next((s for s in ('Pending', 'Unknown', 'Passed') if s in states), 'Skipped')


def dashboard_items(kind, raw):
    items = json.loads(raw)
    if not isinstance(items, list):
        raise ValueError('Missing list')
    rows = []
    for item in items[:5]:
        if (not isinstance(item, dict) or type(item.get('number')) is not int
                or not 0 < item['number'] <= 2147483647 or not isinstance(item.get('title'), str)):
            raise ValueError('Invalid review row')
        title = ''.join(c if ' ' <= c <= '~' else ' ' if c.isspace() else '?' for c in item['title'])
        row = dict(kind=kind, number=item['number'], title=' '.join(title.split())[:120])
        if kind == 'pr':
            row['ci'] = dashboard_checks(item.get('statusCheckRollup'))
            row['review'] = {'APPROVED':'Approved', 'CHANGES_REQUESTED':'Changes requested',
                             'REVIEW_REQUIRED':'Review required'}.get(item.get('reviewDecision'), 'No decision')
            if item.get('isDraft') is True:
                row['review'] = 'Draft'
        rows.append(row)
    return rows


def review_rows(operation, text):
    """Keep the 68k list small. Never manufacture a patch from clipped output."""
    if operation in ('issues', 'pulls'):
        rows = []
        for item in json.loads(text)[:40]:
            number = item['number']
            if type(number) is not int or not 1 <= number <= 999999999:
                continue
            title = re.sub('[^ -~]', '?', item['title'])[:160]
            rows.append({'kind': 'issue' if operation == 'issues' else 'pr',
                         'label': f'#{number}  {title}', 'number': number})
        return rows

    rows, budget = [], 48000
    staged, marker, unstaged = text.partition('\nUnstaged:\n')
    if not marker:
        return []
    for kind, block in [('unstage', staged), ('stage', unstaged)]:
        for diff in re.split(r'(?m)^diff --git ', block)[1:]:
            name = re.match(r'a/([a-zA-Z0-9_./-]+) b/\1\n', diff)
            if not name:
                continue
            path = name[1]
            try:
                relative(path)
            except ValueError:
                continue
            parts = re.split(r'(?m)(?=^@@ -)', diff)
            if not parts[0].endswith(f'--- a/{path}\n+++ b/{path}\n'):
                continue
            # Drop the index hash for partial patches. Keep exact context lines.
            header = f'diff --git a/{path} b/{path}\n--- a/{path}\n+++ b/{path}\n'
            for part in parts[1:]:
                patch = header + part.rstrip('\n') + '\n'
                if len(patch) > min(4096, budget) or re.search(r'[^\t\n -~]', patch):
                    continue
                line = part.partition('\n')[0].split(' @@')[0]
                rows.append({'kind': kind, 'label': f'{kind.title()}  {path}  {line}',
                             'path': path, 'patch': patch})
                budget -= len(patch)
                if len(rows) == 64:
                    return rows
    return rows


SYNC_BINDINGS = frozenset(
    'send profile newline editor history transcript quit activity find mark top bottom '
    'pageup pagedown up down palette chat left right'.split())


def settings_data(scope, data):
    """Only portable UI fields enter Git. Never archive the configuration drawer."""
    if scope == 'layout':
        numbers = data.split(' ') if isinstance(data, str) else []
        if (len(numbers) == 10 and numbers[0] == '1'
                and all(v in ('0','1') for v in numbers[1:5])
                and all(re.fullmatch('[1-9][0-9]{0,4}', v) and int(v)<=65535 for v in numbers[5:])):
            return data
    elif scope == 'keys' and isinstance(data, dict) and set(data)=={'version','bindings'}:
        bindings = data['bindings']
        if (type(data['version']) is int and data['version']==1 and isinstance(bindings, dict)
                and set(bindings)==SYNC_BINDINGS and all(
                    isinstance(pair,list) and len(pair)==2 and
                    type(pair[0]) is int and 0<=pair[0]<=255 and
                    type(pair[1]) is int and 0<=pair[1]<=7 for pair in bindings.values())):
            return data
    raise ValueError('Invalid UI settings. Only panel layout, colours and shortcut bindings can sync.')


def validate_settings(operation, profile, scope, base, data):
    if (not isinstance(profile,str) or not re.fullmatch('[a-z][a-z0-9_-]{0,19}',profile)
            or scope not in ('layout','keys') or not isinstance(base,str)
            or (base and not re.fullmatch('[0-9a-f]{40}',base))):
        raise ValueError('Invalid settings profile, scope or revision')
    if operation=='publish':
        settings_data(scope, data)
    elif operation!='fetch' or data is not None or base:
        raise ValueError('Choose Fetch or Publish for settings')


def request(value):
    if not isinstance(value, dict) or set(value) - {'baseline'} != {'protocol', 'id', 'workspace', 'action', 'options', 'files'}:
        raise ValueError('Invalid request fields')
    if type(value['protocol']) is not int or value['protocol'] != 1 or not isinstance(value['id'], str) or not ID.fullmatch(value['id']):
        raise ValueError('Unsupported protocol or job ID')
    if not isinstance(value['workspace'], str) or not value['workspace'] or len(value['workspace']) > 383 or any(ord(c) < 32 for c in value['workspace']):
        raise ValueError('Invalid workspace identity')
    action, options = value['action'], value['options']
    required = {'settings': {'operation','profile','scope','base','data'}, 'mirror': {'operation'}, 'status': set(), 'github-check': set(), 'index': set(), 'search': {'query'}, 'navigate': {'mode', 'query'},
                'index-search': {'mode', 'query'}, 'group': {'mode', 'members', 'query'},
                'plan-set': {'mode', 'query', 'minutes'}, 'plan-report': set(), 'plan-stop': set(),
                'download': {'url', 'sha256', 'name'}, 'extract': {'name'},
                'git': {'action', 'repository', 'branch', 'base', 'title', 'body'},
                'rust': {'operation'}}
    if action not in required or not isinstance(options, dict) or set(options) - ({'upstream', 'path', 'from_ref', 'to_ref', 'patch', 'number'} if action == 'git' else set()) != required[action]:
        raise ValueError('Unsupported action or options')
    sources(value['files'])
    if sum(len(data.encode('latin1')) for data in value['files'].values()) > 262144:
        raise ValueError('Source snapshot exceeds 256 KiB')
    if 'baseline' in value:
        if action != 'git':
            raise ValueError('Only Git accepts a baseline')
        decode_snapshot(value['baseline'])
    if action not in ('index', 'index-search', 'git', 'rust') and value['files']:
        raise ValueError('This operation does not accept source files')
    if action == 'rust':
        if options['operation'] not in ('status', 'build', 'test', 'run'):
            raise ValueError('Unsupported Rust operation')
        if options['operation'] == 'status' and value['files']:
            raise ValueError('Rust status does not accept sources')
    if action == 'git':
        if options['action'] not in GIT_ACTIONS:
            raise ValueError('Unsupported Git operation')
        if not isinstance(options['repository'], str) or not re.fullmatch(r'[A-Za-z0-9_-][A-Za-z0-9_.-]{0,99}/[A-Za-z0-9_-][A-Za-z0-9_.-]{0,99}', options['repository']):
            raise ValueError('Use GitHub owner/repository')
        if 'upstream' in options and options['upstream'] and (not isinstance(options['upstream'], str) or not re.fullmatch(r'[A-Za-z0-9_-][A-Za-z0-9_.-]{0,99}/[A-Za-z0-9_-][A-Za-z0-9_.-]{0,99}', options['upstream'])):
            raise ValueError('Use GitHub owner/repository for upstream')
        if 'upstream' in options and not isinstance(options['upstream'], str):
            raise ValueError('Invalid upstream')
        if branch(options['branch']) == branch(options['base']):
            raise ValueError('Use a task branch different from base')
        for name, limit in (('title', 200), ('body', 4096)):
            if not isinstance(options[name], str) or len(options[name]) > limit or '\0' in options[name]:
                raise ValueError('Invalid Git description')
        if options['action'] in ('sync', 'pr', 'commit-staged') and not options['title'].strip():
            raise ValueError('Enter a commit / PR title')
        operation = options['action']
        if operation in ('stage', 'unstage', 'stage-hunk', 'unstage-hunk', 'resolve-ours', 'resolve-theirs'):
            relative(options.get('path'))
        if operation == 'compare':
            branch(options.get('from_ref')); branch(options.get('to_ref'))
        if operation in ('stage-hunk', 'unstage-hunk'):
            patch = options.get('patch')
            name = options['path']
            if (not isinstance(patch, str) or not 1 <= len(patch) <= 4096 or '\0' in patch or any(ord(c) > 255 for c in patch)
                    or not patch.startswith('diff --git a/' + name + ' b/' + name + '\n')
                    or patch.count('diff --git ') != 1
                    or '\n--- a/' + name + '\n+++ b/' + name + '\n' not in patch):
                raise ValueError('Use one Amiga Latin1 text-file diff with unchanged paths, up to 4096 characters')
        if operation in ('issue', 'pull-review') and (type(options.get('number')) is not int or not 1 <= options['number'] <= 1000000000):
            raise ValueError('Enter a positive issue / PR number')
    if action == 'plan-set':
        if type(options['minutes']) is not int or options['minutes'] not in (5,60,1440):
            raise ValueError('Use a 5 minute, hourly or daily interval')
    if action in ('navigate','index-search','plan-set'):
        if options['mode'] not in ('definition', 'references', 'outline', 'prefix', 'python', 'text', 'clangd', *LIVE_MODES):
            raise ValueError('Unknown navigation mode')
        query = options['query']
        if options['mode'] == 'clangd':
            clang_target(query)
            if action == 'plan-set':
                raise ValueError('Use clangd on demand')
        elif options['mode'] in LIVE_MODES:
            if query != '' or action == 'index-search':
                raise ValueError('Live checks use the Pi checkout and take no snapshot or query')
        elif options['mode'] == 'python':
            if query != '':
                raise ValueError('Python check takes no query')
        elif options['mode'] == 'text':
            if not isinstance(query, str) or not 1 <= len(query) <= 256:
                raise ValueError('Enter a search string of 1 to 256 characters')
        elif not isinstance(query, str) or not (IDENTIFIER.fullmatch(query) or (not query and options['mode']=='outline')):
            raise ValueError('Enter a single identifier, or leave Outline blank')
    if action == 'settings':
        validate_settings(**options)
    if action == 'mirror' and options['operation'] not in ('start','report','stop'):
        raise ValueError('Choose start, report or stop for live mirroring')
    if action == 'group':
        members, mode, query = options['members'], options['mode'], options['query']
        if not isinstance(members, list) or not 2 <= len(members) <= 8:
            raise ValueError('Link two to eight task drawers')
        if any(not isinstance(name, str) or not 1 <= len(name) <= 383 or
               not name.isprintable() for name in members):
            raise ValueError('Invalid group member')
        if len(set(name.casefold() for name in members)) != len(members) or value['workspace'].casefold() not in {
                name.casefold() for name in members}:
            raise ValueError('Choose distinct members including the current task')
        if mode not in ('search', 'status', 'diff', 'github') or not isinstance(query, str):
            raise ValueError('Choose group search, status, diff or GitHub')
        if mode == 'search':
            if not 1 <= len(query) <= 256 or not query.strip():
                raise ValueError('Enter a search string of 1 to 256 characters')
        elif query:
            raise ValueError('Group Git reports take no query')
    if action == 'search' and (not isinstance(options['query'], str) or not 1 <= len(options['query']) <= 256):
        raise ValueError('Enter a search string of 1 to 256 characters')
    if action in ('download', 'extract'):
        if len(relative(options['name']).parts) != 1:
            raise ValueError('Use an archive filename, without directories')
    if action == 'download':
        https_url(options['url'])
        if not isinstance(options['sha256'], str) or not re.fullmatch(r'[0-9a-fA-F]{64}', options['sha256']):
            raise ValueError('A published SHA256 checksum is required')
    return value


def https_url(url):
    if not isinstance(url, str) or len(url) > 2048 or any(ord(c) < 33 for c in url):
        raise ValueError('Invalid download URL')
    parsed = urllib.parse.urlsplit(url)
    if parsed.scheme != 'https' or not parsed.hostname or parsed.username or parsed.password or parsed.fragment:
        raise ValueError('Use HTTPS without embedded credentials or fragment')
    return url


class HTTPSRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        https_url(newurl)
        return super().redirect_request(req, fp, code, msg, headers, newurl)


def decode_snapshot(value):
    if not isinstance(value, dict) or len(value) > 128:
        raise ValueError('Invalid transfer snapshot')
    decoded = {}
    for name, data in value.items():
        if not isinstance(data, str) or len(data) > 65536 or not re.fullmatch(r'(?:[0-9a-f]{2})*', data):
            raise ValueError('Invalid transfer bytes')
        decoded[name] = bytes.fromhex(data).decode('latin1')
    sources(decoded)
    if sum(len(data) for data in decoded.values()) > 262144:
        raise ValueError('Transfer exceeds 256 KiB')
    return decoded


class Cancelled(Exception):
    pass


def exchange_drawers(left, right):
    """Publish or restore both names together. Never leave a gap at the Git path."""
    import ctypes
    libc = ctypes.CDLL(None, use_errno=True)
    a, b = os.fsencode(left), os.fsencode(right)
    if hasattr(libc, 'renameat2'):
        rc = libc.renameat2(-100, a, -100, b, 2)  # AT_FDCWD, RENAME_EXCHANGE
    elif hasattr(libc, 'renamex_np'):
        rc = libc.renamex_np(a, b, 2)  # macOS RENAME_SWAP
    else:
        raise ValueError('Filesystem exchange support is required for live mirroring')
    if rc:
        raise OSError(ctypes.get_errno(), 'Cannot exchange checkout directories')
    sync_directory(left.parent)


class LiveMirror:
    """One explicit Pi task -> parent Workspace preview. Never edit the original."""
    PERIOD = 5
    MAX_BYTES = 8 * 1024 * 1024

    def __init__(self, worker):
        self.worker = worker
        self.journal = worker.state / 'live-mirror.json'
        self.active = None
        self.source = {}
        self.output = {}
        self.next_scan = 0
        self.paused = ''

    @staticmethod
    def parent(task):
        match = re.fullmatch(r'(.+)/Tasks/[^/:]+', task, re.I)
        if not match or not task.isprintable():
            raise ValueError('Choose a task inside a Workspace to start mirroring')
        return match[1]

    def paths(self, record):
        task, backup = record['task'], record['backup']
        if not re.fullmatch('mirror-[a-f0-9]{16}', backup):
            raise ValueError('Invalid mirror journal. Inspect the Pi before continuing.')
        parent = self.worker.workspace_path(self.parent(task))
        return self.worker.workspace_path(task), parent/'git', parent/backup

    @staticmethod
    def identity(folder):
        info = folder.lstat()
        if not stat.S_ISDIR(info.st_mode):
            raise ValueError('Expected a real checkout directory')
        return [info.st_dev, info.st_ino]

    def layout(self, record):
        _, target, saved = self.paths(record)
        actual = self.identity(target), self.identity(saved)
        pair = record['preview'], record['original']
        if actual == pair:
            return True
        if actual == pair[::-1]:
            return False
        raise ValueError('Checkout moved. Inspect the Pi mirror journal before restoring.')

    def owner(self, workspace):
        return self.active and workspace.casefold() in (
            self.active['task'].casefold(), self.parent(self.active['task']).casefold())

    def manage(self, task, operation):
        if operation == 'start':
            return self.start(task)
        if not self.active:
            return 'Live mirror is off.\n'
        if not self.owner(task):
            raise ValueError('Another Workspace owns the Pi mirror. Stop it from the source task or its parent.')
        if operation == 'stop':
            return self.restore()
        if not self.paused:
            self.refresh()
        return self.report()

    def report(self):
        state = 'Paused: '+self.paused if self.paused else 'Live'
        task = self.active['task']
        return ('%s\n%s -> %s\n%d files. Pi checkout only. Stop to restore the Workspace.\n'
                % (state, task, self.parent(task), len(self.output)))

    def origin(self, root):
        url = self.worker.checkout_read(root, 'config', '--get', 'remote.origin.url').strip()
        if not re.fullmatch(r'https://github\.com/[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+', url, re.I):
            raise ValueError('Use a Termic GitHub checkout for each drawer')
        return re.sub(r'\.git$', '', url.casefold())

    @staticmethod
    def signature(info):
        if not stat.S_ISREG(info.st_mode):
            raise ValueError('Links, special files and submodules cannot be mirrored')
        return info.st_ino, info.st_size, info.st_mtime_ns, info.st_ctime_ns, info.st_mode

    def inventory(self, root):
        raw = self.worker.checkout_read(root, 'ls-files', '-z', '--cached', '--others', '--exclude-standard')
        names = set(raw.rstrip('\0').split('\0')) if raw else set()
        if len(names)>MAX_FILES:
            raise ValueError('Mirror limit is 2048 files')
        result = {}
        total = 0
        for name in names:
            parts = PurePosixPath(name)
            if (parts.is_absolute() or str(parts)!=name or not name.isprintable() or
                    any(p.casefold() in ('..','.git') for p in parts.parts)):
                raise ValueError('Unsupported mirror filename')
            path = root/'git'
            try:
                for part in parts.parts[:-1]:
                    path = path/part
                    self.identity(path)
                info = (path/parts.name).lstat()
            except FileNotFoundError:
                continue  # Unstaged removal
            result[name] = self.signature(info)
            total += info.st_size
            if total>self.MAX_BYTES:
                raise ValueError('Live mirror limit is 8 MiB of working files')
        return result

    def verify_output(self, target):
        # Walk directories as well, so newly created files cannot be overwritten.
        self.identity(target/'.git')
        head = target/'.git/HEAD'
        if not stat.S_ISREG(head.lstat().st_mode) or head.read_bytes()!=self.active['head'].encode()+b'\n':
            raise ValueError('Preview HEAD changed. Stop to preserve local changes.')
        found = {}
        def raise_error(exc):
            raise exc
        for base, dirs, files in os.walk(target, onerror=raise_error):
            directory = Path(base)
            if directory==target:
                if '.git' not in dirs:
                    raise ValueError('Preview metadata changed')
                dirs.remove('.git')
            for child in dirs:
                self.identity(directory/child)
            for child in files:
                path = directory/child
                name = str(path.relative_to(target))
                if name not in self.output:
                    raise ValueError('Files added in the preview. Stop to preserve them.')
                found[name] = self.signature(path.lstat())
        if found != self.output:
            raise ValueError('Preview was edited. Stop to preserve local changes.')

    def update(self, source, target, files):
        # Recheck the opened file before publication. Link only into an empty
        # name so an intervening save can never be silently overwritten.
        for name in sorted(self.output.keys() | files.keys()):
            if name in self.source and self.source[name] == files.get(name):
                continue
            self.worker.check()
            dest = target/name
            if name in self.output:
                if self.signature(dest.lstat()) != self.output[name]:
                    raise ValueError('Preview changed during update')
                history = target/'.git'/'mirror-history'
                history.mkdir(exist_ok=True)
                self.identity(history)
                old = history/os.urandom(12).hex()
                dest.rename(old)
                # Rename changes ctime. Retain a raced save, not a copy of
                # every build ever produced on the Pi's SD card.
                moved = self.signature(old.lstat())
                expected = self.output[name]
                if moved[:3]!=expected[:3] or moved[4]!=expected[4]:
                    raise ValueError('Concurrent edit retained under .git/mirror-history')
                old.unlink()
                del self.output[name]
            if name not in files:
                continue
            dest.parent.mkdir(exist_ok=True, parents=True)
            fd = os.open(source/name, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK)
            with os.fdopen(fd,'rb') as incoming:
                before = os.fstat(fd)
                if self.signature(before)!=files[name]:
                    raise ValueError('Task changed during copy. Restart the mirror.')
                with tempfile.NamedTemporaryFile(dir=dest.parent) as tmp:
                    shutil.copyfileobj(incoming,tmp,65536)
                    tmp.flush()
                    os.fchmod(tmp.fileno(),before.st_mode & 0o755)
                    if self.signature(os.fstat(fd))!=files[name]:
                        raise ValueError('Task changed during copy. Restart the mirror.')
                    os.link(tmp.name,dest)
            self.output[name] = self.signature(dest.lstat())
        self.source = files

    def start(self, task):
        if self.active or self.journal.exists():
            raise ValueError('Stop the current mirror before starting another')
        record = dict(task=task, backup='mirror-'+os.urandom(8).hex())
        source, target, preview = self.paths(record)
        record['origin'] = self.origin(source)
        if record['origin']!=self.origin(target.parent):
            raise ValueError('The task and Workspace need the same GitHub origin')
        head = self.worker.checkout_read(target.parent, 'rev-parse', '--verify', 'HEAD').strip()
        if not re.fullmatch('[0-9a-f]{40}',head):
            raise ValueError('The Workspace needs a Git commit')
        files = self.inventory(source)
        self.source, self.output = {}, {}
        record['original'] = self.identity(target)
        record['head'] = head
        preview.mkdir(mode=0o700)
        try:
            self.worker.command(['git','init','-q','--template=',str(preview)])
            record['preview'] = self.identity(preview)
            # Borrow the parked Workspace objects without copying its history,
            # remotes, local configuration or hooks to the detached preview.
            objects = preview/'.git/objects'
            (preview/'.git/HEAD').write_text(head+'\n')
            self.worker.command(['git','-c','core.hooksPath=/dev/null','read-tree',head],cwd=preview,
                                environment={'GIT_ALTERNATE_OBJECT_DIRECTORIES':str(target/'.git/objects'),
                                             'GIT_ALLOW_PROTOCOL':'','GIT_NO_LAZY_FETCH':'1'})
            (objects/'info/alternates').write_text(str(objects)+'\n')
            self.update(source/'git',preview,files)
            self.worker.check()
        except Exception:
            shutil.rmtree(preview)
            raise
        atomic(self.journal,record)
        self.active = record
        self.paused = ''
        try:
            exchange_drawers(target,preview)
        except Exception:
            self.restore()
            raise
        self.next_scan = time.monotonic()+self.PERIOD
        return self.report()

    def restore(self):
        record = self.active
        _, target, saved = self.paths(record)
        if self.layout(record):
            exchange_drawers(target,saved)
        if self.layout(record):
            raise ValueError('Workspace restoration requires inspection')
        # The parked files now live beside the restored checkout. Keep
        # git diff usable there without writing through edited metadata.
        note = ''
        info = saved/'.git/objects/info'
        try:
            if info.resolve()!=info:
                raise ValueError('Unexpected metadata path')
            with tempfile.NamedTemporaryFile(dir=info,delete=False) as alt:
                alt.write(os.fsencode(target/'.git/objects')+b'\n')
            os.replace(alt.name, info/'alternates')
        except (OSError, ValueError, RuntimeError):
            note = 'Preview Git metadata needs inspection.\n'
        self.journal.unlink()
        sync_directory(self.journal.parent)
        self.active = None
        self.source, self.output = {}, {}
        return note+'Workspace restored. Preview files retained on the Pi at %s\n' % saved

    def recover(self):
        if self.journal.exists():
            self.active = json.loads(self.journal.read_text())
            self.restore()

    def refresh(self):
        source, target, _ = self.paths(self.active)
        try:
            if not self.layout(self.active) or self.origin(source)!=self.active['origin']:
                raise ValueError('The task origin or Workspace changed')
            self.verify_output(target)
            self.update(source/'git',target,self.inventory(source))
        except (ValueError,OSError,RuntimeError) as error:
            self.paused = str(error)[:180]
        self.next_scan = time.monotonic()+self.PERIOD

    def tick(self):
        if self.active and not self.paused and time.monotonic()>=self.next_scan:
            self.refresh()


class Worker:
    def __init__(self, shared, state):
        self.shared, self.state = Path(shared).resolve(), Path(state).resolve()
        self.jobs = self.shared / 'jobs'
        self.jobs.mkdir(parents=True, exist_ok=True)
        self.state.mkdir(parents=True, exist_ok=True, mode=0o700)
        self.claims = self.state / 'claims'
        self.claims.mkdir(exist_ok=True)
        self.stopping = False
        self.job = None
        self.last_heartbeat = 0
        self.clang_reports = OrderedDict()
        self.plans = self.state / 'plans'
        self.plans.mkdir(exist_ok=True, mode=0o700)
        self.next_check = 0
        self.mirror = LiveMirror(self)

    def heartbeat(self):
        if time.monotonic() - self.last_heartbeat >= 2:
            atomic(self.jobs / 'ready.json', {'protocol': 1, 'backend': 'a314-pi', 'slots': 1,
                   'job': self.job, 'time': int(time.time()), 'git_transfer': 1, 'git_review': 1, 'rust': 1, 'navigation': 1, 'review_rows': 1, 'index_search': 1, 'plans': 1, 'live_checks': 1, 'groups': 1, 'dashboard': 1, 'mirror': 1, 'settings': 1, 'ndk': int((NDK/'exec/types.h').is_file())})
            self.last_heartbeat = time.monotonic()

    def check(self):
        self.heartbeat()
        if self.stopping or (self.job and (self.jobs / (self.job + '.cancel')).exists()):
            raise Cancelled('Stopped on the Pi; child processes have exited')

    def command(self, args, cwd=None, environment=None, timeout=180, progress=False, encoding="utf8", stdin=subprocess.DEVNULL):
        self.check()
        env = dict(os.environ, GIT_TERMINAL_PROMPT='0', GH_PROMPT_DISABLED='1', GIT_PAGER='cat')
        if environment:
            env.update(environment)
        # Temporary output avoids pipe deadlocks and unbounded RAM use on Pi Zero.
        with tempfile.TemporaryFile() as output:
            proc = subprocess.Popen(args, cwd=cwd, env=env, stdin=stdin,
                                    stdout=output, stderr=output if stdin == subprocess.DEVNULL else subprocess.DEVNULL,
                                    start_new_session=True)
            try:
                deadline = time.monotonic() + timeout
                offset, published = 0, 0
                while proc.poll() is None:
                    self.check()
                    if time.monotonic() >= deadline:
                        raise TimeoutError('Pi command exceeded %d seconds' % timeout)
                    if output.tell() > MAX_REQUEST:
                        raise ValueError('Pi command output exceeded limit')
                    if progress and self.job and time.monotonic() - published >= 2:
                        # pread does not move the child's shared file offset.
                        data = os.pread(output.fileno(), 8192, offset)
                        if data:
                            atomic(self.jobs / (self.job + '.prog'), {
                                'protocol': 1, 'id': self.job, 'start': offset,
                                'end': offset + len(data), 'text': data.decode('utf8', 'replace')})
                            offset += len(data)
                        published = time.monotonic()
                    time.sleep(.1)
            except BaseException:
                if proc.poll() is None:
                    os.killpg(proc.pid, signal.SIGTERM)
                    try:
                        proc.wait(timeout=3)
                    except subprocess.TimeoutExpired:
                        os.killpg(proc.pid, signal.SIGKILL)
                        proc.wait()
                raise
            output.seek(0)
            data = output.read(MAX_REQUEST + 1)
        if len(data) > MAX_REQUEST:
            raise ValueError('Pi command output exceeded limit')
        text = data.decode(encoding, 'replace')
        if proc.returncode:
            raise RuntimeError(text[-16384:].strip() or 'Pi command failed')
        return text

    def workspace_path(self, identity):
        key = hashlib.sha256(identity.casefold().encode('utf8')).hexdigest()[:24]
        return self.state / 'projects' / key

    def workspace(self, identity):
        root = self.workspace_path(identity)
        root.mkdir(parents=True, exist_ok=True)
        return root

    def rust(self, root, operation, files):
        home = Path.home() / '.local/share/termic-rust'
        cargo = home / 'cargo/bin/cargo'
        if not cargo.is_file():
            raise ValueError('Pi Rust is not installed. Run scripts/pi/install_rust.py on the Pi as its login user.')
        env = {'CARGO_HOME': str(home / 'cargo'), 'RUSTUP_HOME': str(home / 'rustup'),
               'RUSTUP_TOOLCHAIN': '1.85.1', 'CARGO_BUILD_JOBS': '1',
               'CARGO_PROFILE_DEV_DEBUG': '0', 'CARGO_PROFILE_TEST_DEBUG': '0',
               'CARGO_INCREMENTAL': '0', 'CARGO_TERM_COLOR': 'never',
               'PATH': str(cargo.parent) + os.pathsep + os.environ.get('PATH', '')}
        if operation == 'status':
            self.command([str(cargo.parent / 'rustc'), '--print', 'cfg'], environment=env)
            return self.command([str(cargo), '--version'], environment=env) + self.command(
                [str(cargo.parent / 'rustc'), '-vV'], environment=env)
        if 'Cargo.toml' not in files:
            raise ValueError('Create or import a Rust project with Cargo.toml first')
        # A complete fresh snapshot avoids stale/deleted modules and cannot
        # overwrite a Git checkout. Only Cargo's build cache persists.
        rust = root / 'rust'
        rust.mkdir(exist_ok=True)
        cache = rust / 'target'
        if cache.is_symlink():
            raise ValueError('Rust build cache must not be a symbolic link')
        env['CARGO_TARGET_DIR'] = str(cache)
        with tempfile.TemporaryDirectory(prefix='source-', dir=str(rust)) as temp:
            source = Path(temp)
            for name, data in files.items():
                path = inside(source, name)
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(data, encoding='utf8')
            # CLI/REPL use belongs in Pi console; queued jobs have no stdin.
            result = self.command([str(cargo), operation, '--offline', '-j', '1'],
                                  cwd=source, environment=env, timeout=1800, progress=True)
        return 'Pi Rust %s completed (Pi Linux, not an Amiga executable).\n%s' % (operation, result)

    def github_check(self, repository=None):
        if not shutil.which('gh'):
            raise ValueError('GitHub CLI missing. Install gh on the Pi, then sign in from the Pi console')
        try:
            # Read-only authenticated endpoint. Do not put account details,
            # response bodies or CLI diagnostic output in shared job receipts.
            self.command(['gh', 'api', '--hostname', 'github.com', '--method', 'GET',
                          'user', '--silent'])
            if repository:
                permission = self.command(['gh', 'api', '--hostname', 'github.com', '--method', 'GET',
                                           'repos/' + repository, '--jq', '.permissions.push == true'])
                if permission.strip() != 'true':
                    raise ValueError('The Pi GitHub account cannot push to this repository; no project files changed')
        except (RuntimeError, TimeoutError, OSError):
            raise ValueError('GitHub verification failed. Check Pi networking and run '
                             'gh auth login --hostname github.com --git-protocol https --web '
                             'in the Pi console. No project files changed') from None
        return ('GitHub authenticated request succeeded from the Pi. Credentials stay on the Pi.\n'
                'Repository write access is checked separately before Create PR.\n')

    # Git owns repository history; Termic owns the workspace transfer contract.
    # Check the selected checkout before editing history: time travel has rules.
    def git(self, root, options, files, acknowledged=None):
        if not shutil.which('git'):
            raise ValueError('Install Git on the Pi')
        if options['action'] in ('pr', 'push', 'merge-pr'):
            self.github_check(options['repository'])
        if options['action'] in ('issues', 'pulls', 'issue', 'pull-review'):
            return self.forge_review(options)
        repo = root / 'git'
        url = 'https://github.com/' + options['repository'] + '.git'
        hooks = self.state / 'no-hooks'
        hooks.mkdir(exist_ok=True)
        prefix = ['git', '--literal-pathspecs', '-c', 'core.hooksPath=' + str(hooks), '-c', 'protocol.file.allow=never']
        def git(*args):
            return self.command(prefix + ['-C', str(repo)] + list(args),
                                **({'encoding': 'latin1'} if args[0] == 'diff' else {}))
        created = False
        if not repo.exists():
            if options['action'] in ('checkout', 'abort-merge'):
                raise ValueError('No Pi checkout exists for this task; use Worktree status first')
            pending = root / 'clone-pending'
            if pending.exists():
                raise ValueError('An interrupted clone needs review on the Pi')
            # Retain commit history for merge-base/diff, but fetch historical
            # file contents only when needed. Avoid transferring old binaries
            # and screenshots to a Pi Zero for every task checkout.
            self.command(prefix + ['clone', '--filter=blob:none', '--no-checkout', '--', url, str(pending)])
            os.rename(str(pending), str(repo))
            git('checkout', '-b', options['branch'], 'origin/' + options['base'])
            created = True
        if git('remote', 'get-url', 'origin').strip().lower() != url.lower():
            raise ValueError('Pi repository belongs to a different remote')
        action = options['action']
        upstream = options.get('upstream', '')
        remote = 'upstream' if upstream else 'origin'
        if action == 'set-upstream':
            if not upstream:
                raise ValueError('Enter the upstream GitHub repository')
            upstream_url = 'https://github.com/' + upstream + '.git'
            remotes = git('remote').splitlines()
            return git('remote', 'set-url' if 'upstream' in remotes else 'add', 'upstream', upstream_url) + 'Upstream configured; origin unchanged.\n'
        if upstream and action in ('fetch', 'merge-base', 'diff'):
            if git('remote', 'get-url', 'upstream').strip().lower() != ('https://github.com/' + upstream + '.git').lower():
                raise ValueError('Configure the selected upstream before fetching or merging')
        if action == 'branches':
            return git('branch', '-a')
        if action == 'remotes':
            return git('remote', '-v')
        if action == 'create' and created:
            return 'Created Pi task branch %s from origin/%s.\n' % (options['branch'], options['base'])
        if action in ('create', 'checkout'):
            if (repo / '.git/MERGE_HEAD').exists():
                raise ValueError('Resolve or abort the Pi merge before changing branch')
            if git('status', '--porcelain', '--untracked-files=all', '--ignored=matching').strip():
                raise ValueError('Pi checkout has uncommitted changes; branch left unchanged')
            if action == 'create':
                return git('checkout', '-b', options['branch'], 'origin/' + options['base'])
            # No --force, reset, or implicit tracking-branch creation.
            git('show-ref', '--verify', 'refs/heads/' + options['branch'])
            return git('checkout', options['branch'])
        if git('branch', '--show-current').strip() != options['branch']:
            raise ValueError('Pi checkout has a different branch; select a separate Termic task')
        if action == 'status':
            return git('status', '--branch')
        review = self.git_review(repo, options, git)
        if review is not None:
            return review
        if action == 'diff':
            flags = ['--no-ext-diff', '--no-textconv']
            return ('Task branch against cached ' + remote + '/' + options['base'] + ':\n' +
                    git('diff', *flags, remote + '/' + options['base'] + '...HEAD', '--') +
                    '\nUncommitted Pi changes:\n' + git('diff', *flags, 'HEAD', '--'))
        if action == 'abort-merge':
            if not (repo / '.git/MERGE_HEAD').exists():
                raise ValueError('No merge is in progress; nothing changed')
            return git('merge', '--abort') + 'Pi merge aborted.\n'
        if action == 'fetch':
            return git('fetch', '--no-tags', remote) + 'Fetched ' + remote + ' on the Pi; task files were not changed.\n'
        if (repo / '.git/MERGE_HEAD').exists():
            raise ValueError('Pi merge is unresolved. Inspect conflicts in Pi console or choose Abort merge')
        if git('status', '--porcelain', '--untracked-files=all', '--ignored=matching').strip():
            raise ValueError('Pi checkout has uncommitted changes; review them before syncing')
        if action == 'pull':
            exported, skipped, total = {}, [], 0
            for name in git('ls-files', '-z').split('\0'):
                if not name:
                    continue
                self.check()
                try:
                    path = inside(repo, name)
                    if not path.is_file() or path.stat().st_size > 32768:
                        raise ValueError('Not bounded text')
                    data = path.read_bytes()
                    sources({name: data.decode('latin1')})
                    # These are managed separately by the native instruction editor.
                    if name.lower() in ('agents.md', 'claude.md'):
                        raise ValueError('Workspace instructions')
                except (ValueError, UnicodeError):
                    skipped.append(name)
                    continue
                if len(exported) >= 128 or total + len(data) > 262144:
                    raise ValueError('Editable source snapshot exceeds 128 files / 256 KiB; no transfer made')
                exported[name] = data.hex()
                total += len(data)
            decode_snapshot(exported)  # Reject case collisions before returning any sources.
            return {'text': 'Prepared %d editable sources (%d bytes) for Amiga conflict checks.\nSkipped %d unsupported entries:\n%s' %
                    (len(exported), total, len(skipped), '\n'.join(skipped)), 'transfer': exported,
                    'repository': options['repository'], 'branch': options['branch'],
                    'revision': git('rev-parse', 'HEAD').strip()}
        if action == 'push':
            return git('push', '--set-upstream', 'origin', options['branch']) + 'Pi task branch pushed.\n'
        if action == 'merge-pr':
            head = git('rev-parse', 'HEAD').strip()
            rows = json.loads(self.command(['gh', 'pr', 'list', '--repo', options['repository'],
                '--head', options['branch'], '--base', options['base'], '--state', 'open',
                '--json', 'number,headRefOid,headRepositoryOwner,isCrossRepository']))
            if len(rows) != 1 or rows[0].get('isCrossRepository') or rows[0].get('headRefOid') != head:
                raise ValueError('Exactly one same-repository PR matching the Pi commit is required; push and review first')
            number = rows[0].get('number')
            if type(number) is not int or number <= 0:
                raise ValueError('Invalid PR number')
            return self.command(['gh', 'pr', 'merge', str(number), '--repo', options['repository'],
                '--merge', '--match-head-commit', head]) + 'Pull request merge requested; GitHub rules apply.\n'
        # Fail before changing sources when the Pi has no commit identity.
        git('var', 'GIT_AUTHOR_IDENT'); git('var', 'GIT_COMMITTER_IDENT')
        if action == 'merge-base':
            git('fetch', '--no-tags', remote)
            try:
                return git('merge', '--no-edit', remote + '/' + options['base'])
            except RuntimeError as error:
                if (repo / '.git/MERGE_HEAD').exists():
                    raise RuntimeError('Merge needs attention on the Pi. No files were copied to the Amiga. '
                                       'Resolve in Pi console or choose Abort merge.\n' + str(error)) from error
                raise
        if not files and not acknowledged:
            raise ValueError('No source files supplied')
        tracked = {name.lower(): name for name in git('ls-files', '-z').split('\0') if name}
        for name in files:
            if name.lower() in tracked and tracked[name.lower()] != name:
                raise ValueError('Pi source path differs only by case: ' + name + '; no sources changed')
        targets = [(inside(repo, name), data.encode('latin1')) for name, data in files.items()]
        baseline_path = root / ('git-sync-' + hashlib.sha256(options['branch'].encode()).hexdigest()[:16] + '.json')
        baseline = json.loads(baseline_path.read_text()) if baseline_path.exists() else {}
        if not isinstance(baseline, dict):
            raise ValueError('Pi sync baseline needs inspection')
        if acknowledged is not None:
            baseline = {name: hashlib.sha256(data.encode('latin1')).hexdigest()
                        for name, data in decode_snapshot(acknowledged).items()}
        # A clean worktree can still contain newer committed Pi edits. Check
        # every destination before touching any file, not just git status.
        for name in set(files) | set(baseline):
            data = files.get(name)
            path = inside(repo, name)
            current = path.read_bytes() if path.exists() else None
            digest = hashlib.sha256(current).hexdigest() if current is not None else None
            expected = baseline.get(name)
            desired = data.encode('latin1') if data is not None else None
            if digest != expected and current != desired:
                raise ValueError('Pi source changed since last sync: ' + name +
                                 '. Review it before syncing; no sources were overwritten')
        for path, data in targets:
            self.check()
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
        removed = set(baseline) - set(files) if acknowledged is not None else set()
        for name in removed:
            path = inside(repo, name)
            if path.exists():
                path.unlink()
        if action != 'prepare':
            git('add', '-A', '--', *(set(files) | removed))
            if git('diff', '--cached', '--name-only').strip():
                git('commit', '-m', options['title'])
        for name in removed:
            baseline.pop(name, None)
        baseline.update({name: hashlib.sha256(data.encode('latin1')).hexdigest() for name, data in files.items()})
        atomic(baseline_path, baseline)
        result = ('Amiga snapshot copied to Pi for selective staging; nothing committed.\n' if action == 'prepare' else '') + git('status', '--short', '--branch')
        if options['action'] == 'pr':
            git('push', '--set-upstream', 'origin', options['branch'])
            rows = json.loads(self.command(['gh', 'pr', 'list', '--repo', options['repository'],
                                          '--head', options['branch'], '--state', 'open', '--json', 'url']))
            result += rows[0]['url'] if rows else self.command(['gh', 'pr', 'create', '--repo', options['repository'],
                '--head', options['branch'], '--base', options['base'], '--title', options['title'], '--body', options['body']])
        if acknowledged is not None:
            return {'text': result, 'baseline': {name: data.encode('latin1').hex() for name, data in files.items()},
                    'repository': options['repository'], 'branch': options['branch']}
        return result

    def git_review(self, repo, options, git):
        """Explicit index edits; never reset a branch or publish a commit here."""
        action = options['action']
        flags = ('--no-ext-diff', '--no-textconv')
        if action == 'history':
            return git('log', '-40', '--date=short', '--format=%h %ad %s', '--')
        if action == 'changes':
            return (git('status', '--short') + '\nStaged:\n' + git('diff', *flags, '--cached', '--') +
                    '\nUnstaged:\n' + git('diff', *flags, '--'))
        if action == 'compare':
            # Resolve both before diff, so an unknown name cannot become a path.
            before = git('rev-parse', '--verify', options['from_ref'] + '^{commit}').strip()
            after = git('rev-parse', '--verify', options['to_ref'] + '^{commit}').strip()
            return git('diff', *flags, before, after, '--')
        if action == 'conflicts':
            return git('diff', '--name-only', '--diff-filter=U', '--') or 'No unresolved conflicts.\n'
        if action == 'commit-staged':
            if git('ls-files', '-u').strip():
                raise ValueError('Resolve all conflicts before committing')
            if not git('diff', '--cached', '--name-only').strip():
                return 'Nothing staged; no commit created.\n'
            return git('commit', '-m', options['title']) + git('status', '--short', '--branch')
        if action not in ('stage', 'unstage', 'stage-hunk', 'unstage-hunk', 'resolve-ours', 'resolve-theirs'):
            return None
        name = options['path']
        inside(repo, name)  # A deleted file is valid, a symlink is not.
        if action == 'stage':
            git('add', '-A', '--', name)
        elif action == 'unstage':
            git('restore', '--staged', '--', name)
        elif action in ('resolve-ours', 'resolve-theirs'):
            conflicts = git('diff', '--name-only', '-z', '--diff-filter=U', '--').split('\0')
            if name not in conflicts:
                raise ValueError('The selected file is not an unresolved conflict')
            git('checkout', '--ours' if action == 'resolve-ours' else '--theirs', '--', name)
            git('add', '--', name)
        else:
            # Git applies the index transaction atomically. --check is a preview,
            # and apply still validates the actual index if something changed.
            with tempfile.TemporaryDirectory(prefix='patch-', dir=str(repo.parent)) as folder:
                patch = Path(folder) / 'selection.diff'
                patch.write_bytes(options['patch'].encode('latin1'))
                args = ['apply', '--cached', '--whitespace=nowarn', '--include=' + name]
                if action == 'unstage-hunk':
                    args.append('--reverse')
                git(*args, '--check', str(patch))
                git(*args, str(patch))
        return git('status', '--short') + '\nSelected staged diff:\n' + git('diff', *flags, '--cached', '--', name)

    def forge_review(self, options):
        """Read-only GitHub review queries. GitHub prose is data, never a command."""
        if not shutil.which('gh'):
            raise ValueError('Install and sign in to GitHub CLI on the Pi')
        action = options['action']
        repo = options['repository']
        if action in ('issues', 'pulls'):
            kind = 'issue' if action == 'issues' else 'pr'
            return self.command(['gh', kind, 'list', '--repo', repo, '--state', 'open', '--limit', '40',
                                 '--json', 'number,title,state,url,labels'])
        number = str(options['number'])
        if action == 'issue':
            return self.command(['gh', 'issue', 'view', number, '--repo', repo,
                                 '--json', 'number,title,body,state,url,labels,comments'])
        return self.command(['gh', 'pr', 'view', number, '--repo', repo, '--json',
            'number,title,body,state,url,headRefName,baseRefName,mergeable,reviewDecision,statusCheckRollup,reviews,comments'])

    def index(self, root, files):
        if not files:
            raise ValueError('No source files supplied')
        # The complete snapshot is replaced in a transaction. Failed indexing
        # preserves the preceding searchable snapshot and its digest.
        with closing(sqlite3.connect(str(root / 'index.db'))) as db, db:
            db.execute('BEGIN IMMEDIATE')
            db.execute('CREATE TABLE IF NOT EXISTS sources(path TEXT PRIMARY KEY, body TEXT, digest TEXT)')
            fresh = not db.execute("SELECT 1 FROM sqlite_master WHERE type='table' AND name='symbols'").fetchone()
            db.execute('CREATE TABLE IF NOT EXISTS symbols(path TEXT, name TEXT, line INTEGER, col INTEGER, preview TEXT)')
            db.execute('CREATE INDEX IF NOT EXISTS by_name ON symbols(name)')
            db.execute('CREATE INDEX IF NOT EXISTS by_path ON symbols(path)')
            previous = dict(db.execute('SELECT path,digest FROM sources'))
            changed = 0
            for name, data in files.items():
                self.check()
                digest = hashlib.sha256(data.encode('latin1')).hexdigest()
                if not fresh and digest == previous.get(name):
                    continue
                changed += 1
                db.execute('DELETE FROM symbols WHERE path=?', (name,))
                db.execute('INSERT OR REPLACE INTO sources VALUES(?,?,?)', (name, data, digest))
                db.executemany('INSERT INTO symbols VALUES(?,?,?,?,?)',
                               ((name, *symbol) for symbol in outline(name, data)))
            for name in previous.keys()-files.keys():
                self.check()
                db.execute('DELETE FROM symbols WHERE path=?', (name,))
                db.execute('DELETE FROM sources WHERE path=?', (name,))
            self.check()
        return 'Indexed %d source files on the Pi. %d changed. Search uses this snapshot.\n' % (len(files), changed)

    def clang_symbols(self, root, query):
        binary = clang_binary()
        if not binary:
            raise ValueError('clangd is unavailable on this Pi. Use Outline for lexical results.')
        path, position = clang_target(query)
        with closing(sqlite3.connect(str(root / 'index.db'))) as db:
            # A cold clangd launch costs seconds on a Pi Zero. The saved
            # digests include headers added, replaced or removed since lookup.
            relevant = " FROM sources WHERE path=? OR path LIKE '%.h' OR path='termic-clang.txt' ORDER BY path"
            revision = tuple(db.execute("SELECT path,digest" + relevant, (path,)))
            ndk = NDK.resolve() if (NDK/'exec/types.h').is_file() else None
            key = (root, binary, query, revision, ndk, ndk.stat().st_mtime_ns if ndk else None)
            if key in self.clang_reports:
                self.clang_reports.move_to_end(key)
                return self.clang_reports[key]
            files = dict(db.execute("SELECT path,body" + relevant, (path,)))
        if path not in files:
            raise ValueError('That filename is missing from the Pi snapshot. Check case and re-index.')
        if position:
            lines = files[path].split('\n')
            if position['line'] >= len(lines) or position['character'] >= len(lines[position['line']]):
                raise ValueError('Cursor outside the indexed file. Save and re-index.')
        with tempfile.TemporaryDirectory(prefix='termic-symbols-') as directory, tempfile.TemporaryFile() as data:
            # Use only indexed headers and our own compile flags. No project
            # configs, build commands or plugins are copied into this drawer.
            folder = Path(directory).resolve()
            flags = clang_settings(files.pop('termic-clang.txt', ''), ndk)
            (folder/'compile_flags.txt').write_text(flags)
            targets = {}
            for name, body in sources(files).items():
                target = folder / relative(name)
                targets[target.as_uri()] = name
                if name != path:
                    target.parent.mkdir(exist_ok=True, parents=True)
                    target.write_text(body, encoding='utf-8')
            data.writelines(symbol_request(folder, path, files[path], position))
            data.seek(0)
            raw = self.command([binary, '--sync', '--enable-config=0', '--background-index=0',
                                '--compile-commands-dir=' + str(folder), '--clang-tidy=0',
                                '--pch-storage=memory', '--log=error'], cwd=folder, timeout=30,
                               stdin=data, environment={'CLANGD_FLAGS': ''})
            report = symbol_report(raw.encode(), path, targets if position else None, ndk)
        self.clang_reports[key] = report
        if len(self.clang_reports) > 8:
            self.clang_reports.popitem(last=False)
        return report

    def checkout_read(self, root, *args):
        repo = root/'git'
        if repo.is_symlink() or not (repo/'.git').is_dir() or (repo/'.git').is_symlink():
            raise ValueError('Use Worktree status to create the Pi checkout first.')
        return self.command(['git', '--no-optional-locks', '-c', 'core.fsmonitor=false',
                             '-c', 'core.hooksPath=/dev/null', *args], cwd=repo, timeout=30,
                            environment={'GIT_NO_LAZY_FETCH':'1', 'GIT_ALLOW_PROTOCOL':''})

    def checkout_python(self, root):
        paths = self.checkout_read(root,'ls-files','-z','--cached','--','*.py')
        names = sorted(set(paths.rstrip('\0').split('\0'))) if paths else []
        if len(names)>128:
            raise ValueError('Live Python checks support at most 128 tracked files')
        def sources():
            for name in names:
                self.check()
                try:
                    yield name, read_tracked_python(root/'git',name)
                except (OSError,ValueError):
                    yield re.sub('[^A-Za-z0-9_./-]', '?', name)[:180], None
        return self.python_report(sources(),'live Pi checkout')

    def python_check(self, root):
        """Compile snapshot text in memory. Never import or execute the project."""
        with closing(sqlite3.connect(str(root / 'index.db'))) as db:
            rows = db.execute("SELECT path,body FROM sources WHERE path LIKE '%.py' ORDER BY path")
            return self.python_report(rows, 'Pi snapshot')

    def python_report(self, rows, source):
        issues = []
        count = 0
        for path, body in rows:
            self.check()
            count += 1
            if body is None:
                issues.append('%s:1:1: Cannot check. Require a regular UTF-8 file up to 32 KiB.' % path)
                continue
            try:
                compile(body, path, 'exec', dont_inherit=True)
            except SyntaxError as exc:
                line, col = max(1, exc.lineno or 1), max(1, exc.offset or 1)
                message = re.sub('[^ -~]', '?', exc.msg)[:160]
                issues.append('%s:%d:%d: %s' % (path, line, col, message))
            except (RecursionError, OverflowError):
                issues.append('%s:1:1: Expression exceeds Pi Python compiler limits.' % path)
        if not count:
            return 'No Python files in the %s.\n' % source
        issues.append('Pi Python %d.%d checked %d files. %d with errors. No code executed. Source: %s.' %
                      (*os.sys.version_info[:2], count, len(issues), source))
        return '\n'.join(issues) + '\n'

    def search(self, root, query, mode='text'):
        if mode == 'git-status':
            return 'Pi checkout (local only)\n' + self.checkout_read(
                root, 'status', '--short', '--branch', '--ignore-submodules=all', '--untracked-files=normal')
        if mode == 'git-python':
            return self.checkout_python(root)
        if not (root / 'index.db').is_file():
            raise ValueError('Index this task on the Pi first')
        if mode == 'clangd':
            return self.clang_symbols(root, query)
        if mode == 'python':
            return self.python_check(root)
        folded = query.casefold()
        word = re.compile(r'\b'+re.escape(query)+r'\b') if mode == 'references' else None
        def rows(db):
            if mode in ('definition', 'prefix', 'outline'):
                if not db.execute("SELECT 1 FROM sqlite_master WHERE type='table' AND name='symbols'").fetchone():
                    raise ValueError('Re-index this task to enable symbol navigation')
                sql = 'SELECT path,line,col,preview FROM symbols'
                args = ()
                if mode=='definition':
                    sql += ' WHERE name=?'
                    args = (query,)
                elif query:
                    sql += ' WHERE substr(name,1,?)=?'
                    args = (len(query),query)
                yield from db.execute(sql+' ORDER BY path,line LIMIT 65', args)
                return
            for path, body in db.execute('SELECT path,body FROM sources ORDER BY path'):
                self.check()
                for line, text in enumerate(body.splitlines(), 1):
                    if word:
                        match = word.search(text)
                        if match:
                            yield path,line,match.start()+1,text[:160]
                    elif folded in text.casefold():
                        yield path,line,0,text[:256]

        limit = 100 if mode=='text' else 64
        matches = []
        with closing(sqlite3.connect(str(root / 'index.db'))) as db, db:
            for path,line,col,text in rows(db):
                if len(matches)==limit:
                    matches.append('Stopped at %d matches.' % limit)
                    break
                clean = ''.join(c if c.isprintable() else ' ' for c in text)
                matches.append('%s:%d:%s %s' % (path,line,('%d:' % col) if col else '',clean))
        return '\n'.join(matches) + ('\n' if matches else 'No matches in the Pi snapshot.\n')

    def download(self, root, options):
        folder = root / 'downloads'
        folder.mkdir(exist_ok=True)
        target = inside(folder, options['name'])
        if target.exists():
            raise ValueError('Download already exists; choose another filename')
        fd, name = tempfile.mkstemp(prefix='download-', dir=str(folder))
        os.close(fd)
        pending = Path(name)
        digest, size = hashlib.sha256(), 0
        try:
            opener = urllib.request.build_opener(HTTPSRedirect())
            with opener.open(https_url(options['url']), timeout=10) as reply, open(pending, 'wb') as output:
                while True:
                    self.check()
                    data = reply.read(65536)
                    if not data:
                        break
                    size += len(data)
                    if size > MAX_DOWNLOAD:
                        raise ValueError('Download exceeds 64 MiB')
                    digest.update(data)
                    output.write(data)
            if digest.hexdigest() != options['sha256'].lower():
                raise ValueError('Downloaded SHA256 does not match')
            os.rename(str(pending), str(target))
        finally:
            if pending.exists():
                pending.unlink()
        return 'Verified %d bytes on Pi: %s\nSHA256 %s\n' % (size, target, digest.hexdigest())

    def extract(self, root, name):
        source = inside(root / 'downloads', name)
        destination = root / 'extracted' / name
        if destination.exists():
            raise ValueError('Extraction destination already exists')
        destination.parent.mkdir(exist_ok=True)
        temp = Path(tempfile.mkdtemp(prefix='extract-', dir=str(destination.parent)))
        total, count, folded = 0, 0, set()
        def copy(name, size, directory, reader):
            nonlocal total, count
            self.check()
            path = inside(temp, name.rstrip('/'))
            if name.rstrip('/').casefold() in folded:
                raise ValueError('Duplicate or case-colliding archive entry')
            folded.add(name.rstrip('/').casefold())
            total += size
            count += 1
            if total > MAX_EXPANDED or count > MAX_FILES:
                raise ValueError('Archive expansion limit exceeded')
            if directory:
                path.mkdir(parents=True, exist_ok=True)
            else:
                path.parent.mkdir(parents=True, exist_ok=True)
                remaining = size
                with reader() as incoming, open(path, 'xb') as outgoing:
                    while remaining:
                        self.check()
                        chunk = incoming.read(min(65536, remaining))
                        if not chunk:
                            raise ValueError('Truncated archive member')
                        outgoing.write(chunk)
                        remaining -= len(chunk)
        try:
            if zipfile.is_zipfile(source):
                with zipfile.ZipFile(str(source)) as archive:
                    for info in archive.infolist():
                        kind = (info.external_attr >> 16) & 0o170000
                        if kind not in (0, 0o100000, 0o040000):
                            raise ValueError('Archive links and special files are refused')
                        copy(info.filename, info.file_size, info.is_dir(), lambda: archive.open(info))
            elif tarfile.is_tarfile(str(source)):
                with tarfile.open(str(source)) as archive:
                    for info in archive:
                        if not (info.isfile() or info.isdir()):
                            raise ValueError('Archive links and special files are refused')
                        copy(info.name, info.size, info.isdir(), lambda: archive.extractfile(info))
            else:
                raise ValueError('Supported archives: ZIP and tar (including gzip/bzip2/xz)')
            os.rename(str(temp), str(destination))
        finally:
            if temp.exists():
                shutil.rmtree(str(temp))
        return 'Extracted %d entries, %d bytes on Pi: %s\n' % (count, total, destination)

    def github_dashboard(self, members):
        """Read each distinct GitHub origin once per refresh. Never fetch the working tree."""
        cache, rows = {}, []
        for index, name in enumerate(members):
            self.check()
            try:
                origin = self.checkout_read(self.workspace_path(name), 'config', '--local', '--get',
                                            'remote.origin.url').strip()
                match = re.fullmatch(r'https://github[.]com/([A-Za-z0-9][A-Za-z0-9-]{0,38}/[A-Za-z0-9_.-]{1,100})[.]git',
                                     origin, re.I | re.ASCII)
                if not match or match[1].split('/')[1] in ('.', '..'):
                    raise ValueError('Unsupported origin')
                repo = match[1]
            except (ValueError, RuntimeError, OSError):
                rows.append(dict(member=index, repo='', kind='info',
                                 title='Use Worktree status to set up this GitHub checkout on the Pi.'))
                continue
            key = repo.lower()
            if key not in cache:
                entries = []
                for kind, fields in [('pr','number,title,isDraft,reviewDecision,statusCheckRollup'),
                                     ('issue','number,title')]:
                    self.check()
                    try:
                        raw = self.command(['gh',kind,'list','--repo','github.com/'+repo,'--state','open',
                                            '--limit','5','--json',fields],timeout=25)
                        entries.extend(dashboard_items(kind,raw))
                    except (ValueError, TypeError, RuntimeError, OSError):
                        # CLI errors can contain private URLs or account details.
                        entries.append(dict(kind='info',title=('Reviews' if kind=='pr' else 'Issues')+
                                            ' unavailable. Check the Pi GitHub login and network.'))
                cache[key] = entries or [dict(kind='info',title='No open reviews or issues.')]
            rows.extend(dict(row, member=index, repo=repo) for row in cache[key])
        return dict(text='Open Repository group > GitHub to review the latest snapshot.',
                    dashboard=dict(members=members, rows=rows, utc=time.strftime('%Y-%m-%d %H:%M',time.gmtime())))

    def group_report(self, members, mode, query):
        """Use existing snapshots and checkouts only. No fetch, checkout or sync."""
        if mode == 'github':
            return self.github_dashboard(members)
        sections = []
        for number, name in enumerate(members, 1):
            self.check()
            root = self.workspace_path(name)
            try:
                if mode == 'search':
                    text = self.search(root, query)
                elif mode == 'status':
                    text = self.search(root, '', 'git-status')
                else:
                    text = self.checkout_read(root, 'diff', '--no-color', '--no-ext-diff',
                                              '--no-textconv', '--ignore-submodules=all', 'HEAD', '--')
                    if not text:
                        text = 'No tracked changes against HEAD.'
            except (ValueError, RuntimeError, OSError, sqlite3.Error) as exc:
                text = 'Unavailable: ' + str(exc)
            # Leave space for every member, even when one has a very large diff.
            if len(text) > 7400:
                text = text[:7400] + '\n[Truncated. Open this member for details.]'
            text = ''.join(c if c.isprintable() or c in '\n\t' else ' ' for c in text)
            sections.append('[%d] %s\n%s\n' % (number, name, text.rstrip()))
        return '\n'.join(sections)

    def sync_settings(self, operation, profile, scope, base, data):
        """Each profile and scope has one Git ref. No remote or working tree."""
        repo = self.state/'ui-settings.git'
        ref = 'refs/heads/'+profile+'/'+scope
        env = dict(GIT_CONFIG_NOSYSTEM='1', GIT_CONFIG_GLOBAL=os.devnull, GIT_ALLOW_PROTOCOL='',
                   GIT_AUTHOR_NAME='Termic', GIT_AUTHOR_EMAIL='ui@termic.invalid',
                   GIT_COMMITTER_NAME='Termic', GIT_COMMITTER_EMAIL='ui@termic.invalid')
        if repo.is_symlink():
            raise ValueError('Settings repository must be a private directory')
        if not repo.exists():
            if operation=='fetch':
                raise ValueError('No saved settings on this Pi yet. Publish first.')
            self.command(['git','init','--bare','-q','--template=','--object-format=sha1',str(repo)], environment=env)

        def git(*args, content=None):
            cmd = ['git','--git-dir='+str(repo),'-c','core.hooksPath=/dev/null',*args]
            if content is None:
                return self.command(cmd, environment=env).strip()
            with tempfile.TemporaryFile() as src:
                src.write(content.encode('ascii'))
                src.seek(0)
                return self.command(cmd, environment=env, stdin=src).strip()

        head = git('for-each-ref','--format=%(objectname)',ref)
        if head and not re.fullmatch('[a-f0-9]{40}',head):
            raise ValueError('Unexpected settings history')
        if operation=='fetch' and not head:
            raise ValueError('No saved settings for this profile and selection. Publish first.')
        previous = settings_data(scope,json.loads(git('show',head+':ui.json'))) if head else None
        if operation=='publish':
            if base!=head and data!=previous:
                raise ValueError('Pi settings changed. Fetch and review before publishing.')
            if data!=previous:
                text = json.dumps(data,sort_keys=True,separators=(',',':'))+'\n'
                blob = git('hash-object','-w','--stdin',content=text)
                tree = git('mktree',content='100644 blob '+blob+'\tui.json\n')
                commit = git('commit-tree',tree,*(['-p',head] if head else []),'-m','Save '+scope)
                git('update-ref',ref,commit,head or '0'*40)
                head = commit
        else:
            data = previous
        return json.dumps(dict(profile=profile,scope=scope,revision=head,data=data),separators=(',',':'))

    def execute(self, value):
        if value['action']=='settings':
            return self.sync_settings(**value['options'])
        if value['action']=='mirror':
            return self.mirror.manage(value['workspace'], value['options']['operation'])
        if value['action']=='git' and self.mirror.active and value['workspace'].casefold()==self.mirror.parent(self.mirror.active['task']).casefold():
            raise ValueError('Stop the live mirror before running Git in this Workspace')
        if value['action'] == 'group':
            return self.group_report(**value['options'])
        root = self.workspace(value['workspace'])
        action, options = value['action'], value['options']
        self.check()
        if action == 'status':
            return 'Pi/A314 worker ready. Python %s. Git: %s. GitHub CLI: %s. clangd: %s. Amiga NDK: %s.\n' % (
                os.sys.version.split()[0], 'available' if shutil.which('git') else 'missing',
                'available' if shutil.which('gh') else 'missing',
                'available' if clang_binary() else 'missing',
                'available' if (NDK/'exec/types.h').is_file() else 'missing')
        if action in ('plan-set','plan-report','plan-stop'):
            return self.plan(root, action, options)
        if action == 'github-check':
            return self.github_check()
        if action == 'rust':
            return self.rust(root, options['operation'], value['files'])
        if action == 'git':
            return self.git(root, options, value['files'], value.get('baseline'))
        if action == 'index':
            return self.index(root, value['files'])
        if action == 'index-search':
            summary = self.index(root, value['files'])
            return summary + self.search(root, options['query'], options['mode'])
        if action in ('search', 'navigate'):
            return self.search(root, options['query'], options.get('mode','text'))
        if action == 'download':
            return self.download(root, options)
        return self.extract(root, options['name'])

    def plan(self, root, action, options):
        path = self.plans / (root.name + '.json')
        if action == 'plan-set':
            if options['mode'] in LIVE_MODES:
                self.checkout_read(root,'rev-parse','--is-inside-work-tree')
            elif not (root / 'index.db').is_file():
                raise ValueError('Index this task before scheduling a Pi check')
            active = 0
            for entry in self.plans.glob('*.json'):
                if entry == path or entry.is_symlink():
                    continue
                try:
                    active += bool(json.loads(entry.read_text())['due'])
                except (KeyError, TypeError, ValueError, OSError):
                    continue
            if active >= 64:
                raise ValueError('Stop an existing Pi check first')
            plan = dict(options, due=int(time.time()) + options['minutes']*60,
                        result='Awaiting first check.', runs=0)
            atomic(path, plan)
            self.next_check = 0
        elif not path.exists():
            return 'No background check for this task.\n'
        else:
            plan = json.loads(path.read_text())
        if action == 'plan-stop':
            plan['due'] = 0
            atomic(path, plan)
            self.next_check = 0
        when = time.strftime('%Y-%m-%d %H:%M UTC', time.gmtime(plan['due'])) if plan['due'] else 'stopped'
        source = 'live Pi checkout' if plan['mode'] in LIVE_MODES else 'last indexed snapshot'
        return ('Pi %s check every %s min on %s. Next: %s. Runs: %d\n%s\n' %
                (plan['mode'], plan['minutes'], source, when, plan['runs'], plan['result']))

    def check_plans(self):
        # One read-only job per idle pass. No SD directory scan on every queue tick.
        now = int(time.time())
        if self.stopping or now < self.next_check:
            return False
        # Only this worker edits plans. Set/stop invalidate the deadline and
        # restarts rebuild it. Recheck the directory at most an hour later.
        self.next_check = now + 3600
        for path in self.plans.glob('*.json'):
            if not re.fullmatch('[a-f0-9]{24}',path.stem) or path.is_symlink():
                continue
            try:
                plan = json.loads(path.read_text())
                due = plan['due']
                if not due:
                    continue
                if due > now:
                    self.next_check = min(self.next_check, due)
                    continue
                period = plan['minutes'] * 60
                # Persist the next slot before work. A reboot cannot replay this slot.
                plan.update(due=due + ((now-due)//period+1)*period, runs=plan['runs']+1,
                            result='Check interrupted. The claimed slot will not repeat.')
                atomic(path,plan)
                try:
                    result = self.search(self.state/'projects'/path.stem,plan['query'],plan['mode'])
                    stamp = time.strftime('%Y-%m-%d %H:%M UTC',time.gmtime(now))
                    plan['result'] = stamp + '\n' + result[:32000]
                except Cancelled:
                    return False
                except Exception as error:
                    plan.update(due=0,result='Paused after '+type(error).__name__+'. Check the source and schedule again.')
                atomic(path,plan)
                self.next_check = 0
                return True
            except (ValueError,KeyError,TypeError,OSError,ZeroDivisionError) as error:
                print('Unreadable Pi schedule',path.name,type(error).__name__,flush=True)
        return False

    def recover(self):
        self.mirror.recover()
        # A claimed operation is never repeated, even if a crash happened before
        # the first side effect. The operator reviews its Pi checkout/download.
        for path in self.claims.glob('*.json'):
            if ID.fullmatch(path.stem) and not (self.jobs / (path.stem + '.res')).exists():
                atomic(self.jobs / (path.stem + '.res'), {'protocol': 1, 'id': path.stem,
                       'status': 'interrupted', 'text': 'Pi worker restarted. Job was not replayed; inspect its Pi workspace.\n'})

    def tick(self):
        self.heartbeat()
        for path in sorted(self.jobs.glob('*.req')):
            if not ID.fullmatch(path.stem) or path.is_symlink():
                continue
            claim = self.claims / (path.stem + '.json')
            try:
                fd = os.open(str(claim), os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600)
            except FileExistsError:
                continue
            with os.fdopen(fd, 'wb') as output:
                output.write(b'{}')
                output.flush()
                os.fsync(output.fileno())
            sync_directory(self.claims)
            self.job = path.stem
            status = 'failed'
            payload = {}
            try:
                with open(path, 'rb') as incoming:
                    raw = incoming.read(MAX_REQUEST + 1)
                if len(raw) > MAX_REQUEST:
                    raise ValueError('Request exceeds 2 MiB')
                value = request(json.loads(raw.decode("latin1")))
                if value['id'] != path.stem:
                    raise ValueError('Job ID does not match its filename')
                text = self.execute(value)
                if isinstance(text, dict):
                    payload = dict(text)
                    text = payload.pop('text')
                if value['action'] == 'git':
                    operation = value['options']['action']
                    if operation in ('issues', 'pulls', 'changes'):
                        payload['review_rows'] = review_rows(operation, text)
                    if operation in ('issues', 'pulls', 'issue', 'pull-review'):
                        text = review_text(operation, text, payload.get('review_rows'))
                status = 'completed'
            except Cancelled as error:
                status, text = 'cancelled', str(error)
            except Exception as error:
                text = type(error).__name__ + ': ' + str(error)
            if len(text) > 65536:
                text = text[:65000] + '\n[Pi output truncated; inspect the full result on the Pi.]\n'
            atomic(self.jobs / (path.stem + '.res'), {'protocol': 1, 'id': path.stem,
                   'status': status, 'text': text, **payload})
            self.job = None
            return True
        self.mirror.tick()
        return self.check_plans()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--shared', required=True, type=Path, help='Pi path mapped as PI0:Termic')
    parser.add_argument('--state', required=True, type=Path, help='Private Linux state, outside the A314 share')
    args = parser.parse_args()
    import fcntl
    worker = Worker(args.shared, args.state)
    # Exclude workers sharing either state OR mailbox. Locks live on the Pi.
    with open(worker.state / 'worker.lock', 'a') as state_lock, open(worker.jobs / 'worker.lock', 'a') as queue_lock:
        for lock in (state_lock, queue_lock):
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        def stop(*_):
            worker.stopping = True
        signal.signal(signal.SIGTERM, stop)
        signal.signal(signal.SIGINT, stop)
        worker.recover()
        try:
            while not worker.stopping:
                if not worker.tick():
                    time.sleep(.25)
        finally:
            if worker.mirror.active:
                worker.mirror.restore()
            ready = worker.jobs / 'ready.json'
            if ready.exists():
                ready.unlink()


if __name__ == '__main__':
    main()
