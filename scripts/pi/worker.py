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
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import re
import shutil
import signal
import sqlite3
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
GIT_ACTIONS = ('status', 'branches', 'create', 'checkout', 'diff', 'fetch',
               'merge-base', 'abort-merge', 'remotes', 'sync', 'pr', 'pull', 'push', 'merge-pr', 'set-upstream')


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


def request(value):
    if not isinstance(value, dict) or set(value) - {'baseline'} != {'protocol', 'id', 'workspace', 'action', 'options', 'files'}:
        raise ValueError('Invalid request fields')
    if type(value['protocol']) is not int or value['protocol'] != 1 or not isinstance(value['id'], str) or not ID.fullmatch(value['id']):
        raise ValueError('Unsupported protocol or job ID')
    if not isinstance(value['workspace'], str) or not value['workspace'] or len(value['workspace']) > 383 or any(ord(c) < 32 for c in value['workspace']):
        raise ValueError('Invalid workspace identity')
    action, options = value['action'], value['options']
    required = {'status': set(), 'github-check': set(), 'index': set(), 'search': {'query'},
                'download': {'url', 'sha256', 'name'}, 'extract': {'name'},
                'git': {'action', 'repository', 'branch', 'base', 'title', 'body'},
                'rust': {'operation'}}
    if action not in required or not isinstance(options, dict) or set(options) - ({'upstream'} if action == 'git' else set()) != required[action]:
        raise ValueError('Unsupported action or options')
    sources(value['files'])
    if sum(len(data.encode('latin1')) for data in value['files'].values()) > 262144:
        raise ValueError('Source snapshot exceeds 256 KiB')
    if 'baseline' in value:
        if action != 'git':
            raise ValueError('Only Git accepts a baseline')
        decode_snapshot(value['baseline'])
    if action not in ('index', 'git', 'rust') and value['files']:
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
        if options['action'] in ('sync', 'pr') and not options['title'].strip():
            raise ValueError('Enter a commit / PR title')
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

    def heartbeat(self):
        if time.monotonic() - self.last_heartbeat >= 2:
            atomic(self.jobs / 'ready.json', {'protocol': 1, 'backend': 'a314-pi', 'slots': 1,
                   'job': self.job, 'time': int(time.time()), 'git_transfer': 1, 'rust': 1})
            self.last_heartbeat = time.monotonic()

    def check(self):
        self.heartbeat()
        if self.stopping or (self.job and (self.jobs / (self.job + '.cancel')).exists()):
            raise Cancelled('Stopped on the Pi; child processes have exited')

    def command(self, args, cwd=None, environment=None, timeout=180, progress=False):
        self.check()
        env = dict(os.environ, GIT_TERMINAL_PROMPT='0', GH_PROMPT_DISABLED='1', GIT_PAGER='cat')
        if environment:
            env.update(environment)
        # Temporary output avoids pipe deadlocks and unbounded RAM use on Pi Zero.
        with tempfile.TemporaryFile() as output:
            proc = subprocess.Popen(args, cwd=cwd, env=env, stdin=subprocess.DEVNULL,
                                    stdout=output, stderr=output, start_new_session=True)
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
        text = data.decode('utf8', 'replace')
        if proc.returncode:
            raise RuntimeError(text[-16384:].strip() or 'Pi command failed')
        return text

    def workspace(self, identity):
        key = hashlib.sha256(identity.casefold().encode('utf8')).hexdigest()[:24]
        root = self.state / 'projects' / key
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
        repo = root / 'git'
        url = 'https://github.com/' + options['repository'] + '.git'
        hooks = self.state / 'no-hooks'
        hooks.mkdir(exist_ok=True)
        prefix = ['git', '-c', 'core.hooksPath=' + str(hooks), '-c', 'protocol.file.allow=never']
        def git(*args):
            return self.command(prefix + ['-C', str(repo)] + list(args))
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
        git('add', '-A', '--', *(set(files) | removed))
        if git('diff', '--cached', '--name-only').strip():
            git('commit', '-m', options['title'])
        for name in removed:
            baseline.pop(name, None)
        baseline.update({name: hashlib.sha256(data.encode('latin1')).hexdigest() for name, data in files.items()})
        atomic(baseline_path, baseline)
        result = git('status', '--short', '--branch')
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

    def index(self, root, files):
        if not files:
            raise ValueError('No source files supplied')
        # The complete snapshot is replaced in a transaction. Failed indexing
        # preserves the preceding searchable snapshot and its digest.
        with sqlite3.connect(str(root / 'index.db')) as db:
            db.execute('CREATE TABLE IF NOT EXISTS sources(path TEXT PRIMARY KEY, body TEXT, digest TEXT)')
            db.execute('DELETE FROM sources')
            for name, data in files.items():
                self.check()
                db.execute('INSERT INTO sources VALUES(?,?,?)', (name, data, hashlib.sha256(data.encode('latin1')).hexdigest()))
        return 'Indexed %d source files on the Pi. Search uses this snapshot.\n' % len(files)

    def search(self, root, query):
        if not (root / 'index.db').is_file():
            raise ValueError('Index this task on the Pi first')
        matches = []
        with sqlite3.connect(str(root / 'index.db')) as db:
            for path, body in db.execute('SELECT path,body FROM sources ORDER BY path'):
                self.check()
                for line, text in enumerate(body.splitlines(), 1):
                    if query.casefold() in text.casefold():
                        matches.append('%s:%d: %s' % (path, line, text[:256]))
                        if len(matches) == 100:
                            return '\n'.join(matches) + '\nStopped at 100 matches.\n'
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

    def execute(self, value):
        root = self.workspace(value['workspace'])
        action, options = value['action'], value['options']
        self.check()
        if action == 'status':
            return 'Pi/A314 worker ready. Python %s. Git: %s. GitHub CLI: %s.\n' % (
                os.sys.version.split()[0], 'available' if shutil.which('git') else 'missing',
                'available' if shutil.which('gh') else 'missing')
        if action == 'github-check':
            return self.github_check()
        if action == 'rust':
            return self.rust(root, options['operation'], value['files'])
        if action == 'git':
            return self.git(root, options, value['files'], value.get('baseline'))
        if action == 'index':
            return self.index(root, value['files'])
        if action == 'search':
            return self.search(root, options['query'])
        if action == 'download':
            return self.download(root, options)
        return self.extract(root, options['name'])

    def recover(self):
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
        return False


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
            ready = worker.jobs / 'ready.json'
            if ready.exists():
                ready.unlink()


if __name__ == '__main__':
    main()
