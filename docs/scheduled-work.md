# Scheduled work

The development build adds **Task > Scheduled work**. The scheduler dispatches
while Termic is running, using the Amiga's local clock. Agent calls still run
through the selected native/proxy profile; builds use the existing build path.
It does not install a second daemon or schedule work while the Amiga is off.

Select a saved Workspace or task, open Scheduled work and choose New. Give it
a name, a future `YYYY-MM-DD HH:MM` time and an action:

- **New agent task** copies the source into a separate task and runs the selected
  agent with the saved instruction. Each run has independent files and history.
- **New build task** builds a separate source copy, leaving the original intact.
- **Message this task** sends the saved message to the existing task through its
  conversation path, without replacing `task.txt`.

Choose Once, Hourly, Daily, Weekdays or Weekly. Save creates/updates a paused
schedule; Enable explicitly permits dispatch. Agent selection uses that
profile's saved settings at run time, including its access limits, model and
hooks. New task copies have YOLO off. Messages retain the target task's existing
execution settings and use the selected profile's resume setting.

Pause prevents subsequent runs; it does not cancel an active one. Last task
opens the most recent task, where Stop retains its normal cooperative behaviour.
Report shows the recorded outcome and task path. Run reports are kept under
`<Workspace>/.schedules/`; task transcripts and build logs stay in their tasks.
An outcome of 20 may mean an unconfirmed launch/completion, not an observed
program exit code. Inspect the task and Recovery before trying again.

The schedule list holds 16 entries, with instructions up to 4096 bytes each.
Names are limited to 79 bytes. There is at most one active run per schedule;
the existing worker and proxy limits also apply. Busy sources and unsaved
source/instruction buffers defer dispatch without saving them automatically.
An unavailable or archived Workspace/task, or a missing profile, pauses the
affected schedule.

One overdue slot runs on return; missed repeats are skipped rather than
creating a burst of old jobs. Subsequent slots keep the original local clock
time. The Amiga clock must be correct; there is no separate timezone database
or automatic daylight-saving adjustment. Moving the clock backwards cannot
replay a recorded slot.

`Program/Config/schedules.json` and its backup retain the definitions and each
run claim. A claim is saved before creating files or submitting a worker.
Interrupted monitoring becomes Needs attention on restart and disables that
schedule; it never automatically resubmits an uncertain run. Inspect the
existing task, choose a new future time, Save and Enable to continue. Removing
a definition preserves its existing tasks and reports.

Idle schedule timers can sleep up to 30 seconds. A new build/search shortens
that wait immediately; busy work retains the existing polling cadence. There
are no directory scans or network requests on an ordinary idle schedule tick.
Definitions and reports remain on disk, not in the disposable RAM view cache.

Native UI and worker acceptance are tracked in `docs/verification.md`.

## Inspecting saved schedules

Run **Termic:TermicMCP --schedules Demo** locally, or add a decimal ID as the
last argument to inspect one schedule. With MCP enabled, call schedule_list
with {"project":"Demo"} or schedule_report with {"project":"Demo","id":"1"}.
Use the Workspace drawer name. Both return JSON arrays with the stored state,
due time, last claimed time, run count and latest result when available.
These read-only summaries omit prompt bodies. A saved working state is not a
live process check. MUI owns dispatch, run claims and recovery.

## Change schedules from Shell or MCP

Open the matching development build of Termic. The native client sends edits
to the running MUI application through a local Exec message port. Only that
application changes the schedule store. No timer polls for commands.

Save this example as RAM:build.json. Choose a future time on the Amiga clock
and replace Demo with the Workspace drawer ID.

    {"project":"Demo","name":"Check build","action":"build","due_local":"2027-01-04 09:15","repeat":"weekdays"}

Use Shell to create and review it. Replace 3 below with the returned ID.

    Termic:TermicMCP --schedule create RAM:build.json
    Termic:TermicMCP --schedules Demo 3
    Termic:TermicMCP --schedule enable Demo 3
    Termic:TermicMCP --schedule pause Demo 3
    Termic:TermicMCP --schedule delete Demo 3

New entries always start paused. Review instructions and profile settings in
Task > Scheduled work before enabling an externally supplied entry. Enabling
an overdue slot permits immediate dispatch. Pause leaves active work alone.
Delete requires a paused, idle entry and the Scheduled work window closed.
Tasks and reports survive deletion.

With MCP enabled, schedule_create accepts the same JSON fields. The optional
task field is a task drawer ID within the Workspace. Use action build, agent
or message. For agent and message include agent (a saved profile ID) and
instruction (1 to 4096 bytes). Repeat defaults to once. Other values are
hourly, daily, weekdays and weekly. Weekend dates for weekdays advance to
Monday. To pause, call schedule_pause with {"project":"Demo","id":"3"}.
MCP cannot enable or delete schedules. CLI commands are local and independent
of the MCP setting.

If the client reports an unconfirmed change, inspect the list before trying
again. A timeout can occur after the owner has written the change. The client
does not replay expired requests.
