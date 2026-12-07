# Remaining feature implementation

Scope approved by the maintainer on 3 December 2026: implement and test the
remaining 0.2.5 feature list. A row is complete only when its implementation,
documentation and relevant automated/physical acceptance have passed.

| Item | Acceptance scope | Status |
| --- | --- | --- |
| Workspace/task navigation | One expandable hierarchy; safe switching, compact layout, native mouse/keyboard | Implemented and built. Isolated switching, failed-save refusal, creation, board opening, refresh, compact resize, real mouse disclosure and arrow-key expansion all passed on Amiga hardware. Three synthetic screenshots inspected; installed for next launch on 6 December with CRC verification and rollback copies. Existing window preserved |
| Workspace/task organisation | Persistent Hide/Show, Archive/Restore and recoverable Delete/Trash for either scope | Implemented. Two isolated Amiga runs passed native confirmation/Escape, persistence, busy child refusal, Kanban sync and 340x280 layout. Final regression run passed; installed with the Workspace dialog on 6 December, with rollback copies and the existing window preserved |
| Workspace creation/details | Single + dialog, per-Workspace task creation, name/description editing, model and GitHub settings | Complete and installed for next launch. Creation/editing, real trailing-[+] mouse input, title/URL validation, task-local models, default-model compatibility, source/cursor preservation, native Escape and 340x280 resizing passed. 284 portable tests completed (one skip); Guide and ReadMe updated |
| Fullscreen startup and windowed restore | Open fullscreen by default; allow switching to a smaller Workbench window without losing editor/task state | Complete and installed as an isolated 0.2.5 update: 1920x800 startup, native smaller-window restore, unsaved-buffer/cursor preservation and 320x240..1024x800 page matrix passed; full-size synthetic capture inspected |
| Parallel host agents and race mode | Independent mailboxes, bounded concurrency, isolated sessions, first-success race cancellation, no replay after failure | Implemented. Two real native workers ran concurrently with isolated mailboxes and sessions; first-success cancellation, worker cleanup and durable no-replay dispatch passed. Capability publication now retains a fresh previous record during replacement; interrupted-publication tests passed |
| Interactive embedded CLI | Persistent Shell input/output, interactive prompts and REPL, resizing and Stop | Candidate transport passed physical Shell persistence, editing/history, Ask, raw input, timed WaitForChar, Stop, MicroPython and Pi Python 3 REPL tests. Pi PTY resize and interrupt passed. MUI per-workspace sessions, keyboard/field input, resizing, Pi REPL, Stop and clean shutdown passed; synthetic screenshot inspected. Installed for next launch on 5 December; the existing window was preserved |
| Guide links and Python documentation | Click local links after wrapping/scrolling, preserve history and selection; document bundled MicroPython and optional Pi Python | Candidate built and physically tested at 340x280 and 640x480, including tabs, clicks, keyboard activation and clean shutdown. Guide, native ReadMe and main README updated. Installed for next launch on 5 December |
| MCP discovery/pairing | List client requests/registrations, explicitly pair, authenticate calls and revoke pairing | OAuth/PKCE gateway and private Mac adapter grant installed; three concurrent sessions and six real Amiga reads passed, missing/invalid tokens rejected. Candidate MUI client list, approval/decline, revoke/forget and reconnect passed on hardware. MUI controls installed for next launch. Bonjour publisher installed on Pi and discovery/pairing wizard installed on Mac. Local multicast/Qt OAuth tests and real SSH/MUI approval, permission enforcement and revocation passed. Actual Pi-to-Mac LAN visibility, Windows installation and reboot persistence remain unverified. Automatic provider configuration remains separate; see [pairing](mcp-pairing.md) |
| Complete Git workflow | Pi/A314 execution, bidirectional transfer with conflict checks, merge workflow, PR merge and alternate remotes | Implemented: Pi-owned clone, push, PR create/merge, merge/abort and explicit upstream controls. Bidirectional bounded source transfer, conflict preflight, tracked deletion backups and interrupted-import recovery pass portable tests. Real Amiga/Pi source round trip and compact Git UI acceptance passed. Pi authenticated push/create/merge passed in PR #1 against a temporary test base; temporary refs removed and main unchanged. Installed for next launch on 6 December with CRC verification and rollback copies; the running window was preserved |
| Pi Rust through A314 | Optional ARMv6 toolchain, project creation, Cargo Build/Test/Run and Stop | ARMv6 Rust 1.85.1 installed and verified by compile/run/unit-test on Pi. Native A314 build/test/run, compiler failure, Stop and subsequent Run passed. Full Workspace regression and Rust UI at 480x280 / 340x280 passed on hardware. Installed for the next Amiga launch with the open workspace preserved; signed Mac proxy updated. No new release published. See [Pi setup](a314.md) |
| ZZ9000 compute | Capability/ownership checks, a working optional ARM compute path and measured fallback | Deferred at the maintainer's request. Excluded from active implementation and release completion requirements until explicitly resumed |
| Processor telemetry | Expose supported live metrics with provenance; identify genuinely unavailable OS/firmware metrics | OS3 interface review complete. Signal masks, Metrics source panel, explicit unavailable values and zero-sample correction implemented. Portable and physical MUI sampling/pause/sort/resize/shutdown tests passed; installed for next launch on 6 December |
| Offline coding | Tiny handles offline guide answers and small explicit edits; selected Codex/Claude profiles do main coding through the Mac/Windows proxy | Candidate /edit implemented and physically tested, including permission refusal and review backups. Guide lookup/handoff already available; main coding stays on selected host profiles. Installed for next launch on 5 December |
| Agent controls | Provider-supported reasoning/image input/hooks, live access changes, subagent/session controls | Effort dropdown and Codex/Claude mappings implemented, built and physically tested in candidate; installed for next launch on 5 December. Native hooks, Codex/Claude forks, explicit task images and optional text-only second opinions implemented. MUI Save/Use/Cancel, provider gating, image add/remove, busy guard, resize and shutdown passed. Real Codex image + fork, host-only advice and native second-opinion + image integration passed; parallel/race hardware acceptance passed. Claude physical acceptance is blocked by its organization disabling subscription access. Installed for next launch on 6 December, preserving the running window |
| Preferences/prompts | Presets, SETTINGS overrides, labels and explicit task/profile destinations | Review/Balanced/Deep profile presets, per-profile default instructions and explicit prompt destinations implemented. Existing Save/Use/Cancel supplies saved versus temporary overrides. Portable tests and the first MUI functional run passed. Gateway recovered after diagnosing a classic filename-limit collision. Corrected black-editor and fixture timer-cleanup acceptance passed; installed for next launch on 6 December. Arbitrary desktop SETTINGS JSON overrides remain outside supported native fields |
| Distribution | AmiPkg catalog submission/signing, Mac Developer ID/notarization, Windows signing path | Candidate Mac proxy built and verified with Developer ID + hardened runtime; bundled smoke/mailbox/adapter/desktop acceptance passed. Notarization credential profile, Windows signing identity and upstream catalog submission remain pending |
| Fresh 0.2.5 AmiPkg acceptance | Complete official native installation in an isolated drawer and restore production | Pending |

The complete development increment is installed for the next Termic launch,
with CRC-verified binaries, Guide/ReadMe and top-level README/licence files and
rollback copies. The existing running window was preserved. The Mac proxy and
Pi worker are also updated. This does not constitute a new published release
or official fresh AmiPkg installation acceptance.
Hardware tests use isolated fixtures and the reserved gateway on port 55110.
No unsupported metric, mock result, or configured-but-unexercised provider is
reported as a completed feature. Test captures remain outside release staging.

Pi/A314 also owns indexing/search and downloads/extraction. See [candidate details](a314.md).
The separate [Pi/A314 bridge relay](pi-relay.md) is installed with a persistent
Mac adapter. Multi-client access, host file staging, use from the laptop's new
network and paused service-restart recovery passed on hardware. Full machine
reboots, physical Windows adapter testing and administrator-level restriction
of the existing A314 control listener remain outstanding.
The Mac bundled adapter also passed real Pi/A314 CLI and file-transfer tests
after rebuilding with the validated Python 3.14 runtime. The control-port
firewall helper passed isolated kernel/network tests on the Pi and is staged;
applying it to the live Pi still requires local administrator authentication.
The persistent Pi service has passed physical status/index/search acceptance.
The Termic-Amiga public source checkout and checksum-verified ARMv6 GitHub
CLI are installed on the Pi. GitHub login, repository push permission, the
native authenticated check and a Git push dry run have passed. Commit author
identity is configured on the Pi. Actual Pi push/create/merge acceptance and the native source round trip passed on
6 December. The updated worker and native increment are installed; full Pi reboot persistence remains unverified.
