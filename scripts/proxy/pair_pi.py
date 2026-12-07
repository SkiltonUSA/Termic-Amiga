#!/usr/bin/env python3
"""Pair this computer's local adapter using the Pi gateway's OAuth/PKCE flow.

Approve the matching code in Termic > Agent access > Paired clients. Existing
explicit client Bearer tokens remain independent of this computer grant.
"""
import argparse
import asyncio
import base64
import hashlib
import json
from pathlib import Path
import re
import secrets
import time
from urllib.parse import parse_qs, urlsplit

import httpx
from pi_credentials import RESOURCE, private_write, token_record


async def pair(endpoint, destination, name, *, notify=print, transport=None, timeout=300, scopes="amiga:read amiga:control", on_code=None):
    if scopes not in ('amiga:read', 'amiga:read amiga:control'):
        raise ValueError('Choose Read only or Read and control')
    if not isinstance(name, str) or not 1 <= len(name) <= 80 or any(ord(c)<32 for c in name):
        raise ValueError('Use a short printable computer name')
    base = RESOURCE.removesuffix('/mcp')
    if endpoint != base:
        raise ValueError('Pair through the local adapter at http://127.0.0.1:55110')
    if destination.exists():
        raise ValueError('A computer grant already exists; revoke and explicitly move it before pairing again')
    verifier = secrets.token_urlsafe(48)
    challenge = base64.urlsafe_b64encode(hashlib.sha256(verifier.encode()).digest()).rstrip(b'=').decode()
    state = secrets.token_urlsafe(32)
    redirect = 'http://127.0.0.1:55600/termic-pair'
    async with httpx.AsyncClient(transport=transport, timeout=15, follow_redirects=False) as client:
        response = await client.post(base+'/register', json={'client_name': name,
            'redirect_uris': [redirect], 'token_endpoint_auth_method': 'none',
            'grant_types': ['authorization_code', 'refresh_token'], 'response_types': ['code'],
            'scope': scopes})
        if response.status_code != 201:
            raise ValueError('Paired gateway registration is unavailable')
        identity = response.json()['client_id']
        response = await client.get(base+'/authorize', params={'response_type': 'code', 'client_id': identity,
            'redirect_uri': redirect, 'code_challenge': challenge, 'code_challenge_method': 'S256',
            'resource': RESOURCE, 'scope': scopes, 'state': state})
        location = response.headers.get('location', '')
        target = urlsplit(location)
        if response.status_code != 302 or target.scheme != 'http' or target.netloc != '127.0.0.1:55110' or target.path != '/pair':
            raise ValueError('Gateway did not return its local pairing page')
        deadline = time.monotonic()+timeout
        shown = False
        while time.monotonic()<deadline:
            response = await client.get(location)
            if response.status_code == 302:
                returned = urlsplit(response.headers.get('location', ''))
                query = parse_qs(returned.query)
                if returned.scheme != 'http' or returned.netloc != '127.0.0.1:55600' or returned.path != '/termic-pair' or query.get('state') != [state] or len(query.get('code', [])) != 1:
                    raise ValueError('Pairing callback did not match this computer')
                response = await client.post(base+'/token', data={'grant_type': 'authorization_code',
                    'client_id': identity, 'code': query['code'][0], 'code_verifier': verifier,
                    'redirect_uri': redirect, 'resource': RESOURCE})
                if response.status_code != 200:
                    raise ValueError('Pairing token exchange failed; start a new pairing request')
                private_write(destination, token_record(identity, response.json()), exclusive=True)
                notify('Computer paired. Access is controlled by the permissions approved on the Amiga.')
                return {'scope': response.json().get('scope', '')}
            if response.status_code != 200:
                raise ValueError('Pairing declined, revoked or expired')
            if not shown:
                code = re.search(r'<strong>([0-9]{8})</strong>', response.text)
                if not code:
                    raise ValueError('Pairing page did not contain a comparison code')
                if on_code: on_code(code[1])
                notify('In Termic > Agent access > Paired clients, select '+name+' and compare code '+code[1]+'.')
                shown = True
            await asyncio.sleep(2)
    raise TimeoutError('Pairing timed out without approval; no credential was saved')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--name', default='Termic computer adapter')
    args = parser.parse_args()
    asyncio.run(pair(RESOURCE.removesuffix('/mcp'), args.output, args.name))
