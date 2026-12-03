# Follow-up messages and recovery

Termic Amiga 0.2.4 Beta adds **Workspace > Follow-up messages**
(Right Amiga T). This is a separate composer, available while the selected
task's instructions are locked by a worker. It does not replace `task.txt`.

Write a message and choose **Queue message**. The target is shown above the
composer. A draft stays attached to that workspace if you switch tasks. Close
an empty composer and reopen it to choose a different workspace. Each entry
keeps the task's saved agent profile, model, read-only setting and conversation
resume setting. Unsaved profile changes in Settings are not used. Changing
those saved profile settings before dispatch pauses the entry for inspection.
A blank model still inherits the provider or global default at dispatch;
the queue does not freeze account credentials or global provider defaults.

Choose **Resume** to enable delivery. Messages run in arrival order, one at a
time, when their target workspace is idle and a worker slot is available.
A blocked first message holds later messages. Host requests share the existing
serial relay. The regular task queue also uses worker slots and can delay
follow-ups. **Pause** prevents subsequent launches; Stop cancels active work.
The queue holds 16 entries of up to 4096 bytes each. Sent entries remain until
removed or cleared. CLI, ARexx and script profiles are not message targets.

Delivery uses the profile's existing conversation handling. A saved resumable
host/API session can continue; disabling Resume starts a new conversation.
Tiny's local commands, such as `/docs`, `/read` and `/remember`, are supported.
Tiny inference still accepts only a short question of up to 72 ASCII characters;
queueing a longer message does not expand the model's context or capabilities.
The queue stores message text locally, so avoid putting credentials in it.

## Failure and restart

The queue is stored in `Termic:Config/messages.json`. It starts paused after
Termic restarts. A registered worker is reattached. A completed delivery needs
a matching `.message-result` receipt; an uncertain or failed delivery becomes
**Needs attention**. It is never retried automatically. Inspect the task log,
remove that entry, and explicitly queue a new message if a retry is appropriate.
Resume remains blocked while an attention entry is present. A message with an
existing receipt is refused by the worker if submitted again.

If the queue cannot be read or saved, delivery is disabled. Preserve
`messages.json`, its `.bak`, and the task's `.message.json`, `.message-result`
and logs while investigating. Do not delete locks or replay a request merely
because the UI lost contact with its worker. Disk writes use backup-and-replace;
there is no claim of transactional delivery across a power failure.

## Recovery controls

**Tools > Recovery** (Right Amiga D) shows the selected workspace's worker,
last result and task locks. Refresh updates the report; Task log shows its
output. Stop worker requests cooperative cancellation of that workspace's
registered worker. Messages and Task queue open their existing management
windows. An absent worker port does not prove an asynchronous launch is idle,
so this window preserves uncertain locks instead of clearing them blindly.

In the Mac or Windows **AI Proxy**, stop the proxy and open **Recovery**:

- **Inspect** reads gateway state without taking ownership or changing it.
- **Enable after inspection** requires the checkbox confirming that Workbench
  has no requester or command pending. It does not restart a task.
- **Release my idle reservation** resumes only the proxy's saved token, checks
  for active/queued gateway operations and Amiga worker/relay ports, and then
  releases it. A foreign reservation, active worker or failed check is retained.

The desktop controls use port 55110 and the same private reservation file and
process lock as the relay. They cannot recover another acceptance client's
reservation; use that run's recovery instructions instead. Tokens never appear
in the dialog. Paused state is never cleared automatically.

See [gateway recovery](bridge-recovery.md), [task workflow](task-workflow.md)
and [AI Proxy setup](ai-proxy.md) for the related controls.
