# Pi/A314 relay operation

The Pi runs one DevBench hardware backend and one multi-client Amiga-MCP
gateway. Mac and Windows clients use a local adapter on
`http://127.0.0.1:55110/mcp`. The adapter reaches the Pi gateway through an
authenticated OpenSSH tunnel over Tailscale. The Pi reaches AmigaBridge over
the A314 Ethernet interface. Coding models and their credentials stay on the
Mac or Windows host; Tiny remains the offline Amiga option.

There is one hardware queue, on the Pi. The host adapter preserves MCP session
IDs, request IDs and reservation tokens. It does not open an Amiga TCP
connection, maintain a second hardware queue or retry submitted commands.

The upgraded Pi gateway requires [paired OAuth/PKCE access](mcp-pairing.md).
The installed Mac adapter supplies its private computer grant for local clients;
explicit client tokens retain their own permissions. Native MUI pairing controls
are physically tested candidates pending installation. Legacy relay bundles
require the documented upgrade before they enforce this authentication.

## Installed layout

New source installations require the pairing modules in the checksum manifest
and generate a `--paired` service unit. Registration and authorization endpoints
are available before a computer has a grant; approve its code through the local
Pi/A314 owner channel. Installation does not start or enable hardware access.
Existing installations are preserved and use the separate migration procedure.

On the Pi, under the normal user's home:

| Location | Purpose |
| --- | --- |
| `.local/lib/termic-relay/` | Backend/gateway sources, supervisor, staging helper and upstream licences |
| `.local/share/termic-relay/venv/` | Verified Python dependencies |
| `.local/state/termic-relay/` | Reservation, installation manifest, service log and private staging |
| `.config/systemd/user/termic-amiga-relay.service` | Supervises the backend/gateway pair |

The backend binds only to loopback port 55010, its debugger to loopback 55012,
and the gateway to loopback 55110. No new MCP listener is exposed on the LAN
or tailnet. Do not expose A314's internal control service as an MCP endpoint.

The Mac adapter is installed under
`~/Library/Application Support/Termic-Amiga/PiRelay/`, with a LaunchAgent named
`com.skiltonusa.termic.pi-relay`. Windows setup can use a private directory under
`%LOCALAPPDATA%\Termic-Amiga\PiRelay` and a per-user logon task. Credentials,
logs and staging never belong in a release archive or repository.

## Installation and cutover

1. Complete [A314 preflight](a314.md), including native ARM dependency imports.
   Verify the Pi SSH host key independently before trusting it. Do not replace
   TF4060 ROM drivers with drivers for a different A314 hardware variant.
2. Prepare a private bundle containing `program/`, `wheels/`, a fully pinned
   `requirements.txt` with SHA-256 hashes, `install_relay.py` and `manifest.json`.
   `program/` contains `backend/amiga_devbench/`, `gateway/src/amiga_mcp/`,
   `relay_backend.py`, `relay_service.py`, `relay_stage.py`, and both upstream
   licences. The manifest records `machine`, upstream revisions and a `files`
   mapping from relative filenames to SHA-256 hashes. Use the tested gateway
   revision and reply-classification patch described in [a314.md](a314.md).
   Wheel compatibility must be verified on the actual Pi CPU, not inferred
   from an ARM filename. This internal bundle is not a published release.
3. Run the installer as the normal Pi user, with an existing Python environment
   containing pip as the bootstrap interpreter:

   ```sh
   python3 install_relay.py --bundle /private/verified-bundle \
     --bootstrap-python /private/bootstrap-venv/bin/python \
     --amiga 192.168.2.2 --receipt /private/install-receipt.json
   ```

   It verifies every manifest entry, installs offline with required hashes and
   creates the user unit. It does **not** start or enable it. Existing program,
   virtual environment or unit paths are preserved; upgrades require an
   explicit stop/backup/update procedure. User lingering is needed for operation
   while logged out; enabling lingering may require local administrator access.
4. Prepare each host with `scripts/proxy/setup_pi_adapter.py`. Supply its private
   state directory, Pi Tailscale address/login, host Tailscale address, verified
   `known_hosts`, Pi home directory, and absolute adapter command after `--`.
   Source installations use Python 3.11+ and `pi_adapter.py`, with `httpx`,
   `starlette` and `uvicorn` installed. Bundled proxy builds support
   `"Termic AI Proxy" --pi-adapter`. Keep source/runtime outside temporary workspaces.
   The tool generates a dedicated key, SSH configuration and startup definition;
   it does not connect to the Pi or activate startup.
5. Append the generated `authorized-key.txt` line to the Pi user's
   `~/.ssh/authorized_keys` through the existing trusted setup connection.
   It restricts the source to that host's Tailscale address, forces the staging
   helper and confines TCP forwarding/listening to Pi loopback port 55110.
   It disables interactive shells, PTYs, agent/X11 forwarding and user RC files.
   The host adapter uses local forwarding only. Remove temporary setup keys
   after verification. Each host needs its own key and staging directory.
6. Finish active Amiga work, reserve the old gateway, retain its recovery token,
   and stop the old gateway **then its backend** before starting the Pi unit.
   Do not run both hardware backends together. Start the Pi user service and
   load the host startup definition. A restarted gateway is deliberately paused;
   inspect the target and resume any reservation before enabling it.
7. Run `scripts/amiga/accept_pi_relay.py --output /private/evidence` on the host.
   It checks two clients, reservation isolation, CLI output and a binary
   round trip between a **host-local** file and Amiga RAM. It records its owned
   RAM filename before writing, removes it after success and releases ownership.
   On failure inspect the recorded file and reservation before a new run.
8. Test an idle service restart and reservation recovery before enabling the
   Pi unit with `systemctl --user enable termic-amiga-relay.service`.

On macOS, copy the generated plist into `~/Library/LaunchAgents/`, then load
it with `launchctl bootstrap gui/$(id -u) /absolute/path/to/the.plist` after the
old port owner has stopped. On Windows, register the generated `startup.xml`
with `schtasks /Create /TN "Termic Amiga Pi Relay" /XML <path>` and start it with
`schtasks /Run /TN "Termic Amiga Pi Relay"`. The task uses the signed-in user's
interactive token and stores no account password. Windows startup definitions
have unit coverage; physical Windows 11 execution remains to be validated.

## Amiga startup

`scripts/pi/TermicA314` is an optional Roadshow interface configuration for the
TF4060 ROM device. Its example addresses must be checked for conflicts first.
For manual startup in the development build, use
[Tools → A314 Network](a314.md#start-and-stop-a314-ethernet) and place the
profile in `Program/Config/TermicA314`. For automatic startup only, first
test driver availability during boot. Inspect `S:Network-Startup` before
placing the file in `DEVS:NetInterfaces/TermicA314`. A standard
Roadshow startup already loads interface files from that directory. If it does,
no new `S:User-Startup` commands are needed. The configuration supplies no
default gateway or DNS changes. Remove this one configuration file to undo
future automatic interface startup. Do not take the live interface down while
the relay owns the hardware connection.

## File transfers and interrupted work

`amiga_push_file` and `amiga_pull_file` translate absolute host paths into
random files inside a private, per-host Pi staging directory. Transfers are
bounded to 128 MiB each, with two staging operations per host at a time and a
128-file staging limit. Stale files count toward the limit; they are not silently
deleted. Other tools that accept backend filesystem paths still refer to the
Pi filesystem; this adapter does not translate arbitrary tool arguments.

Host/Pi transfers verify SHA-256; Pi/Amiga transfers must report verified CRC32.
A download replaces its host destination atomically only after verification.
A broken transfer preserves the existing local file. Uncertain results retain
staging for inspection. A cleanup failure after a successful write is logged
without turning the completed write into a reason to replay it.

If the laptop moves networks, the SSH tunnel reconnects automatically. Existing
MCP requests are not resubmitted. An error may mean the operation finished but
its reply was lost. Inspect gateway status, the retained reservation and the
actual source/destination files. Match the transfer ID from the error to
`~/.local/state/termic-relay/staging/<host-address>/<id>.bin` on the Pi. If the
reply itself was lost, inspect the private staging directory and the caller's
recorded test filename; do not guess which file to delete. Retained files may
contain project data and must stay private.

## Restart, logs and rollback

The Pi supervisor stops the gateway before the backend. If either child exits,
the pair restarts together. Reservations survive restarts, and forwarding
starts paused every time. The supervisor gives slow Pi Zero backend startup
up to four minutes; first startup can take substantially longer than warm
operation. It never auto-enables hardware or replays commands.

Use `systemctl --user status termic-amiga-relay.service` and the private
`.local/state/termic-relay/service.log`. The host adapter writes `adapter.log`
beside its SSH configuration when installed with the setup tool. Its `/health`
reply reports `relay_ready`, `file_staging` and the central gateway state.

For rollback, finish or inspect any uncertain work, retain the Pi reservation,
stop/unload the host adapter and stop the Pi service. Verify the Pi backend is
gone before restoring the original Mac backend. Wait for that backend to be
ready before starting its gateway, resume the saved old-gateway token and
enable only after confirming the target is idle. A retained old-gateway lease
is a rollback safeguard, not ownership of the new Pi gateway.

Full Pi/Amiga power-cycle validation is distinct from a service restart.
Do not claim reboot recovery until it has been exercised on the target.

References: [OpenSSH authorized-key restrictions](https://man.openbsd.org/sshd.8#AUTHORIZED_KEYS_FILE_FORMAT),
[Windows logon task example](https://learn.microsoft.com/en-us/windows/win32/taskschd/logon-trigger-example--xml-).

## Restricting the existing A314 control listener

The installed TF4060 daemon listens on all IPv4 interfaces at TCP 7110. Its
local service clients need this port, but remote MCP clients use the authenticated
relay instead. `scripts/pi/a314_guard.py` provides a separate nftables rule
that rejects TCP 7110 arriving on any interface except `lo`. It leaves other
ports, existing firewall tables, routing, SSH and Tailscale unchanged. It does
not replace or restart the TF4060 daemon or drivers.

The helper is staged, checksum-verified and unit-tested. It also passed an
actual Pi kernel test in disposable user/network namespaces: the test peer
could connect before applying the rule, was refused on port 7110 afterward,
and retained access to another port. Loopback and repeat application passed.
Run `python3 scripts/pi/accept_a314_guard.py` on Linux to repeat this isolated
check without sudo; it does not modify the host firewall. Installation and
live firewall acceptance still require local Pi administrator authentication:

```sh
# In the Pi Terminal on the Amiga; enter the password locally.
sudo python3 ~/a314shared/Termic/Setup/a314_guard.py install
```

Installation checks the rules with nft before creating files. It copies the
helper into `/usr/local/lib/termic-relay/`, creates/enables
`termic-a314-guard.service`, and applies only the named `inet termic_a314_guard`
table. An unrelated table with that name or an existing installation is
preserved for inspection. The service is ordered before `a314d.service` at
startup; it does not restart that daemon when installed on a running machine.
Rules remain in place when the guard service stops, including during shutdown.

After applying, verify all of the following before reporting hardening complete:

- TCP 7110 is refused from another machine over Tailscale and the LAN.
- Pi loopback TCP 7110 remains reachable and the existing A314 daemon PID has
  not changed.
- The gateway, PI0 shared files and an Amiga CLI/file-transfer check still work.
- The guard unit is enabled and active. Check it again after the planned full
  reboot; an ordering rule alone is not proof of successful boot protection.

To inspect or deliberately undo this one change locally:

```sh
sudo python3 /usr/local/lib/termic-relay/a314_guard.py status
sudo python3 /usr/local/lib/termic-relay/a314_guard.py uninstall
```

Uninstall removes only this service/helper and its marked table; it preserves
other firewall configuration and does not restart A314. Review the
[nftables batch/check semantics](https://www.netfilter.org/projects/nftables/manpage.html)
when changing these rules. A full firewall reset is never part of this setup.

## Host build validation

`scripts/proxy/check.py` includes the host adapter and startup-definition tests.
Windows uses a portable fake Pi peer for binary-pipe tests; actual Pi ownership
and symlink checks remain POSIX tests. Neither substitutes for a real Windows
OpenSSH connection to the Pi.

`scripts/proxy/accept_pi_adapter.py --source` starts the real local HTTP adapter
with an intentionally absent SSH executable, checks its offline response and
Host/Origin restrictions, then stops it. Pass a built proxy executable instead
of `--source` to exercise the frozen `--pi-adapter` entry point and bundled
dependencies. Both variants are now included in the macOS/Windows build
workflow. They require no hardware, cloud model or user credentials.

For a real bundled-hardware check, run the bundled adapter on two unused local
ports and use `accept_pi_relay.py --server http://127.0.0.1:<adapter-port>/mcp
--output /private/evidence`. All adapters still share the one Pi hardware
queue. Keep generated evidence outside release directories. No Windows pass
should be claimed until that platform has actually run the relevant checks.

The local Python 3.14 Mac build passed packaged thread-pool/Qt/stdio-MCP startup,
offline adapter checks and the real Pi/A314 two-client, CLI and binary-transfer
acceptance. Windows source and bundle checks are wired into CI, but have not
been run on Windows in this verification session. Full Pi/Amiga reboot tests
also remain pending; the working live relay was left enabled and unreserved.

## Optional Bonjour publisher

The user service `termic-amiga-discovery.service` advertises the Pi gateway
without opening another MCP listener. It uses the existing Avahi system
service through D-Bus. The restricted SSH helper's `gateway_info` operation
returns only the public discovery identity from the fixed owner state path.
The proxy verifies that identity over SSH before pairing.

Prepare a directory containing `gateway_advertise.py`, `relay_stage.py` and
`install_gateway_discovery.py` from `scripts/pi/`, plus the unmodified
`dbus_next-0.2.3-py3-none-any.whl`. The installer verifies the wheel's SHA-256:
`58948f9aff9db08316734c0be2a120f6dc502124d9642f55e90ac82ffb16a18b`.
Keep its embedded upstream licence with the wheel. On the Pi, as its normal
login user, run:

```text
python3 install_gateway_discovery.py --source /path/to/discovery-kit --tail PI_TAILSCALE_IP --receipt /path/to/receipt.json
```

Avahi must already be active. No sudo is used. The installer backs up changed
helpers and the user unit, preserves the gateway identity, and starts only the
publisher. `systemctl --user stop termic-amiga-discovery` withdraws it; disable
the unit too to keep it stopped after login. The existing MCP queue, grants
and gateway enable state are unchanged. A314 launches explicitly use the
normal user's `/run/user/UID` service bus. See [pairing](mcp-pairing.md).
