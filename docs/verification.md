# Verification and limitations

The Amiga application was exercised on an A4000TX with a TF4060/68060,
Workbench 3.2.3, MUI 3.8 and subsequently MUI 5.0 (muimaster 21.227),
TextEditor.mcc 15.56, AmiSSL 5.27 and ZZ9000 RTG.
The screenshots show synthetic fixtures on that machine.

## Development checks on 17 December 2026

The Amiga tests ran in isolated drawers. The Pi worker service was updated
after verification. No release was built or installed.
See the [phase guide](development-phases.md) for the controls and limitations.

- 404 automated tests passed. The development application, agent and MCP
  worker cross-compiled for 68k. All internal links in the 32-node
  AmigaGuide resolved. This does not cover rendered navigation on every screen.
- On the A4000TX, `scripts/amiga/accept_workspace_form.py --bar-only`
  checked the seven permanent headings, generated the menus and checked
  Copy availability and the Quick Open command ID. The fixture opened
  View and sent Escape. Unsaved text survived resizing from 1024×700 to
  340×280 and back. Individual menu selections still need a manual pass.
- The same fixture with `--batch-only` refused a busy member, created two
  independent task copies and verified the paused queue and unchanged
  originals. It exercised dashboard filters and member selection with
  synthetic data at compact and full sizes. No cloud job ran.
- Separately, `scripts/pi/check_development.py` queried the Termic-Amiga
  repository from the Pi. Both live GitHub lists were empty. Nonempty
  review and CI results were covered with fixtures.
- On the A4000TX, the Workspace fixture exercised Quick Open, tabs,
  identifier completion, prompt filtering, hiding and restoring side panels,
  setup cancellation, failed and successful preference saves, resizing to
  340×280 and back to 1024×700, and shutdown. It verified that a child
  started with a source copy and no inherited session file, and tested the
  running indicator with a simulated job. It switched chats, compared two
  synthetic transcripts, saved a winner and rechecked both source trees.
- A second launch with a synthetic saved layout restored the light editor,
  Files and CLI colours. The actual MUI horizontal and vertical weights
  matched the saved fixture (24 and 120). An earlier fixture incorrectly
  ran Reset before reading those weights. The corrected fixture passed.
  Both windows closed and the test reservations were released.
- The setup fixture on the A4000TX used a private layout file. It exercised
  Back, Later, Finish, a saved last Workspace with no layout, a saved layout
  with setup deferred, and an unknown layout version. Normal quit preserved
  the unknown layout and did not write unchanged settings. The fixture
  reloaded settings in the same process. It also checked enabled controls for
  Git status, live Python, clangd and text search without submitting any production jobs.
- The CLI fixture checked cursor changes by sampling screen pixels in the
  task prompt, source editor, filename field, command input and console.
  Real Shell commands, Stop, terminal resizing, the Pi Python 3 REPL and
  shutdown passed. The fixture preserved input focus, an unfinished command
  and unsaved editor text during 32 simulated progress messages. The loop
  took 35 ticks at 50 Hz including eight deliberate waits. In the same run,
  200 disk-based availability checks took 51 ticks versus one tick using
  the in-memory menu check. This is not an overall UI speed measurement.
- A second pass used `accept_cli_window.py --native-build` with the
  installed SDK under `SD032G:Termic-Amiga/Program`. A private Shell
  compiled a C file with vbccm68k, assembled and linked the program and ran
  it on the TF4060. The console received `NATIVE_TEST_42`. Checks for input
  focus, the unfinished command, unsaved source, Pi Python, cache cleanup
  and the original set of CLI ports all passed. The 32 simulated updates
  took 51 ticks including the deliberate waits. The loop timer does not
  measure the total build time. No live agent was invoked.
- The Pi ran the candidate worker in a disposable A314 queue. Python checks,
  lexical definitions, live Git status on a temporary checkout and a missed
  schedule slot passed. The test started and cleanly stopped two separate
  worker processes. An unclaimed job ran, an interrupted claim returned
  interrupted, and the second worker preserved both replies. The overdue
  schedule ran once. A further test confirmed that scheduled live Python
  checks see edits to tracked files after a worker process restart.
- The Pi resolved an Amiga system type from a private tree of 687 NDK headers,
  and a project symbol with local include and preprocessor options. In the
  latest two-file benchmark a cold lookup took 9.613 s and an identical
  repeat took 0.119 s, excluding Amiga transfer and UI time. The idle Pi
  worker was backed up and replaced with the same tested file. Its checksum,
  active unit, capabilities and advancing heartbeat were checked. No board
  reboot was performed.
- The A4000TX TermicAgent fixture contacted the updated service through
  A314. Status, indexing, a Latin-1 search and a definition guarded by a
  task-local preprocessor flag all returned exit 0. The last check resolved
  ULONG to exec/types.h, line 114, column 18 in the installed NDK.
- A public GitHub issue fetched through the Pi was supplied as a saved review
  snapshot to the A4000TX fixture. Cancel and Create passed, including a
  check that the task copied the selected source instead of the Workspace
  root, kept the issue link and repository, disabled automatic approval and
  queued no Git request. No issue or repository was modified.
- A private clangd 19.1.7 installation under the Pi login passed the C
  document symbol test and found a function in an included header on the
  real ARMv6 Pi and on macOS. In one run on the Pi Zero, a definition
  lookup with two synthetic files took 9.806 seconds. Repeating the same
  index-and-search request took 0.202 seconds. Both timings include local
  queue and indexing work and exclude the Amiga transfer and UI. The
  worker caches up to eight reports. Tests cover changed and removed headers
  and eviction. The earlier read-only GitHub check opened issue and review data.
- On the A4000TX, an unsaved task note was previewed with a heading, a
  checklist, a quote and a C code fence. Switching back preserved the cursor
  and dirty flag. Save wrote the original Markdown with no presentation
  escapes. The Scratchpads window and the isolated test app closed cleanly.
- The A4000TX Repository group test linked two tasks in separate Workspaces,
  rejected duplicate links and ports, preserved a local brief, switched the
  active Git context and verified Cancel, unlink, save failure and conflict
  handling. At 822×444 all three lists were visible. At 340×280 the page
  selector gave each list its own full width, with the port and action
  controls inside the window. Changing pages retained the member selection,
  brief and search query. The test app closed normally.
  A separate TermicAgent test indexed the two synthetic drawers
  and sent the group search produced by MUI. Both main.c hits came back
  with distinct member paths through the installed Pi service. Group
  output was marked to keep cross-repository results out of the active
  task's compiler diagnostics.
- On the Pi Zero, two disposable Git repositories with staged and unstaged
  edits passed the grouped status and diff checks. HEAD, staged file hashes
  and working file contents matched before and after both reports. The
  tested worker matched the installed file. The tests used no remote.
- Live mirror passed a Pi Zero queue test in a private temporary state
  directory. A change to the task appeared in the preview, a direct edit
  paused refresh, Stop retained that edit in the saved preview, and a new
  worker recovered the original directory and contents after simulated
  interruption. Test remotes were synthetic and no network Git ran.
- At 340×280 on the A4000TX, Start was disabled at the Workspace root.
  Selecting a child enabled it and displayed the expected source and
  destination. Closing submitted nothing and restored the main window.
  A separate TermicAgent Status request through A314 returned "Live mirror
  is off" from the installed Pi service with exit code 0. Start and Stop
  used the isolated Pi queue only. No live user checkout was mirrored.
- The A4000TX ran `scripts/amiga/accept_workspace_form.py --profiles-only`.
  A temporary pair of profiles had separate Starter Workspaces and local
  state. The test rejected an invalid name, persisted the next launch
  choice, exercised a failed save, applied a layout and closed at 340×280.
- `scripts/amiga/accept_settings_pi.py` takes that passed fixture and
  a SettingsAgent built with `tests/test_settings_agent.c` in place of
  `worker.c`. It runs the generated layout and shortcut requests through
  A314 against the installed Pi worker code, using a separate test queue
  and temporary Git state. Both publish/fetch pairs returned exit code 0.
  Values and revisions matched the local receipts. The final run rejected
  any request carrying a Workspace path or file attachments by requiring
  the fixed TermicUI identity and an empty file list. No user Git, settings
  or accounts were involved. This is a single-machine round trip. The
  native MCP profile selection and connector arguments were tested on the
  host, without a live external provider.
- Source preview passed on the A4000TX in an isolated Workspace using
  `scripts/amiga/accept_workspace_form.py --preview-only`. The HTML reader
  showed the unsaved revision, decoded entities and omitted script text.
  Closing preserved the editor cursor, dirty flag and original file.
  The first SVG check compared two dark regions and found equal pixel
  values. With exact pen requests and contrasting sky and sun samples,
  the 340×280 retest passed. Capture showed the test illustration, and
  refreshing to unsupported content and back released and reacquired
  the pens. Close released them. This covers the documented subset only.
  Host sanitizer checks included 10,000 mutated input pairs.
- A314 Ethernet, the relay, service discovery and the user worker were active.
  The Mac and Pi were on different subnets. Two Bonjour scans found no Pi.
  Same-LAN discovery, a full reboot, Windows and the admin-installed A314
  firewall guard remain outstanding. This check used the existing paired
  gateway over Tailscale.
- Live model services and subscription events, real login
  separation and Windows remain outside these tests. The host suite uses
  synthetic accounts, event fixtures and a loopback HTTP listener.

## Earlier hardware checks

The earlier CLI/script update cross-built
for 68k and passed 11 portable test groups, including profile persistence,
credential separation, read-only API enforcement, MCP protocol handling and
filesystem boundaries. After a physical reboot, the written `accept_agents.py`
hardware suite passed profile Save/Use/Cancel, the MCP enable setting, task
creation, source writes, scratchpad round trips and traversal rejection.
The native command profile passed a worker-local environment value to AmigaDOS
Get. The host stdio connector completed initialization, listed all 15 tools and
called project_list through the real DevBench bridge and native TermicMCP.

Asynchronous MCP builds produced a native Hunk executable with VBCC on the Amiga.
An intentional compiler failure returned exit code 20 and left the previous
executable byte-for-byte intact. Tests use absolute SDK paths without changing
system compiler assigns. The final fixture closed normally, its public control
port disappeared, and original settings, assign and production window geometry
were restored. Screenshots show synthetic fixtures without API credentials.

An earlier test cleanup left an orphan window and stale control port; its cause
was not established. The test now closes through normal MUI events and checks
that the public port is removed. Task-list refresh notifications were also
corrected before the successful post-reboot runs. Authenticated API calls remain
unverified without a user key. Peer discovery, desktop pairing and automatic
client registration are not part of this native implementation.
The tested GUI, worker and TermicMCP were installed with a rollback backup.
The CLI/script update's CRC32 values are DEACE341, 6421F5AB and 920AB511 respectively;
the installed guide and changed source files also match the host copies.
The production window was restored to 1920 by 789 at (0, 11).
See [Agents and MCP](agents-and-mcp.md) for implemented features and limitations.

The CLI/script acceptance run also passed ARexx and MicroPython example scripts
through both saved launch profiles and the worker actions used by Build / CLI.
Each printed the expected output and returned exit code zero. The tested native
runtime identifies itself as MicroPython v1.28.0, build 239; its binary, license,
upstream README and pinned provenance accompany the installation.
ARexx used the system RX command and the already-running RexxMast.
MicroPython networking, TLS, third-party modules and interactive REPL behavior
have not been exercised by this suite. Script execution adds no new custom
Termic ARexx host commands. At that stage API/MCP writes were limited to C/H;
the instruction update also permitted reading six named project guidance files.
The agent execution update below supersedes that agent-file limitation.

Verified through the written hardware suites:

- Project/task creation, panel navigation, local compilation and program execution.
- Embedded editing, backup saves and exact plain-source export from coloured text.
- Local Git initialization, commits, status and diffs on an FFS long-filename image.
- Shell/build failure reporting and preservation of the previous executable.
- Quit/reopen with last-workspace restoration.
- About opening from the editor, closing/reopening, and all three Amiga version tags.
- Native menu order and command keys, ghosted Copy/Paste states, and menu shortcuts.
  Rechecked with menu-only editing controls, restored Helvetica/Courier fonts
  and framed sections; workspace, Settings and About screenshots were inspected.
- Clipboard output is an IFF FORM FTXT with the expected CHRS text; pasting into
  task instructions and saving produces exact plain text without colour codes.
- Preferences Use leaves saved defaults unchanged; Cancel discards edits; Save
  persists the restored effective values. Tests use synthetic models and no key.
- Help launches the 18-node AmigaGuide manual in MultiView; Shift-Help opens About.
  Keyboard link navigation reached the Installation and dependencies chapter.

After the MUI 5 upgrade, the same file/clipboard, preferences, About and Help
checks passed with `accept_style.py --mui-custom-menus`. MUI 5 did not expose
these menus through the Intuition MenuStrip inspected by the helper, so that
mode checks actual shortcut effects and explicitly records the menu-structure
inspection as untested. All GUI test launches use a 256 KiB stack.

The final production editor, preferences and About screenshots were inspected,
and the installed GUI, worker and guide matched host CRC32 checks. A subsequent
production Help launch stalled at MultiView’s “Loading…” window; its screenshot
request and a follow-up bridge request timed out. Production Help navigation
therefore still needs a repeat check, despite the fixture Help pass. The reboot
also exposed a separate MUI warning for Poseidon’s PoPo helper (8192-byte stack;
MUI recommends 32000); that system compatibility issue remains unresolved.

The `accept_style.py` suite uses a fresh temporary installation and restores the
previous clipboard and production app afterwards. Native menus were inspected
while MagicMenu and ToolsDaemon were already running. Mouse popup appearance and
new ToolsDaemon launcher entries have not been separately exercised.
Single-line MUI fields consume some application keys: Tab to a button or use the
mouse menus. Buttons in this setup activate with Return, not Space.

Portable checks validate the manual's node/link graph, packaging inclusion and
preference precedence alongside the existing protocol, agent, syntax and file tests.
See [Amiga interface conventions](amiga-interface.md) for the implemented scope.

The worker's stale-output regression failed before its fix and passed afterward.
Verified HTTPS returned the expected unauthenticated HTTP 401.
Authenticated cloud model/tool exchange has not been verified with a user key.

The existing long-filename image was prepared separately. Startup mounting and
refusal to recreate an active volume were exercised; automatic fresh-image
creation by `TermicStorage --create` has not been hardware-tested.
No ARM compute payload or firmware change is part of this application.
Automated checks and screenshots do not replace human interaction testing.

The API key is stored in plaintext in the local installation's Config drawer
and, when applied through preferences, in ENV:Termic until reboot.
It is excluded from this repository and installation kits. Source and requested
compiler output are sent to the selected cloud API when an agent runs.

The installed GUI, worker and guide were checked against the host-built files
using CRC32 after transfer. Previous executables and changed source files were
retained in the installation's Backup drawer before promotion.

## Custom title bar and Files list

The custom bar was built for 68020+ and exercised on MUI 5 on the A4000TX.
The written `accept_chrome.py` suite uses the same native window identifier as
`inspect_chrome.c` and tests Zoom/restore, title-bar dragging, grip resizing,
and Back/foreground restoration with actual injected input. Its optional final
step clicks X and checks that the window is gone. Host tests cover movement at
screen edges and resize limits, including a screen smaller than the minimum.
The Files list was visually inspected with light text on black.

Older native-title suites remain historical evidence for editor, clipboard and
preferences behaviour; their window-name guards are not compatible with the
new borderless main window. The custom bar has not been retested on MUI 3.8.
The existing Poseidon/MultiView issues above are not resolved by this change.

The title-bar icon update was rebuilt and passed the same hardware controls
suite, including X close, depth, zoom/restore, dragging and resizing. The compact
buttons use MUI custom Area drawings with explicit minimum/default/maximum sizes;
MUI supplies the frames and input handling. The final editor/preferences captures
were inspected after installation, and transferred executable/guide CRCs matched
the host files.

The resolution-scaled bar was rebuilt and passed the same hardware suite at
1920x800, including close. Its content height is now 26 rather than 32 pixels
at that resolution. Host tests cover the low-resolution minimum, 800/1080/1600
line sizes, the upper cap and invalid inputs. Other display resolutions have
not been exercised on the physical Amiga. Scaling uses the default public
screen height at launch; a resolution change requires restarting Termic.
The installed executable and guide matched host CRC32 checks. Editor and
preferences screenshots were inspected, and the user's maximized window
rectangle was restored after the windowed acceptance run.


## Prompt library, instructions, shortcuts and action icons

The combined update cross-builds for 68k and passes 14 portable groups. These
include shipped/default prompt resolution, edited/default separation across
updates, custom persistence, ordering, disable/delete state, invalid contents,
keyboard context boundaries, guidance serialization and MCP guidance file
copy/read/write restrictions. The skill template passes quick_validate.py.

The written accept_agents.py suite calls accept_workflow.py in its isolated
installation. The final A4000TX run passed:

- Installing guidance twice while preserving a project-owned AGENTS.md.
- Tab-to-send and Ctrl J in the prompt, with missing credentials stopping the
  request before network access; editor Tab does not launch another agent.
- Commands and keyboard-reference windows opening and closing.
- All 17 shipped prompts displayed; Review inserted without automatic send.
- Prompt Save, Use, duplicate, repeated reopening and Cancel after draft removal.
  Saving untouched defaults produces no overrides.
- Agent profile Save/Use/Cancel and MCP enable, through native icon controls.
- Native MCP task/file/scratchpad routines, traversal rejection, successful
  compilation, failed-build preservation, and host stdio transport.
- CLI environment inheritance, ARexx and MicroPython examples through profiles
  and worker command actions.
- Normal application close, public-port removal, and restoration of original
  ENV settings, Termic assign and 1920x789 production window geometry.

The final workspace, prompt library and shortcut screenshots were inspected.
The sidebar groups retain readable widths with compact icon actions. Tooltips
and descriptive menu commands accompany the icons. The prompt body is light
text on black. The screenshots contain synthetic task data and default prompt
examples, not findings from a review of the application.

A test exposed a queued List_Active refresh loop when reopening Prompts.
Notifications are now detached while rebuilding the list and reattached after
selection is restored; repeated reopen/save/cancel passed after the fix.
A title-bar key handler also ran after the active TextEditor handler; shortcuts
now register on the editor itself, with a main-window/focus guard.

Image paste, adjustable reasoning, subagent switching and custom keymaps remain
unavailable. Ctrl G opens the built-in editor. Shift Tab changes profiles.
Transcript search and selection use the native TextEditor widget; the suite
exercises transcript/search focus, not every scroll/selection combination or
physical-keyboard timing of double Escape. Cloud authentication is still not
verified with a real user key. The action icons have been tested on MUI 5 at
1920x800; other MUI versions and display resolutions need a separate check.

The verified build was installed with checksum verification for every promoted
file. Installed executable CRC32 values are EFC5E768 (GUI, 121848 bytes),
F62B6823 (worker, 63564 bytes), and 8726B98B (MCP, 58716 bytes). Previous files
are retained in SD032G:Dev/Termic/Backup/agents-1794598993. Missing project
instructions were installed while existing files were preserved. The production
application reopened successfully at 1920x789 with its control port present.

## Codex on Mac relay

Twenty portable test groups pass, including native relay frame ordering, stale
IDs, session validation, call limits, host mailbox ordering, stopped jobs,
read-only tool exposure, completion and resumption dispatch. All 68k binaries
cross-build. Codex CLI 0.166.0 reports ChatGPT authentication in the isolated
relay configuration; no API key or sign-in token was transferred to the Amiga.

The existing core hardware checks passed during the integrated runs: profiles,
prompts, shortcuts, native MCP, build/failure preservation, CLI, ARexx and
MicroPython. Relay failures were then narrowed with a focused rerun of the
written accept_codex.py checks in the same isolated installation. The final
relay checks passed on the A4000TX:

- The MUI composer launched the selected Codex on Mac profile with Tab.
- A real signed-in Codex turn listed/read source and guidance, wrote a small
  C89 console program, and compiled it with the native Amiga toolchain.
  The resulting Program has an Amiga Hunk header. The program was not run.
- A second turn resumed the saved thread and recalled the generated marker.
- Shift F10 stopped a worker waiting for the Mac without starting inference.
- Native read-only mode rejected write_source and build even when the test
  client explicitly requested them. Source bytes were preserved.
- A read_file request outside the task was rejected.
- The clipboard, ENV preferences, Termic assign and production window geometry
  were restored after the test.

Native probes exposed two compatibility issues. Append/update fopen modes
failed on this setup; the relay now uses bounded backup-and-replace transcript
writes, closing the file between messages. Long temporary mailbox names could
be created through stdio but failed native Rename with DOS error 205. A direct
long/short comparison confirmed shorter names work; all generated mailbox
filenames, including temporary suffixes, are now at most 30 characters.

The direct API branch still uses append-mode transcript output and needs a
separate repair/verification on this filesystem. The verified Codex relay does
not use that branch. Its completed-message display is not token streaming.
One relay task runs at a time. Live cancellation during inference/compiler
execution, disconnect/reboot recovery and different MUI/display configurations
remain additional hardware checks; stop-before-connection and portable
disconnection handling were exercised. No AmiPkg release was published.

Installed files were checksum-verified. GUI: 122308 bytes, CRC32 A4E31D38;
worker: 68832 bytes, B200C168; MCP: 58760 bytes, 3793A0B3. The rollback
backup is SD032G:Dev/Termic/Backup/agents-1794608665. The production app
reopened at 1920x789 with its control port present. The installed MCP handshake,
15-tool catalogue and disabled-by-default gate passed. The Mac launcher
uses an installed copy of the tested relay and passes the sign-in check.

## Desktop proxy, Claude and Cursor

The desktop proxy adds native profile kinds 6 and 7, provider-specific session
references, model arguments, a bounded stdio MCP adapter and cross-host file
transfers. The Mac GUI is bundled with Qt/Python; Windows uses the same source.
Portable tests include real stdio MCP communication, invalid client tokens,
read-only rejection, call limits, provider/model/resume routing, completed and
failed CLI responses, missing login cleanup and duplicate proxy locks.

A live Claude request was attempted. Its status command reported a saved
Claude.ai Pro login, but inference failed because that OAuth session could not
be refreshed. The user chose to finish without live Claude testing. Cursor's
CLI was installed but no authenticated Cursor request has passed. Neither
provider is claimed to have passed live cloud inference. The host status label
says Login saved because stored login state alone cannot establish live access.

The written `accept_providers` suite uses synthetic MCP clients against native
Amiga workers. It checks each provider/model request, C/H read/write, native
VBCC compilation, history resumption, read-only rejection and waiting-worker
Stop. This establishes the local tool path independently of cloud access.
The bundled smoke test checks Qt startup and actual executable-to-executable
MCP pipes; it does not authenticate to any model or contact the Amiga.

The Claude/Cursor hardware suite passed on the A4000TX with MUI 5, in the
isolated fixture agents-1794607649. It restored production at 1920 x 789.
Twenty-six host test groups passed. The macOS bundled GUI and stdio MCP smoke
test passed. Live inference for the two new providers remains unverified.

The packaged macOS application also passed written Start, Stop, restart and
window-close tests against a synthetic HTTP MCP bridge. These use actual
GUI button handlers and worker processes, with no cloud or Amiga dependency.

Both platform jobs in [desktop build 43522993207](https://github.com/SkiltonUSA/Termic-Amiga/actions/runs/43522993207)
passed their portable suite, packaging, bundled GUI/MCP smoke test and written
Start/Stop/restart/close test. Windows ran on a GitHub-hosted Windows runner;
a physical Windows 11 PC connected to this Amiga has not been tested.
The Windows artifact ZIP was downloaded and its integrity and executable /
_internal layout checked. No model credentials were used in CI.

The tested native build was installed with checksum verification and backup
at `SD032G:Dev/Termic/Backup/agents-1794610294`. GUI CRC32 4FBA275C,
worker 0EE89984, MCP B3344EDF. Installed MCP handshake, 15 tools and the
default-disabled gate passed. Production geometry and settings were restored.
The Mac desktop app was installed and its running relay connection verified.


## Proxy connection recovery

The installed proxy was subsequently found stopped with an opaque MCP
TaskGroup error. The original nested exception was not recorded, so its exact
cause is unknown. Transport failures now reconnect with bounded backoff and
show a readable status. Partially initialized MCP contexts are closed before
retry. The running proxy retains its consumed job ID across reconnects.
Regression tests cover failed initialization cleanup, interrupted-job replay
prevention, retry backoff, Stop during retry, lock release, fatal input errors,
HTTP status classification and an actual refused localhost connection.
The packaged GUI test now starts with an unavailable synthetic Amiga and
simulates a second disconnection after connecting, before Stop/restart/close.

All 18 portable proxy test groups passed after this change, as did the local
macOS bundled startup/MCP and expanded GUI connection-recovery tests.

[Recovery build 43526908696](https://github.com/SkiltonUSA/Termic-Amiga/actions/runs/43526908696)
passed on macOS and Windows, including the expanded packaged GUI recovery
checks. The installed Mac app was updated with a local backup and reconnected
to the actual Amiga bridge. The new Windows download passed archive integrity
checks. Claude and Cursor live authentication remains unverified.


## Claude subscription authentication completed

The user refreshed Claude's browser login. Claude Code then reported a
Claude.ai Pro login and passed a real model/MCP smoke test. The authenticated
Amiga acceptance subsequently passed GUI task submission, source reading and
writing, native compilation, conversation resume, Stop while waiting,
read-only enforcement and path-traversal rejection. The generated program was
compiled but not run. This supersedes the earlier expired-Claude-login result.
The live transcript recorded the actual read_source, write_source and build
calls. The resume check examines only the new turn's response text.

Claude emits the same session ID on many events. The relay now saves it once
per turn, avoiding redundant Amiga file writes, and rejects a changed ID
within a turn. A subprocess protocol regression test covers repeated IDs.
Cursor browser sign-in and authenticated Cursor execution remain pending.

[Session update build 43529096729](https://github.com/SkiltonUSA/Termic-Amiga/actions/runs/43529096729)
passed portable, packaged MCP and desktop lifecycle/recovery checks on macOS
and Windows. The updated Mac app was installed and restarted after restoring
the production Amiga workspace and removing the temporary helper. The Windows
archive was downloaded and integrity-checked. Cursor sign-in is still pending.

## Cursor subscription authentication completed

Cursor browser sign-in is now saved in the proxy's dedicated configuration.
The first authenticated smoke test exposed missing MCP discovery: the CLI
did not load the adapter from the custom CLI configuration directory.
Registering it in the dedicated workspace's `.cursor/mcp.json` fixed the
failure. The regression test checks discovery configuration at subprocess
launch and cleanup after both successful and failed turns.

The real Cursor smoke test then called list_sources successfully. On the
A4000TX, authenticated acceptance passed GUI submission, read_source,
write_source, native VBCC compilation, conversation resume, Stop while waiting,
native read-only enforcement and path-traversal rejection. The resulting
Hunk executable was compiled, not run. Settings, clipboard, assign and the
production window were restored. This supersedes the earlier pending-Cursor
results. All three host providers have now passed authenticated Amiga tests.

All 18 portable proxy tests, the rebuilt macOS GUI/MCP smoke test and packaged
connection-recovery/Start/Stop/restart/close checks passed. The Mac application
was backed up and updated with the MCP discovery fix.

[Cursor MCP build 43543665677](https://github.com/SkiltonUSA/Termic-Amiga/actions/runs/43543665677)
passed portable tests, packaging, bundled MCP and desktop lifecycle/recovery
checks on both macOS and Windows. A physical Windows 11 connection to this
Amiga remains untested.

## Persistent CLI beneath Files

The right sidebar now retains Files above a CLI panel with an adjustable
roughly half-height split. CLI, ARexx and MicroPython command entry stays
visible alongside the editor or agent view. The Build / CLI tab keeps the
larger mirrored job log. This is captured command execution, not a PTY for
interactive full-screen shell applications.

The focused written hardware acceptance passed on the A4000TX with the final
GUI and worker: Return-to-run, successful output, native exit code 20, output
replacement and clipboard copy, source staying visible, one character typed
exactly once, save/undo/save restoring the original source, and resizing from
1400x650 to 1920x789. The test restored the production preferences, clipboard,
assign and window. Both captured layouts were read back and inspected.

The run exposed and verified fixes for click-to-focus after TextEditor was
unlocked, saving an undo back to its original imported text, and completion
being published before buffered command output reached the log. The worker
now flushes output before publishing its result, and the GUI reads the log
once more after observing completion. All 33 portable tests and the final
68k cross-build passed.

The verified GUI and worker, matching sources, ReadMe and AmigaGuide were
installed after staging, checksumming and backing up the previous files.
Production reopened at 1920x789. Installed GUI: 123340 bytes, CRC32
`C4EC0264`; worker: 69284 bytes, CRC32 `820A3498`. The backup is
`SD032G:Dev/Termic/Backup/cli-panel-1794624848`.

The historical CLI captures are archived locally. See the
[current documentation gallery](screenshots.md) for the current UI.

## Live host-agent feedback

Codex, Claude and Cursor now forward buffered text deltas during generation.
Real authenticated smoke checks against a synthetic tool endpoint observed
396 Codex deltas, 180 Claude deltas and 460 Cursor deltas. Text reached the
mailbox before completion in all three cases, the start/end markers each
appeared exactly once, and each provider called list_sources. These smoke
checks validate real provider events; their tool endpoint uses synthetic
source data rather than the Amiga filesystem.

The portable suite passes 38 tests, including chunk batching, final-message
reconciliation, wrong-thread filtering, duplicate Cursor flushes, Claude text
versus tool/reasoning deltas, transport failure, buffer limits and tool ordering.
The standalone TextEditor native regression preserves a sentence split across
two inserts exactly.

Repeated live updates exposed a native reply-file publication failure. The
proxy now removes an acknowledged reply before publishing the next request,
so it does not poll an old reply during replacement. Native publication also
uses a shorter temporary basename: the stop-marker temporary filename had
exceeded the classic 30-byte filename limit. The mailbox order regression
checks that reply removal happens before each new request.

The written A4000TX acceptance passed with text visible while the worker
remained busy, exact joining across partial-text boundaries, stable clipboard
selection (including when the job completes), catch-up after selection
release, tool start/return markers and
final completion without duplication. Stop after partial output published its
marker successfully and rejected further text. Production settings, assign,
clipboard and window geometry were restored. The refreshed Mac bundle passed
GUI/MCP smoke and Start/Stop/reconnect/restart/close checks.

The historical live-feedback capture is archived locally. See the
[current documentation gallery](screenshots.md) for the current UI.

The final GUI and worker were installed with matching source files, ReadMe
and AmigaGuide, after staging and checksum verification. Installed GUI:
124144 bytes, CRC32 `4C9A117E`; worker: 69496 bytes, CRC32 `15796181`.
The rollback backup is
`SD032G:Dev/Termic/Backup/live-feedback-1794668662`. The production window
reopened at 1920x789, and the Mac proxy bundle was backed up and updated.
This supersedes the earlier completed-message-only display limitation.

[Live feedback build 43608154271](https://github.com/SkiltonUSA/Termic-Amiga/actions/runs/43608154271)
passed portable tests, packaging, bundled MCP and desktop lifecycle/recovery
checks on macOS and Windows. The Windows archive passed integrity and
executable/dependency-layout checks. A physical Windows 11 connection to the
Amiga remains untested.


## Agent execution and live hardware queries

The shared native dispatcher now provides system_info, run_arexx and
run_program for direct API and host-agent profiles. All 38 portable tests
passed, including read-only enforcement, tool schemas, ARexx file access,
path rejection, and build permission invalidation after edits or failures.
The worker, GUI and MCP programs cross-built for 68k. The Mac proxy bundle
passed its GUI and stdio MCP smoke test.

The written hardware acceptance passed ARexx output and syntax-error status,
native VBCC build-and-run, nonzero program exits, failed-build diagnostics,
preservation of the previous executable, refusal to run a stale build,
live hardware queries and cooperative Stop. Testing caught and corrected
RX treating a quoted filename as inline ARexx and the build script exiting
or losing its failure status before displaying compiler diagnostics.

Authenticated Codex acceptance then queried the actual hardware, wrote an
ARexx script containing the detected CPU and memory values, executed it,
and returned its output and exit code. This ran in an isolated fixture
through the real relay and existing host login. The test verifies the worker
log, saved script, transcript and completion status. No credentials were
copied to the Amiga.

At this stage the new execution tools had been exercised live with Codex.
Claude and Cursor shared the dispatcher and passed portable adapter tests;
the subsequent execution checks are recorded below.
Direct API execution and a physical Windows 11 connection remain untested.
See [Agent execution](agent-execution.md) for the synchronous run limits,
cooperative Stop and New conversation requirement after upgrading.

The subsequent `accept_build_agent.py` check used the installed worker and
an isolated C task. Authenticated Codex read the deliberately broken source,
received the real compiler failure, corrected the source, rebuilt and ran
Program exactly once. Native log ordering, captured output, exit code zero,
final source and the Hunk executable all passed verification. The Mac proxy
was restored after the check; existing user tasks were not edited.

All 17 shipped prompt introductions now describe ARexx execution, build/run
and hardware queries, with read-only restrictions. The eight native test
groups passed, including prompt limits and preservation of custom overrides.
The importer reproduced the updated defaults byte-for-byte from the desktop
source. User-customised prompts remain unchanged.

[Execution proxy build 43619273350](https://github.com/SkiltonUSA/Termic-Amiga/actions/runs/43619273350)
passed portable tests, packaging, bundled MCP smoke tests and desktop
lifecycle/recovery checks on both macOS and Windows. Download links are in
[AI Proxy setup](ai-proxy.md). This does not establish a physical Windows 11
to Amiga connection test.


## Session saving, Cursor operation polling and Stop cleanup

Long profile IDs could make a session filename and its temporary save share
one truncated 30-character name on the target filesystem. Such IDs now use a
short stable filename, with room for temporary and backup suffixes. Ordinary
short IDs retain their existing filenames. Boundary, provider-separation,
known-hash and replacement-save tests passed.

A live Cursor build check received MCP request timeouts and issued repeated
tool calls. Cursor now starts one native operation and collects its result
with `await_operation`, using polls of at most 20 seconds. Pending requests
return the existing operation ID. Completed results remain available for the
current task; poll cancellation does not cancel or repeat the native action.
Read-only restrictions and the native tool budget still apply. A provider
cannot finish successfully while its operation result remains uncollected.

Stopping the failed fixture exposed a second defect: the default VBCC
Ctrl-C handler could exit during file I/O without releasing worker resources.
A native control probe reproduced the abrupt exit; the replacement handler
latched cancellation and returned normally. The written Stop-during-build
acceptance then verified cancellation, exit status 20, and removal of both
public ports, the relay request and the task lock on the final worker.

All eight native test groups and 27 portable proxy tests passed, including
real stdio MCP polling, duplicate requests, cached results, cancelled polls,
read-only enforcement, task limits and cleanup. The rebuilt Mac bundle passed
GUI/MCP smoke tests and desktop reconnect, Start, Stop and close acceptance.

Authenticated Claude and Cursor then both passed the hardware-to-ARexx and
C repair/build/run checks using the final candidate worker. Each C check
required exactly one failed build, one repaired build and one execution.
Native logs, saved sources, captured output, Hunk headers and exit status were
verified independently of the model's report. Cursor completed operations
lasting longer than a minute by polling, with no repeated native builds or
executions. Temporary profiles were removed and original settings restored.
These checks supersede the earlier Claude/Cursor execution verification gap.
Direct API execution and a physical Windows 11 connection remain untested.

The verified native GUI, worker and MCP binaries, matching changed source
files, ReadMe and AmigaGuide were installed after checksum validation and a
rollback backup. The production window reopened with its control port active.
The installed worker is 76056 bytes, CRC32 `6C8D75FC`. Original Amiga profiles
were checked against their pre-test state; no fixture worker ports remained.
The Mac proxy was backed up, replaced with the tested bundle, and confirmed
ready with an idle relay.

[Provider reliability build 43630569708](https://github.com/SkiltonUSA/Termic-Amiga/actions/runs/43630569708)
passed portable tests, packaging, bundled MCP smoke tests and desktop
lifecycle/recovery checks on both macOS and Windows. Updated downloads are
linked in [AI Proxy setup](ai-proxy.md). The Windows archive passed integrity,
executable-header and bundled Python/Qt layout checks. Windows hardware
connectivity remains outside this automated verification.


## Packaged task pickup and bridge mailbox recovery

A subsequent production task timed out waiting for the host before any
provider connection or native tool action. Earlier authenticated hardware
checks dispatched jobs from the source helper; the packaged desktop checks
covered connection lifecycle but did not exercise pending task pickup.

The shell-based existence check could receive a capture filename or an
unrelated bridge error. It has been replaced with validated directory and
file operations. A two-client read control failed with the old transport;
all 20 reads passed with the replacement. A separate native-file probe
verified checksum, publication, readback and deletion. Reading a running
worker's exclusively opened log also reproduced an unrelated READFILE error
interrupting CHECKSUM. Only read-only verification is retried, never the
write, rename or native execution.

The packaged acceptance now presents an actual synthetic request through
MCP, injects malformed directory and unrelated checksum replies, verifies
ordered acknowledgements, and requires the packaged worker to report a
missing provider executable back to the simulated Amiga. This needs no
account or model access and runs in both desktop CI jobs. All 35 portable
proxy tests passed locally. Native binaries are unchanged by this fix.

The reported production task then passed through the installed Mac app's
normal idle mailbox pickup. The previous conversation and transcript were
backed up; a fresh conversation loaded the current native tool schema.
Hardware detection, source save and exactly one ARexx execution completed
with captured output and exit status 0. The earlier transcript remained
intact. This exercises the previously missing packaged-app-to-hardware path.
Private task contents and hardware transcripts are not public fixtures.

The final installed Mac bundle matches the tested build. The app is running,
the production task is in Review with exit status 0, its lock is gone, the
relay is idle, and the native GUI remains active. The worker checksum is
unchanged. [Mailbox recovery build 43641003631](https://github.com/SkiltonUSA/Termic-Amiga/actions/runs/43641003631)
passed all 35 proxy tests, packaging, bundled MCP smoke, packaged mailbox
acceptance and desktop lifecycle checks on macOS and Windows. The current
downloads are linked in [AI Proxy setup](ai-proxy.md). A physical Windows 11
to Amiga connection remains untested.

## Activity follows the latest line

The activity viewport used a conditional follow check and mixed TextEditor
pixel positions with line counts. Replacing content could leave the cursor
at the start, allowing a subsequent show/layout to return there. Activity
now moves the cursor to EOF and asks TextEditor to reveal it after loading,
appending or replacing content, and after the initial window opens. Selected
text still holds incoming updates until the selection is released. Typing
focus is not moved away from the input field.

The synthetic native MUI regression in `test_activity_scroll.c` checks long
content loading, following after manual scroll-up with an unchanged cursor,
appending, replacement, reopening, input focus preservation and short text.
It runs through `accept_activity_scroll.py` without opening production task
files or changing settings. The eight portable native test groups passed.
The GUI and regression probe cross-compiled with VBCC.

All native scroll checks passed on the Amiga's installed MUI/TextEditor
classes. The tested GUI, matching sources, ReadMe and AmigaGuide were
installed after staging, checksum verification and a rollback backup.
The GUI is 126304 bytes, CRC32 `A694DF95`. Production reopened at its original
window geometry and AI Proxy was restarted. No worker or proxy code changed.


## Proxy transport latency

A nine-frame physical Amiga benchmark used four pings, four synthetic text
updates and one source read, without cloud inference. The previous transport
had a median round trip of 3.80 seconds. With negotiated alternating reply
files the median was 1.55 seconds, about 59% lower (2.4 times faster). Repeating
the legacy mode against the candidate worker gave 3.91 seconds. These are
short local transport measurements, not end-to-end model response timings.
The fast run used no shell calls during the measured exchanges, versus eight
for the legacy run, and reduced directory calls from 73 to 54.

The proxy checks idle tasks every 0.5 seconds instead of two seconds, and
coalesces live output for 0.2 seconds instead of one second. Messages still
use checksum verification, strict sequence/ID checks and no automatic replay.
The native protocol rejects invalid reply slots before invoking tools.
Older hosts and workers retain the `.out` exchange. Both modes passed the
packaged worker acceptance; all 36 portable proxy checks and the native
protocol checks passed locally.


A repeat on the installed worker measured a 1.73-second median and then
saved and executed a synthetic ARexx script successfully through the fast
mailbox. An earlier attempt overlapped app autostart and was discarded;
the repeat held exclusive proxy ownership. The installed app also picked
up and completed a synthetic Codex task through the new reply mode.
The updated native worker is 76380 bytes, CRC32 `6C934D91`; it and the Mac
proxy were installed with rollback backups. The activity-scroll GUI remains
unchanged. Physical Windows-to-Amiga connectivity remains untested.

[Fast reply build 43644759972](https://github.com/SkiltonUSA/Termic-Amiga/actions/runs/43644759972)
passed all 36 portable proxy tests, packaging, bundled MCP smoke, both
legacy and slot-based packaged mailbox tests, and desktop lifecycle checks
on macOS and Windows. Updated downloads are in [AI Proxy setup](ai-proxy.md).
Final checks confirmed the installed Mac app matches the build, the worker
matches its deployed checksum, the GUI remains active, and the relay is idle.


## Batched mailbox checks

A further host-only optimization shares directory listings within each
message operation. Response and Stop polling use one fresh snapshot. Initial
upload checks are combined, but publication still requires a fresh listing
and checks Stop again after checksum verification. Cleanup refreshes the
snapshot after every deletion. No snapshot survives into another message.

The same nine-frame hardware benchmark used 35 directory calls instead of
56 and measured a 1.40-second median, versus the preceding installed run's
1.73 seconds. A synthetic ARexx save and execution also passed. These short
transport samples vary with bridge load and do not measure AI thinking time.
All 39 portable proxy tests passed, including new Stop-during-upload,
snapshot-refresh and pending-request preservation checks. The rebuilt Mac
bundle passed both mailbox modes, MCP smoke and desktop lifecycle acceptance.
The Amiga GUI and worker require no update for this change.


The repeat using the installed worker measured a 1.36-second median with
37 directory reads and passed the ARexx save/run check again. The native
worker and activity-scroll GUI are unchanged. The Mac proxy was replaced
with the tested bundle after a rollback backup.

[Batch-check build 43652953017](https://github.com/SkiltonUSA/Termic-Amiga/actions/runs/43652953017)
passed all 39 portable proxy tests, packaging, bundled MCP smoke, both mailbox
modes and desktop lifecycle checks on macOS and Windows. Final local checks
confirmed the installed app matches the tested build, the proxy is running,
the native binaries retain their previous checksums and the relay is idle.
Downloads are updated in [AI Proxy setup](ai-proxy.md). A physical Windows
to Amiga connection remains untested.

## Task workflow and development services

The portable suite passes 72 tests, including ASan/UBSan checks for persistent
queue serialization/recovery, allocation failures, review conflicts and interrupted
reverts, compiler locations, syntax modes and protected file names. The proxy
suite passes 47 tests. The rebuilt macOS bundle passes its GUI/MCP smoke, both
mailbox protocols and reconnect/Start/Stop/window-close acceptance.

On the physical 68060, the written execution suite passes ARexx, MicroPython,
native build/run, actual nonzero exit codes, stale-run rejection, failed-build
preservation and cooperative cancellation. Native Git branch creation/list/switch
passes on the long-filename project volume. A native host-Git request reads its
Amiga task sources through the relay and commits them into an isolated host
worktree without changing the host's original checkout. That acceptance uses a
local synthetic repository; it does not push or open a GitHub PR.

The dependency checker detects the installed CPU, AmigaOS, MUI 5, TextEditor,
SDK, MicroPython, Git, ARexx and AmiSSL requirements. Editor recolouring preserves
text, cursor, dirty state and Undo on the installed TextEditor class. Written MUI
checks cover accepting/reverting agent changes and creating/saving a scratchpad.

[Workflow proxy build 43671383900](https://github.com/SkiltonUSA/Termic-Amiga/actions/runs/43671383900)
passed the 47-test suite, packaging, bundled MCP smoke, both mailbox modes and
desktop lifecycle checks on macOS and Windows. The tested macOS bundle was
installed with an independent rollback copy. A physical Windows-to-Amiga
connection remains outside that CI acceptance.

A fresh isolated installation on the Amiga passed original SDK archive checks,
SDK/UI extraction, compilation of all five native programs and `TermicCheck`.
The written Kanban acceptance covers startup pause, ordered execution, failure
pause, explicit resume without replaying a failed entry, Done/Archive/Restore,
queue reorder/removal and clearing completed history. Review accept/revert and
scratchpad creation/save also passed in that installation. A second GUI launch
is rejected before changing the running installation's assign or preferences;
the hardware regression checks both the assign and original window identity.

The full queue regression was repeated with the final native-built GUI and
worker after repairing completion publication. A deterministic observer test
fails with the previous port-before-result ordering and passes with final
state, flushed output and result published before unregistering the worker.
The GUI now counts consecutive absent-worker polls and waits for registration
to disappear even when a result is already present. Time spent compiling no
longer consumes the missing-result grace period.

The process-monitor task also reproduced a native build that outlasted the
old 180-second proxy budget. The updated proxy completed a 298-second native
build with exit zero. A deliberately early `Quit 0` now fails with a structured
error and leaves the old executable unchanged; BuildProject must publish its
fresh completion receipt after promoting Program.new.

The Process Monitor task completed the actual native queue workflow: reviewed
source updates through agent file tools, queued VBCC compilation and self-test,
Review, acceptance of all six audited files and Done. The self-test enumerated
and sampled the physical Exec task list, rejected self/stale/dependency failures,
restarted its authenticated disposable service through the shared state machine,
and cooperatively stopped it. It never signalled an unrelated process.
All six remote source checksums matched the audited host files.

The read-only report detected the 68060 and ZZ9000 AutoConfig graphics/shared
RAM boards. Its live task data stays private. The synthetic MUI window opened,
resized to 1200 by 650 and 1000 by 580, and closed normally; both screenshots
were inspected. The task's review journal was empty before marking it Done.
Host tests also cover the actual UI control handler, including selected service,
confirmation, dependencies and ownership changing before restart.

CPU percentages are statistical VBlank samples. Per-process memory is partial
Exec tracking plus stack capacity, not RSS or a complete heap measurement.
Dependencies require opt-in service definitions. The installed legacy ZZ9000
firmware has no supported ARM task/load/private-heap API; those fields remain
unavailable, and no firmware/reset operation was attempted.

The final live-window check exposed selection scrolling as Exec moved tasks
between Ready and Wait lists. The monitor now orders its copied inventory by
address outside the scheduling/interrupt locks. Its queued native build,
disposable-service self-test, review and Done flow passed again. The installed
live window retained the selected row during refresh; its private screenshot
was inspected. The final monitor is 34844 bytes, CRC32 `44F08E90`.

The tested platform and monitor were installed with separate rollback copies.
Existing projects/preferences were preserved, and the new Process Monitor
project/task received missing AGENTS, CLAUDE and Termic skill guidance without
replacing project-owned files. Production window geometry was restored and
the AI Proxy restarted. The installed dependency checker reports zero missing
requirements.

The final native LHA and pinned AmiPkg entry passed upstream schema validation,
client parser/resolver/CPU constraints and a fresh host copy-plan installation.
The expected validator notice concerns the explicitly reviewed AmigaDOS pre/post
scripts. Those SDK/UI scripts and dependency checks also passed the earlier
fresh installation on the actual Amiga. The standalone monitor LHA passed its
archive integrity check and includes the tested binary, Workbench icon and source.

## Activity integration candidate (15 November 2026)

The native process monitor is now linked into TermicNative as View >
Activity / processes (Right Amiga I). The integration candidate cross-builds
without diagnostics for the workspace, standalone monitor and native
`tests/test_activity.c` harness. All 73 host tests pass, including CPU/memory
ordering, overflow boundaries, existing service-control guards and guide links.

The native lifecycle harness passed on the A4000TX: singleton opening,
selected-task retention through sorting, pause/resume, close/reopen,
timer/sampler cleanup and parent application survival. The full workspace
passed View-menu opening, resizing, closing and reopening Activity with real
Exec data. Synthetic normal, paused and resized screenshots were inspected.
The candidate adds no firmware changes or new runtime dependencies.
Native VBCC compilation also passed on the A4000TX. The resulting workspace
executable (181040 bytes, CRC32 `74230737`) was installed after backing up the
previous executable, source and guide. The installed version passed menu
opening, closing and reopening Activity without closing the workspace; its
live screenshot was inspected. TermicCheck reported zero missing dependencies.
The rebuilt local candidate LHA passed AmiPkg schema, parser/resolver, CPU
constraints and fresh host copy-plan validation, with the expected notice to
review the package's AmigaDOS installation scripts. This was an upgrade of the
existing installation, not a fresh target installation of that archive.
The published 0.1.0 Beta release has not been replaced by this candidate.

### Process column separators (15 November 2026)

Both the integrated Activity window and standalone Process Monitor now use
MUI's native multi-column list, title row and vertical bars. Numeric columns
align right; the process name column takes the remaining width. Both VBCC
cross-builds and the native lifecycle harness passed, as did all 73 host tests.
Synthetic screenshots confirm the separators and heading alignment at 1000
and 900 pixels wide.
The checked cross-built workspace (177624 bytes, CRC32 `DE846AB6`) and standalone
monitor (35304 bytes, CRC32 `BE523469`) were installed with rollback copies.
The installed Activity window passed opening, closing and reopening, and its
live screenshot was inspected. The Amiga-native compiler was not rerun for
this presentation change.

### Process Monitor menu and shortcut reference (15 November 2026)

Tools > Process Monitor now owns Right Amiga I; View > Activity / processes
remains an alternative entry without a duplicate shortcut. The in-app keyboard
reference, AmigaGuide, ReadMe and keyboard table document Right Amiga I and the
prompt-only F4 alternative. All 73 host tests and the VBCC cross-build passed.
The installed workspace (CRC32 `8DB7CB8E`) passed shortcut opening/closing.
Native menu and shortcut-reference screenshots were inspected. Automated mouse
menu selection did not open the window; mouse selection remains a manual check.
The prior executable and changed source/help files were backed up on target.

## 0.1.1 Beta monitor release (15 November 2026)

The optional ZZ9000 panel starts hidden in the integrated and standalone
monitors. The button shows/hides it and hidden panels do not query board/ARM
state. The native lifecycle harness verifies default visibility, show/hide,
reopening, sorting, pause/resume and sampler/timer cleanup. Synthetic screenshots
of both panel states, pause and resizing were inspected.

The earlier mouse-menu check is now superseded: a native input sequence from
`amiga/native/tests/click_menu.c` selected Tools > Process Monitor on the actual
Amiga, and the installed window opened, closed and reopened successfully.
This required no change to the menu event handler.

All 73 portable tests passed. The five native programs and standalone monitor
were cross-built with VBCC, installed with rollback copies, and their 0.1.1 Beta
version output checked on the Amiga. TermicCheck reported zero missing
dependencies. The existing TLS source emits an NDK timeval pointer-type warning
in this cross-build; authenticated direct-API execution remains unverified.
The standalone version output also now retains the initial T in Termic.

The native LHA and AmiPkg entry passed schema, resolver, CPU-floor, dependency
minima and fresh host copy-plan validation, with the expected installation-script
review notice. This was an upgrade on the target; a fresh Amiga installation of
this exact archive was not repeated. Physical Windows-to-Amiga testing remains
outstanding. The native direct-API credential file is empty, so no authenticated
API request was attempted. ZZ9000 telemetry/offload is not implemented by the
display toggle.

## 0.1.2 Beta workflow checks (15 November 2026)

All 74 portable tests passed, including unified-diff reconstruction and bounded
large changes, shortcut map validation, and queue worker limits. The five native
programs and standalone monitor cross-built with VBCC. The existing TLS timeval
pointer warning remains; no authenticated direct-API test was possible.

The native workflow fixture exercised shortcut Use/Cancel/Save/reload, independent
broadcast copies and their instructions, relay serialization, and two overlapping
native build workers. Both builds produced Amiga executables. A real input.device
mouse gesture moved a task from Review to Done and the persisted state was checked.
The board uses a local MUI pointer handler with a captured task path, destination
feedback and Esc cancellation. Native checks also covered cancellation, refusal of
manual Working transitions, and reserved-task protection. No synthetic agent
profile made a model request.

Synthetic captures of the board, shortcut preferences/reference, broadcast and
queue were inspected. Broadcast text imports explicitly apply light colours on
black; shortcut preferences use native columns. An unrelated bridge file-data
error interrupted the last queue capture after the other captures succeeded.
The fixture's successful completion and saved drop marker were recovered and its
binary checksum matched. The complete queue screenshot from the preceding run
was retained; production queue code was unchanged. Partial screenshot transfers
were rejected and retried, never treated as valid images.

The actual review window passed plain-text export checks in both unified and
before/after modes. The unified view uses green additions, red removals and blue
headers, with whole-file Accept/Revert operations. Large changes fall back to
replacement alignment without omitting file contents.

The LHA and AmiPkg entry passed schema, dependency minima/order, missing-dependency
rejection, CPU constraints and a fresh host copy-plan validation. AmiPkg reported
zero errors and its expected notice to review AmigaDOS installation scripts.
Physical Windows-to-Amiga use and authenticated direct-API execution remain
unverified. ZZ9000 information remains optional; ARM compute offload is not part
of this release.

The 0.1.2 upgrade was installed on the A4000TX after checksum verification of
rollback copies. All 24 updated files matched their staged CRCs. The five native
programs and standalone monitor reported 0.1.2 Beta; TermicCheck reported zero
missing dependencies. The normal workspace reopened at its original size, and
Tools > Process Monitor opened and closed successfully. User projects and
configuration were preserved. This was an upgrade, not a fresh target install.

## Proxy reliability and real agent workflow (15 November 2026)

All 83 portable tests passed, including 20 mailbox transport tests. The
proxy-focused subset passed all 56 checks. Added faults cover same-sized wrong
file bytes, file replacement between chunks, timeouts, incomplete uploads and
lost write/delete/rename acknowledgements. Assertions require single mutation
attempts, exact checksum verification and ID/sequence-matched replies. Four
recovery tests fail against the preceding relay implementation and pass with
this change. This demonstrates the tested recovery paths, not a diagnosis of
every earlier live bridge failure.

The rebuilt macOS desktop bundle passed its startup/stdio smoke test, legacy
and alternating-slot mailbox acceptance, and desktop start/stop/reconnect/close
checks. It was installed with a rollback copy of the previous app. No native
production executable changed; the installed Amiga version remains 0.1.2 Beta.

`accept_agent_workflow.py` and `tests/test_agent_workflow.c` exercised the real
production queue, worker, review and board functions in an isolated Acceptance
drawer through the installed desktop proxy. Codex authenticated with the Mac's
existing ChatGPT sign-in; no credential was copied to the Amiga. A saved Codex
profile was added while retaining the existing OpenAI/CLI defaults.

The agent read the fixture requirements, replaced the deliberately incomplete
`main.c`, compiled a native System Summary program with VBCC on the Amiga and
executed it exactly once. Both build and execution returned zero; the captured
output ended in `SYSTEM_SUMMARY_OK`. The generated source uses public Exec
interfaces to report library version and available Chip/Fast memory. It makes
no process, service or ARM hardware changes. Its source and native tool log were
inspected before accepting the file through the real review handler. The task
then reached persisted Done state, and the harness exited successfully. Ready,
coloured review and Done screenshots were inspected; these contain synthetic
task data and source, not the target's memory readings.

The harness invokes the real queue and review handlers through a control file;
this is not a manual mouse/keyboard test of the entire main window. The normal
workspace was reopened after the fixture, with no active worker or pending
request. Physical Windows-to-Amiga acceptance and authenticated direct API
requests remain outstanding. Host AI tasks remain serial.

To repeat the authenticated acceptance, compile `test_agent_workflow.c` with
the same GUI dependencies and embedded monitor used by `test_workflow_window.c`.
Compile `tests/inspect_chrome.c` as ChromeProbe. Keep the desktop proxy running,
use an editable native profile with ID `codex`, and supply a VBCC driver config
whose compiler, assembler, linker, headers and libraries use absolute target
paths:

```sh
python scripts/amiga/accept_agent_workflow.py \
  --binary /path/to/AgentWorkflowCheck --probe /path/to/ChromeProbe \
  --compiler-config /path/to/native-build.config \
  --output .context/agent-workflow-new
```

The output directory must be new. At Review, inspect the generated `main.c` and
`job.log`; put the source SHA256 from `review-ready.json` into `approve-review`
in that directory to continue. Approval is bound to the exact generated source.
Each run creates a separate target drawer and retains its generated program.

## Responsive native MUI workspace (15 November 2026)

The custom borderless title bar was replaced with native MUI/Intuition window
controls. The workspace uses a compact page selector below 800x500 and shows
Projects/Tasks plus Files/CLI beside the work page at larger sizes. Fonts now
follow MUI preferences. Large forms and auxiliary windows have native virtual
groups with automatic scrollbars. This is layout adaptation, not bitmap or
automatic DPI scaling.

`test_responsive_window.c` builds the actual workspace UI in a separate MUI
application with synthetic data. Its size/page matrix passed at 320x240,
340x280, 480x320, 640x480, 800x600 and 1024x800, including repeated transitions
between compact and wide layouts. All nine workspace choices were exercised;
unsaved source and instructions, dirty flags and the source cursor survived.
The editor Find field and CLI command field were checked inside the visible
window. Native borders and sizing gadgets were present. Agents, MCP access,
Kanban, queue, review, scratchpad, Git and the synthetic integrated monitor
also resized to 340x280. Large tables/forms use scrolling at this size.

The written host acceptance captured and inspected the compact editor, agent,
CLI and settings pages plus the 1024x800 workspace. A capture obscured by another
application was discarded; the final capture routine verifies foreground state
before and after transfer and requires all pixel rows. Screenshots contain
synthetic task text, model names and project paths. The tests resize windows
on the existing RTG screen; they do not switch Workbench display modes or
constitute a human test of native drag/zoom gestures.

All 83 portable tests passed. The workspace, standalone monitor and native
acceptance program cross-built. The installed workspace and 19 accompanying
source/manual files matched their staged CRC32 values, with a verified rollback
copy made before replacement. The new native-title workspace reopened, and
TermicCheck reported zero missing dependencies. Projects, credentials and
application configuration were retained. The standalone monitor was cross-built;
its separately installed project executable was not replaced in this update.
The native version remains 0.1.2 Beta; the published archive predates this UI.

To repeat the UI acceptance, compile `tests/test_responsive_window.c` with the
GUI dependencies, `TERMIC_EMBEDDED` and the process-monitor include directory.
Compile `tests/inspect_chrome.c` as the window probe, then run:

```sh
python scripts/amiga/accept_responsive_ui.py \
  --binary /path/to/ScalingCheck --probe /path/to/ChromeProbe \
  --output .context/responsive-ui-new
```

The output directory must be new. The fixture uses its own application identity
and Acceptance drawer; the normal workspace can remain open.

## Original workspace arrangement on MUI 5 (15 November 2026)

The screenshot reference is restored as Projects/Tasks on the left, the five
native MUI Title tabs in the centre, and Files above CLI on the right. The
header includes the version and Build, Run, Settings, About and Quit icons.
Task instructions sit beside the profile/YOLO/action controls below the
coloured activity log. Helvetica 13 and Courier 13 restore the earlier text
presentation, with MUI role fallbacks if those disk fonts are unavailable.
This supersedes the font choice and column order in the preceding update.
Native title, close, depth, size and zoom controls remain in use.

At compact sizes the cycle selector exposes all nine workspace panes; the
five work pages retain labelled native tabs. Hiding Title.mui directly left
empty tab outlines in the first hardware capture, so the tabs remain visible.
The final wide arrangement gives the agent controls enough room to display
the profile and YOLO values. Forms can still scroll on small windows.

The 83 portable tests passed. The native workspace, standalone monitor and
resize fixture cross-built without warnings. Hardware acceptance exercises
all nine panes from 320x240 through 1024x800, including repeated compact/wide
transitions and preservation of unsaved source, instructions and cursor.
The fixture also checks column order, tab notification/selector synchronization
and the visible right edge of the agent controls at 1024x800. Captures use
synthetic data; the normal workspace is not the screenshot fixture.

The complete hardware run passed, including 340x280 auxiliary windows and
the integrated monitor. Final 340x280 and 1024x800 captures were inspected.
The installed executable and four source/manual files matched staged CRC32
checksums. A verified rollback copy was retained, the native-title application
reopened, and TermicCheck reported zero missing dependencies. Testing resized
windows on the existing RTG screen; it did not change Workbench display modes.
The native version remains 0.1.2 Beta, and the published release archive has
not been replaced by this development build.


## Live MUI development workflow (16 November 2026)

The real application exposed a gap in the earlier size fixture: requesting
340x280 after a wide view left the live window at 347x280. The fixture called
`workspace_layout()` itself between input passes, whereas the production loop
only did so for returned action IDs. The production loop now reconciles layout
after draining MUI input and before waiting. It adds no timer or idle polling.

`accept_agents.py --editor-workflow-only` runs the actual workspace binary in
an isolated installation. It uses native mouse and keyboard input rather than
calling layout or build functions directly. The hardware run passed:

- Exact source replacement and Save from the focused editor.
- Native header Build and Run icons, producing and executing a 68k program.
- Compiler failure with the previous Program retained byte for byte and the
  build-success marker removed, followed by successful repair/build/run.
- Actual 1024x800 and 340x280 window dimensions; the compact Save icon and
  F6/F7 shortcuts work after live resizing.
- F2 returns from both CLI and Files to the already selected Editor tab.
  These shortcuts passed without a production change.
- Shift-F3, CLI Return execution, displayed output and clipboard copy.

The host runner now closes native windows normally, waits for the application
port to disappear, verifies uploaded checksums, and requires complete streamed
screenshots with foreground checks. Test evidence can use a separate output
directory. Native screenshots of successful execution, compiler failure, the
compact CLI and source editor were inspected. The normal workspace's ENV
preferences, clipboard, assign and window geometry were restored, and the
previously running AI Proxy was restarted. No model request was made.

The workspace and native fixtures cross-built without warnings, and all 83
portable tests passed. The final workspace binary matched the hardware-tested
fixture executable by CRC32 and size. This supplements the previous geometry
matrix with coverage of the production input loop; it is not a human test.

To repeat on an idle Amiga with a screen of at least 1024x800, stop the AI Proxy
and leave input devices idle. Supply the current cross-built applications,
`inspect_chrome.c` probe and MicroPython runtime. Compile `inspect_ui.c` to
`.context/inspect-ui` for clipboard preservation, then run:

```sh
python scripts/amiga/accept_agents.py --editor-workflow-only \
  --gui /path/to/TermicNative --worker /path/to/TermicAgent \
  --mcp /path/to/TermicMCP --probe /path/to/ChromeProbe \
  --micropython /path/to/micropython --output .context/editor-workflow-new
```

The successful run writes `editor-workflow-passed.json` and `restored.json`.
The test requires the installed VBCC SDK and uses absolute compiler paths to
avoid changing system toolchain assignments.

The deployed executable and GUI source matched their staged checksums, with a
verified rollback copy retained. Termic reopened with its native title bar and
TermicCheck reported zero missing dependencies. The version remains 0.1.2 Beta;
the published release archive is unchanged.

## Compact Projects and Tasks action rows

Projects now has one row of three icons (New, Rename, Import Folder), and
Tasks has one row of five (New, Rename, Kanban, Queue, Mark Done). The buttons
use 24x24 frames with hand-drawn 16px glyphs and full hover labels. Other
workbench toolbars retain their existing sizes.

The native MUI acceptance matrix passed from 320x240 through 1024x800,
including repeated compact/wide transitions. It checks the expected button
counts, shared top edge, non-overlap, pane containment and hover help, alongside
existing source, cursor and dirty-state preservation checks. Compact Projects
and Tasks screenshots and the wide workspace were captured on the Amiga with
synthetic content and visually inspected. All auxiliary-window size checks
also passed. This is automated hardware verification, not a human test.

The fixture suppresses DOS requesters in its own process so optional preferences
do not block it when the normal workspace is closed. The host runner checks
the relay using an absolute installation path and retries transient screenshot
probe failures up to three times, retaining foreground and complete-row checks.
A first capture run encountered a bridge command error; the subsequent complete
acceptance run passed. The workspace and native fixtures cross-built without
warnings, and all 83 portable tests passed.

The installed executable and five accompanying source/manual files matched
staged checksums after replacement. A verified rollback copy was retained,
Termic reopened successfully with its native title bar, and TermicCheck
reported zero missing dependencies. The version remains 0.1.2 Beta; the
published release archive is unchanged.

## Direct source editing and Editor-frame Save

The Editor frame now includes a Save icon beside Find/Next at both compact
and wide sizes. Clicking the source text allows direct editing. The filename
shows an asterisk while changes are unsaved; a read-only caption and disabled
Save icon identify a locked workspace or an unreadable file. F8,
Right-Amiga-S and Project > Save remain available.

The native input acceptance clicked into the source editor and typed real
key events without clipboard insertion. It verified that the file on disk
remained unchanged before Save, that clicking the Editor-frame icon saved
exactly the typed bytes, and that the previous contents survived in `.bak`.
Screenshots of the unsaved and saved states were inspected. The same run
passed source replacement, F8 Save, compact Editor Save, sidebar navigation,
wide and compact build/run, compiler-error recovery preserving the previous
program, and CLI execution/copy. The isolated test restored production
preferences, clipboard, assignment and window geometry. No AI request was
made. All 83 portable tests passed, and native cross-builds had no warnings.

The size/page matrix also passed from 320x240 through 1024x800, checking
Save-button containment, unsaved filename state, read-only disabling and
click-to-focus restoration after unlocking. The two search actions now have
distinct symbols: Find uses a magnifier, and Find Next uses a down arrow with
explicit hover help. Their existing search behavior is unchanged.

The final build with distinct search icons passed the complete native layout
acceptance and its screenshots were inspected. The installed executable and
five matching source/manual files were checksum verified, a rollback copy was
retained, and Termic reopened successfully. TermicCheck reported zero missing
dependencies. The version remains 0.1.2 Beta; no release archive was replaced.

## Single agent-control row below task instructions

The Files helper footer and redundant Agent profile caption were removed.
The profile selector keeps its natural text width on the left. YOLO and
four action buttons align to the right on the same row below Task Instructions.
The four buttons are equal 22x22 squares matching the native selectors' height,
with 16px symbols, equal two-pixel gaps and full hover labels. Projects and
Tasks retain their existing 24x24 buttons.

The final native size/page matrix passed from 320x240 through 1024x800,
including repeated compact/wide transitions. Updated geometry checks verify
selector heights and alignment, button dimensions, row containment and the
position below the instructions. Existing buffer, cursor, unsaved-state and
sidebar checks also passed. Compact and wide synthetic screenshots were
inspected. The native workspace and fixtures cross-built without warnings.

The YOLO selector now contains its label in both states, "YOLO Off" and
"YOLO On", with no separate caption. A final focused native run repeated
all workspace views and row/state checks at 320x240, 340x280 and 1024x800.
All passed, and the compact and wide screenshots were inspected. Horizontal
selector padding was reduced to retain the full labels and button spacing.
The guide clarifies that this toggle adds native profile launch arguments
and has no effect on API or proxy profiles.

The final executable and six source/manual files were installed with CRC32
verification and a rollback backup. Termic reopened successfully, and
TermicCheck reported zero missing dependencies. The native version remains
0.1.2 Beta; the published release archive was not replaced.

## 0.1.3 Beta AmiPkg release (17 November 2026)

Rebuilt TermicNative, TermicAgent, TermicStorage, TermicMCP, TermicCheck and
ProcessMonitor with VBCC for 68020, including a fresh TLS object. All six
outputs have Amiga Hunk headers and the 0.1.3 Beta version string. Both
Workbench icons specify a 262144-byte stack. All 94 portable tests passed.
The native archive includes the MUI 5 layout and editor changes previously
verified on the A4000TX, plus pinned SDK and MicroPython inputs.

Upstream AmiPkg authoring validation reported zero errors and the expected
pre/post-install-script review warning. The scripts were reviewed. The real
AmiPkg parser, resolver, version comparator and recipe planner passed under
ASan/UBSan, including dependency order/minima, missing-dependency rejection,
68020 CPU floor, copy-plan execution, byte identity, blank credentials and
archive hash checks. Both LHA archives passed integrity testing.

Companion Mac and Windows proxy artifacts come from successful GitHub Actions
run 44218789237 at source commit 207eccaa92f5284435a4b238b615b38e254e4aa7.
Both platforms passed portable tests, bundled GUI/MCP smoke tests, reservation
and mailbox tests, and desktop startup/reconnect/stop checks. Their displayed
proxy version remains 0.1.0 Beta; native Termic has its own version number.
These builds connect through Amiga-MCP port 55110.

The bridge was paused during release preparation. A fresh on-Amiga install,
execution of these newly versioned binaries and AmigaDOS pre/post scripts
were not repeated. Host staging validation does not establish installed
system-library versions or authenticated API operation. The AmiPkg JSON is
published as a pinned entry for catalog review, not submitted to or signed
into the public AmiPkg catalog. Existing installation drawers are refused
by its fresh-install preflight; use the documented backup/upgrade procedure.

### 0.1.4 Beta release packaging (18 November 2026)

All six native programs were rebuilt with VBCC for 68020. Their Hunk headers
and 0.1.4 Beta version strings were checked; the AmigaGuide and monitor About
text use the same version. All 100 host tests passed.

The main LHA contains the pinned original Tiny 2.1 model/runtime and notices,
MicroPython, the SDK archives, native binaries and source. AmiPkg validation
reported zero errors and the expected pre/post-script review warning. Its
actual C resolver and recipe planner passed dependency order/minima, CPU-floor
and missing-dependency checks under ASan/UBSan. A fresh host install tree
matched the copy plan, had blank credentials and retained the correct original
Tiny model hash. LHA integrity and the experimental checkpoint ZIP CRC checks
passed. SHA256SUMS pins all five downloadable packages/metadata files.

The trained Termic candidate and its resumable checkpoint are separate backup
assets, excluded from the install recipe and default model. Their limitations
remain documented in the candidate model card: 31/71 unseen answers correct
and incomplete float/reference parity. Host proxy binaries are unchanged from
0.1.3 and are linked from that release.

No target connection or installation was attempted during this packaging run.
Physical acceptance of offline tasks, the Processors tab and fresh-install
AmigaDOS scripts remains pending. The other hardware-validation session was
not interrupted. A package validation pass is not a physical Amiga test.


### 0.1.4 Beta documentation gallery (18 November 2026)

Captured 22 native views from the production MUI widgets on the physical
Amiga, plus the Mac proxy's built-in screenshot fixture. The gallery covers
Tiny selection/profile, the workspace, Codex/Claude/Cursor, MCP preferences,
prompts, shortcuts, About, Kanban, queue, review, broadcast, Processors,
optional ZZ9000 details and three 340x280 views. Images were visually inspected.
All data are synthetic; Tiny inference and live process sampling were not run.
The native application and release packages were not replaced.

The capture runner verifies transferred fixture bytes, foreground windows,
complete screenshot rows, source preservation and Tiny's default selection.
The shortcut reference rejected an oversized geometry request; resuming at its
native size passed. Broadcast was retaken with light instruction text. Only
its first line is visible in the retained capture; the fixture now colours
each line, with a final multiline retake still pending.

MultiView opened the current guide. Its long requested ARexx port name was
truncated; the fixture now uses a short name. A subsequent attempt timed out
on ChromeProbe front after a window-resize request. The gateway auto-paused,
and guide cleanup could not be verified. No further target commands were
sent through an alternate connection. The user was asked to inspect/close
the guide or reboot and restart AmigaBridge. Guide capture remains pending;
the revised helper leaves MultiView at its native size and checks foreground
through window enumeration. That revised guide path is not yet validated.

All 100 host tests passed in the configured Python environment; fixture
cross-compilation and Python syntax checks passed. An initial run with the
system Python lacked the MCP dependencies and was rerun in that environment.
These checks do not establish release installation or model inference.

### Native MUI 5 guide update (18 November 2026)

The user requested a native MUI 5 help window. Help now reads the local
Termic.guide inside Termic, with chapter selection, Contents, Index, bounded
Back history, previous/next chapter controls, related-topic links and
Find/Find next. The body uses light text on black with soft wrapping. The
same file remains compatible with external MultiView. No additional MUI
classes or system libraries are required beyond the workspace dependencies.
The bounded reader handles the shipped guide's nodes, formatting and local
links; it rejects executable/external link directives.

All 101 host tests passed under the configured Python environment. The new
ASan/UBSan test covers malformed nodes, duplicate IDs, missing targets,
unsafe directives, control bytes, size limits and all 27 shipped chapters.
The native MUI fixture passed chapter selection, related links, Back,
previous/next, successful/missing searches, close/reopen, read-only content,
source preservation and resizing to 900x650 and 340x280. The inspected final
screenshots confirm the black background and visible navigation icons.
Small layouts use native scrolling for controls that do not fit.

The earlier guide capture block is resolved by the native MUI reader; it no
longer launches or resizes MultiView. The Broadcast retake now shows all three
instruction lines. The gallery contains 26 current screenshots including the
new guide, its Tiny chapter and compact view.

The existing hardware installation was 0.1.2 Beta. Its affected files were
backed up under Backup/mui-guide-1795016458 inside the application drawer,
and their CRC32/lengths checked before replacement. All 89 files in the
separate guide-update kit were verified in staging and after installation.
The kit contains the new GUI, matching 0.1.4 workers, source, documentation
and the pinned original offline Tiny runtime/model. Projects, Config, SDK,
startup files and system libraries were not replaced. The original 0.1.4
release archives/checksums remain unchanged; the update is a separate LHA.

The installed application launched and its Help key opened the MUI guide.
TermicCheck passed with zero missing dependencies: dos.library 47.30,
muimaster.library 21.227, TextEditor.mcc 15.56 and AmiSSL 5.27 were detected.
Termic and its guide were left open. This validates help and installation;
Tiny inference, cloud execution and fresh AmiPkg installation were not part
of this follow-up. Automated checks do not replace human interaction testing.

## 0.1.5 Beta package validation (22 November 2026)

The full native kit consolidates the post-0.1.4 CLI, preferences, MUI guide
and Tiny assistant updates. All six native programs were rebuilt for 68020;
Hunk headers and 0.1.5 Beta version strings were checked. All 132 host tests
passed, including new recovery/concurrency checks and the existing proxy/MCP
suite. Both native-kit and standalone-monitor LHA integrity checks passed.

The pinned AmiPkg entry passed upstream schema validation with zero errors
and the expected AmigaDOS script-review warning. The upstream C parser,
dependency resolver and recipe planner passed under ASan/UBSan, including
version minima/order, missing dependencies, CPU rules and a fresh host copy
plan. The staged tree contains the original pinned Tiny model and blank
credentials. SHA-256 values are published with the release.

The CLI screenshot is from the earlier physical 0.1.4 post-release widget
acceptance; it illustrates the same CLI implementation included in 0.1.5.
This release packaging run did not install or execute the new package on the
physical Amiga. Its AmigaDOS pre/post scripts and installed dependencies
still require target acceptance. The separate Mac/Windows proxy executables
remain the older published binaries; the new recovery logic is in source.

## 0.2.0 Beta release packaging (22 November 2026)

Six native programs were rebuilt with 0.2.0 Beta version strings. All 137
native/host tests passed, including five release-policy cases; the proxy's
97 portable checks and packaged GUI/stdio, mailbox and desktop lifecycle
checks passed. The Mac app reports 0.2.0 and its local signature verifies.

The separate Amiga-MCP package uses upstream commit
`994292aa2043edb77ff1079bf09de3519fd40225` (version 0.1.0 Alpha).
All 13 upstream tests passed. The packaged executable passed a five-client,
24-call HTTP MCP check against an isolated synthetic backend, with correct
reply routing, one hardware transaction at a time, paused startup and
reservation takeover/release. Defaults remain 64 sessions and 32 queued calls.
The running gateway and physical Amiga were not changed by these tests.

The native LHA and AmiPkg entry passed upstream validation and the host fresh
copy/dependency plan. The public staging area contains only the six approved
downloads/checksums. PNG checks cover the Mac ZIPs, native LHA contents and
nested SDK archive listings. No screenshot assets are included. The exact
0.2.0 installation still requires physical-Amiga acceptance. Mac packages
have ad-hoc signatures and are not Developer ID notarized.

## Readable colours, Workbench launcher and Guide (22 November 2026)

Current source was cross-compiled and installed on the development Amiga after
0.2.0 Beta publication. The existing release archives were not replaced.
All 143 host/native tests passed, including shared-palette conversion, guide
link styling and single-column contents, missing-assign preflight and source
archive exclusion of documentation images.

The target's 24-bit Workbench screen reported no available exclusive colour
pen. The editor now uses shared screen pens, with readable fallback colours,
instead of depending on TextEditor's exclusive RGB pen allocation. Native
captures confirm visible source syntax, CLI output, Files and agent activity
on black. Colours may approximate the requested RGB values when the screen
palette is full; the orange Guide link colour appears amber/yellow on this
screen. The parser styles only validated local link labels and restores body
text colour afterwards; Tiny's plain documentation lookup is unchanged.

The production-widget gallery passed on the physical Amiga using synthetic
projects, tasks and process rows. CLI acceptance exercised both command input
methods, protected history and unsent drafts. Guide acceptance exercised
Contents, Index, Back, related-topic navigation, chapter selection, search,
close and reopen. Captures were inspected for readable text; reviewed images
are in the [documentation gallery](screenshots.md), outside release staging.

The development installation moved to `SD032G:Termic-Amiga`, with matching
`Termic:` assignment. Configuration files were checksum-compared across the
move; the previous application files are backed up on the target. The native
`Termic Amiga` launcher resolves its sibling executable without requiring that
assign beforehand. Its 64x56 transparent Workbench ColorIcon and drawer icon passed native
validation, including colour-image metadata, transparency, frameless rendering
and the 262144-byte launch stack. The normal and selected artwork passed host
bounds checks under ASan/UBSan; the installed icon was inspected on Workbench. The updated application
opened without a volume requester and `TermicCheck --gui` passed with zero
missing dependencies (MUI 21.227 / TextEditor 15.56).

A CLI acceptance attempt initially encountered an unassigned `Termic:` volume.
The assignment was restored and the requester cleared before rerunning the
successful test. The runner now checks `Assign LIST` before starting CLI jobs
and fails early when the installed assignment is absent.

Release-policy validation passed for the six unchanged 0.2.0 downloads,
including archive contents, checksums and the AmiPkg pin. Documentation PNGs
are allowed only under `docs/screenshots/`; `.gitattributes` excludes that
directory from source archives. Installers and release assets still reject
all PNGs.

## 0.2.1 Beta packages and Windows download (22 November 2026)

Seven native programs, including the new Workbench launcher, were rebuilt with
0.2.1 Beta version tags. The kit now extracts as `Termic-Amiga` and contains the
64x56 transparent colour launcher icon, updated Guide and contrast fixes.
The old `TermicNative.info` launch icon is omitted. The AmiPkg recipe copies
the application and drawer icon, preserves its fresh-install preflight, then
regenerates icons at the actual installation path.

All 143 host/native tests passed. Upstream AmiPkg authoring validation reported
zero errors and the expected AmigaDOS-script review warning. Its C parser,
dependency resolver and complete file-copy plan passed ASan/UBSan, including
the new launcher and parent drawer icon. LHA integrity and the seven-asset
release policy passed, covering all ZIP/LHA contents, nested SDK listings,
checksums and the exact AmiPkg archive pin. PNGs remain documentation-only.

The separate Mac Proxy is the unchanged 0.2.0 Beta binary. Its 97 portable
checks and packaged GUI/stdio, mailbox and reconnect/Start/Stop/close tests
passed again. The Windows x64 Proxy is the unmodified artifact from successful
[CI run 45086711499](https://github.com/SkiltonUSA/Termic-Amiga/actions/runs/45086711499)
at `a2e518adf2776eeca8f475d66c43db6798870d25`, which ran those checks on
Windows. Its artifact SHA-256 was compared with GitHub's recorded digest
before promotion to `Termic-AI-Proxy-Windows.zip`; it includes the executable
and complete `_internal` directory.

The separate multi-client gateway remains upstream 0.1.0 Alpha at
`994292aa2043edb77ff1079bf09de3519fd40225`, with unchanged package bytes.
All 13 upstream tests and the packaged five-session/24-call test passed again
against an isolated synthetic backend. The live bridge was not restarted.

The UI changes and icon were verified on the physical Amiga in the preceding
development build. This exact 0.2.1 kit's full fresh install and AmigaDOS
pre/post scripts have host validation, not a physical fresh-install acceptance.
Mac packages remain ad-hoc signed; Windows acceptance is from CI, not a manual
Windows 11 desktop session. Component versions are stated separately in the
release notes instead of relabelling unchanged proxy or gateway binaries.

## 0.2.2 Beta offline release documents (23 November 2026)

README.txt and ABOUT-LICENSE.txt now accompany all five application archives
(native workspace, standalone monitor, Mac Proxy, Windows Proxy and gateway),
and are separate release downloads. README.txt is generated from the main
GitHub README with image dependencies removed and relative links expanded.
ABOUT-LICENSE.txt contains credits and the full GNU AGPL text; the gateway's
copy additionally contains its complete upstream MIT licence. Original
component notices are retained. Previous setup notes in host archives were
renamed Proxy-Setup.txt or Gateway-Setup.txt to avoid case-insensitive clashes
with README.txt. No signed application contents were modified.

All 148 host/native tests passed, including document generation, source-link
conversion, upstream licence preservation, document placement and proxy
payload preservation. The seven native binaries were rebuilt with 0.2.2 Beta
tags. AmiPkg authoring and the upstream C dependency/full-copy-plan checks
passed, including both newly installed documents. Release policy requires
nine assets and checks document presence in every ZIP/LHA as well as no PNGs,
archive integrity, checksums and the AmiPkg pin.

Mac Proxy checks (97 portable tests, packaged GUI/stdio, mailbox and desktop
lifecycle) and gateway checks (13 upstream tests and the packaged five-client,
24-call test) passed again. Every pre-existing entry in all three host ZIPs
was compared byte-for-byte with 0.2.1; only documentation was added or renamed.
The Windows executable/dependency payload is still from CI run 45086711499;
the ZIP itself has a new checksum because it now contains the documents.

Native, monitor and gateway build scripts generate the documents automatically.
The proxy packaging step puts them outside the signed Mac .app and beside the
Windows executable. CI now produces platform ZIPs containing these files and
runs the offline-document tests. Exact physical fresh-install acceptance of
the complete native kit remains outstanding; this packaging update did not
change the running Amiga or gateway.


## Clean installation drawer (2026-12-03, development target)

The development installation was migrated from 70 top-level entries to the
launcher and native icon, README.txt, ABOUT-LICENSE.txt, Projects and Program.
Supporting binaries, SDKs, source, configuration, relay files, old test builds,
logs and backups now live under Program. The original starter project was
moved into Projects/Starter; configured external project paths were retained.
All nine configuration-file checksums matched before and after migration.
The 64 MB project image also retained its checksum before it was mounted.
Replaced files were backed up and each rename was journalled locally.

The relocated launcher's target and native icon checks passed, as did
TermicCheck --gui with MUI 5 and TextEditor.mcc. The local LHA and AmiPkg
fresh-tree validation passed, alongside 150 host tests and native cross-builds.
No published release bytes were replaced.

After reconnection, native compilation and execution, CLI file access, CLI
working directory and caller restoration all passed using a fresh synthetic
project. Termic opened through the relocated Workbench launcher, and Help
opened the built-in MUI 5 Guide. The Guide's menu-path documentation correction
was installed. All nine saved configuration files still matched their originals
after launch. Termic was left open with no active worker and the clean drawer
visible; the gateway reservation was released.

The first build harness accidentally redirected worker output to build.log,
which the compiler also opens. AmigaDOS repeatedly retried the locked file;
this was a test harness conflict. Separate worker log names resolved it in the
fresh run. Recovery records and synthetic evidence remain host-local. The
large project-image check was also moved into a separate native process after
the synchronous bridge checksum exceeded its timeout.

The drawer icon explicitly shows all files, so README, licence and the two
folders appear with standard Workbench icons without extra .info clutter.
The regenerated native launcher/drawer icons passed on-target validation.

## 0.2.3 search, review and Shell recovery

154 host tests passed, including ASan/UBSan source search and partial-review
tests: nested paths, case matching, locations, exclusions, symlinks, binary
and size limits, cancellation, stale hunk rejection, missing newlines, journal
write failures, and a full 64-file review journal. All seven 68k binaries
cross-built with 0.2.3 Beta tags.

On the physical Amiga, `accept_command_recovery.py` verified the colliding
build.log case fails before compilation, a native C app builds and runs,
Stop interrupts an owned waiting Shell, a subsequent command succeeds and
a missing command retains its AmigaDOS exit code. No worker ports or .busy
locks remained. `accept_agents.py --search-review-only` verified a nested
search result opens the correct source, a line-referenced comment persists
without starting an agent, one change is accepted and another reverted, and
the review window resizes to 340x280 with its MUI viewport. Synthetic screenshots
were inspected. The suite restored clipboard, session settings, the Termic
assign and the production application's geometry.

The unchanged Mac Proxy payload again passed 97 portable checks, packaged
GUI/stdio, mailbox and desktop lifecycle tests. The unchanged gateway passed
13 upstream tests and the packaged five-client / 24-call ownership test.
Windows payload provenance remains its prior successful Windows CI build;
no new manual Windows 11 test is claimed. The exact complete AmiPkg recipe
still needs a physical fresh-install test. Cooperative cancellation cannot
guarantee termination of programs that ignore break signals.

The installed 0.2.3 build passed its launcher/icon and MUI dependency checks;
all nine recorded preference files retained their checksums. A rollback backup
was retained on the Amiga. `accept_release_smoke.py` streamed the unchanged
64 MiB project image through TermicCheck in a registered worker: CRC32 remained
4f3b0370. During that operation 132 gateway pings succeeded, with a maximum
observed round trip of 0.494 seconds. This measures that run, not a latency
guarantee. Offline Tiny guide lookup, project-file reading and model inference
all returned zero. The updated native Guide opened and closed normally, and
no worker or gateway reservation remained afterwards.


## Follow-up queue and recovery development build

The 0.2.4 candidate passed 165 portable tests on macOS, including queue
persistence/limits/receipt checks and simulated foreign, busy, paused and
unreachable gateway recovery. The packaged 0.2.1 Proxy passed its desktop
start/stop/reconnect and recovery-dialog checks against a synthetic gateway.

The physical Amiga MUI suite queued a message while a command was running,
sent messages in order, paused on failure, blocked Resume until the failed
entry was removed, and continued the remaining message explicitly. It also
refused a duplicate delivery with an existing receipt and reconciled a receipt
after GUI restart while keeping pending work paused. Task instructions and
profile selection were preserved. Native recovery displayed task state on a
black background at 340x280. Tests restored the production workspace and
preferences. This is automated acceptance, not a human usability sign-off.

Written suite: `scripts/amiga/accept_agents.py --messages-only` with the same
binary/probe/runtime arguments as the other isolated UI suites. Evidence is
kept outside install/release directories. The first AmiPkg attempt lost the
target connection during library inventory, before Termic installation. A later
run with the official client completed installation and resumed GUI acceptance
with the crash/reboot caveat documented below.
See [the installation status](amipkg-release.md#physical-installation-status).


## 0.2.4 production upgrade

On 3 December 2026, the A4000TX was upgraded to 0.2.4 Beta after the target
restarted and the idle reservation from the interrupted package test was
released. All 82 staged files were checksum-verified before replacement;
existing files were copied to `Program/Backup/beta-024-1796319266` and the
backups verified before each destination was replaced. Installed checksums
matched the staged bytes. The nine existing configuration files checked before
and after installation were unchanged.

TermicCheck reported AmigaDOS 47.30, muimaster.library 21.227 and TextEditor.mcc
15.56 with zero missing GUI dependencies. The launcher resolved to
`SD032G:Termic-Amiga/Program/TermicNative`; icon validation passed. Both the GUI
and worker reported 0.2.4 Beta, and the production window opened at 1000x700.
The root contained only Projects, Program, the launcher/icon, README.txt and
ABOUT-LICENSE.txt. Installation evidence is host-local under
`.context/release-0.2.4/install/`; screenshots remain outside release staging.


## Native AmiPkg 0.2.4 acceptance and caveat

The official pinned AmiPkg 0.7.11 client adopted existing TextEditor/AmiSSL
libraries, passed its dependency dry run, downloaded all 21,750,070 archive
bytes from the public release and verified SHA-256
`5b3f8e74bf3043425dcd772b380e26fce5a318d2a291f4f8907e11d4fe283cca`.
The exact published recipe installed 154 files into a fresh SYS:Programs drawer,
ran SDK/UI setup and passed all TermicCheck runtime/build checks and launcher
icon validation. No production project was relocated.

The initial fresh GUI raised `80000004` after the test sent a shutdown signal
immediately after detecting its window. Binary CRC32 was A504E40D, matching
production and the release. After a reboot, the production Guide worked; a
diagnostic build then opened its Guide and closed, and the unchanged release
executable passed with fresh workspace selection and isolated ENV settings.
The revised harness verifies an interactive Guide before closing through MUI.
At that point the original crash remained unexplained; this was qualified
acceptance, not an uninterrupted end-to-end run. The later controlled shutdown
investigation is recorded below.

The completed installer was resumed from its receipt, never rerun. Its Latin-1
log and an empty cleanup log exposed host test-harness readback assumptions;
those were corrected locally. The temporary installation and diagnostic binary
were removed, production's assignment was restored, and the gateway reservation
was released. Host-local evidence: `.context/amipkg-physical-024/passed.json`,
`install.json`, `install.log`, `checks.log`, `windows.txt` and the failure capture.


After production restoration, the version-aware installed-release smoke passed
all three offline Tiny checks: guide lookup, project-file reading and inference.
The 64 MiB project image retained CRC32 `4f3b0370`. During its background checksum,
129 gateway pings succeeded, with a maximum observed round trip of 0.662 seconds.
The native MUI Guide opened and closed, no worker remained and the test released
its gateway reservation. These are measurements from this run, not latency
guarantees. Evidence: `.context/installed-024/passed.json` and `guide.png`, outside
release staging.


## 0.2.5 cooperative shutdown regression

On 3 December 2026, native VBCC controls reproduced exit code 20 when Ctrl-C
was pending during a file read or write. The GUI's `_chkabort()` override
completed both operations, preserved Ctrl-C and an unrelated allocated signal,
and returned zero. The write check verified persisted bytes rather than relying
on the runtime's unbuffered `fputc()` return convention.

That override alone did not fix early external closing. A diagnostic trace
completed normal startup and all cleanup stages, but an external Ctrl-C sent
as soon as the window appeared raised `80000006` inside MUI window opening,
before the GUI event loop. An even earlier request also failed. The earlier
0.2.4 fresh-install test had reported `80000004`. These tests establish the
unsafe timing; they do not identify an internal MUI instruction defect.

External close helpers now use the dedicated Ctrl-F signal, which the GUI
handles after startup through its normal save-and-quit path. The singleton
port remains registered until MUI, timers and libraries have been cleaned up;
late close and refresh signals are cleared before returning to the Shell.
Ctrl-C handling in the normal event loop remains available.

The uninstrumented fix passed twelve native cycles before the version bump.
The exact 0.2.5 Beta executable then passed fifteen cycles: three each of
normal window close, close at port registration, close at window creation,
repeated close requests, and saving directly typed unsaved source while
repeated close requests arrive. Every GUI and timing helper returned zero,
no software failure appeared, and both the window and public port disappeared.
Production's assignment, ENV settings and app were restored after both suites.
All 165 portable tests passed. This is automated acceptance, not a human
usability sign-off.

Maintained suite: `scripts/amiga/accept_shutdown.py`; compiler/test procedure:
[GUI shutdown](gui-shutdown.md). Host-local evidence is under
`.context/startup-investigation/cooperative/` and
`.context/startup-investigation/beta-025/`, including binary SHA-256 identities,
completion journals and exact saved-source checks. Diagnostic failure captures
remain local and are excluded from release staging and archives.

The installed upgrade then checksum-verified 15 updated files and their
rollback copies at `SD032G:Termic-Amiga/Program/Backup/beta-025-1796337707`. GUI/worker versions, MUI dependencies,
launcher target, 64x56 Workbench icon and the clean six-entry root passed.
All nine checked configuration files were unchanged.

The installed 0.2.5 smoke passed offline Tiny guide search, project reading and
inference, plus native Guide opening/closing. The 64 MiB project image retained
CRC32 `4f3b0370`; 133 gateway pings completed during its background checksum,
with a maximum observed round trip of 0.624 seconds. Evidence is under
`.context/installed-025/`, outside release staging.

The new LHA and AmiPkg recipe passed upstream validation and the actual
client parser/resolver/planner checks with ASan/UBSan, including missing
dependencies, CPU minimum, fresh host file-copy plan, blank credentials and
archive hash. No new full native AmiPkg install is claimed for 0.2.5.
Mac proxy GUI/MCP-worker, mailbox and desktop recovery tests passed again.
The packaged gateway passed five-session/24-call ownership and serial routing
checks; all 13 upstream gateway tests passed. Windows executable payloads are
unchanged from the previously successful Windows CI build; their byte identity
was verified when refreshing bundled documents.

## Development candidate: Pi Git and bounded Tiny edits

The portable suite exercises real Git branch changes, dirty-file refusal,
committed-Pi-edit protection, merge conflicts and abort restoration in
synthetic local repositories. No GitHub writes occur in these tests.
The normal native build and the isolated MUI scaling fixture compile with
VBCC. The fixture preserves unsaved buffers across the size/page matrix.
Git and Pi utility windows have been checked at 340x280 and larger sizes.
Screenshots stay in local evidence directories outside release staging.

`accept_pi_git.py --offline` uses a disposable Pi checkout copied from the
existing public source clone. It tests the native Init/Status/Diff/Branch/
Checkout/Commit switches through A314, including a synthetic local commit.
It never pushes. Default mode instead tests a public network clone and fetch;
a disconnected Pi or DNS failure is a failed network test, not an offline pass.

`accept_tiny_edits.py` uses a worker compiled with isolated `TinyConfig/`
preferences. It checks read-only refusal, one explicit replacement, ambiguous
match/path rejection and the on-disk before/after review records. It does not
invoke neural inference or any provider. Portable tests additionally check
reverting the edit, cancellation and JSON/string limits.

These checks are candidate validation, not a new release or a claim that the
remaining implementation checklist is complete. Internet-backed GitHub
write operations and production deployment remain separate acceptance steps.

After Pi Wi-Fi restoration, the default `accept_pi_git.py` passed all eight
native operations, including a fresh public GitHub partial clone and fetch.
The preceding full clone reached its 180-second limit; its failure is retained
as evidence. No commits or pushes were made by the successful network test.
The candidate now retains Git history while fetching blobs on demand. A
portable real-Git test verifies history remains complete and current sources
are fetched correctly without eagerly fetching historical blobs.

`accept_pi.py --service --github-check --expect-github-unavailable` passed
status, indexing, Latin-1 search and the expected authentication-check refusal
on hardware. It does not claim a successful GitHub login. Portable tests cover
missing CLI, API failure, cancellation, repository push permission and PR
preflight leaving source files and commits unchanged on failure. The complete
portable suite passes 201 tests; all seven native executables build. Credentials
and account details are omitted from the shared authentication-check receipt.
The updated Pi utilities window, including Check GitHub login, passed the
native layout matrix and 340x280/680x400 captures; Git passed at 340x280/780x480.
All four captures were inspected. Compact dialogs use native scrollbars.
The fixture closed cleanly and released the gateway reservation.

After completing device login on the Pi, `accept_pi.py --service
--github-check` passed all four native operations: status, indexing, Latin-1
search and an authenticated GitHub request. Its `--project-root` option lets
acceptance use an already-mounted fixture drawer after a reboot. A separate
Pi check verified repository push permission, Git's credential helper and
the configured no-reply author/committer identity. An authenticated
`git push --dry-run` also passed with the source checkout unchanged. No
remote branch, commit or PR was created; actual push/PR acceptance remains
pending. Device-login instructions now explain the expected missing-browser
message on the Pi and how to finish the flow from another computer.


## Maximized Workbench startup

The native responsive-window fixture now verifies that the first window fills
Workbench, that the native zoom gadget restores a smaller window and returns
to the full size, and that both unsaved editors and the source cursor survive.
The existing 320x240 through 1024x800 size/page matrix remains in place.
`inspect_chrome.c` supports `zoom` for the paired visual captures in
`accept_responsive_ui.py`. Capture output belongs in `.context`, never a release.

Both the current feature candidate and an isolated build of the verified 0.2.5
source with only the startup-window change passed the physical native matrix.
The unchanged 0.2.5 source reproduced the installed executable's exact size
and CRC32 before preparing the isolated update. All 19 portable native tests
and the guide graph check passed. The first full-size Pi-relayed screenshot
exceeded the 60-second client deadline; gateway recovery confirmed the fixture
had closed successfully and the reservation was released. The complete 1920x800 capture succeeded with a bounded 180-second timeout
and was visually inspected. Pi-backed captures can use `--pi-ssh-config`
with the existing host adapter configuration; the image is copied through
restricted SSH staging, not installed on the Amiga.

The isolated update was installed with checksum-verified rollback copies.
The normal Workbench launcher opened it at 1920x800; the native zoom restored
a smaller window and returned to 1920x800. The dependency check passed.
The program, its matching GUI source, guide and native ReadMe were updated;
unrelated candidate features were not included in this production update.


### Interactive CLI and optional Pi Python candidate

The isolated native transport and MUI window acceptance tests passed on the
development Amiga: persistent variables/current directory, cooked history and
editing, Ask input, raw input, timed WaitForChar, oversized-input refusal, Stop,
MicroPython REPL and optional Pi Python 3 REPL. The latter reported Python
3.13.5. A314 PTY resize and interrupt, per-workspace sessions, unavailable-Pi
checks, private FTXT paste and closing a live Pi REPL also passed. The inspected
640x480 capture contains synthetic output only. These candidate changes have
not replaced the production application or published release downloads.

Runners: `scripts/amiga/accept_cli.py` and `accept_cli_window.py`; native fixtures:
`tests/test_cli_session.c` and `tests/test_cli_window.c` under `amiga/native`.
MicroPython is bundled with the application; Pi Python is optional and executes
on the Pi using Linux paths. Presence of PI0: and C:Pi is an availability check;
the subsequent A314 connection still has to succeed.


### MUI Guide link activation candidate

The previous reader coloured link labels but only supported navigation through
the topic selector and Open button. The candidate makes labels clickable and
supports Return at a link cursor, without treating plain matching text as a
link or navigating during a drag selection. Guide selection no longer copies
to the clipboard automatically.

`amiga/native/tests/test_guide_window.c` and
`scripts/amiga/accept_guide_window.py` passed on the physical Amiga with MUI 5
and TextEditor 15.56: shipped Contents links, topic selector, Back, keyboard
activation, wrapped/tab-indented text at an actual 340x280 window, scrolled
links, plain-text clicks, drag refusal and clean window shutdown. The inspected
640x480 capture uses an isolated documentation window. The shipped 28-node
guide graph and link-coordinate boundaries also pass the portable sanitizer
tests. The main installed Termic application and published downloads have not
been replaced by this candidate.

### Authenticated Pi gateway and MUI client management

The development Pi gateway now wraps the existing upstream queue with MCP SDK
OAuth/PKCE authentication. The persistent Mac adapter holds a private computer
grant outside the repository and forwards explicit client tokens independently.
The owner-triggered migration backed up the prior service, activated a timed
rollback watcher and confirmed the resulting paired receipt. The full Pi Zero
service restart took about three minutes. No second hardware backend was opened.

Physical acceptance verified three concurrent authenticated MCP sessions and
six Amiga task-inventory reads. Missing credentials at the Pi boundary and
explicit invalid credentials through the Mac adapter returned HTTP 401.
The gateway was idle with no reservation after verification. These are direct
transport checks, separate from the isolated UI fixture's synthetic clients.

`test_access_window.c` and `accept_access_window.py` passed approval restricted
to read-only, decline, revoke, forget, persisted reconnect and clean shutdown
through the real A314 owner channel. The latest 800x650 synthetic MUI screenshot
was inspected. The fixture uses a separate access database and deliberately
reports unavailable enforcement instead of claiming its fake clients control
the live gateway. During the rerun, setup paused on an uncertain response before
launch. After the owner confirmed responsive Workbench with no requester,
inspection found no test workers. The original reservation was recovered and
the completed run released it. Setup now records launch attempts and skips
directory creation when the directory already exists.

The portable proxy regression suite passed 127 tests. Targeted authentication,
owner-protocol, credential, installer, rollback and native protocol checks also
passed. A real HTTP test using the upstream gateway and simulated hardware
verified single-operation queueing across authenticated clients, read-only
denial, session ownership, revocation and session cleanup. All eight native
executables rebuilt with valid Amiga Hunk headers. The 28-chapter Guide and all
local links validated after the pairing documentation update.

The updated shared CLI transport passed a further physical MUI regression:
workspace sessions, field and keyboard input, resizing, Stop, Pi Python 3 and
shutdown. Its 640x480 black-console capture was inspected. The Mac proxy was
rebuilt with Python 3.14; its ad-hoc signature, Qt/thread startup, bundled stdio
MCP worker and offline adapter checks passed. These bundled checks did not use
Pi hardware or real credentials; live authenticated acceptance above used the
installed source adapter.

The installed gateway/adapter are upgraded; production native UI replacement,
frozen proxy distribution, physical Windows acceptance and full-machine reboot
testing remain separate outstanding steps. No release or repository push was
performed for this increment. ZZ9000 computing remains deferred.

## Effort selection candidate (5 December 2026)

The MUI General page now selects Codex/Claude reasoning effort per profile.
The written `accept_effort_window.py` fixture passed on MUI 5: Save, Use,
Cancel, legacy defaults, provider-specific cycles, resize and clean shutdown.
Its synthetic 1000x600 capture was inspected; preferences were isolated and
production profiles/window were preserved. MUI Cycle entries are init-only,
so provider switching uses separate cycles in a page group.

All 130 portable proxy tests and 28 targeted native/profile/relay/Guide tests
passed, including unsupported Codex effort rejection before turn creation,
resume overrides and old-proxy capability refusal. All eight native Hunk
binaries built. The rebuilt Mac proxy passed bundled Qt/stdio MCP smoke and
offline frozen adapter checks. The Amiga reservation was released after the
fixture closed. Evidence is local under `.context/features/effort/`.

These are candidate builds, not a production installation or published
release. Provider execution used simulated responses; no live billed Codex
or Claude inference was claimed. Installed Codex model metadata and Claude
CLI help were checked. Claude model/account caps still govern effective effort.
Windows shares the tested proxy code but was not physically tested this turn.

## Gateway discovery and pairing (5 December 2026)

The new proxy wizard passed written Qt tests for discovery result merging,
comparison-code display, approval, read-only grants, decline, cancellation,
closing during pairing, offline handling and preserving an existing grant.
Its synthetic screenshot was inspected. A real local multicast fixture was
advertised, discovered and withdrawn successfully. The Pi user service is
installed and confirms its advertisement through Avahi's established state;
the hardware gateway was not restarted. The Mac was outside the Pi's LAN,
so actual Pi-to-Mac multicast visibility was not claimed. Its saved Tailscale
connection returned the correct gateway identity through pinned SSH.

`accept_gateway_pairing.py` then passed against the real Pi and Amiga:
registration and PKCE over SSH, the MUI comparison-code check and approval,
a fresh SSH connection using the approved grant, refusal of a control request
under read-only access, revocation rejecting the existing session, removal of
the test client and clean owner-channel shutdown. The first run's fixture
mistakenly wrote JSON quotes around the expected code; the MUI comparison
correctly refused it. The harness now writes the literal code and monitors
fixture failure while pairing is pending. That expired test registration was
removed separately; production grants were preserved.

All 136 portable proxy tests, 24 native/Tiny/Guide regression tests, bundled Mac
Qt/stdio MCP smoke checks and the offline frozen-adapter checks passed. The
Tiny test harness explicitly references the shared Guide hit-test helper to
avoid an unused-function compile error in its headless translation unit.
The rebuilt Mac app is installed with a rollback copy. It is locally ad-hoc
signed, not Developer ID signed/notarized. Windows code is shared and covered
by portable tests; a physical Windows install and full Pi reboot remain open.
Evidence is under `.context/features/discovery/`, outside release staging.

The native development update was subsequently installed for the next launch:
TermicNative, TermicAgent, TermicCLI, TermicMCP, TermicStorage, TermicCheck,
Termic.guide and ReadMe. Every staged file and promoted file passed a CRC
comparison. Previous files remain under Program/Backup, and the before/after
window lists matched. No running Termic window was closed or relaunched.
The new MUI controls require saving work and reopening Termic. The final gateway
health check reported enabled, idle, zero queued work and no reservation.
This supersedes earlier candidate-not-installed notes for these binaries; it
does not claim a fresh AmiPkg install, new release, or unperformed Git/race tests.

## Measurements and profile defaults candidate (6 December 2026)

Added an optional Metrics source/limitations panel, Exec received/waiting signal
masks, explicit zero-sample N/A values and an observed-span label that does not
claim wall time. The physical telemetry fixture passed sampling, selection,
sorting, pause/resume, resizing, panel toggling and complete timer/sampler
shutdown. Its synthetic screenshot was inspected.

Added profile Review/Balanced/Deep presets, bounded per-profile default
instructions for API/host turns and explicit task-versus-profile prompt
insertion. Save/Use/Cancel retains its saved/temporary/draft semantics. The
first isolated MUI run passed these functional flows and resizing. Its capture
revealed a grey Instructions editor; the editor now joins the existing dark
palette path at construction, and the fixture asserts that configuration.

The full portable suite passed 276 tests with one skip before the final fixture
cleanup guard. All eight native binaries built. After adding direct API
instruction assertions and the cleanup guard, all 22 native tests passed.
The Guide graph and five monitor tests passed. No billed provider inference
was performed; the API integration tests use captured synthetic requests.

The second profile run paused the gateway on MakeDir, before uploading or
launching its app. No production binary was promoted. Inspection then found
that the profile/effort/Guide/pairing fixtures did not close the embedded monitor
timer before disposing their parent application. That cleanup is now present;
the profile/effort completion receipt is also written after teardown. This is
a possible cause of the later bridge failure, not a confirmed diagnosis.
The production workspace already closes the embedded monitor correctly.

After the maintainer confirmed Workbench was responsive, a second attempt
failed at the same MakeDir. Read-only inspection through the reserved gateway
showed a responsive Workbench and the existing completed fixture drawer.
The captured script output explicitly reported "already exists" and return code
10. The 33-character profile-options-window name was truncated to 30 characters,
so successive timestamps collided. FailAt 10 then stopped the script before the
bridge's completion sentinel, causing its uncertainty pause. This explains the
observed pauses; the separate timer-cleanup defect was still corrected.

The harness now uses a short hexadecimal nonce; portable tests verify the
classic component-length limit and distinguish names even after truncation.
The old reservations were recovered and released without replaying a job.
The full portable suite subsequently passed 279 tests with one skip, including
the new path regressions. The corrected physical profile run then passed presets,
instructions, both prompt destinations, Save/Use/Cancel, resizing and shutdown.
Its black Instructions editor screenshot was inspected. The gateway returned to
enabled, idle and unreserved before installation. Evidence is local
under `.context/features/telemetry/` and `.context/features/preferences/`.

The verified development update was installed for the next launch on 6 December:
TermicNative, TermicAgent, TermicMCP, Termic.guide and ReadMe. Every replacement
was staged and CRC-verified before promotion, then verified again. Previous
files remain under Program/Backup/features-1796598153. The window list was
unchanged, no user window was closed, and all acceptance reservations were
released. Save work and reopen Termic to load the new controls. No release,
version bump or GitHub push was performed.


## Combined project/task navigation — 6 December 2026

The candidate replaces the separate project/task lists with a single native
MUI list. The written `test_navigation_window.c` fixture uses isolated,
synthetic projects and duplicate task labels, exercising selection by drawer
path, collapse/expand without saving edits, failed-save refusal, project/task
creation, Kanban opening, status/rename refresh, MCP refresh, all nine compact
views, and teardown. `accept_navigation.py` drives it through the reserved
55110 gateway, retrieves screenshots over the existing Pi relay, and injects
real mouse and keyboard input. Recovery checkpoints avoid replaying a native
input whose response was lost. Captures remain outside release staging.

The first run passed the workspace behavior checks but stopped at a one-step
Intuition resize assertion. The fixture now waits for MUI's compact minimum
size recalculation and retries the requested geometry, as the existing size
matrix fixture does. A second run passed the compact layout and buffer checks
but caught a real disclosure-click failure that direct handler calls did not
catch. The editor was preserved. Disclosure handling was moved from the
window-level handler to a native Listview subclass's own handler. The third
run passed real mouse disclosure and Right-arrow expansion, preserving the
unsaved source and current task. Its test runner was safely resumed after a
duplicate acknowledgement error; acknowledgement publication is now idempotent
and has three portable regression cases. No failed candidate was installed.
All three synthetic screenshots were inspected, including the 340x280 panel.
The final receipt is `.context/features/navigation/physical3/passed.json`.

The portable suite passed 282 tests (one skip); all eight production Hunk
binaries built, along with the navigation, scaling, CLI, gallery, workflow
and agent-workflow fixtures. Guide validation and native portable checks also
passed. Local evidence is under `.context/features/navigation/`.

The passing development build, `Termic.guide` and native `ReadMe` were installed
for the next launch with per-file CRC verification. Before/after window lists
matched; the user's running Termic was not closed. Rollback copies are under
`Program/Backup/navigation-1796600866`; the installation receipt is
`.context/features/navigation/native-installed/passed.json`. No new release
was published, and no screenshots were copied into the installation.


## Workspace organisation controls — 6 December 2026

The Workspace panel (renamed from Projects & tasks) now has Active, Hidden,
Archived, All and Trash filters. Project and Workspace menus expose Hide/Show,
Archive/Restore and Delete/Restore from Trash. Delete is a confirmed,
recoverable classification: files stay in place and no disk space is freed.
Task archive interoperates with Kanban; project archive preserves child states,
and trashed work is excluded from the board.

The written `test_visibility_window.c` fixture isolates all data and tests
persistent flags, main-workspace versus whole-project scope, failed writes and
source saves, busy/queued children and live Shell refusal, retained unsaved
buffers, archive/restore, Delete cancellation/confirmation, post-requester busy
rechecks, Trash restoration, Kanban updates and 340x280 sizing. The first
physical run passed all checks, with synthetic organisation, confirmation and
compact screenshots inspected. A second run passed explicit project/task
names in the requester, including native Escape cancellation. The final
caption-only change to Workspace is included in the rebuilt binary and docs.

Portable checks passed 283 tests (one skip), including filter precedence and
Trash separation. The 23 native portable checks passed. Eight production Hunk
binaries and the affected UI fixtures compiled. Physical evidence lives under
`.context/features/visibility/`; no user project was hidden, archived or deleted
by these tests. Installation is included with the Workspace creation/details update below.


## Workspace creation and details — 6 December 2026

The sidebar now uses Workspace terminology, bold headings, >/< disclosure
arrows, indented tasks and a trailing [+] for adding a task directly to that
Workspace. Idle Ready suffixes are omitted. The duplicate name fields and
action rows were replaced by one bottom +, opening New Workspace / Add Task /
Edit Selected. Double-click and Workspace/Task Edit menus open details. The
form accepts a name, optional GitHub address, agent, task-local model and
description. Drawer names derive from titles; edits retain paths and queue
identity. Git preparation uses the existing Pi/A314 worker and never starts
an AI task, pushes or imports the entire remote tree onto the Amiga.

Written native coverage: `tests/test_workspace_form_window.c` and
`scripts/amiga/accept_workspace_form.py`. Synthetic fixtures isolate preferences
and source files. The first complete run passed URL/title behaviour, validation,
Cancel/Escape, creation, model persistence, editing, busy/save-failure refusal,
collisions, 340x280 resizing and shutdown; all four captures were inspected.
The first relocated [+] real-mouse test failed before installation. Its text
measurement used the shared RastPort's current font. Using the list object's
font corrected its position; the third run passed the same real mouse action
and complete flow. The fourth run passed unreadable-description
refusal and preservation of the open source file/cursor, along with the full
flow, real mouse action, native Escape, compact resizing and clean shutdown.

Portable suite: 284 tests completed, one skipped, including
repository/path validation and matching-profile model overrides; 24 native
portable checks passed. Native model selection was additionally exercised by
`test_profile_model_native.c`/`accept_profile_model.py`, without credentials or
AI calls. Its first run caught missing-override fallback failure on the native
stdio runtime; switching the native existence check to DOS Lock/IoErr corrected
it. The second run passed default selection, saved overrides, profile isolation,
invalid-model refusal and the Codex profile path. Evidence and synthetic PNGs remain in `.context/features/workspace-form/`;
no screenshots are installed or staged as release assets. The final organisation regression run also passed. Native, Agent, MCP, Guide
and ReadMe were CRC-verified, backed up and installed for next launch; the
window list was unchanged. Rollback: `Program/Backup/workspace-1796607899`.
The installation receipt is `workspace-form/native-installed/passed.json`.
No new release or GitHub push was performed.

## Git source transfer and agent controls, 6 December 2026

The Pi Git worker now supports push, pull-back, merge/abort, PR merge and an
explicit upstream remote. Source transfer is a bounded text subset, with
byte-exact hex transport, per-file baselines, conflict preflight, recoverable
tracked deletions and an interrupted-import journal. A real Amiga/Pi round trip
passed Latin-1 and nested source transfer in both directions, conflict refusal,
deletion backups and final synchronisation. Compact Git/Pi MUI acceptance
passed; all four synthetic captures were inspected. Authenticated Pi GitHub
push/create/merge passed against a temporary test base in PR #1. Temporary
branches were removed and the production main branch was unchanged by the test.

Native before/after ARexx hooks passed successful execution, failed-before
refusal, changed-after refusal and read-only gating. Hooks also wrap explicit
Tiny handoff to a host profile. Codex session fork and original-thread resume
passed using synthetic conversations. Two real Codex turns through the Amiga
identified a synthetic attached image and saved distinct fork session IDs.
A first integration run found a heartbeat sequence gap: cancelling an in-flight
heartbeat could consume a sequence number before the final reply. Heartbeats
now drain before completion; interrupted publication leaves the mailbox broken
instead of sending a later frame. The repeated native image/fork run passed.

The profile/image MUI fixture passed Save/Use/Cancel, preset and destination
behaviour, provider gating, hook/fork/advice persistence, two-image selection,
third-image refusal, removal without changing the original, busy-task refusal,
340x280 resize and clean shutdown. Synthetic profile and image captures were
inspected and are in the documentation screenshot directory only.

Optional second opinions are bounded text-only children: no files, images,
MCP tools or recursive consultation, at most two per parent task, with timeout
and Stop propagation. Portable isolation/cancellation tests passed. An actual
Codex child returned a synthetic arithmetic answer and was archived afterward.
Claude's live acceptance reached its installed CLI but was refused because the
account's organization disables subscription access. No Claude live success is
claimed, and no credential was copied to the Amiga.

Evidence is retained locally under `.context/schedule/`: `transfer-native2`,
`git-ui-native`, `github-pi2`, `hooks-native`, `codex-fork`, `images-codex4`,
`agent-ui1` and `advice-host`. Fixtures use private acceptance drawers and the
reserved 55110 gateway; the user's running Termic window remains open.

The parallel/race fixture started two real native workers, observed both worker
ports concurrently, checked independent transcripts and saved session IDs,
completed the first task and observed automatic Stop of its sibling. Both
workers exited and durable host claims prevented replay. A preceding run found
a capability-publication gap: deleting host.json before rewriting it could make
a new worker choose the legacy protocol. Publication now stages and checks the
new record while retaining a fresh previous record across DOS renames. Native
readers apply the same freshness limit to both records. Interruption tests and
the repeated real scheduler/worker run passed (`race-native5`).

The final native Codex integration also passed an actual `consult_agent` call
followed by recognition of the selected synthetic image. The Amiga transcript
contained the second-opinion return marker, correct arithmetic and both image
colours; native completion returned zero (`advice-native`). No host credential
was transferred. The final portable suite completed 311 tests with one skip under both Python
3.15 and the CI-matching Python 3.14 runtime,
and the Mac/Windows-portable proxy suite passed 153 tests.

The Mac proxy was rebuilt as 0.2.5 Beta using Python 3.14, signed with Developer
ID and hardened runtime, and passed signature, bundled GUI/MCP, legacy and
parallel mailbox, recovery/reconnect/Start/Stop/window-close checks. The final
app was installed with a backup and left stopped; user settings were preserved.
It is not notarized: the configured notarization credential profile is absent.
The local native LHA and AmiPkg candidate passed upstream schema, dependency
order/minima, CPU floor, missing-dependency rejection and a fresh local copy
plan. PNG exclusion and package README/licence checks passed. These are local
development artifacts; they do not replace published 0.2.5 release bytes, and
the official fresh target install remains pending the user's saved-work
confirmation.

The Pi worker was redeployed with the final case-collision checks and an
automatic backup of its previous code/service unit. The installer confirmed
that the user service is active and boot enablement is configured. This is not
a claim that a full Pi reboot was exercised.

The final Git/agent increment was CRC-verified and installed for the next
Termic launch: Native, Agent, MCP, CLI, Storage, Check, Guide, native ReadMe and
the root README/licence documents. The window inventory was unchanged. Each
previous file is retained under `Program/Backup/schedule-1796614006`.
Receipt: `.context/schedule/native-installed/passed.json`. The active Termic
window was preserved; close/reopen after saving to load the new binaries.


### Screen-titlebar menus (7 December 2026)

`accept_native_menus.py` with the maintained `WorkspaceFormCheck menus`
fixture passed on the Amiga using the reserved 55110 gateway. The main bar
shows Workspace/Edit/Task/View/Tools/Settings/Help, while the Pi Rust dialog
inherits Workspace/Settings/Help. The fixture checks menu placement, disabled
Save, cancellation, real Right-Amiga-G/H, restoration of both windows and an
unsaved buffer after iconification, and clean fixture shutdown. Both synthetic
full-screen captures were inspected; they remain in local evidence, outside
release staging. Earlier interrupted input runs were inspected and closed
before the successful run; no production window was closed.

All eight production native binaries rebuilt. The portable suite completed
321 tests (one skip); the 25 native portable checks and Guide graph check also
passed. This is automated hardware acceptance, not a human manual test or a
new published release. MagicMenu interaction and other MUI menu appearance
settings were not separately exercised.

The next-launch TermicNative, Guide, ReadMe and generated top-level README/licence
files were installed with CRC verification and rollback copies. The before/after
window lists matched: the user's running Termic window was preserved. No release
assets or screenshots were installed.

### UI responsiveness and CLI repaint candidate (7 December 2026)

The idle input path no longer probes four on-disk task markers on every menu
refresh. Menu state uses local jobs, registered worker ports and the in-memory
queue; command handlers retain their existing filesystem busy guards before
saving, launching or changing task data. An external marker can therefore leave
a command enabled, but the action still refuses the locked task.

CLI polling handles at most 16 messages per session per input round and rearms
its signal if messages remain. Status-only messages do not dirty the terminal.
TextEditor contents/cursor updates use Quiet batching and unchanged display
text is not re-imported. Scrollback/selection holds the displayed snapshot until
the user returns to the bottom or types; terminal output continues to be parsed
into the bounded model. Programmatic ANSI cursor movement does not enable that
hold. The main loop no longer polls/paints the CLI twice around Wait().

The native app and extended CliWindowCheck build with VBCC for 68020. All 25
portable native tests passed, including Guide links. The physical fixture adds
message-budget/signal checks, external-lock write refusal, menu timings,
scrollback, selection and cursor-home updates to the existing real Shell,
workspace-switching, resizing, Stop and Pi Python checks. The final physical run passed scrollback, selection, resize while reading,
cursor-home updates, existing Shell/keyboard/workspace/Stop/Pi Python checks
and clean shutdown. The synthetic black-console screenshot was inspected.
Two earlier runs exposed fixture ambiguity and resize following the cursor;
those were resolved before the final run. A transient gateway cleanup error
was recovered with the saved reservation, without relaunching the test.

On the final run, 200 old filesystem menu checks took 196 ticks (3.92 seconds);
200 new in-memory checks took one tick (0.02 seconds) at 50 Hz. This measures
the menu checks on this machine, not whole-app frame rate. The external-lock
write guard passed. Evidence is in `.context/ui-latency/accept-4/`.

Installed for the next launch with CRC verification of TermicNative,
Termic.guide and the three changed installed source files. The existing
production window and its Shell were preserved. Rollback copies are under
`Program/Backup/ui-speed-<timestamp>`; local installation evidence is in
`.context/ui-latency/install/`. This is an unreleased development update to
the 0.2.7 installation: the published archive and AmiPkg receipt were not
rewritten. AmiPkg integrity checks will report these five development files
as locally modified until replaced by a versioned package.

### RAM view cache and incremental CLI candidate (7 December 2026)

The follow-up candidate patches changed CLI text spans and removes expired
scrollback rows, rather than re-importing all retained text for each update.
Formatting/comparison still occurs in memory; MUI may redraw its visible area.
This is not a claim of pixel-only painting or a measured whole-app speedup.
Generated console/Activity/Build edits no longer accumulate undo history.

Log readers share the active snapshot and skip content reads when source
metadata is unchanged. Appended job logs check their prefix and read new bytes;
changed transcripts, truncated logs and replacement files are reloaded.
Recent snapshots and directory catalogues use eight RAM slots, up to 2 MiB
of payload per instance. Source files and durable logs remain on disk.
Every recorded directory is validated before a catalogue is reused; explicit
Refresh and build completion bypass the catalogue. Normal exit removes the
instance's cache; missing or invalid RAM data falls back to source reads.

All 26 portable native tests passed with address/undefined-behaviour sanitizers
on the new C tests. A 10,000-byte log plus a five-byte append required 133 bytes
of reads (two 64-byte prefix anchors plus the new tail); an unchanged poll read
zero content bytes. Tests cover replacement, truncation, a rename gap, RAM
reuse, eviction, corruption, nested-directory invalidation and unavailable
cache fallback. The generated-text patch test preserves 120 history rows while
replacing the seven-byte prompt line.

The physical fixture checks exact exported CLI text after cursor/colour/erase
operations and 160 output rows, followed by log updates, RAM restoration,
catalogue reuse/invalidation and cache cleanup. Its initial append step exposed
an existing target C-runtime issue: `fopen` modes `a`, `ab` and `r+b` returned
ERROR_INVALID_LOCK, while `rb`, `wb` and native DOS MODE_READWRITE worked in an
isolated probe. The fixture now appends through DOS; the cache reads through
`rb`. Local probe evidence is `.context/ui-cache/io-probe.log`.

The final physical run passed all cache/patch checks and the existing Shell,
workspace-switching, keyboard/paste, history/selection, resize, Stop and Pi
Python regression checks. Its RAM drawer was removed on shutdown and the
user's pre-existing console port set was unchanged. The synthetic 640x480
black-console screenshot was inspected. Evidence is in
`.context/ui-cache/accept-3/` (including `view-cache.txt` and `passed.json`).
The earlier interrupted staging operation was inspected and recovered using
its own reservation before continuing; no uncertain launch was replayed.

Installed for the next launch with CRC checks of the native binary, Guide and
seven matching source/header files. Existing files were backed up and verified
before replacement; the new cache headers had no prior installed copies.
Rollback drawer: `Program/Backup/ui-cache-1796688236`. Local evidence is in
`.context/ui-cache/install/`. The running production window and Shell were
preserved. The initial staging transfer failed before any production write;
inspection confirmed an idle gateway and absent staged binary before resuming.
This remains a development update to 0.2.7: the published release and immutable
AmiPkg receipt were not changed, so integrity checks report the modified
managed files until a versioned package replaces them.

### Scheduled work and Pi Git review (8 December 2026)

The development candidate adds explicit native schedules and a Pi Git review
form. It does not claim full desktop parity; remaining work is tracked in
[the implementation sequence](plans/desktop-parity.md).

All 27 portable native tests and 92 Pi tests passed. The new schedule tests
cover calendar boundaries, missed repeats, backward clock changes, durable
claims, serialization limits and invalid definitions. Real Git tests cover
selective files/hunks, stale patches, conflict-side selection, unresolved
commit refusal and Latin1 patch round trips. GitHub query argument tests use
synthetic responses; they are not live GitHub acceptance.

The physical Git review form passed request serialization, validation,
640x480/340x280 resizing and clean shutdown. Its black patch editor was
captured and inspected. A stale validation banner on reopening was corrected
and the final candidate passed a fresh form/capture run. The same fixture
verified the schedule window's corrected sizing. Local evidence:
`.context/desktop-parity/git-ui-2/`. Interrupted staging was inspected before
resuming; the gateway was idle and the test had not launched.

Native TermicAgent then ran Prepare, Stage, Unstage, Stage, Commit staged,
History and Conflicts through A314 to a synthetic Pi repository. The selected
file was committed; the second file remained unstaged. No push or GitHub
mutation occurred. A transport interruption between the commit and history
was inspected using the original reservation. The completed commit was not
replayed; history and conflicts were submitted separately and passed.
Evidence: `.context/desktop-parity/pi-git/` and `finish-pi-git.log`.

The final Pi worker, including Latin1 hunks and `git_review: 1`, is installed.
The installer backed up the previous worker and service configuration. Its
first readiness read fell in the service startup gap; later inspection and
receipt-only continuation confirmed readiness without restarting it again.
Evidence: `.context/desktop-parity/pi-install-final/`.

The final physical schedule run completed two native builds and a Tiny
documentation follow-up, preserved the task instruction, and checked pause,
dirty-buffer deferral, interrupted claims, archived targets and timer cadence.
The first fixture exposed an unsupported target-runtime date parser; explicit
fixed-format parsing replaced it. The next exposed a fixed-width button group
constraining the window, corrected with stretchable form actions. Visual
inspection then caught the list crowding the instruction editor. The final
layout gives the list less space and scrolls the fields independently of the
black instruction editor. Its visible editor geometry, 640x480 capture,
340x280 resize and clean shutdown all passed. The capture was inspected;
the pre-existing user Shell ports were unchanged. Evidence:
`.context/desktop-parity/schedule-7/`.

The final native binary, worker, Guide, Pi worker source and nine matching
native source/header files were installed for the next launch. All 13 files
were CRC-verified after replacement. Every existing file was backed up and
verified first, under `Program/Backup/parity-1796695559`; new headers had no
prior installed copies. The running production window and Shell ports were
preserved. Evidence: `.context/desktop-parity/native-install/`.
The Mac AI proxy GUI was restarted after gateway release; its new worker
reported ready for Codex, Claude and Cursor. This confirms reconnection, not
a fresh inference acceptance for each provider. The unrelated AmigaVision
transfer remained running.

This is a development update to 0.2.7, not a new release. Published archives
and AmiPkg receipts remain unchanged; managed development files will appear
locally modified to an integrity check. No screenshot was installed or put
in release staging.

## Workspace switching on the A4000TX, 14 December 2026

The 0.2.8-dev MUI Workspace fixture passed on the physical machine. With two
expanded synthetic Workspaces, each with a main row and one child task,
a full Active tree refresh called the fixture metadata reader 52 times.
Updating one visible task to Running called it five times. These counts measure
reader calls, not elapsed time or physical disk accesses. Archive and restore
also passed, with the affected row disappearing and returning.

The same run checked a real trailing [+] click, dialog cancellation, Workspace
and task renames, title and model persistence, busy and failed-save refusal,
the selected file and cursor after a task switch, fallback after file deletion,
Rust project creation, 340x280 layout and clean shutdown. The 1024x700 capture
used synthetic code and Shell output. The host suite passed 342 tests with
one skip. This check did not run an external AI provider or a real user task.

## 17 December 2026 development rebuild

The A4000TX ran isolated MUI 5 fixtures. The Workspace test covered file
tabs, a failed-save refusal, Quick Open, task switching, cursor restoration,
deleting a background file, shared Workspace notes and the compact layout.
The first attempt switched tasks before processing the Quick Open window's
pending events. Pumping the MUI event queue between actions made the individual
sidebar, task and source assertions pass. The Git fixture used synthetic issue
and patch rows, captured requests locally, opened an editable task draft, and
checked operation-specific fields at 640 by 480 and resizing to 340 by 280.
The tests did not publish content or alter a real repository.

Run scripts/pi/benchmark_navigation.py beside worker.py to reproduce the
isolated benchmark. On the installed ARMv6 Pi, 48 generated C files contained
54,016 bytes and 1,536 symbols. Initial indexing took 1,901 ms and a one-file
update took 119 ms. Medians of five unchanged passes, definition lookups and
reference searches were 58 ms, 21 ms and 121 ms respectively. Timing surrounds
Worker.execute only. It excludes A314 transport, queue delay and MUI rendering.
The test used a disposable database and the new worker separately from the
running service.

Instrumenting the allocation requests in syntax_colours on the Mac using the
first 32,768 bytes of the same gui.c input gave 1,048,608 bytes at baseline and
65,675 bytes in the candidate. Styled output fell from 172,428 to 65,148 bytes.
The shipped starter source needed 176,448 and 11,165 bytes respectively.
These are allocation sizes for one buffer, not application memory totals.

The editor-only Workspace fixture exercised tab activation, Quick Open, local
identifier completion, syntax colours, prompt labels and zero-result filter
recovery. The final run used the 0.2.8-dev header, bold active tab and compact
close control and closed normally. The Git and Workspace layout tests were
separate synthetic runs. No authenticated GitHub operation was performed.

The host suite passed all 351 tests with TERMIC_GATEWAY_SOURCE set to the
gateway source staged for 0.2.7. The local 0.2.8-dev LHA was extracted and
checked against the candidate executables, 106 source/header files, Guide and
benchmarked Pi worker. It includes README.txt and ABOUT-LICENSE.txt and no
PNG files. SHA-256 for this local build is
93c7cc6523654928843725952ed45fe7cec06d7cd8d57914c25e6ef0d0bcfc85.
Neither a full installation of the archive nor a live service replacement was
part of this test.

## 17 December 2026 development checks

The host suite passed 358 tests with TERMIC_GATEWAY_SOURCE pointing to the
existing gateway sources. Cross-compilation covered TermicNative, TermicMCP,
TermicAgent and isolated 68k test programs. This work did not create a release
or replace the installed Workbench application or Pi service.

After the reboot, the Termic: assign was missing. The test used a temporary
assignment to SD032G:Termic-Amiga/Program. No startup file changed. The
A4000TX ran the independent schedule fixture with its own Exec port, copied
source, synthetic profiles and schedule store. Native builds, recurring
dispatch, pause, delayed Tiny work, interrupted-run recovery, compact layout
and normal shutdown passed. A separate client created a paused MCP entry,
enabled it from Shell, paused it through MCP and created a second Shell draft.
Both active and paused summaries preserved 2090-01-02 09:15. The earlier
signed 32-bit conversion had rejected this valid Amiga timestamp on readback.

The Pi ran scripts/pi/check_development.py with the candidate worker and a
temporary job queue. A combined snapshot and definition query returned the
expected line and column. Python syntax checking reused the unchanged index
and located an intentional error without executing the valid file. Authenticated
read-only GitHub queries on SkiltonUSA/Termic-Amiga returned empty lists.

The separate Workspace test on MUI 5 used synthetic data and a 1024 by 700
window. Quick Open, file tabs, identifier completion and prompt filtering
passed. It created a child with copied source, a parent reference and YOLO
off. No agent ran. A simulated failed save kept the child's buffer and
selection intact. A successful retry preserved the independent child edit,
restored the parent source, switched back and recovered the parent link after
dismissing the tabs. The window closed normally. The fixture used the
existing 0.2.7 Beta banner. This was a development test, not an upgrade.

A second read-only Pi run on niklasekstrom/a314 returned seven open issues
and seven open pull requests. The worker loaded and formatted the first detail
record of each kind. This verifies the populated list and detail paths. Test
data covers specific review and CI states. No repository was modified.
