# Installation drawer layout

Version 0.2.3 Beta uses the following layout. Historical 0.2.2 Beta archives
retain their original flat layout; their bytes are unchanged. The development
Amiga has been migrated without moving external projects.

```text
Termic-Amiga/
  Termic Amiga
  Termic Amiga.info
  README.txt
  ABOUT-LICENSE.txt
  Projects/
    Starter/
  Program/
    TermicNative, TermicAgent, TermicMCP, TermicStorage, TermicCheck
    Config/, Prompts/, Tools/, SDK/, Source/, Template/, Examples/, apps/
    Termic.guide, ReadMe, LICENSE, build and installation scripts
```

The launcher and its `.info` appear as one application icon in Workbench.
The drawer explicitly shows all files, so the documents and folders use
standard Workbench icons without additional .info files.
ABOUT-LICENSE.txt includes the complete project licence. The original LICENSE
and dependency notices are retained under Program. The parent drawer icon is
`Termic-Amiga.info`, beside the installation drawer on its containing disk.

All additional installation files belong under Program, including Relay,
Backup, Acceptance, worker logs and the optional Projects.hdf disk image.
Do not store screenshots anywhere in the installed tree or release archives.
Screenshot evidence stays in the host's gitignored `.context` directory.
Source repository structure is separate from this user-facing installation.

## Launching and building

The launcher resolves Program/TermicNative relative to its own location.
No existing assign is needed to launch it. TermicNative assigns `Termic:` to
its own Program drawer. Existing tool, SDK, configuration, relay and Guide
paths therefore remain `Termic:Tools`, `Termic:Config`, and so on.

On a fresh installation the local project root is `Termic:/Projects`; the
slash after the colon selects the parent of Program in AmigaDOS. Starter is
`Termic:/Projects/Starter`. GUI, worker and MCP defaults agree. A configured
external project root, for example `TMGIT:Projects`, takes precedence.
Older flat development fixtures retain their previous project defaults.

For Shell operations, substitute your actual installation path:

```text
Assign Termic: SD032G:Termic-Amiga/Program
Execute Termic:Setup
Termic:TermicCheck --gui
"SD032G:Termic-Amiga/Termic Amiga" --check
```

`Execute Termic:BuildNative` builds supporting binaries in Program and the
launcher in its parent. It refuses the old flat source layout. AmiPkg creates
the same layout under SYS:Programs and assigns Termic: to its Program child.

## Migrating an existing installation

Do not drag only the executable into Program or unpack over a live installation.
The launcher, supporting binaries, scripts and saved paths must change together.
Use an exclusive gateway reservation for remote migration. A paused gateway or
another task's reservation must be resolved before touching the machine.

1. Finish all Termic workers and relay requests, save the editor and close
   Termic normally. Check that no TermicJob ports remain. Back up the installation
   and S:User-Startup outside the active drawer, recording checksums for Config,
   project data and any files being replaced. Keep recovery evidence private.
2. Inventory the existing drawer. Refuse to merge into an existing Program
   drawer without reviewing it. Leave Projects in place. Move the old Project
   starter into Projects/Starter only if that destination does not exist.
   Preserve every project and task file; never replace them with package samples.
3. Move supporting files and drawers into Program, including Config, SDK, Tools,
   Source, Template, Prompts, Examples, apps, Relay, Acceptance and Backup.
   Keep only the launcher, its icon, README.txt, ABOUT-LICENSE.txt, Projects and
   Program at the top. Archive old launch icons inside Program/Backup. Review
   unknown directories before moving them so an unconfigured user project is
   kept with Projects. Do not delete unknown files as cleanup.
4. If Projects.hdf is mounted through diskimage.device, finish all clients and
   safely eject that image before moving it. Do not rename an active backing
   image or recreate it. Remount from Program/Projects.hdf and verify the same
   TMGIT volume and project data afterwards.
5. Install the matching new launcher and supporting binaries/source/scripts.
   Preserve Config, user prompts and credentials. Update known saved paths
   only where their destination moved: `Termic:Projects` becomes
   `Termic:/Projects`, and `Termic:Project` becomes `Termic:/Projects/Starter`.
   Apply the same mapping to physical paths inside this installation. Inspect
   projects-drawer, last-workspace, queue paths, ENV:/ENVARC: preferences, custom
   scripts and host proxy settings. External project paths remain unchanged.
   Back up every edited file; do not do a global replacement across credentials,
   source, model data or transcripts.
6. Update any existing Termic assign in S:User-Startup to the Program drawer.
   Update custom absolute SDK/tool/relay paths to include Program. Prefer
   `Termic:Relay` in proxy settings. Do not create duplicate startup assignments.
7. Set the assign, run Setup and the dependency checker, and use the launcher's
   `--check` and `--check-icons` options. Launch from the Workbench icon and verify
   Guide, project selection, file editing, a synthetic native build and CLI
   working directory. Check saved settings and project checksums again.

If migration fails, keep its journal and reservation for recovery. Close any
started Termic processes before restoring the saved launcher, reversing the
recorded renames and restoring only edited settings/startup files. Restore the
previous assign and image mount. Never delete project edits created after the
backup, and never run the migration a second time over a partial move.

## Packaging checks

package_native.py and validate_amipkg.py enforce an exact root allowlist and
check that native binaries, the Guide and tools are inside Program and Starter
is inside Projects. CI tests reject stray executables, icons, legacy ReadMe,
backups and PNGs at the top level. Existing no-PNG and licence checks still apply.
