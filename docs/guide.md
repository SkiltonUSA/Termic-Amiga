# Termic Amiga quick start

Press **Help** on the Amiga or choose **Help → Contents**. Click orange links to
open chapters. **Back** retraces your steps. **Find** searches the current
chapter. For offline reading outside Termic, open `Program/Termic.guide` in
MultiView. [Installation and upgrades](amipkg-release.md) covers prerequisites.

## Run a program without a network

1. Choose **Workspace → New Workspace**, enter **CounterLab** and leave
   the GitHub address empty. Choose **Create**. Expand the Workspace and
   select **Main workspace**.
2. Open **main.c** under Files. Search for `Termic Project` using the field
   beneath the editor. Change the title inside the quotes to `My Counter`.
3. Press **F8** to save, then **F6** to build. Check **Build log** for
   success. Double-click a diagnostic to jump to its source. If the build
   failed, fix it before running. The previous executable stays available.
4. Press **F7** to run. In **My Counter**, choose **Increment** twice and
   **Reset**. The counter should return to zero. Choose **Quit**.

## Read the source with Tiny

On **Agent**, select **Tiny 2.1**. Put `/files` in **Task instructions** and
choose **Task → Start Agent**. Run `/read main.c` the same way. Look in
activity for the saved source. Try `/docs yolo` to search the installed
manual. [Tiny commands](tiny.md) explains memory, editing and handoff.

## Choose where to work

| Goal | Action | What changes |
| --- | --- | --- |
| Ask another question about the same files | Change the Chat selector | Separate history, shared task files |
| Try a different solution | Click **[+]** after the Workspace name | A task gets its own source copy |
| Compare two agents | Save, finish the Shell, then **Task → New child agent** | A linked task starts with its own files and automatic approval off |
| Keep a result | **Task → Compare agents** after both finish | Selects a winner and keeps both copies. Merge separately. |

Use **View → Review agent edits** to inspect changes and **View → Kanban board**
to track work. **Review** means the agent finished. Build and check the result
before **Task → Mark Done**.

## Find a control or recover a job

- The top magnifier opens **Quick Open**. Type a filename or start with
  `>` for actions. The lower magnifier searches inside the active file.
- Choose **View → Reset panel sizes** to recover hidden panels. In a small
  window use the pane selector to reach Workspace, Files or CLI.
- Check **View → Task queue** if work stalls. **Pause** holds new work.
  **Stop** requests cancellation. After a disconnection, check activity,
  files and **Tools → Recovery** before resending a job.
- **View → Refresh status** checks the proxy heartbeat. Verify the host
  proxy and pairing for remote agents. Local builds and Tiny work offline.

## Next steps

[Agents and accounts](development-phases.md#host-accounts-and-models) ·
[Pi setup](a314.md) · [Git and repository groups](git-review.md) ·
[Scheduled work](scheduled-work.md) · [Full AmigaGuide source](../amiga/native/Termic.guide)
