# Amiga interface conventions

Left-click the permanent headings in the main window. Escape dismisses a menu.
The headings share commands with the native menu strip, with Workspace and Edit first,
Settings next to Help, separators, command keys and disabled actions.
The Workspace Open requester imports a source drawer into a managed project.
The full workspace remains available beneath the menu strip.

Like MiamiDX, menus appear in the **screen title bar** when Termic is active
and the right mouse button is held. Move onto a heading, then release over
an item to select it; release outside to cancel. MUI 5 owns the menus and
their fonts, colours and command-key rendering. In **MUI Settings > Menus**,
Global menus / Appearance offers **on screen titlebar** and **like system
menus**; the latter uses the system menu style. Open these settings from
Termic to customise this application's appearance. No extra toolbar or
global Workbench preference change is required.

**Tools** groups Git/worktrees, Pi jobs, Pi console, Pi Rust, image attachments
and [A314 Network](a314.md#start-and-stop-a314-ethernet) in 0.2.8 Beta.
**View** contains the workspace views, panel toggles, reset and status refresh.
The [development UI](development-phases.md#phase-4--arrange-the-workspace)
adds setup, colour presets, per-task source tabs and a combined file and
command search. Agent tabs display a running marker from the job table.
The indicator adds no file checks or timer polling.
Tool and settings dialogs inherit an application-owned **Workspace / Settings / Help**
strip. It offers Iconify, MUI Settings, Contents, shortcuts and About, without
exposing task-changing or editor-save actions from an unrelated dialog.
The main window retains its fuller window-owned strip. Existing menu-free
reference windows (Guide, shortcuts, Commands, Prompts and About) stay menu-free.
**Workspace > Iconify** (Right-Amiga-H) hides the application as a Workbench icon while
retaining its windows and unsaved buffers. Reopen the icon to restore it;
existing jobs continue. Native zoom still controls window versus full size.

References: [MUI application menu inheritance](https://github.com/amiga-mui/muidev/wiki/MUI_Application#muia_application_menustrip),
[Intuition menu behaviour](https://wiki.amigaos.net/wiki/Intuition_Menus) and
[the MiamiDX reference](https://wiki.amigaspirit.hu/index.php/MiamiDx_networking_simplified).

The maintained `scripts/amiga/accept_native_menus.py` acceptance driver uses
`WorkspaceFormCheck` (its `menus` mode) and `ChromeProbe` on the reserved 55110
gateway. It captures the main and inherited strips, sends actual Right-Amiga-G/H,
and checks cancellation, disabled Save, iconify/restore and unsaved-buffer retention.
It uses a private synthetic workspace and leaves the existing Termic window open.
Pass `--fixture`, `--probe`, a fresh `--output` directory and `--pi-ssh-config`.
Inspect interrupted runs before retrying; never replay input from their evidence.

Edit actions follow the focused TextEditor gadget, including task instructions
and selectable log output. Single-line fields keep their MUI editing behavior;
Tab to a button before using application keys that a field consumes.
Save is available inside the Editor frame beside Find/Next, in the compact
icon row and in the Workspace menu. Click the source text to type directly;
Find uses a magnifier; Find Next uses a down arrow and its own hover label.
Return in the search field runs Find Next. Both wrap to the first match
and tell you when the search has wrapped. Workspace search selects its first
result and distinguishes a stopped search from a completed one.
Files sorts paths alphabetically, ignoring case. Opening a search result or
compiler diagnostic highlights its file. Double-click the highlighted row
to return to the editor without reloading it. A failed save keeps the
previous file selected and preserves the edit. Refresh still scans the
drawer, but leaves an unchanged list in place.
F8 and Right-Amiga-S also save. An asterisk before the filename marks unsaved
changes. A read-only caption and disabled Editor Save button identify a busy
workspace or a file that could not be loaded. Undo, Redo,
Cut, Copy and Paste remain in Edit. The reference layout uses Helvetica 13
for workspace controls and Courier 13 for source text. If either disk font is
unavailable, the corresponding MUI font role is used. Settings > MUI Settings
controls gadget appearance; the native title bar follows system preferences.
Termic does not draw a separate blue title bar.

The FinalWriter reference supplied by the user guides presentation: crisp text,
framed groups, aligned form labels and consistent spacing. Projects and tasks share one named frame;
Files has its own frame; preferences stack labelled fields in a scrollable form. Interface colours and gadget bevels use MUI; the requested
black source background and syntax palette remain local to the editor.
AmigaGuide 101 governs the help document structure, not the application typeface.
TextEditor handles IFF FTXT clipboard exchange. Source and task saves export
without formatting, and pasted colours are disabled so clipboard styles do not
become escape sequences in source files or task instructions.

Save writes application defaults in `Termic:Config` and current overrides in
`ENV:Termic`; Use writes only the latter, lasting until reboot. Cancel restores
the effective settings and discards unapplied edits. Project-drawer changes need
an application restart. Worker processes read the same overrides, so subsequent
jobs use the applied model/key. Already running jobs retain their loaded values.
API keys remain plaintext local files and are never displayed in the editor.
The **Save build command** and **Save preferences** buttons have text labels,
matching widths and left alignment. Use and Cancel are text buttons with the
same row spacing. Build-command saving is separate workspace data. Preference writes are atomic
per file, not a transaction spanning the whole set; a partial failure is reported.

Help opens the locally installed `Termic.guide` in a native MUI 5 window.
A chapter selector, Contents, Index, Back, previous/next chapter controls,
related-topic navigation and Find/Find next keep the manual inside Termic.
The candidate reader makes orange link labels directly clickable, using
TextEditor's logical cursor coordinates so soft wrapping and scrolling do not
change the destination. Return opens the link at the cursor; dragging selects
text without following it. Selection does not replace the clipboard automatically.
The read-only body uses light text on black and soft wrapping. Native scrolling
keeps controls reachable at small sizes. Escape closes the help window;
reopening preserves the selected chapter. The reader only follows local node
links and never executes commands or opens external URLs. MultiView can still
open the guide file separately. Shift-Help and Workspace > About show version and credits.
The local installation-kit builder includes the guide automatically.

The candidate CLI pane shows the selected workspace and retains a real Shell
for it. `CD` and variables persist; switching tasks restores each session.
The black pane accepts direct keyboard input, while the field submits a line
to the same Shell or REPL. Agent logs stay separate. CLI, ARexx and bundled
MicroPython work locally. Shell output continues to arrive while the pane
is hidden. Termic paints the latest state when the CLI becomes visible.
Optional Pi Python 3 and Pi Linux require a visible
A314 share and C:Pi; connection errors are shown in the console. See
[CLI modes and limitations](agents-and-mcp.md#cli-arexx-and-micropython).

File catalogues and recent log snapshots use a bounded, disposable
`RAM:TermicCache` store to reduce disk reads when switching workspaces.
Directory metadata is validated before reuse; Refresh always rescans.
Saved logs and project data stay on disk. See [cache behaviour](agents-and-mcp.md#cli-arexx-and-micropython).

The heading shows the Workspace and task names. Hover over it to see the
drawer path. Termic keeps up to eight file and cursor positions in memory
for the current session. Returning to a task reads the source from disk.
If its file is missing from the catalogue, the editor falls back to `main.c`.
A failed save keeps the original task open.

Switching within a Workspace reuses the sibling list. Starting or completing a
visible task updates its row in the Active view. Archiving or restoring a task
still refreshes membership. Use Refresh after external changes.

Native MUI Title tabs select Agent, Editor, Build log, Changes, Settings and Processors.
At compact sizes, a top cycle selector also provides Workspace, Files
and CLI as full-width panes. F1-F5 and existing menu shortcuts continue to
select the corresponding work pages.

The left **Workspace** panel is one continuous, scrollable hierarchy. A project
is now called a **Workspace** in the interface; existing drawer names, metadata
and MCP protocol names remain compatible. Bold Workspace headings start with
**>** (collapsed) or **<** (expanded). Click the arrow to toggle, or use Left/Right
with the list focused. The idle `[Ready]` suffix is omitted; other lifecycle states remain visible.
Tasks are slightly indented, with a Main workspace row
for the original source. Collapsing preserves unsaved edits and running jobs.

Click **[+] after a Workspace name** to create a task directly under that Workspace,
even if another task is active. The single **+ below the list** opens a dialog
with **New Workspace**, **Add Task**, and **Edit Selected** modes. Single-click
opens an item; double-click its name to edit its name, description/instructions,
agent and model. Workspace/Task > Edit provides the same action. Renaming changes
the displayed name without moving files or breaking running references.

The dialog accepts an optional GitHub HTTPS address or `owner/repository`.
For a new Workspace it suggests the repository name as the title, while keeping
any title the user has typed. Credentials, subpage URLs and non-GitHub addresses
are refused. New drawer names derive from the title, respect classic filesystem
limits, and receive a numeric suffix on collision. Failed creation leaves a
hidden `.new-NNNN` recovery drawer; it does not publish an incomplete Workspace.

The AI selector lists configured AI profiles. The model field permits a task-local
model ID for API/proxy profiles; an empty value uses the configured provider
default. Tiny keeps its installed offline model. `agent-profile` and
`.agent-model.json` persist the choice without modifying shared preferences.
A stored model applies only to its matching profile; invalid model metadata
stops launch rather than silently running a different model. Description is
saved as `task.txt` and becomes the item's agent instructions.

Create saves the Workspace and does not start an AI task. When a GitHub address
is supplied, the clone and branch live on the Pi. A new GitHub Workspace starts
empty and imports supported editable source files with conflict checks. Added
tasks continue to copy parent sources. Unsupported entries are listed in activity;
this does not import the repository's complete tree. The initial base is
`main`; other bases can be set in Git branches/worktrees. If the Pi is offline,
settings remain saved and Pull sources can retry after it reconnects. No
push or PR is made by Create. An existing item's repository cannot be rebound
in this dialog; use a new Workspace for another repository.

Cancel/Escape changes no details. Saving first checks queued/running jobs and
open Shells; adding a task to a trashed or archived Workspace requires restoring
it first. The captured parent remains stable while the dialog is open. The main
window sleeps until the dialog closes. At 340x280 the form scrolls and its
Create/Save and Cancel buttons remain outside the scroller.

The **Show** selector offers **Active**, **Hidden**, **Archived**, **All**, and
**Trash**. Active excludes hidden, archived and trashed items; All includes
hidden/archived items but keeps Trash separate. Matching children retain their
project heading as context. Project flags apply to its whole branch; Main
workspace can also be hidden, archived or trashed independently as a task.

Use **Workspace > Hide Workspace / Archive Workspace / Delete Workspace...** or the
corresponding **Task** commands. They change to **Show**, **Restore**,
or **Restore from Trash** when appropriate. Hide only changes list visibility
and preserves unsaved buffers and running jobs. Archive saves pending edits
and refuses queued/running work or open persistent Shells; project actions
check every task, not just those displayed. Task archive uses the existing
Kanban Archived state; Restore returns it to Backlog. Project archive retains
child states and presents them under Archived on the board until the project
is restored. Hidden items still participate in Kanban; trashed items do not.

**Delete is recoverable removal from Termic's lists**, not filesystem erasure.
Its requester names the captured target and explains that files remain in the
original drawer, no space is freed, and restoration is available from Trash.
Cancel (or Escape) changes nothing. Confirmation rechecks queued/running jobs,
open Shells and save failures. Restoring retains previous hidden/archive
settings; restore a trashed parent project before expecting its tasks in the
normal list. No worker is stopped and no source/history file is removed.

These classifications persist in small dot-prefixed files inside their
workspace drawers (`.hide-project`, `.hide-task`, `.archive-project`,
`.trash-project`, `.trash-task`); task archive uses `state.txt`. New source
copies omit these flags. Failed writes retain the previous metadata. The Show
filter itself starts at Active each launch. These are organisation settings,
not access controls: known paths and external tools can still access files.

MUI owns menu creation, layout and disposal on 68k AmigaOS. The OS4 interface
pointers in the current GadTools example are not used by this AmigaOS 3.x build.
Menu strings have static lifetimes. MUI notifications dispatch existing actions.

ReBuild provides a concrete menu reference: Project/Edit ordering, grouped
actions, command keys, submenus and disabled/checkable items. Its menu editor
builds native GadTools menus using CreateMenusA and LayoutMenusA. Termic keeps
MUI ownership of its equivalent native menu strip; ReBuild is a design reference,
not a new runtime dependency or a replacement GUI toolkit.

MagicMenu's `src/misc.c` hooks Intuition menu-strip functions. MUI 5 can
render menus itself; select its system-menu appearance to use that path.
No MagicMenu code is embedded and its runtime interaction is not verified.
ToolsDaemon concerns Workbench launchers; the manual explains optional
ToolsPrefs entries using absolute installation paths. Neither tool is installed
or reconfigured by Termic. No system startup files are changed.

This is an adaptation of the applicable conventions, not a claim of complete
style-guide compliance. Preset import/export, SETTINGS ToolTypes/CLI overrides,
an IFF project format, live file notifications, clipboard unit selection and an
application ARexx port remain unimplemented. Text source remains compiler-readable.
The main window uses native MUI/Intuition title, drag, depth, close, size and
zoom controls. Its ScreenTitle remains `Termic Amiga Workspace`. The window
opens within the current public screen's usable area; no system font or screen
mode is changed. Source and Files retain their black backgrounds.

Below 800 pixels wide or 500 pixels high, only the selected workspace pane is
shown. At larger sizes, Projects/Tasks sit on the left, the tabbed work page
in the centre, and Files above CLI on the right. The Agent page places task
instructions above a single row containing the profile selector, YOLO
control and four action icons, below the activity log. The profile selector
keeps its natural text width on the left; YOLO and the action buttons align
to the right. The YOLO selector labels its states "YOLO Off" and "YOLO On",
without a separate caption. The redundant profile caption is omitted. Both selectors match
the 22-pixel action-button height, and the four buttons have equal gaps.
The header shows the version and Build, Run, Settings, About and Quit
icons. Files and CLI have a native balance divider; column widths can also
be adjusted. Resizing changes visibility of existing widgets rather
than replacing their buffers, so unsaved text and editor position survive.

Settings and large auxiliary dialogs use MUI virtual groups and automatic
scrollbars. Tables and long forms can be scrolled at small sizes; their full
contents are not reduced to unreadable text. Status messages have hover help
for text that does not fit the available width. The application uses MUI font
metrics, not bitmap scaling or automatic physical-DPI detection.

References consulted:

- [MUI Title tabs](https://github.com/amiga-mui/muidev/wiki/MUI_Title)
- [MUI Group layout](https://github.com/amiga-mui/muidev/wiki/MUI_Group)
- [MUI scrolling and automatic scrollbars](https://github.com/amiga-mui/muidev/wiki/MUI_Scrollgroup)
- [Native MUI windows](https://github.com/amiga-mui/muidev/wiki/MUI_Window)
- [Hello MUI visual reference](https://keasigmadelta.com/blog/hello-mui-how-to-write-your-first-amigaos-app-using-mui/)
- [Workbench manual](https://wiki.amigaos.net/wiki/AmigaOS_Manual:_Workbench)
- [Workbench Fonts](https://wiki.amigaos.net/wiki/AmigaOS_Manual:_Workbench_Fonts)
- [Menus](https://wiki.amigaos.net/wiki/UI_Style_Guide_Menus)
- [Preferences](https://wiki.amigaos.net/wiki/UI_Style_Guide_Preferences)
- [Data Sharing](https://wiki.amigaos.net/wiki/UI_Style_Guide_Data_Sharing)
- [AmigaGuide 101](https://wiki.amigaos.net/wiki/AmigaGuide_101)
- [ReBuild menu editor](https://github.com/dmcoles/ReBuild/blob/main/menuObject.e)
  and [application menus](https://github.com/dmcoles/ReBuild/blob/main/rebuild.e),
  reviewed at `9884ee4e282e7c551a90ff6bd493929828c490c2`.
- [GadTools Menus](https://wiki.amigaos.net/wiki/GadTools_Menus)
- [MagicMenu source](https://github.com/jens-maus/magicmenu), reviewed at
  `01a29e65596ff870e7bb171e36c3ff1e89d4599a`.
- [ToolsDaemon 2.1a](https://aminet.net/package/util/boot/ToolsDaemon21a), including
  the original archive's ToolsDaemon.doc and its ToolsPrefs instructions.

The linked English Amiga Board discussion was blocked by an anti-bot check and
was not used as evidence. Runtime evidence and remaining checks belong in
[verification.md](verification.md).

## Action icons

Common actions use compact, pixel-aligned MUI icon buttons: floppy disk for
Save, triangle for Run/Execute, square for Stop, hammer for Build, gear for
Settings, magnifier for Find, speech bubble for Prompts and a keyboard for
Shortcuts. Dialog Save/Use/Cancel use floppy/check/cross symbols. Library
management uses new, duplicate, trash, refresh and arrow symbols.

The Tasks panel has one row of five 24x24 buttons with 16px glyphs: New,
Rename, Kanban (columns), Queue (list) and Mark Done (tick). Each has a full
action name in its hover help. Projects uses the same compact size for its
single row of New, Rename and Import Folder buttons. The agent control row
uses 22x22 action buttons to match its selectors. Other toolbars keep their existing size.

Hover for the action name and applicable shortcut. Native MUI handles focus,
pressed and disabled states; the menu strip retains descriptive names.
The icons are drawn locally with the current MUI text pen, without an icon
font, image files or another class dependency. Agent-type selectors and
command-palette entries keep their descriptive labels.

## Processors tab

The Processors tab contains the integrated native process monitor.
Tools > Process Monitor... (Right Amiga I) selects that tab. View > Activity / processes remains an alternative entry.
F4 selects it from the agent prompt. The page lives inside the main workspace
window; no separate application or child window is launched. Its asynchronous
timer lets the workspace and job queue continue servicing events.

The inventory lists all Exec tasks, executable names, task addresses, states,
priorities, stack sizes, partial tracked memory and sampled CPU. Native MUI
column separators and aligned headings distinguish each field; numeric columns
align right and the name column expands with the window. Address order
is stable; CPU and memory sort descending, name ascending. Selection follows
task identity. Pause stops sampling and freezes the display while confirmed
service restart supervision continues. Switching tabs stops CPU sampling,
while pending service restarts still complete. Returning resumes sampling
unless paused. Closing Termic releases the sampler and timer.

The existing cooperative stop and opt-in service restart protections apply.
Service definitions are read from `services.txt` beside `TermicNative`.
OS3 uptime, output counters and full private memory usage are unavailable.
The optional ZZ9000 button shows/hides the board information panel; it starts
hidden and makes no board queries until opened. It does not enable compute
offload. There is no inferred project hierarchy or ARM process inventory. ARM telemetry
is explicitly unavailable; firmware and board ownership are never changed.

`TermicNative --activity-fixture` opens Activity with synthetic data and disabled
process controls for screenshots. It does not replace normal workspace data.
The monitor sources ship under `apps/process-monitor` in the native kit and
are linked directly by `BuildNative`; no extra executable is needed.
