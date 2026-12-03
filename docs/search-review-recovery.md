# Workspace search, change review and command recovery

Added in 0.2.3 Beta. These features run in the native MUI 5 application.

## Find in workspace

Choose **Edit > Find in workspace** (Right Amiga F), enter text and press
Return or Find. Search includes subdirectories of the selected workspace;
a task searches its own snapshot, not other tasks or unrelated projects.
It is case-insensitive and lists one result per matching line. Double-click
or Open opens the file at its line and column. Unsaved editor contents are
saved before searching or opening a result. After switching workspaces,
search again; old results cannot open a file in a different workspace.

Scanning yields to MUI between small batches. Stop and Close release its
locks. Limits are 128 matching lines, 4096 directory entries, eight directory
levels and 32 KiB per source file. Binary files, filesystem links, hidden
state, logs, SDK/Tools, backups, node_modules and nested Tasks are excluded.
The six named agent guidance files are included. Skipped files and limit
conditions appear in the status. Results describe disk contents at scan time;
editing or external changes can move a previously reported line.

## Review individual changes

Choose **View > Review agent edits** (Right Amiga U). Select a file, then a
change below it. The focused diff shows its original and generated line
positions. Accept change updates the review baseline without changing the
working file. Revert change restores only that change. Other changes remain
pending. Whole-file Accept/Revert remains available; after partial acceptance,
Revert file restores the updated baseline and preserves accepted changes.

Enter a comment and choose Add to task to append its filename, generated line
and text to task instructions. Nothing is sent automatically. Start the agent
when ready. Busy or queued tasks cannot be reviewed or commented on.

Up to 128 distinct changes can be selected per file. Larger reviews use the
whole-file actions. Diff alignment remains bounded on 68k; a large changed
region can appear as one replacement. User edits since the agent's write
cause a conflict. Refresh stale selections; do not discard later edits to
make the review pass. The journal covers agent file-writing tools, not arbitrary
CLI/ARexx side effects or native MCP writes. Use Git diff for those.

Partial review uses fresh snapshot slots and backup-and-replace journal saves.
An interrupted write deliberately becomes a conflict. Keep the working file,
its .bak, .review.json and .review.json.bak, and .review-*.before/after when
recovering; compare them before restoring a journal. Do not automatically
replay a revert after a storage failure.

## Commands and Stop

Each Shell command runs in an owned asynchronous Shell. TermicAgent waits for
it to exit and requires a fresh command result receipt. Stop sends cooperative
break signals to that Shell. The worker's port and .busy remain until the
Shell has exited, so another client cannot start work over a running command.
After ten seconds without an exit the worker reports the delay. Programs that
ignore breaks may still require operator intervention; this is not forced
process termination or a guarantee that arbitrary code can be stopped.

Keep worker output in job.log or a separate *-worker.log. The compiler owns
build.log and the command runner owns .command.log/.command.rc. A locked or
unwritable build.log is rejected before the compiler starts, preventing the
observed Shell redirection retry loop. Do not delete .busy while a TermicJob
port exists. Arbitrary commands that launch their own background processes
remain responsible for those processes.

## Large file checksums

Use the background checker for archives and disk images, rather than a long
synchronous amiga_checksum gateway request. TermicCheck --checksum streams
16 KiB blocks and emits CRC32, byte count and the exact path. The host helper
launches it through a registered native worker and polls small receipts:

```sh
python3 scripts/amiga/checksum_remote.py 'Work:archives/example.lha' \
  --output .context/checksum-example
```

The default parent is Termic:Acceptance. Install the 0.2.3 worker/checker first.
The helper uses the reservation gateway on 55110 and never bypasses it. Its
output directory records the synthetic job path and a private recovery-file
pointer. On timeout, inspect the Amiga and gateway, then repeat the same command
with --resume (and the printed --reservation-file if needed). Resume polls the
original job and never launches another one. A timeout cannot establish that
the file or worker is idle; the reservation is retained for recovery. Keep job
files until you have verified the result. CRC32 detects transfer corruption;
release authenticity uses SHA-256 separately.
