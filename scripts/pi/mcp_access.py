"""Private Pi-side MCP client approvals and revocable OAuth credentials.

Only the trusted local operator/Amiga UI calls approve/revoke. Discovery and
registration create untrusted records; neither grants access. Tokens are stored
as SHA256 digests and checked against the current grant on every request.
"""
from contextlib import contextmanager
import hashlib
import hmac
import json
import os
from pathlib import Path
import secrets
import sqlite3
import stat
import time
from urllib.parse import urlsplit

SCOPES = frozenset({'amiga:read', 'amiga:control'})
RESOURCE = 'http://127.0.0.1:55110/mcp'


def digest(value):
    if not isinstance(value, str) or not 1 <= len(value) <= 4096:
        raise ValueError('Invalid credential')
    return hashlib.sha256(value.encode('ascii')).hexdigest()


def scopes(value):
    if not isinstance(value, list) or not value or any(x not in SCOPES for x in value):
        raise ValueError('Unsupported access scope')
    return sorted(set(value))


class AccessStore:
    def __init__(self, directory, *, clock=time.time, resource=RESOURCE):
        parsed = urlsplit(resource)
        if parsed.scheme != 'http' or parsed.hostname != '127.0.0.1' or parsed.path != '/mcp' or parsed.username or parsed.password or parsed.query or parsed.fragment or not parsed.port:
            raise ValueError('Use the loopback MCP resource behind the SSH transport')
        self.resource = resource
        self.root = Path(directory)
        self.clock = clock
        if self.root.is_symlink():
            raise ValueError('Access state must not be a symlink')
        self.root.mkdir(parents=True, exist_ok=True, mode=0o700)
        if not self.root.is_dir() or self.root.stat().st_uid != os.getuid() or self.root.stat().st_mode & 0o077:
            raise ValueError('Access state directory must be private')
        self.path = self.root/'access.sqlite3'
        if self.path.is_symlink():
            raise ValueError('Access database must not be a symlink')
        try:
            fd = os.open(self.path, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600)
        except FileExistsError:
            if not stat.S_ISREG(self.path.stat().st_mode) or self.path.stat().st_uid != os.getuid() or self.path.stat().st_mode & 0o077:
                raise ValueError('Access database must be private')
        else:
            os.close(fd)
        with self.connect() as db:
            db.executescript('''
                CREATE TABLE IF NOT EXISTS settings(key TEXT PRIMARY KEY, value TEXT NOT NULL);
                CREATE TABLE IF NOT EXISTS clients(id TEXT PRIMARY KEY, metadata TEXT NOT NULL,
                    enabled INTEGER NOT NULL DEFAULT 0, grant_scopes TEXT NOT NULL DEFAULT '[]', created INTEGER NOT NULL);
                CREATE TABLE IF NOT EXISTS requests(id TEXT PRIMARY KEY, client TEXT NOT NULL,
                    display_code TEXT NOT NULL, code_hash TEXT UNIQUE NOT NULL, params TEXT NOT NULL,
                    expires INTEGER NOT NULL, state TEXT NOT NULL DEFAULT 'pending', used INTEGER NOT NULL DEFAULT 0);
                CREATE TABLE IF NOT EXISTS tokens(hash TEXT PRIMARY KEY, client TEXT NOT NULL,
                    kind TEXT NOT NULL, scopes TEXT NOT NULL, resource TEXT NOT NULL, expires INTEGER NOT NULL);
            ''')
            db.execute('INSERT OR IGNORE INTO settings VALUES (?,?)', ('secret', secrets.token_hex(32)))
            db.execute('INSERT OR IGNORE INTO settings VALUES (?,?)', ('resource', self.resource))
            if db.execute("SELECT value FROM settings WHERE key='resource'").fetchone()[0] != self.resource:
                raise ValueError('Access state belongs to another MCP resource')

    @contextmanager
    def connect(self):
        db = sqlite3.connect(self.path, timeout=5, isolation_level=None)
        db.row_factory = sqlite3.Row
        try:
            db.execute('BEGIN IMMEDIATE')
            yield db
            db.commit()
        except BaseException:
            db.rollback()
            raise
        finally:
            db.close()

    def register(self, client_id, metadata):
        if not isinstance(client_id, str) or not 1 <= len(client_id) <= 256:
            raise ValueError('Invalid client identity')
        if not isinstance(metadata, dict) or metadata.get('client_id', client_id) != client_id:
            raise ValueError('Client metadata identity mismatch')
        name = metadata.get('client_name', 'Unnamed client')
        if not isinstance(name, str) or not 1 <= len(name) <= 80 or any(ord(c) < 32 or ord(c) == 127 for c in name):
            raise ValueError('Invalid client display name')
        encoded = json.dumps(metadata)
        if len(encoded) > 16384:
            raise ValueError('Client metadata too large')
        with self.connect() as db:
            if db.execute('SELECT count(*) FROM clients').fetchone()[0] >= 128:
                raise ValueError('Client registry full; remove unused clients')
            db.execute('INSERT INTO clients(id,metadata,created) VALUES (?,?,?)', (client_id, encoded, int(self.clock())))

    def client(self, client_id):
        with self.connect() as db:
            row = db.execute('SELECT metadata FROM clients WHERE id=?', (client_id,)).fetchone()
            return json.loads(row['metadata']) if row else None

    @staticmethod
    def code(db, ticket):
        key = bytes.fromhex(db.execute("SELECT value FROM settings WHERE key='secret'").fetchone()[0])
        return hmac.new(key, ticket.encode('ascii'), hashlib.sha256).hexdigest()

    def request(self, client_id, params):
        if not isinstance(params, dict) or len(json.dumps(params)) > 16384:
            raise ValueError('Invalid authorization parameters')
        allowed = scopes(params.get('scopes'))
        if params.get('resource') != self.resource:
            raise ValueError('Authorization belongs to another resource')
        challenge = params.get('code_challenge')
        if not isinstance(challenge, str) or len(challenge) != 43 or any(c not in 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_' for c in challenge):
            raise ValueError('S256 PKCE challenge required')
        now = int(self.clock())
        with self.connect() as db:
            if not db.execute('SELECT 1 FROM clients WHERE id=?', (client_id,)).fetchone():
                raise ValueError('Unknown client')
            db.execute('DELETE FROM requests WHERE expires<=?', (now,))
            if db.execute('SELECT count(*) FROM requests').fetchone()[0] >= 64:
                raise ValueError('Too many pending pairing requests')
            if db.execute("SELECT count(*) FROM requests WHERE client=? AND state='pending'", (client_id,)).fetchone()[0] >= 4:
                raise ValueError('Client already has pending requests')
            ticket = secrets.token_urlsafe(32)
            code = self.code(db, ticket)
            display = f'{secrets.randbelow(100000000):08d}'
            params = dict(params, scopes=allowed)
            db.execute('INSERT INTO requests(id,client,display_code,code_hash,params,expires) VALUES (?,?,?,?,?,?)',
                       (digest(ticket), client_id, display, digest(code), json.dumps(params), now+300))
            return ticket

    def pending(self):
        with self.connect() as db:
            rows = db.execute("SELECT r.id,r.client,r.display_code,r.params,r.expires,c.metadata FROM requests r JOIN clients c ON c.id=r.client WHERE r.state='pending' AND r.expires>? ORDER BY r.expires", (int(self.clock()),)).fetchall()
            return [{'id': r['id'], 'client_id': r['client'], 'name': json.loads(r['metadata']).get('client_name', 'Unnamed client'),
                     'code': r['display_code'], 'scopes': json.loads(r['params'])['scopes'], 'expires': r['expires']} for r in rows]

    def approve(self, request_id, grant, *, accepted, display_code=None):
        grant = scopes(grant) if accepted else []
        with self.connect() as db:
            row = db.execute("SELECT * FROM requests WHERE id=? AND state='pending' AND expires>?", (request_id, int(self.clock()))).fetchone()
            if not row:
                raise ValueError('Pairing request expired or already decided')
            if display_code is not None and (not isinstance(display_code, str) or not hmac.compare_digest(display_code, row['display_code'])):
                raise ValueError('Pairing code changed')
            params = json.loads(row['params'])
            if not set(grant).issubset(params['scopes']):
                raise ValueError('Cannot grant unrequested scopes')
            if accepted:
                # A new grant invalidates every prior token for this client.
                db.execute('DELETE FROM tokens WHERE client=?', (row['client'],))
                db.execute('UPDATE clients SET enabled=1,grant_scopes=? WHERE id=?', (json.dumps(grant), row['client']))
                params['scopes'] = grant
            db.execute('UPDATE requests SET state=?,params=? WHERE id=?', ('approved' if accepted else 'denied', json.dumps(params), request_id))

    def pairing(self, ticket):
        with self.connect() as db:
            row = db.execute('SELECT * FROM requests WHERE id=? AND expires>?', (digest(ticket), int(self.clock()))).fetchone()
            if not row or row['used']:
                return None
            result = {'state': row['state'], 'code': row['display_code'], 'client_id': row['client']}
            if row['state'] == 'approved':
                result.update(authorization_code=self.code(db, ticket), params=json.loads(row['params']))
            return result

    def authorization(self, code, client_id):
        with self.connect() as db:
            row = db.execute("SELECT r.* FROM requests r JOIN clients c ON c.id=r.client WHERE r.code_hash=? AND r.client=? AND r.state='approved' AND r.used=0 AND r.expires>? AND c.enabled=1", (digest(code), client_id, int(self.clock()))).fetchone()
            return dict(json.loads(row['params']), client_id=client_id, expires_at=row['expires'], code=code) if row else None

    def _issue(self, db, client_id, allowed):
        now = int(self.clock())
        access, refresh = secrets.token_urlsafe(32), secrets.token_urlsafe(48)
        db.execute('DELETE FROM tokens WHERE expires<=?', (now,))
        for token, kind, expires in ((access, 'access', now+3600), (refresh, 'refresh', now+2592000)):
            db.execute('INSERT INTO tokens VALUES (?,?,?,?,?,?)', (digest(token), client_id, kind, json.dumps(allowed), self.resource, expires))
        return {'access_token': access, 'refresh_token': refresh, 'token_type': 'Bearer', 'expires_in': 3600, 'scope': ' '.join(allowed)}

    def exchange(self, code, client_id):
        with self.connect() as db:
            row = db.execute("SELECT r.*,c.grant_scopes FROM requests r JOIN clients c ON c.id=r.client WHERE r.code_hash=? AND r.client=? AND r.state='approved' AND r.used=0 AND r.expires>? AND c.enabled=1", (digest(code), client_id, int(self.clock()))).fetchone()
            if not row:
                raise ValueError('Authorization code invalid or already used')
            allowed = json.loads(row['params'])['scopes']
            if not set(allowed).issubset(json.loads(row['grant_scopes'])):
                raise ValueError('Grant changed during authorization')
            db.execute('UPDATE requests SET used=1 WHERE id=?', (row['id'],))
            return self._issue(db, client_id, allowed)

    def token(self, token, kind='access'):
        with self.connect() as db:
            row = db.execute('SELECT t.*,c.grant_scopes FROM tokens t JOIN clients c ON c.id=t.client WHERE t.hash=? AND t.kind=? AND t.expires>? AND c.enabled=1', (digest(token), kind, int(self.clock()))).fetchone()
            if not row or not set(json.loads(row['scopes'])).issubset(json.loads(row['grant_scopes'])):
                return None
            return {'client_id': row['client'], 'scopes': json.loads(row['scopes']), 'expires_at': row['expires'], 'resource': row['resource'], 'token': token}

    def rotate(self, refresh, client_id, requested):
        requested = scopes(requested)
        with self.connect() as db:
            row = db.execute("SELECT t.*,c.grant_scopes FROM tokens t JOIN clients c ON c.id=t.client WHERE t.hash=? AND t.client=? AND t.kind='refresh' AND t.expires>? AND c.enabled=1", (digest(refresh), client_id, int(self.clock()))).fetchone()
            if not row or not set(requested).issubset(json.loads(row['scopes'])) or not set(requested).issubset(json.loads(row['grant_scopes'])):
                raise ValueError('Refresh token invalid or scope escalation')
            db.execute('DELETE FROM tokens WHERE hash=?', (digest(refresh),))
            return self._issue(db, client_id, requested)

    def revoke(self, client_id):
        with self.connect() as db:
            db.execute('UPDATE clients SET enabled=0 WHERE id=?', (client_id,))
            db.execute('DELETE FROM tokens WHERE client=?', (client_id,))
            db.execute("UPDATE requests SET state='denied' WHERE client=?", (client_id,))

    def clients(self):
        with self.connect() as db:
            return [{'id': r['id'], 'name': json.loads(r['metadata']).get('client_name', 'Unnamed client'),
                     'enabled': bool(r['enabled']), 'scopes': json.loads(r['grant_scopes'])}
                    for r in db.execute('SELECT * FROM clients ORDER BY created')]

    def forget(self, client_id):
        """Remove registration as well as grants, so unused slots can be reused."""
        if not isinstance(client_id, str) or not 1 <= len(client_id) <= 256:
            raise ValueError('Invalid client identity')
        with self.connect() as db:
            db.execute('DELETE FROM tokens WHERE client=?', (client_id,))
            db.execute('DELETE FROM requests WHERE client=?', (client_id,))
            db.execute('DELETE FROM clients WHERE id=?', (client_id,))
