#!/usr/bin/env python3
"""Local owner controls over an A314 terminal; never an HTTP admin endpoint.

Run as the Pi login user. Only redacted client/approval records cross to Amiga;
access tokens, registration metadata and authorization codes stay on the Pi.
"""
import argparse
import json
from pathlib import Path
import re
import sys
import termios
import tty
import urllib.request

from mcp_access import AccessStore

MAX_LINE = 4096


def enforcement():
    try:
        with urllib.request.urlopen('http://127.0.0.1:55110/health', timeout=2) as response:
            health = json.load(response)
        return 'required' if health.get('authentication') == 'oauth-pkce' else 'legacy'
    except (OSError, ValueError):
        return 'unavailable'


def snapshot(store):
    return {'resource': store.resource, 'pending': store.pending(), 'clients': store.clients()}


def dispatch(store, request):
    if not isinstance(request, dict) or type(request.get('id')) is not int or not 1 <= request['id'] <= 2147483647:
        raise ValueError('Invalid request ID')
    action = request.get('action')
    fields = {'list': set(), 'approve': {'request', 'code', 'scopes'},
              'deny': {'request'}, 'revoke': {'client'}, 'forget': {'client'}}
    if action not in fields or set(request) != fields[action] | {'id', 'action'}:
        raise ValueError('Unsupported owner operation')
    if action == 'approve':
        # Recheck the displayed code in the same transaction as the decision.
        store.approve(request['request'], request['scopes'], accepted=True, display_code=request['code'])
    elif action == 'deny':
        store.approve(request['request'], [], accepted=False)
    elif action == 'revoke':
        store.revoke(request['client'])
    elif action == 'forget':
        store.forget(request['client'])
    return snapshot(store)


def serve(store, nonce, source, output, probe=None):
    if not re.fullmatch(r'[0-9a-f]{24}', nonce):
        raise ValueError('Invalid session nonce')
    def emit(value):
        if 'data' in value:
            value['data']['enforcement'] = probe() if probe else 'unavailable'
        output.write('@TERM_ACCESS '+nonce+' '+json.dumps(value, ensure_ascii=True, separators=(',', ':'))+'\n')
        output.flush()
    emit({'id': 0, 'ok': True, 'data': snapshot(store)})
    while True:
        line = source.readline(MAX_LINE+1)
        if not line:
            return
        if len(line) > MAX_LINE:
            emit({'id': 0, 'ok': False, 'error': 'Owner request exceeded limit; reconnect'})
            return
        identifier = 0
        try:
            request = json.loads(line)
            if isinstance(request, dict) and type(request.get('id')) is int:
                identifier = request['id']
            data = dispatch(store, request)
        except (ValueError, TypeError, KeyError):
            emit({'id': identifier, 'ok': False, 'error': 'Request invalid, expired or changed; refresh before trying again'})
        else:
            emit({'id': identifier, 'ok': True, 'data': data})


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--state', type=Path, default=Path.home()/'.local/state/termic-relay/access')
    parser.add_argument('--nonce', required=True)
    args = parser.parse_args()
    store = AccessStore(args.state)
    saved = None
    try:
        if sys.stdin.isatty():
            saved = termios.tcgetattr(sys.stdin.fileno())
            tty.setraw(sys.stdin.fileno())
        serve(store, args.nonce, sys.stdin, sys.stdout, enforcement)
    finally:
        if saved is not None:
            try:
                termios.tcsetattr(sys.stdin.fileno(), termios.TCSANOW, saved)
            except termios.error:
                pass


if __name__ == '__main__':
    main()
