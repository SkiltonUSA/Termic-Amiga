# Paired access to the Pi gateway

Termic adds authenticated clients to the existing multi-client Amiga-MCP
gateway on port 55110. It keeps the same hardware queue, reservation ownership
and paused restart behavior. It does not start another Amiga connection.
The native MUI controls have passed isolated acceptance on the real Amiga;
they are installed for the next Termic launch. Save work and reopen Termic to
load them; installation preserved the existing running window.
The development Pi gateway and persistent Mac adapter have been upgraded and
verified with three simultaneous sessions and six real Amiga reads. Requests
with missing or invalid tokens at the Pi boundary were rejected. The upgrade
receipt confirms paired operation and retains the previous service backup.

## Pair and manage clients

Open **Settings > Agent access / MCP > Paired clients**, then Refresh/connect.
This uses the owner's A314 connection to list pending requests and saved clients
on the Pi. The Pi must have the supplied `mcp_admin.py` helper installed under
`~/.local/lib/termic-relay/`.

Start pairing from an MCP client that supports OAuth with PKCE. Compare its
eight-digit code with the code in Termic before approving. Client names are
supplied by the requester and are not verified identities. Choose Read only
or Read and control from the permissions the client requested. Decline refuses
the pending request. Revoke invalidates a client's credentials; Forget also
removes its registration. These actions take effect immediately, independently
of the window's Save, Use and Cancel buttons.

Read only permits the gateway's explicit inspection-tool allowlist. It does
not permit arbitrary commands, file writes or gateway control. Read and control
permits those operations, still subject to the gateway's reservation rules.
Revocation rejects subsequent calls, including calls on an existing session.
A hardware command already submitted may finish. The old token may terminate
only its own existing transport session after revocation; it cannot run tools.

The **Native tools** tab is separate: Save and Use control TermicMCP's local
dispatcher. Turning that setting off does not revoke a computer's Amiga-MCP
machine access. The pairing tab reports legacy or unavailable enforcement
explicitly; a saved approval alone does not prove authentication is enabled.

The Bonjour/DNS-SD publisher is installed on the Pi and the discovery/pairing
wizard is installed in the Mac proxy. Windows shares the implementation but
has not yet received physical installation acceptance.
The Pi advertises `_termic-amiga._tcp.local.` with a stable random gateway ID,
SSH port 22 and its Tailscale route. It does not publish tokens or expose the
loopback MCP/backend ports. Desktop `peer_call` and automatic edits to
Claude/Codex configuration are not implemented.

## Computer adapter

The Mac/Windows adapter forwards explicit client Bearer credentials. It can
also use one private computer grant for local clients without their own token.
Those local clients share that computer's permissions and revocation identity.
The listener remains loopback-only and rejects browser Origin requests.

For source installations, run the pairing utility with the adapter's Python:

```text
python scripts/proxy/pair_pi.py --name "My computer" --output /private/path/computer-access.json
```

Approve the comparison code on the Amiga, then restart the adapter. Its default
credential path is `computer-access.json` beside `ssh.conf`; alternatively pass
`--credential-file` to `pi_adapter.py`. Existing credential files are never
silently overwritten. Revoke an old grant and explicitly move its file before
pairing again. The same flow is available in the proxy's **Find and pair an Amiga** wizard.

On macOS the installed adapter keeps this file under
`~/Library/Application Support/Termic-Amiga/PiRelay/`, outside the repository,
Amiga shared drive and release packages. POSIX files must be owned by the login
user with no group/other access. Use a private user location on Windows too.

Access tokens expire after one hour and refresh tokens after 30 days. The
adapter refreshes before submitting a request; it never replays an Amiga call
after a failed authorization or transport. A refresh is marked uncertain on
disk before submission. If its outcome cannot be confirmed, inspect/re-pair
instead of automatically retrying a possibly consumed refresh token.

## Find and pair from the proxy

Click **Find and pair an Amiga**, then **Find gateways**. The list combines
nearby Bonjour advertisements with the saved SSH connection, so an approved
Pi remains reachable over Tailscale when the laptop is away from the LAN.
LAN discovery itself requires local multicast connectivity. A missing result
does not prove the Amiga is offline; retry or use the saved connection.

Select the Amiga, enter a computer name and request Read only or Read and
control. Read only permits inspection; coding tools need Read and control
approved on the Amiga. The proxy compares the advertised gateway ID and route
with identity fetched over the already verified SSH connection before sending
any pairing request. A first-time computer still needs the restricted SSH key
and verified host key described in [Pi relay setup](pi-relay.md). Discovery
never installs keys or treats an advertised name as proof of identity.

Compare the eight-digit code in the proxy with **Agent access / MCP > Paired
clients** on the Amiga, then approve or decline. The owner can grant fewer
permissions than requested. Cancel or close stops local pairing; a pending
request can be declined on the Amiga or expires after five minutes. Existing
computer grants are preserved, including when another pairing attempt races
with the first. Revoke an old grant and explicitly move its local file before
replacing it. Updated adapters load a newly created grant on their next call.

The Pi publisher is a separate user service, `termic-amiga-discovery.service`.
It uses the existing Avahi daemon through D-Bus and leaves the hardware gateway
running. Its identity is in `~/.local/state/termic-relay/discovery.json`.
`install_gateway_discovery.py` installs verified helper files and a pinned
pure-Python dbus-next wheel into the relay program directory. The wheel's
embedded upstream licence remains with it. The publisher withdraws on stop and
restarts after publication failure; it never enables a paused hardware gateway.

## Installation and recovery

`paired_gateway.py` wraps the pinned upstream gateway using the MCP SDK's
OAuth/PKCE routes. `relay_service.py --paired` selects it. The Pi access database
lives under `~/.local/state/termic-relay/access/` with private permissions.
The administrator helper uses local A314 stdin/stdout; there is no HTTP approval
endpoint. Do not expose either loopback gateway or backend directly to the LAN.
New relay bundles must include `mcp_access.py`, `mcp_admin.py`,
`mcp_authorization.py`, `paired_gateway.py` and `upgrade_access.py` under
`program/` in their checksum manifest. The installer refuses incomplete bundles
before modifying the installation and generates a paired service unit.

For an existing trusted computer, `upgrade_access.py` prepares verified files,
backs up the service unit and creates a private computer grant through SSH
staging. Preparation leaves the live unit unchanged. Its activation watcher
restarts the one existing service and restores the prior unit after ten minutes
unless the host confirms authenticated access. Retain the migration receipt
and inspect it before retrying a partial upgrade. Do not repeat preparation or
start a second gateway to work around a connection failure.

A Pi Zero can take tens of seconds to import the MCP authentication SDK, in
addition to backend startup; the observed full service restart took about three
minutes. After restart, inspect gateway status and confirm
hardware is idle before enabling it. Preserve reservations whose outcome is
uncertain. See [bridge recovery](ai-proxy.md#bridge-connection).

## Validation and limits

Automated tests exercise PKCE, one-use codes, approval/decline, scope checks,
token refresh/revocation, session ownership, redacted health, private files and
timed rollback. A real HTTP MCP test uses the upstream gateway with simulated
hardware to verify three concurrent authenticated sessions and a single
hardware operation at a time. Physical MUI acceptance covers list discovery,
read-only approval, decline, revoke, forget, reconnect and clean shutdown.
Physical Windows installation and full machine reboot acceptance remain open.
