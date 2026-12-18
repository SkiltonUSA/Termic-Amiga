# Task board, queue and review

Open **View > Kanban board** with **Right Amiga Y**. The board uses the same
lifecycle as desktop Termic: **Backlog**, **Needs attention**, **Working**,
**Review**, **Done** and **Archived**. It shows managed Workspaces and
their tasks, with independent column scrolling, counts, search and an
all/current-Workspace filter. Search matches task or Workspace names; press Return
to apply it. Up to 128 matching workspaces are displayed.

Select a row to open its workspace, queue an agent/build, review agent edits,
mark it done, archive it or restore it to Backlog. Working reflects actual
registered jobs. A completed agent run reaches Review; it does not mark the
task Done on your behalf. Queued/running tasks cannot be marked done or archived.
Drag a task with the left mouse button between Backlog, Needs attention, Review,
Done and Archived (Esc cancels), or
use the buttons. A drop saves the task state; it never starts a job. Working
accepts only real running jobs. Queued/running tasks reject state changes,
and a failed save leaves the task in its previous column.

Timed and recurring runs are available through [Scheduled work](scheduled-work.md).

## Persistent queue

**Right Amiga J** opens Queue. Add the current agent instruction or build,
move pending entries up/down, remove pending/finished entries and clear
finished history. The queue holds 64 entries. Queued workspaces are reserved
against simultaneous GUI/MCP writes. Other tasks can still be edited.

The **Parallel work** selector allows one to four independent workers; one is
the default. Resume dispatches queued jobs up to that limit, counting workers
already attached to the UI. Lowering the limit lets existing jobs finish.
Native builds and direct API/native-agent tasks can overlap in separate tasks.
Codex, Claude, Cursor and host Git requests share a relay mailbox, so only one
host request runs at a time. The queue waits at a blocked head entry; it does
not reorder pending work to bypass that entry. Externally launched workers in other
projects can run independently; task locks prevent simultaneous access to the
same task. A failed job pauses the queue and leaves later entries pending. Inspect the failed
task's activity before resuming. Resume continues the remaining work; it does
not retry the failed entry. Add that task again explicitly to retry it.

A failure leaves already-running jobs active and pauses further launches.
Pause prevents the next launch; **Stop** remains the control for an active job.
Queue state is stored in `Termic:Config/queue.json`, with `.bak` backup. Termic
always starts paused. It reattaches to a registered running worker; an
interrupted job without a worker becomes Needs attention and is never replayed
automatically. An invalid queue file disables dispatch until repaired/restored.

## Broadcast to agents

Open **Queue > Broadcast...** from a saved, idle task. Select agent profiles
with Shift-click and enter one shared instruction. **Queue copies** creates a
fresh source-copy task per selected profile, with separate instructions, files,
review journals and conversations. Existing tasks are preserved. YOLO is off in
these copies. Native CLI agent profiles must be configured to read `task.txt`.

Broadcast pauses dispatch and opens the queue. Inspect the new tasks and worker
limit before choosing Resume. Host profiles still run serially; independent
native/API tasks can use the parallel limit. This is not a race mode: every
queued task runs unless explicitly removed or stopped. A partial storage failure
leaves completed copies queued and reports the count; inspect unfinished copies
before retrying. No job starts automatically from the Broadcast dialog.

## Review agent edits

**Right Amiga U**, the Changes page or the board's Review button opens file
review. Select a file for a full-context unified diff on a black background:
green `+` lines are additions, red `-` lines are removals and blue lines are
headers. The View selector also offers the original Before / after comparison.
**Accept file** keeps the edit; **Revert file** restores the original after
confirmation. A generated version is retained as `.bak`. Reverting a new file
moves that file to `.bak`. Changes made since the recorded agent edit cause a
conflict, so review cannot silently overwrite a subsequent user edit.

Snapshots survive restarts in each task's hidden `.review.json` and
`.review-XX.before/after` files. They cover writes made through the agent's
`write_file` and `write_source` tools. Program/ARexx side effects, external
editors and the standalone MCP file interface are not captured by this journal;
use Git diff for those changes. Select an individual change for Accept change
or Revert change; whole-file actions remain available. Add to task appends a
review comment without sending it. See [partial review](search-review-recovery.md)
for limits and conflict recovery. Large changed regions use replacement alignment to bound
68k processing and memory; no lines are discarded. Missing final newlines are
marked explicitly. Resolving edits does not automatically mark a task Done.

## Editor, compiler locations and scripts

C/H, Python and ARexx receive syntax colours, including a delayed refresh after
editing. Recolouring preserves text, cursor, dirty status and Undo. It waits
while text is selected. Saving always exports plain source.

Build log lists recognized compiler locations below the output. Double-click
a VBCC or GCC-style diagnostic to open its source file at that line. Paths must
remain inside the task; unsupported diagnostic formats remain in the log.

Agent and MCP source tools support C/H, Python, ARexx and text/Markdown files.
Reserved task metadata and guidance remain protected from agent writes.
`run_python` executes a task's `.py` file with the pinned native MicroPython
runtime and returns its real exit status and captured output. It follows the
same access limits and cancellation rules as ARexx/program execution.

## Scratchpads

**Right Amiga L** opens task notes. Enter a name containing letters, digits,
`-` or `_`, choose New note, then edit and Save. Notes use the same
`.scratchpads/<name>` storage as the scratchpad MCP tools. Each note is limited
to 32 KiB and saves retain `.bak`. Switching notes and closing the window save
changes; a failed save keeps the note open. Notes cannot be saved while their
task is reserved by a queued or running job.

## Git branches, Pi worktrees and GitHub

**Right Amiga G** opens Git branches and worktrees. All built-in Git controls
run on the Pi, including Changes > Prepare Pi / Status / Diff / Commit.
Set the repository, task branch and base here first. No forced checkout is used.

The candidate's worktree actions now use the Pi over A314. See [Pi setup and
recovery](a314.md). Install Git and authenticate GitHub CLI (`gh`) on the Pi;
configure its Git author there. Mac/Windows remains the AI provider host.

- **Worktree status** prepares and inspects the task's private Pi checkout.
- **List / Create from base / Switch branch** manage Pi branches. Dirty files
  block branch changes. **Diff** compares against the cached base and includes
  uncommitted Pi changes; **Remotes** displays the configured URLs.
- **Fetch** updates origin without changing task files. **Merge base** asks
  before fetching and merging; conflicts remain on the Pi for review.
  **Abort merge** asks before discarding merge-resolution edits.
- **Sync and commit** transfers supported Amiga task source files and commits
  on the Pi branch. Dirty checkouts are refused, including untracked files.
  A first sync refuses different existing Pi files without a matching baseline.
  Subsequent syncs propagate tracked deletions only when the Pi copy is unchanged.
- **Pull sources** imports the Pi branch's supported editable files, preserves local
  edits and preflights conflicts. Deleted sources retain recovery copies.
- **Set upstream** configures an optional second GitHub remote for Fetch, Diff and
  Merge base, without changing the origin used for pushes.
- **Push branch** publishes existing Pi commits. **Merge PR** confirms and requests
  a normal GitHub merge pinned to the current Pi commit; GitHub checks still apply.
- **Create PR** asks before syncing, committing, pushing and creating/reusing
  a GitHub PR. GitHub credentials remain on the Pi.
- **Pi utilities**, also available from Tools, provides status, explicit task
  indexing, snapshot search, checksum-verified HTTPS downloads and ZIP/tar
  extraction on the Pi. Results appear in task activity.

Stop requests cancellation and retains the task reservation until the Pi
acknowledges completion. A crash does not replay claimed work. See [Pi transfer
limits and recovery](a314.md#candidate-operations) before importing a repository.
An interactive Amiga merge-conflict editor is not provided; resolve Git conflicts
in the Pi checkout, then import the result.

## Process-monitor acceptance task

The [Process Monitor](../amiga/apps/process-monitor/README.md) exercises a
complete development task: queue the agent, generate source through native
file tools, inspect kernel-facing code, queue compilation and a disposable
service self-test, review edits and mark the task Done. Its real hardware
report remains local; screenshots use synthetic data with controls disabled.

Long builds keep their worker registered until final state, log and result
are published. The queue waits for that registration to disappear before
starting another entry. A successful build also requires BuildProject's
fresh completion marker after Program.new promotion. Successful nested build
scripts must reach EOF; `Quit 0` can unwind the outer AmigaDOS script early.
Update TermicAgent and BuildProject together.

## Follow-ups and recovery

[Follow-up messages](follow-up-messages.md) can wait for a busy task without
replacing its instructions. Right Amiga T opens that queue; Right Amiga D
opens worker and lock diagnostics for the current task.

## Agent races (candidate)

Broadcast can create a race by selecting at least two agents and enabling
**Race: first successful task stops the other copies**. Each agent works in
its own task copy. Review the paused queue and choose a worker limit before
resuming. Actual host concurrency follows the connected proxy's advertised
capacity; older proxies continue to run one host job at a time.

The first successful completion reported to Termic wins. Queued siblings are
cancelled; running siblings receive cooperative Stop and remain reserved
until their worker exits. A failed contender does not pause its siblings.
If every contender fails, the queue pauses. Results are not automatically
merged into the original project; review the winning copy first.

Cancellation intent survives restart. Termic pauses the queue on restart and
reattaches to surviving workers. Race queues use file version 2, which older
Termic builds cannot read. Queues without race groups retain version 1.
Portable tests and native hardware acceptance passed: two real workers ran
concurrently with isolated sessions, the first success cancelled its sibling,
and both workers exited. Host claims prevent replay after interruption. See
[verification](verification.md) for the tested scope.


### Hidden, archived and trashed work

Project/Workspace menus and the shared list's Show filter manage inactive
work. Hide affects navigation only; hidden work remains on Kanban. Task archive
uses the existing Archived state and restores to Backlog. Archiving a project
places its work in Archived without overwriting child states; restore the
project before changing its task columns. Archive/delete refuse queued jobs,
running workers and live embedded Shells, including a project's child tasks.

Delete asks for confirmation and removes work to Termic's Trash view. It keeps
files in place and frees no disk space. Trashed projects/tasks are omitted from
Kanban. Restore from Trash retains earlier hidden/archive flags. These flags
are durable organisation metadata, not file-access permissions. See
[interface controls and persistence](amiga-interface.md).

## Workspace creation and editing

The tree calls projects Workspaces. `>`/`<` toggle a branch, and `[+]` after
a Workspace name opens Add Task for that parent. Tasks are indented; the idle
Ready suffix is hidden. One bottom + opens New Workspace, Add Task or Edit
Selected. Double-click opens details, including name, task instructions, AI
profile and per-task model. Renaming retains paths and queue identity.
See [the interface guide](amiga-interface.md) for GitHub preparation on the Pi,
model persistence, validation and recovery.

## Independent child agents in the development build

Choose **Task > New child agent** on an idle task, or use Quick Open.
Choose a name, profile, model and instruction. Creation saves the parent
and copies supported source into an independent task under the same Workspace.
The child starts with YOLO off, a new conversation and no remote operation.
Review its instructions before starting the agent. Source files and logs are
independent. Edits do not flow back automatically.

Related tasks appear as tabs above Agent activity. Select **+** for a child
of the current tab. Switching uses the standard save check. An unsuccessful
save leaves the current task selected. **x** dismisses the tab strip without
stopping jobs or deleting tasks. Up to four related tasks stay visible at a
time. Older tasks remain in the Workspace tree. The strip is session-local.
**Task > Open parent task** restores the link from a child after restart.
The parent must still be an active entry in the same Workspace. Hidden,
archived or trashed tasks need restoring first. Each tab is a separate
source-copy task. This does not share one editable checkout across agents.
