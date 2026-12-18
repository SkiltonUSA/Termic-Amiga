# Termic Amiga changelog

## [0.2.8-beta] - 2026-12-18

Use permanent menus, compare agent tasks and review GitHub work across repositories.

### Features

- Add a first-build walkthrough, an offline Tiny exercise and help with task state and recovery.
- Keep menus visible at compact sizes. Add Quick Open, file tabs, panel controls, input cursors, colour presets and setup.
- Separate conversations and child tasks, compare results and configure proxy account aliases. Add local text chat through Ollama and LM Studio.
- Schedule builds and messages, inspect job reports, and keep separate application profiles.
- Add Pi code navigation, Git review, repository groups, a read-only GitHub dashboard and scheduled Pi checks.

### Improvements

- Show Workspace and task names above the editor. Hover for the full drawer path.
- Restore the last file and cursor for up to eight tasks per session.
- Update one visible task row on status changes and avoid scanning sibling
  tasks on every selection. The Build log tab now matches the compact selector.

- Added Tools → A314 Network and a shortcut in Pi utilities. Start, refresh or
  stop one Roadshow A314 interface after Workbench loads. Stop checks for
  connected TCP clients. See [setup](docs/a314.md#start-and-stop-a314-ethernet).

## [0.2.7-beta] - 2026-12-07

Identify the updated Amiga build and include reviewed proxy reliability fixes.

### Bug fixes

- Keep file data containing literal error markers from falsely stranding gateway reservations.
- Start proxy RPC deadlines after queued requests acquire the session lock.

### Improvements

- Separate AmiPkg application ownership from editable settings, prompts and workspaces.
- Document safe one-time adoption and explicit custom installation paths.

- Reduce ordinary gateway cleanup from five calls to three and reuse process-lock handling.
- Include the tested 0.2.6 Beta Mac and Windows proxies as separate downloads.
- Add Studio313, Dominic Skilton source headers and concise section comments.
- Align native application, integrated Process Monitor and Guide version labels at 0.2.7 Beta.

## [0.2.6-beta] - 2026-12-07

Expandable Workspaces, interactive CLI, Pi development tools and shared MUI menus.

### Features

- Create and edit Workspaces and tasks in one expandable hierarchy, with
  model/GitHub settings, Hide, Archive and recoverable Delete.
- Use persistent interactive Shell sessions, REPLs, resizing and Stop.
- Run Pi Git/GitHub, source synchronisation, indexing, Python 3 and optional
  Rust/Cargo through A314. Rust builds Pi Linux executables.
- Discover and pair the Amiga gateway with explicit access approval/revocation.
- Configure provider-supported effort, task images, hooks, conversation forks,
  second opinions, parallel agents and first-success race cancellation.
- Use profile presets, explicit prompt destinations, Tiny offline edits and
  improved processor telemetry. ZZ9000 compute remains deferred.
- Open screen-titlebar menus, shared tool/settings menus and Iconify with
  Right-Amiga-H. Restore windows and unsaved text after iconification.

### Improvements

- Keep the fullscreen/windowed workspace responsive at compact sizes.
- Provide clickable MUI Guide links and updated language/model documentation.
- Keep release archives free of PNGs, user projects and credentials, with
  separate host proxies and a multi-client gateway download.

## [0.1.4-beta] - 2026-11-18

Offline Tiny inference and an integrated Processors workspace tab.

### Features

- Bundle the original Tiny 2.1 model and native runtime for offline 68k
  question answering. Default tasks without a saved agent selection to Tiny;
  preserve existing selections and credentials.
- Open Process Monitor inside the main Processors tab. Pause sampling while
  hidden, retaining supervision of a previously confirmed service restart.
  Keep ZZ9000 board information optional.
- Add a reproducible Termic documentation training pipeline and separately
  labelled experimental model/checkpoint downloads. The candidate scores
  31/71 on unseen questions and is not the bundled default.

### Packaging and validation

- Provide the native LHA/SDK kit, a SHA-256-pinned AmiPkg entry, optional
  standalone monitor and checksums. Existing host proxies remain unchanged.
- 100 host tests pass. AmiPkg dependency resolution and a fresh host install
  plan are checked separately from physical Amiga acceptance.
- Physical installation, offline task execution and the revised Processors
  tab remain unverified on the Amiga for this release.
