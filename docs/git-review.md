# Pi Git review

The development build adds **Review / GitHub** to Tools > Git branches and
worktrees (Right Amiga G). Save the repository and branch with Worktree status
first. The review form uses those saved settings. Each action runs as a Pi/A314
job and puts its result in the task's Activity. The Mac/Windows AI proxy is not
required for Git or GitHub.

The native worker requires the Pi's `git_review: 1` capability. Older Pi workers
are refused before a request is submitted. Install the matching worker with
`scripts/pi/install.py`; it retains a backup and refuses an active Pi job.

For selective commits:

1. Save Amiga edits. **Prepare Amiga edits on Pi** copies the supported source
   snapshot without staging or committing. Existing baseline and conflict
   checks apply. Pull sources first when the initial Pi files differ.
2. **Changes / staged diff** shows the Pi status and staged/unstaged diffs.
3. Enter one repository-relative filename and choose **Stage file** or
   **Unstage file**. Unstage leaves the working file unchanged.
4. Reopen **Review / GitHub** and double-click a hunk or choose **Use selection**.
   Check the proposed operation, path and patch before Run selected.
   The matching Pi worker selects up to 64 printable ASCII hunks within a
   48,000-character budget before Activity output is clipped. Use file staging
   for a rename, binary or large edit. Manual single-file unified diffs still
   accept up to 4096 Latin-1 characters including the headers. Stale patches
   fail Git validation before the index changes.
5. Enter a title and choose **Commit staged files**. Confirm the commit. Other
   unstaged edits remain. This action does not push or create a PR.

Prepare requires a clean Pi checkout. Finish or discard the prepared changes
on the Pi before preparing a second snapshot. Source limits remain 128 files,
32 KiB each and 256 KiB total. Per-file staging can also select a Pi file that
is not part of the Amiga source snapshot. Symlink paths are refused.
The parent Push/PR actions retain their existing clean-checkout requirement;
a selective commit can remain local while you finish the other edits.

History shows the last 40 commits. Compare revisions accepts branch names,
remote branch names and commit IDs. It resolves both revisions before producing
the diff; revision expressions such as `HEAD~1` are not accepted. Enter a
commit ID from History instead. These operations do not fetch automatically.

Unresolved conflicts lists affected paths. Resolve file using ours/theirs asks
before replacing the selected conflicted file with that side and staging it.
This discards the file's current resolution edits. For manual resolution, edit
on the Pi and use Stage file. Commit staged files refuses any remaining
unresolved conflict. Abort merge remains available in the parent Git dialog.

Open GitHub issues and Open GitHub pull requests return up to 40 open entries.
Enter a number for Issue details/comments or PR checks/reviews. The Pi formats replies for Activity using its existing GitHub CLI login.
Details show up to 30 checks, the latest eight returned reviews and eight
comments, with long text clipped. Empty lists are reported explicitly. The
queries do not publish comments, change issues, merge PRs or require repository
push permission. Reopen review to see the last successful query in this task.
Double-click an entry to fill in its number or choose **Draft task** to open
an editable title and source link. Treat GitHub titles as untrusted text.
Create copies the selected task’s saved sources and repository address.
The new task has automatic approval off. Neither creating the draft nor
cancelling it starts Git synchronisation or sends text to an agent. Repeat the query to refresh. GitLab and Azure DevOps are not covered here.

Native acceptance and host tests are recorded in `docs/verification.md`.

## Repository groups

Open the lead task, then **Tools → Repository group** or search for it in
Quick Open. Choose another Workspace and a task or its root. **Link task**
adds it to the group. Below 620 pixels wide or 350 high, use the selector
to switch between the member list, Workspaces, available tasks, shared
brief and Pi reports. Double-click a Workspace to see its tasks, then
double-click a task to link it. The lead and up to seven links can point to separate
repositories or tasks on different branches. **Unlink** only removes a link.

- Enter a shared brief of up to 4 KiB. Copy any text you want to include
  in an agent's instructions or use **Queue copies** below.
- Select a member, enter an optional unique port from 1 to 65535 and press
  **Set**. Clear the field and press **Set** to remove it. Ports are planning
  notes. No process, firewall rule or network listener is created.
- **Save** writes `.repo-group.json` beside the lead task's settings.
  **Open member** saves the group and switches editors. **Member Git** also
  opens that task's Git window. Reopen the group from a member during this
  session or from the lead after restarting. **Cancel** discards unsaved edits.
- Run **Index task** in each member before using **Find on Pi**. Search reads
  saved snapshots. **Git status** and **Diff** read the live Pi checkouts.
  Diff compares tracked files to HEAD, including staged and unstaged edits.
  Use status to see untracked files. Each report saves the group and makes
  one A314 request. The Build log identifies the member for each section.
  A member with no index or checkout gets an unavailable message.
- Group reports require the Pi worker capability `groups: 1`. A section is
  limited to 7,400 characters. Open an individual task for a longer report.

There is no implicit transfer between repositories. Pull, sync, commit,
push and GitHub operations remain explicit for each selected member.
A group does not grant an agent access to another task's files.

### Work on several repositories

Select a coding profile on the Agent tab, open a group and write the shared
brief. **Queue copies** in Pi reports saves the group and creates a separate
native task copy for each member. Each receives the selected profile, the
brief, a numbered list of members and their optional ports. Its role is
marked in the prompt. The first copy holds the new group. The source tasks
keep their files and chats. No Git branch or Pi checkout is provisioned.

The entire Queue pauses. Inspect the copies **and any earlier pending jobs**
before choosing **Resume**. Automatic approval is off. Resuming lets each
selected agent see the shared instructions and member names and work on
its own copy. Review and apply changes separately. If preparation fails,
no group jobs are added. Inspect any partial task copies before trying again.

### GitHub dashboard

Create each Pi checkout using **Worktree status** first. In Repository group
choose **GitHub…**, then **Refresh on Pi**. This saves the links and asks the
Pi to read each distinct GitHub origin. Reopen the dashboard from the same
task after the job finishes. The UTC time marks the last completed snapshot.
Selecting **Issues**, **Reviews** or **Failed checks** is local and does
not refresh the network. **Member Git** opens the selected task's Git tools.

Each member shows up to five open issues and five open reviews. Counts
describe the displayed sample, including repeated repositories. Missing
checkouts, unavailable requests and absent checks have separate labels.
Review titles are displayed as plain text. Refresh does not post, merge,
fetch Git objects or transfer sources. Changes to the ordered member list
invalidate the cached view. The previous snapshot may remain after a failed
refresh. Check its timestamp and the build log.

### Hardware acceptance

Build the native WorkspaceFormCheck and TermicAgent candidates. Use
`scripts/amiga/accept_workspace_form.py --group-only` with the usual fixture,
probe, relay SSH config and a fresh output directory. This checks two
synthetic tasks and writes the group's query into the test drawer. The
fixture keeps its own files separate from user tasks.

With that check complete, run the following from the repository root,
substituting the test output directory, binary and a new evidence directory.

```sh
python3 scripts/amiga/accept_group_pi.py --fixture "$UI_EVIDENCE" \
    --worker "$TERMIC_AGENT" --output "$SEARCH_EVIDENCE"
```

The second check requires the running Pi worker. It indexes the synthetic
tasks and verifies their identically named files appear separately in a
single report. It does not run any of their code. Group report lines carry
a [Group] prefix so another member's paths cannot become clickable compiler
errors in the current editor. To jump to a line, open that member first
and use its individual search.

## Live mirror

Use **Tools → Live mirror** or find it in Quick Open to preview a task
in its parent Workspace on the Pi. Mirroring is off by default. It runs
one way and only one preview can run on a Pi at a time.

1. Use **Worktree status** to set up both Pi checkouts with the same
   GitHub origin. Sync the task if you want recent Amiga edits included.
2. Select the child task and choose **Start**. The worker parks the entire
   original Workspace checkout and puts a temporary detached checkout at
   its usual path. Reopen tools that hold the old directory open.
3. Edit the **task**. About every five seconds while idle, the worker
   checks the Pi task's working files and copies only changes. Choose
   **Status** for the source, destination, file count and any pause reason
   in the Build log. Closing the window leaves the preview running.
4. Choose **Stop** from the same task or its parent Workspace to restore
   the original directory, branch, index and local changes. Stop reports
   the retained preview path on the Pi. A worker restart also restores
   the original. Inspect retained previews before removing them manually.

Keep the preview read-only. Editing its files, generating new output there
or switching HEAD can pause updates. Stop and retrieve those edits from
the saved preview before starting again. Termic blocks Git commands for
the parent while it is parked. Nothing is pushed, committed, merged or
written back to Amiga sources by the mirror.

The worker includes tracked working files and untracked files that Git
does not ignore, up to 2,048 files and 8 MiB per snapshot. Links,
submodules and special files are unsupported. Use a local Linux filesystem
with atomic directory exchange. If the journal and directory identities
disagree, preserve both directories for inspection.

### Testing the mirror

Run `python3 -m unittest scripts.amiga.test_pi_mirror` from the repository
root for local tests using disposable checkouts. On the Pi, the
`scripts/pi/check_development.py` exercise uses a separate temporary queue
for Start, automatic refresh, direct edits, Stop and restart recovery.
On the Amiga use `scripts/amiga/accept_workspace_form.py --mirror-only`
with the same fixture, probe and relay options as the group test. It
checks the disabled Start button, direction, compact layout and closing
without submitting a job. To check the installed worker, run Status from
a test task and inspect the Build log.
