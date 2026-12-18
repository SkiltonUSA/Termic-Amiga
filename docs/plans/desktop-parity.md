# Desktop feature parity: approved implementation sequence

Approved 8 December 2026 after the source comparison. Work in the native
Termic-Amiga repository, preserving existing changes and user sessions.
A feature is complete only after implementation, documentation and relevant
automated/native acceptance. Provider/account limitations must be reported.
ZZ9000 computation remains parked. The 0.2.8 Beta release was requested on 18 December. The remaining
checks below stay open.

## Current phase numbering, 17 December

The phase numbers below supersede the earlier work-item sequence. The
additional backlog stays in scope. The Pi worker is updated. The development
Amiga application runs in isolated test drawers. See [the operating guide](../development-phases.md).

| Phase | Work | Scope and outstanding checks |
| --- | --- | --- |
| 1 | Schedule CLI/MCP automation | Passed on the A4000TX. Local enablement, paused MCP creation and inspection. |
| 2 | Agent management | Four conversations per task, independent child tasks, comparison and winner selection, provider usage, named proxy profiles and two local chat adapters. Child isolation, Chat 1/2 switching and choosing a winner passed on the A4000TX. Live provider acceptance pending. |
| 3 | Raspberry Pi and A314 | Git, GitHub, indexing, search, Python checks, download, extraction and durable jobs on the Pi. Snapshot checks, live Python syntax checks and live Git status run in the background. Private Amiga NDK headers and per-task clangd flags are available. Pi tests passed for clangd 19 document symbols, definitions in included headers, worker process restarts, overdue checks and interrupted jobs. A full reboot, same-LAN discovery, the Windows connection and Pi firewall installation remain. Native builds and agent dispatch still need Termic running. |
| 4 | Native UI | Permanent menu headings, a shared action toolbar, command palette, file tabs, side panel controls, saved proportions, active job and status display, keyboard bindings, cursor feedback, colour presets and setup. Physical 340×280 and 1024×700 checks passed. First-run and upgrade layout tests, cursor feedback, real CLI input, a TF4060 build and simulated job progress passed in isolated fixtures. Provider-backed load testing is deferred with Phase 2. |

## Additional backlog retained from the original comparison

- Git review and editable task drafts use bounded lists. A read-only GitHub query on the Pi fed the A4000TX task form. Cancellation,
  source selection, creation and idle state passed with a public issue. The
  other result type still needs its own end-to-end check.
- [Repository groups](../git-review.md#repository-groups) link two to eight
  existing tasks. The native UI stores membership, a shared brief and port
  assignments. Pi search, local status and tracked diffs use one request per
  report. Queue copies creates an independent task per member from a shared
  brief and leaves the queue paused for review. A combined read-only GitHub
  dashboard shows issues, reviews and checks. Automatic Git branch and
  checkout creation and direct agent access to sibling trees remain open.
- [Live mirror](../git-review.md#live-mirror) previews a task in its parent
  Pi checkout. Amiga-to-Pi file sync remains explicit.
- Shared notes and Markdown preview passed on the Amiga. The offline
  [source preview](../development-phases.md#preview-the-active-file) also
  supports HTML text and basic SVG drawings. Both passed hardware tests.
  Browser layout, CSS and full SVG support are outside the current subset.
- Prompt labels and filtering are available. [Application profiles and Pi sync](../development-phases.md#application-profiles-and-pi-sync)
  separate local data and exchange selected layouts and shortcuts through
  Git on the Pi. Switching takes effect at launch. Sync is manual.
  Automatic merging and simultaneous profile windows remain outside this scope.
- Provider MCP registration and peer delegation.
- Sandbox integration and credential roles.
- Terminal media, additional shortcut coverage and localisation.

The first native interfaces are implemented: [scheduled work](../scheduled-work.md)
provides timed/repeating task copies, follow-ups and reports;
[Git review](../git-review.md) provides Pi file/hunk staging, staged commits,
history/compare/conflict actions and read-only GitHub queries in Activity.
Reopen Git review for selectable hunks or GitHub entries. See [Pi navigation](../a314.md) for symbol lookup.
See [verification](../verification.md) for the exact tested/installed scope.

Use native MUI controls and bounded working sets. Heavy analysis, Git, HTTPS
and indexing belong on the Pi or proxy host. Scheduling itself can check the
Amiga clock cheaply without creating a network request on each UI tick.
Native scheduled dispatch requires Termic running; its jobs use existing
native/Pi/proxy execution paths. Use explicit enablement, durable run claims,
isolated task copies and no replay after uncertain completion.

Do not equate paired gateway access with desktop peer task delegation, a
native permission check with an OS sandbox, or a second opinion with an
independent editing agent. Retain the separate physical Windows, LAN discovery,
reboot persistence, provider-account and release-signing acceptance records.
