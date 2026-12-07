"""Private on-Pi UI fixture. Never touches the actual gateway access database."""
import argparse
import sys
from pathlib import Path
from mcp_access import AccessStore, RESOURCE
from mcp_admin import serve

parser = argparse.ArgumentParser()
parser.add_argument('--nonce', required=True)
args = parser.parse_args()
root = Path(__file__).resolve().parent
if not root.name.startswith('access-') or root.parent.name != 'Acceptance':
    raise SystemExit('Use a private Acceptance/access-* fixture drawer')
store = AccessStore(root/'state')
if not store.clients():
    store.register('fixture-editor', {'client_name': 'Example coding client'})
    store.register('fixture-review', {'client_name': 'Example review client'})
    for client in ('fixture-editor', 'fixture-review'):
        store.request(client, {'resource': RESOURCE, 'code_challenge': 'a'*43,
            'scopes': ['amiga:read', 'amiga:control']})
# Same raw TTY setup and owner protocol as production; the only variation is
# the isolated state and synthetic pending clients, never automatic approval.
import termios
import tty
saved = termios.tcgetattr(sys.stdin.fileno()) if sys.stdin.isatty() else None
try:
    if saved is not None:
        tty.setraw(sys.stdin.fileno())
    serve(store, args.nonce, sys.stdin, sys.stdout)
finally:
    if saved is not None:
        try:
            termios.tcsetattr(sys.stdin.fileno(), termios.TCSANOW, saved)
        except termios.error:
            pass
