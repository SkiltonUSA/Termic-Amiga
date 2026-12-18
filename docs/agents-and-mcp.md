# Agents, CLI, scripts and MCP on Amiga

Settings now opens two native MUI windows: **Agents / CLI / Scripts** and
**Agent access / MCP**. Their controls adapt the desktop registry to the
user-selected direct API and Amiga-native execution model.

## Agent profiles

The launcher on the Agent page selects a saved profile. Profiles are independent
of projects; the selected profile ID and YOLO choice are saved in the task when
it starts. The supplied profiles are Tiny 2.1, OpenAI API and Amiga CLI. Desktop Claude,
Codex and other CLI executables are not bundled or marked as installed.

- Add API, Add Codex, Add Claude, Add Cursor, Add CLI, Add ARexx and
  Add MicroPython create editable profiles, up to 32.
- Duplicate makes a separate profile. API duplicates need their own credential;
  they do not silently inherit another account's key.
- Built-ins can be edited and reset but not removed. Reset preserves credentials
  and custom profiles. Removing a custom profile does not delete its credential
  file; profile IDs are not reused. Tasks naming a removed profile must choose
  another before running.
- All / API and CLI agents / CLI and Scripts filters the list. Show in launcher controls
  new selections; a task's existing hidden selection is retained.
- Save persists settings to Config and ENV. Use updates ENV until reboot. Cancel
  closes without applying draft changes. Launches use applied settings.

An API profile chooses a model, key, source access, step limit (1–32), output
limit (256–16384 tokens), session resumption and token reporting. The built-in
OpenAI profile retains the existing main Settings key. An empty model uses the
main Settings model. An empty key field retains that profile's existing key.
Only OpenAI's Responses API is implemented for direct API profiles; other providers need their own
transport and request/response adapters.

Read-only agent profiles expose reads, listing and live hardware inspection.
They reject writes, builds and execution even if requested. Editable profiles
support C/H and ARexx files, native builds and the run_arexx/run_program tools.
See [Agent execution](agent-execution.md) for limits and result fields.
API sessions are separated by profile, task and conversation. New conversation
resets the selected profile's session in the active chat. Long profile IDs use short, stable session
filenames so temporary saves fit classic 30-character filesystems. Existing
short-ID sessions keep their filenames; a long-ID profile starts a fresh
conversation after this upgrade. Usage displays actual input/output tokens
supplied by the API for each response, not a subscription quota or context-capacity estimate.

The **Codex on Mac** profile uses the [Mac relay](codex-relay.md) and ChatGPT
sign-in. Its key, CLI arguments, token limit and usage controls are disabled;
model, file access, tool-call limit and session resumption apply.

### Conversations, accounts and local chat

[Development setup](development-phases.md) covers the four chats, independent
child tasks and saving a winner without overwriting sources. The optional
**Proxy account** field selects a host alias. Its separate request mailbox
requires a matching proxy. Native tools have no access to host login files.
Ollama and LM Studio profiles provide text advice. Context size and quota
percentages only appear when reported by a provider.

### Reasoning effort

General places an **Effort** dropdown below Model for Codex and Claude proxy
profiles. Default preserves the provider default. Codex offers Low, Medium,
High, Extra high, Maximum and Ultra high, sent as `low`, `medium`, `high`,
`xhigh`, `max` and `ultra`. The proxy checks the selected model's advertised
capabilities before starting its turn and explains unsupported selections.
Claude offers the same list through Maximum; its CLI has no Ultra effort.
Claude model or account limits can cap the request, so the activity log labels
it as requested effort. See [Claude model configuration](https://code.claude.com/docs/en/model-config).

Effort is saved independently per profile. Save persists it, Use applies it
until reboot and Cancel discards the draft. Changes apply to the next run,
including a resumed conversation, rather than changing an active turn.
Selecting Default clears a previous override on resume. Existing registries
without this setting load as Default. Higher effort can increase latency and
usage; it does not grant additional tools, permissions or subagents.

Tiny, Cursor, direct API and native command profiles show a disabled Default.
Use the matching updated Amiga worker and Mac/Windows proxy: explicit effort
requires the proxy's effort capability acknowledgement. Older proxies fail
with an update message instead of silently ignoring the selection.

### Native lifecycle scripts and session forks

Launch / Sessions provides optional **Before agent script** and **After agent
script** paths for API/Codex/Claude/Cursor profiles. These are explicit task-relative
ARexx (`.rexx`/`.rx`) or bundled MicroPython (`.py`) scripts, executed on the Amiga.
They are inactive for read-only, Tiny and native command/script profiles. Blank
paths disable them. They are not provider-host shell hooks and do not receive
host credentials. Their output appears in task activity.

The after-script must exist before starting the agent. A failed before-script
prevents the agent from starting. The after-script runs after success or failure,
but Stop skips it. An after-script failure turns a successful task into a failure;
it never hides an earlier agent failure. Its original contents are captured
before the turn; if the agent or another program changes that script, Termic
refuses to execute the replacement. Scripts have ordinary AmigaDOS permissions,
so enable hooks only for scripts you intend to run in each Workspace using the
profile. A Tiny handoff runs the selected host profile's hooks; Tiny's own profile never runs them. Read-only presets retain the configured paths but do not run them.

**Fork when resuming** is available for Codex and Claude. With Resume enabled
and a saved session, the proxy creates a new conversation from that session,
leaving the original conversation intact. The new ID becomes this task/profile's
saved session. With no saved session, the run starts a fresh conversation. With
Resume off, each run starts fresh. Existing New conversation clears the task's
selected session reference, not the provider's stored history. Fork requires an
updated proxy handshake and is refused by unsupported providers.

### Selected task images

Use **Tools > Task image attachments...** to add or remove PNG/JPEG files.
Termic copies up to two images into the selected task's `.attachments` drawer;
originals are unchanged. Each image must be at most 512 KiB, 4096 pixels per side
and 4,194,304 pixels in total. The list is saved in `.agent-images.json`. Copies
are sent on every turn until removed, including resumed/forked conversations.
Images are task-specific and are not silently copied to new or broadcast tasks.

Only Codex and Claude relay profiles accept images. Codex must advertise image
input for the selected model; unsupported models/providers stop before a turn.
The proxy downloads only the explicitly selected copies through the reserved
gateway, verifies size, CRC32 and format, and removes its temporary copies after
the turn. These are user project attachments, never packaged screenshots or
release assets. An active task's attachments cannot be changed through the UI.
A model's answer is still subject to its image interpretation limits.

### Read-only second opinions

**Launch / Sessions > Read-only second opinion** enables `consult_agent` for
Codex or Claude. It starts a separate turn using the same provider/model and
requested effort. The parent supplies a question (up to 2048 UTF-8 bytes) and
context (up to 8192 bytes). The child receives only that text: no Workspace,
file tools, images, commands, MCP servers or recursive delegation. The parent
receives its answer and remains responsible for any changes. Activity labels
these requests as read-only second opinions.

At most two consultations are allowed per parent turn; each also consumes one
of the profile's relay calls. Each has a three-minute timeout and an 8 KiB answer
limit. Stop/connection failure cancels the child. Codex child conversations are
archived; Claude children do not persist sessions. There is no independent
child editing or subagent terminal to switch to. Start a new Codex conversation
after enabling advice for an older conversation, since Codex retains that
conversation's original tool catalog. Advice is off by default, including for
older saved profiles. It also requires the matching proxy capability handshake.

Native CLI and script profiles run a configured Amiga executable in the task drawer.
Default arguments are always passed. YOLO arguments are appended only when
selected in the launcher. Resume arguments apply after a successful launch of
that profile when resumption is enabled. Arguments are AmigaDOS shell syntax,
not POSIX syntax. Environment accepts one NAME=value per line (1023 bytes total)
and sets worker-local variables inherited by its child command, without writing
them to ENV:. Native commands have ordinary AmigaDOS access; they are not an OS
sandbox. Amiga CLI opens its own console; Termic tracks the launcher exit,
not the separate console's entire lifetime.

Desktop Keychain roles, Docker, host CLI login stores, live terminal YOLO
commands and external CLI hook installation are not implemented. Native workers
report their own running/completion/failure state. This is not full desktop
feature parity.

Profiles live in Config/agents.json, with ENV:Termic/agents.json taking precedence.
Keys are separate plaintext files: api-key for the built-in API profile and
key-PROFILE for other API profiles. The registry contains no API keys; environment
values can still be sensitive, so it is local configuration and is not packaged.

## Amiga MCP and CLI

TermicMCP is a native 68k executable. It presents adapted Termic routines through
newline-delimited JSON-RPC on standard input/output. It supports legacy MCP
initialization (2025-11-25) and modern server/discover metadata (2026-07-28).
The original desktop transport and tool names were consulted in
src-tauri/src/mcp_server.rs; the Amiga implementation uses native source-copy
tasks rather than desktop Git worktrees or PTYs.

Enable tools in **Settings → Agent access / MCP**, then Save or Use. The default
is disabled. Turning it off rejects further tool calls; it does not cancel
workers already started. No network listener or automatic startup service is
installed by this setting.

Native Shell connection:

```text
Termic:TermicMCP --stdio
```

The development build also supports [application profiles](development-phases.md#application-profiles-and-pi-sync).
Enable native tools separately in each profile. For example, start
`Termic:TermicMCP --profile work --stdio` for the work profile, or add
`"--profile", "work"` to the connector argument list below. For file
requests, put the profile option before `--request`. Omission selects
`default` even when the Workbench launcher is set to another profile.
Changing the launch selection leaves a connected client on its original
profile. Paired clients and gateway permissions are machine-wide.

A file-based CLI uses the same dispatcher:

```text
Termic:TermicMCP --request request.json --reply reply.json
```

Example request:

```json
{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"project_list","arguments":{}}}
```

For a client on another computer, run scripts/amiga/mcp_bridge.py with a Python
environment containing the `mcp` package. It uses the already-running Amiga-MCP
gateway; it neither starts that service nor changes its access policy. The bridge
and connector must share the host filesystem used for temporary transfers.
Requests and replies use temporary files that the connector removes afterwards.

Example MCP client configuration, replacing the paths with your local checkout
and Python environment:

```json
{
  "mcpServers": {
    "termic-amiga": {
      "command": "/path/to/venv/bin/python",
      "args": ["/path/to/Termic-Amiga/scripts/amiga/mcp_bridge.py",
               "--bridge", "http://127.0.0.1:55110/mcp"]
    }
  }
}
```

This is a stdio connection, not an HTTP endpoint at that bridge URL for Termic
clients: the URL belongs to Amiga-MCP, which transports requests to TermicMCP
through its DevBench backend. The connector reserves protected operations
and releases between requests once Termic workers are idle. Use
`--reservation-file /private/path/connector.json` to reuse a known recovery
file for one connector instance; do not share it across running clients. See
[bridge connection and recovery](ai-proxy.md#bridge-connection).
Configure the command in the client's MCP settings. The candidate's Pi gateway
supports [OAuth pairing and native client management](mcp-pairing.md).
The proxy can discover an advertised Pi gateway on the LAN. Desktop peer_call
and automatic Claude/Codex registration are still pending.

| Routine | Amiga behavior |
| --- | --- |
| project_list / task_list | List managed projects and independent task drawers. |
| agent_list | List profile names, IDs and types, without keys or environment. |
| task_new | Copy project C/H sources into a new named task; does not start an agent. |
| task_send | Save a prompt and start the task's direct API profile. |
| task_status / task_log / task_result | Read running state, worker output and saved transcript. |
| task_stop | Request cancellation of an MCP-created task's native worker. |
| task_build | Start a native build in an MCP-created task. |
| file_read / file_write | Read or save task-relative C/H files, retaining backups. |
| schedule_list / schedule_report | Read saved schedule state by project and optional decimal ID. See [Scheduled work](scheduled-work.md). |
| schedule_create / schedule_pause | Create a paused entry or prevent further runs. Local enablement only. |
| scratchpad_write / scratchpad_read / scratchpad_list | Keep notes in a task's hidden .scratchpads drawer. |

Project and task arguments use drawer IDs, containing letters, digits, `-` or `_`.
Every task routine takes both project and task. Tool schemas are authoritative;
unsupported desktop arguments are rejected rather than silently ignored.
Read and write payloads are bounded to 32 KiB, prompts to 8 KiB and RPC requests
to 64 KiB. New tasks receive Git ignore rules for metadata and scratchpads.

Task file writes and launches require tasks created by MCP. They refuse active
jobs and the workspace selected in the editor. A per-task lock serializes these
mutations. Schedule changes instead go through the running MUI application.
They require a managed Workspace and local approval to enable dispatch.
This preserves independent user workspaces. MCP can read managed task C/H files,
but cannot read Config credentials, select arbitrary device paths or run arbitrary
shell commands. The existing bridge grants access to the machine; this local
stdio adapter does not add its own network authentication layer.

The native UI is notified through an Exec signal when MCP changes tasks or a
worker finishes. It refreshes the task list without reloading the current editor.
Scratchpads are exposed through MCP and the native task-notes window (Right Amiga L). Direct API inference requires an API key. The separate Codex relay uses the
Mac's ChatGPT sign-in; see its documentation and verification record.

Protocol references: [stdio transport](https://modelcontextprotocol.io/specification/2026-07-28/basic/transports/stdio)
and [Streamable HTTP](https://modelcontextprotocol.io/specification/2026-07-28/basic/transports/streamable-http).

## CLI, ARexx and MicroPython

The candidate embedded CLI uses persistent AmigaDOS Shell sessions, one per
workspace (up to eight). Variables, current directory and output survive task
switches. Click the black console and type, or submit a line from the separate
field. Arrow keys/history and backspace edit cooked Shell input; raw programs
receive keys directly. Stop/Ctrl-C interrupts the session cooperatively.
EndCLI closes it; Termic waits for outstanding console ownership on shutdown.
Build/agent output remains in the Activity and Build log views.

CLI changes are applied as text spans, with expired scrollback rows removed
separately, inside one MUI Quiet update. Unchanged text is not imported again;
generated console and log updates do not accumulate editor undo history.

Disposable workspace catalogues and log snapshots share eight slots under
`RAM:TermicCache/<instance>`, at most 256 KiB each (2 MiB of cache payload per
Termic instance, in addition to its active view buffers). Workspace switches
reuse a catalogue only after checking every recorded directory's metadata.
Explicit Refresh and completed builds rescan the source drawer; use Refresh
if another tool changes files on a filesystem with coarse timestamps.

The active log reader checks metadata, reads appended bytes with prefix checks,
and shares the result between Activity and Build. Truncation or replacement
reloads the file. Transcripts are reloaded when changed, rather than assumed
to be append-only. Cached snapshots are checked against the source before reuse.
`job.log`, transcripts, source, task state and recovery files remain on disk:
RAM is a viewing cache, not the only copy of a log. Missing, corrupt or
unavailable caches fall back to disk. Large snapshots are not cached; cache
writes are skipped when less than 1 MiB would remain free. Normal shutdown
removes this instance's cache; a reboot clears any cache left by a crash.


The mode picker provides CLI, ARexx, MicroPython, Pi Python 3 and Pi Linux.
ARexx prefixes script arguments with RX and requires RexxMast. MicroPython is
**bundled with Termic**, including its licence and provenance under
`Program/Tools/MicroPython`; an empty field opens its REPL. Raw interactive
programs receive field input unchanged, so entering Python expressions does
not start another interpreter.

Pi Python 3 is optional full CPython on the Raspberry Pi. The picker checks
for a mounted `PI0:` device and `C:Pi`; unavailable modes disable Execute and
explain the requirement. Selecting the mode again rechecks. The picmd service
must also be running and is verified by C:Pi on connection; mounted does not
mean connected. No Pi runtime, driver replacement, package installation or
project copying happens implicitly. Linux uses Pi paths. Native MicroPython
continues to work offline without the Pi.

The terminal has bounded 128-row scrollback and follows pane/window resizing.
Incoming output is collected while you scroll back or select text, without
replacing the displayed history. Return to the bottom or type to catch up.
Text and cursor changes are drawn together; status-only replies do not repaint
the console. Output polling is bounded so a busy Shell yields to UI input.
Existing rows are clipped on width reduction, rather than reflowed. Amiga
window-bounds/resize events propagate through picmd to the Pi PTY. Ctrl-D leaves
the Python REPL; `exit` leaves Pi Linux. This is not a complete xterm emulator.
The candidate transport passed real Shell, MicroPython and Pi Python tests;
MUI acceptance and production installation are tracked in
[implementation status](implementation-status.md).

Add CLI creates a `C:NewShell` profile. Add ARexx and Add MicroPython create
profiles with `Termic:Examples/hello.rexx` and `Termic:Examples/hello.py`
respectively. Set Default arguments to your own script path and arguments.
Existing profile IDs and credentials are retained; the original built-in
Amiga Shell display name becomes Amiga CLI, unless it was customized.

The editor and project/task source copies accept `.py`, `.rexx` and `.rx`.
C/H, Rust, Python and ARexx receive live syntax colours.
The cloud agent and MCP can also read the six named project guidance files.
Agent and MCP source writes support C/H, Rust, Cargo manifests, Python, ARexx and text/Markdown,
while reserved metadata and project guidance remain protected.
This adds script execution, not custom Termic ARexx automation commands.
ARexx uses the system RX command and requires a running RexxMast.

The MicroPython runtime is pinned in `amiga/native/micropython-lock.json`.
Fetch it on the development host with:

```sh
python3 scripts/amiga/fetch_micropython.py --output /path/to/Termic/Tools/MicroPython
```

The fetcher verifies SHA-256 and includes upstream LICENSE, README and source
revision metadata. Local installation kits also include this runtime and the
sample scripts; `package_native.py --download` fetches missing dependencies.
The native runtime runs on the 68k CPU, not the ZZ9000 ARM processor. It is
MicroPython, not full desktop CPython; libraries must be checked for compatibility.
The existing host MCP connector continues to require host CPython and its `mcp`
package. Installing the native runtime does not replace that connector.

Upstream: [MicroPython Amiga port](https://github.com/OoZe1911/micropython-amiga-port).
ARexx command reference: [AmigaOS ARexx utilities](https://wiki.amigaos.net/wiki/AmigaOS_Manual:_ARexx_Command_Utilities).

## Claude, Cursor and the desktop proxy

Add Claude and Add Cursor create kinds 6 and 7. Model, file access, relay-call
limits and resume settings apply as for Codex. Effort is available for Claude;
Cursor keeps Default. Credentials stay on the host.
The bundled [AI Proxy app](ai-proxy.md) supports macOS and Windows 11; native
profile labels retain "on Mac" for compatibility. Provider tools are restricted
to the shared native file, build, execution and hardware-query interface.
Live cloud access still requires a valid provider login and account entitlement.

## Offline Tiny and default selection

Tiny 2.1 is now the fallback profile for tasks without an `agent-profile`
file. Existing task selections remain unchanged. Native MCP `task_new`
defaults to Tiny and `task_send` accepts Tiny or a direct API profile. Tiny
executes locally with no API key or relay. Its local assistant supports guide
lookup, read-only project files and persistent context. Explicit `/handoff`
commands send the request and recent context to a configured host profile.
Tiny supports explicit small /edit operations with writable access; main coding and builds use the selected host profile. See [offline Tiny setup and limits](tiny.md).

## Profile presets, instructions and prompt destinations

General > Apply preset changes only the current draft. Review selects read-only,
8 tool calls and Low effort; Balanced coding selects writable access, 16 calls
and Medium; Deep coding selects writable access, 32 calls and High. All enable
resume. API profiles retain Default effort; Codex/Claude still validate effective
model support. Model, identity, instructions and credentials are preserved.
Use Duplicate for a named reusable profile. Tiny and scripts reject these presets.

Save persists the draft, Use writes a temporary ENV override until reboot, and
Cancel discards changes. Instructions holds up to 1023 bytes of profile defaults,
included with each API/host turn, including resumed conversations. The current
user task takes precedence. These defaults do not change tool permissions.
Older registries load with empty instructions; Tiny/scripts do not use the field.

Prompts now explicitly targets the Task composer or Profile instructions. The
window identifies the task and profile captured when opened. Task insertion
refuses if the selected task changed. Profile insertion opens an editable draft
for Save, Use or Cancel and refuses to overwrite an already-open profile draft.
It appends, never sends automatically, and refuses text exceeding the profile
limit. The existing Insert + Use action also uses the prompt library until reboot.

### Pi Rust target

A root `Cargo.toml` selects optional Pi Linux Rust for the native worker's
Build/Run actions and the coding agent's build/run tools. The worker sends
a fresh source snapshot over A314 to Cargo, returns actual output and marks
failed or cancelled jobs accordingly. `.rs`, `.toml` and root `Cargo.lock`
are supported editable sources. The existing read-only capability and
successful-build-before-agent-run requirements still apply.

Use **Tools > Pi Rust** to create a template in a new task and check the
toolchain. Binaries stay on the Pi; these tools do not cross-compile Rust
for AmigaOS or execute it on ZZ9000. See [setup and bounds](a314.md).
