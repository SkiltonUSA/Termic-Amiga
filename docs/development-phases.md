# Termic Amiga development guide, phases 2–4

These features ship in 0.2.8 Beta. Keep the Amiga worker, UI,
Pi worker and AI Proxy in sync when testing.
See [the schedule](plans/desktop-parity.md) and [verification](verification.md).

## Phase 2 · Choose a conversation or a child agent

On the Agent page, use **Chat 1–4** for four histories on one task. Chat 1
uses the original drawer. Each other chat has its own transcript, provider
sessions, last reported usage and Tiny memory in a hidden subdrawer. The
files, task instructions and build log are shared. Finish outstanding jobs
and follow-ups and pause timed messages before changing chats.

For independent work, save the task and end its Shell. Choose **Task → New
child agent**, set its profile and instructions and run it separately. Each
child starts with a source copy, its own task and YOLO off. The related
tabs show up to four tasks and mark running jobs. Closing the strip keeps the tasks in Workspace.
**Open parent task** restores the link.

Use **Task → Compare agents** to inspect the saved chats of two idle tasks in
one Workspace. **Keep current** or **Use selected** records a winner and
selects that task. Both source trees survive. Use Changes for review and
decide separately what to merge. Reopen Compare after new results arrive.

### Host accounts and models

Leave **Proxy account** blank for the normal login. To add an alternative,
create a private `accounts.json` in the proxy's relay directory on the host.

- macOS uses `~/Library/Application Support/Termic-Amiga/relay`.
- Windows uses `%LOCALAPPDATA%\Termic-Amiga\relay`.

```json
{
  "work": "codex",
  "review": "claude",
  "other": "cursor",
  "local": "ollama",
  "studio": "lmstudio"
}
```

Use 1–31 lower-case ASCII letters, digits, underscores or hyphens. For a
cloud CLI, create `accounts/<alias>/<provider>` under the relay directory.
Run the provider's sign-in on the host with that directory selected using
`CODEX_HOME`, `CLAUDE_CONFIG_DIR` or `CURSOR_CONFIG_DIR`, respectively.
Codex requires a file-based login with `auth.json`. Check the signed-in
identity there before using it. Keep keys and login files out of the alias
map and off the Amiga. CLI and OS credential storage vary by platform.

Duplicate the matching profile under **Settings → Agents / CLI / Scripts**,
enter the alias in General, set a model and save. Named requests use a
separate mailbox. Old proxies ignore it. A missing alias or mismatched
cloud provider fails the job. Start a new conversation after changing a
host mapping or local model. Keep aliases stable across pending jobs.

For **Ollama** or **LM Studio**, start a local OpenAI-compatible server on the
proxy host. Use loopback port 11434 or 1234 respectively. Duplicate a Codex
profile, give it a local name, select the matching alias and enter the exact
local model. Use default effort, no images, forks or second opinions.
These adapters send task instructions and guidance to the local server,
offer text chat only and retain the latest six exchanges in the host
account folder. They have no source, Shell or build tools.

Provider events supply the last turn's context token count and window,
reported primary/secondary rate-limit percentages, or input/output counts
when available. A rate-limit percentage describes its provider window.
It does not indicate a billing balance. Unknown measurements show as
unavailable. Live account isolation and usage still need provider tests.

## Phase 3 · Choose where work runs

| Machine | Work |
| --- | --- |
| TF4060 | MUI, editor, native compilation, Tiny and dispatch of native scheduled jobs |
| Amiga RAM disk | Bounded catalogue and log caches. Saved work and recovery data remain on disk |
| Pi through A314 | Git/GitHub, indexing, search, optional clangd, Python checks, persistent job queue, scheduled snapshot and checkout checks, downloads, archive extraction and Pi Rust |
| Mac/Windows AI Proxy | Cloud provider logins and requests, optional local model servers |

In **Tools → Pi / A314 jobs**, choose **Index + search** to send saved sources
and search them together. **Search** reuses the last indexed snapshot.
Definition, references, prefix and outline are lightweight lexical tools.
Python check compiles text without running it. Double-click a location in
Build log to jump to the source.

For C, put the cursor on a call and use **Edit → C definition (clangd)** or
Quick Open. This sends saved sources and asks the Pi for the definition in
that file or its included headers. Double-click the location in Build log.
In **C symbols (clangd)** enter `main.c` to list symbols or `main.c:2:25`
to look up line 2, column 25. Both numbers start at 1. The Pi runs clangd
on demand with C99 defaults, a 30-second timeout and a 100-result limit.
The worker keeps eight reports in memory. Repeating a lookup can reuse the
result while the task, source and indexed headers match.
Optional private NDK headers provide system definition locations. For project
settings, save `termic-clang.txt` in the task root and re-index. Use one
option per line, for example `-Iinc`, `-DDEBUG=1` or `-std=c11`. These flags
only affect clangd. Separate translation units are not indexed. [Optional Pi setup](a314.md#optional-clangd-on-the-pi).

**Git status (live)** reads the task's current Pi checkout, including changes
made since the last index. Create that checkout with Worktree status first.
**Python (live)** syntax-checks the tracked Python files in that checkout,
including uncommitted changes, without importing or executing the files.
Use UTF-8 text and at most 128 files of up to 32 KiB each. The worker skips
untracked files and rejects symbolic links. Use **Python check** instead for
the last indexed Amiga snapshot.
**Check now** runs once. The query and upload controls are inactive.
The worker does not fetch remote changes, commit or send files to the Amiga.

For unattended checks, choose a mode, any required query and an interval (five
minutes, hourly or daily). **Schedule check** replaces this task's check.
**Report** reads the last result and **Stop check** disables future runs.
The worker accepts up to 64 active checks. It handles one due check at a
time while idle. It records the next due time before work, coalescing missed
intervals after a restart. Interrupted checks are never blindly replayed.
Clangd runs only on demand. Apart from the two live modes, checks see the latest
indexed snapshot. Re-index to include new Amiga edits.
Native builds, agent dispatch and [timed messages](scheduled-work.md)
still require Termic running. See [A314 setup](a314.md).

Use [Repository group](git-review.md#repository-groups) to link up to eight
tasks, keep a shared brief and use one Pi request to search their indexes
or inspect changes across their checkouts.

[Live mirror](git-review.md#live-mirror) previews the selected task in
its parent Workspace on the Pi. Start, Status and Stop run through A314.
Stop restores the original checkout, including local edits.

To turn a GitHub issue into work, run **Issues** in Git review and reopen
the results. Select an issue, choose **Draft task** and review the title,
link and instructions. **Create** copies the saved files from the active
task. It leaves automatic approvals off. Start the agent or synchronise with
Git when ready.

## Phase 4 · Arrange the workspace

The main window keeps **Workspace, Edit, Task, View, Tools, Settings and Help**
visible. Left-click a heading to open its menu. Escape dismisses it. The
right mouse button still opens the native screen menus. Both paths share
command names, availability and keyboard shortcuts.

The [desktop UnifiedBar](https://github.com/SkiltonUSA/termic/blob/main/src/components/UnifiedBar.tsx)
keeps pane controls, task context and common actions together. The Amiga
version keeps the task heading over the working area and uses the former
version label space for the menus. At full width the two panel buttons
flank Quick Open, Save, Build, Run and Stop. The title bar shows the version.
In compact mode the page selector and actions move below the menus. The
short tab labels retain their full names in bubble help. Save is in the
toolbar, leaving the bottom editor row for Find and Find Next.

Use **Tools → Repository group** to [queue a shared brief or review several
repositories](git-review.md#repository-groups). The Pi performs remote
queries only when requested. Switching filters uses the local snapshot.

- **Settings → Getting started** selects the side panels and light or dark
  editor and console colours. Finish saves your choice. Colours apply on
  reopening. **Later** asks again at the next launch. Existing installations
  with a last Workspace skip automatic setup. Unknown layout formats are
  kept on quit. Only Finish replaces them. Workbench preferences stay unchanged.
- Use **View** to toggle Workspace or Files/CLI. Drag splitters and quit
  normally to save proportions. **Reset panel sizes** restores both panels.
  Small windows use a page selector.
- **Right Amiga /** opens Quick Open. Enter part of a filename or type
  `>` to list commands. Return chooses a result. Escape cancels.
  **Right Amiga W** closes the current source tab.
- In task instructions or history use **Ctrl P** for Quick Open,
  **Ctrl Alt M** for the next chat and **Ctrl Alt W/F** for panels.
  Use Shortcuts to change bindings. The active input caret blinks.
- The status bar samples CPU type, free Fast RAM, proxy heartbeat, active
  jobs and the last usage report on task changes and job transitions.
  Use **View → Refresh status** to sample again. Hover for full text.
  The proxy signal reflects its latest heartbeat, independent of provider
  sign-in. For sampled CPU load open Processors.

### Preview the active file

Open a Markdown, HTML or SVG file. Choose **View → Source preview** or
search for **Source preview** in Quick Open. Keep the window beside the
editor. **Refresh** reads the current tab, including unsaved changes. An
asterisk identifies an unsaved snapshot. Preview and Close leave the file
and edit history alone. Switching tabs still uses the normal save rules.

- Markdown uses the Scratchpad reader. In an HTML file, headings, lists,
  paragraphs, quotations, tables and preformatted text become readable
  text. Scripts, CSS, embedded resources and links are never executed or
  fetched. This is a text reader with no browser layout.
- SVG uses a cached raster of up to 384×256 pixels and 32 colours. It
  supports rectangles, circles, ellipses, lines, polygons, polylines and
  basic M/L/H/V/C/Z paths, with simple fills and one-pixel strokes.
  Use a viewBox and solid hex colours for predictable results. Text,
  transforms, gradients, masks, embedded images and CSS are outside this
  subset. A partial preview can omit details. Very complex files may
  exceed the geometry budget.
- Everything runs locally on the 68k, on demand, with a 32 KiB input
  limit. HTML and SVG editing does not give agents access to those files
  or include them in Pi source snapshots. Save writes the original source.

### Read a note while keeping your edits

Press **Right Amiga L**, select a Scratchpad and choose **Preview**.
The view highlights Markdown headings, `- [ ]` and `- [x]` tasks, block quotes
and fenced code. **Edit** returns to the same text. Toggling the view leaves
the file untouched. Save, switching notes and closing use the original
Markdown. Links and embedded HTML stay plain text. Preview formatting is
limited to the first 1,638 coloured lines to bound memory use.

## Application profiles and Pi sync

Choose **Settings → Application profiles** or search Quick Open for
**Application profiles**. Choose a name or type one, click **Use next launch**,
then save your work and reopen Termic. **Active** identifies this session.
**Next** identifies the profile Workbench will open. Switching does not move
existing work or redirect a running job.

Names start with a letter and accept up to 20 ASCII letters, digits, hyphens
and underscores. Termic folds names to lowercase. Choose `default` to return
to the original settings and Workspace drawer. Each new profile starts with
its own Starter Workspace under `Termic:Profiles/<name>/Projects`. Its agent
preferences, prompts, queue, messages, schedules, shortcuts and layout stay
under that profile. Temporary overrides use `ENV:Termic/Profiles/<name>`.

Run one Termic session at a time. Profiles organise data on a shared machine.
They share Workbench, MUI, networking, Pi services and host sign-ins.
Anyone with access to the disk can read the local files. For a one-off launch
with the original configuration, run `Termic:TermicNative --profile default`
with the Termic assign active. For direct CLI use, put `--profile work` before
other arguments to TermicNative, TermicAgent or TermicMCP. Standalone workers
use the default profile when the option is omitted.

For MCP, enable **Agent access** in the intended profile. Run the connector
with `python3 scripts/amiga/mcp_bridge.py --profile work` to keep that client
on the work profile. An RPC cannot select another profile through this
option. Existing connectors without the flag still use `default`.
Pi pairing permissions are shared separately.

### Share selected settings

With an idle task and an updated A314 worker, open **Application profiles**.
Select **Layout and colours** or **Keyboard shortcuts**. Each has its own
history for the **active** profile. Use the same name on each installation
connected to the same trusted Pi.

1. Click **Publish** to store this selection in local Git on the Pi.
2. On the other installation click **Fetch**. Wait for the job to finish,
   reopen the dialog and select the same settings. Review the revision and
   summary. Fetch leaves your current settings in place.
3. Click **Apply** to replace this selection. The previous saved file is
   retained as a `.bak`. Reopen Termic for colour changes.

If another installation published changes, fetch and review them first.
Apply the new revision, make your edits and publish again. There is no
automatic merge or background upload. Only the selected UI values travel
with the profile name and sync metadata. API keys, account details, prompts,
project paths and workspace contents stay out of the settings history.
