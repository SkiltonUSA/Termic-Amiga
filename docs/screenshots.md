# Termic Amiga screenshots

The README gallery shows the production MUI widgets with synthetic demonstration
projects, task instructions, activity and process rows. The Mac Proxy image
uses its built-in demonstration mode. These images contain no account keys,
private projects or live process telemetry.

Reviewed README images live in `docs/screenshots/`, referenced through relative
paths. They are documentation only: never upload them to GitHub Releases or
copy them into installers, LHA archives, SDK staging or app bundles.
`.gitattributes` excludes this directory from future Git source archives.
Raw capture evidence stays in gitignored `.context/screenshots/` outside release
staging. See [release policy](releases.md).

## Reproduce the captures

Build `amiga/native/tests/test_gallery_window.c` with the production GUI units
and use the written `scripts/amiga/accept_gallery.py` suite with ChromeProbe.
It requires an idle target and reserves the shared gateway on port 55110.
Select screenshots using repeated `--only` arguments; omit them for the full
gallery. Output must be outside release staging. The fixture checks window
geometry, source preservation, Tiny selection and complete screenshot rows,
then closes its own window and releases the reservation.

For the Mac app, run the packaged executable with
`--screenshot-fixture /path/outside/release-staging/ai-proxy.png`.
Inspect every capture before copying it into `docs/screenshots/`; a passing
capture transfer alone does not prove text is visible or the layout is useful.

## Editor overview, 7 December 2026

The main README uses `workspace-overview.png`, captured by the written
`accept_workspace_form.py --capture overview` flow on the Amiga A4000TX.
The production MUI widgets display synthetic Workspace/task rows, example C
source and a clearly labelled example CLI transcript. The fixture restores its
source before continuing the Workspace creation/editing checks and closes only
its own window. No user workspace or account data is included.

![Workspace tree, code editor and CLI](screenshots/workspace-overview.png)

## Current development candidate — 6 December 2026

The Workspace image comes from `accept_workspace_form.py`; the agent controls
and task-image window come from `accept_profile_options.py`. These are isolated
native fixtures on the A4000TX with synthetic names, scripts and image input.
Save/Use/Cancel, provider gating, attachment add/remove, the busy-task guard,
compact resizing and normal fixture shutdown passed. Both new window captures
were inspected. No running user workspace was closed.

![Expandable Workspace/task navigation](screenshots/workspace-navigation.png)

![Native agent controls](screenshots/agent-controls.png)

![Explicit task image attachments](screenshots/task-images.png)

## Earlier release gallery

These Amiga captures were made on 22 November 2026 after the 0.2.0 Beta
release, including the shared-palette contrast fix. The Guide also shows the
new orange link labels and single-column contents. These features are included in 0.2.1 Beta; the captures retain the earlier
0.2.0 development-build title. The Mac image shows
the packaged 0.2.0 Beta proxy in demonstration mode.

### Editor, Files and CLI

![Editor, Files and CLI](screenshots/workspace-cli.png)

### Agent activity and offline Tiny

![Tiny activity](screenshots/live-feedback.png)

![Tiny profile settings](screenshots/tiny-profile.png)

### Kanban

![Synthetic Kanban tasks](screenshots/kanban.png)

### Integrated processors

![Demonstration process rows, not live telemetry](screenshots/processors.png)

### MUI Guide

Orange labels identify local links. On a full Workbench palette, MUI uses
the nearest available shared colour (amber/yellow in this capture), keeping
the links distinct from the light body text. This historical capture predates clickable text links. The current development
Guide supports clicking wrapped links, keyboard activation and history; the
body remains read-only.

![MUI Guide contents](screenshots/guide.png)

### CLI acceptance

The native fixture submitted commands from both input methods and checked
history protection, output updates and unsent draft preservation.

![Native CLI acceptance](screenshots/cli-editable.png)

### Mac AI Proxy

![Proxy demonstration mode](screenshots/ai-proxy.png)

## Workspace search and individual review

`workspace-search.png` and `selected-change.png` show synthetic fixtures from
the written `accept_agents.py --search-review-only` suite for 0.2.3. Search
opened a nested source match; a comment was saved to task instructions, one
change accepted and the other reverted. Original settings and clipboard were
restored. These documentation images are excluded from source archives and
all installable packages.


## Follow-ups and recovery (0.2.4 Beta)

The native capture uses `accept_agents.py --messages-only` on the physical
Amiga with synthetic Tiny commands. It shows completed messages and the black
composer after failure recovery. The Proxy capture uses the packaged 0.2.1
app's `accept_desktop.py` suite against a synthetic MCP gateway. Neither image
contains user projects, tokens or account data.

![Completed follow-ups](screenshots/follow-up-messages.png)

![Proxy recovery](screenshots/proxy-recovery.png)
