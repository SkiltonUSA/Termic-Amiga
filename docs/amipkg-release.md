# Building and validating an AmiPkg release

The release consists of the native `.lha` installation kit and a pinned
`termic-amiga.json` AmiPkg entry. The entry is suitable for catalog review; it
does not by itself add Termic to the public AmiPkg catalog. No catalog submission
or signing is performed by these scripts.

## Prerequisites and installation behavior

The recipe requires AmigaOS 3.2, 68020+, **MUI 5.0 already installed**, and
`C:lha`. It declares dependencies on TextEditor.mcc 15.56 and AmiSSL 5.27. It
deliberately omits the catalog's MUI 3.8 package. MUI core is never installed or
replaced by the Termic kit.

The fresh-install destination is `SYS:Programs/Termic-Amiga`. In the current
source, the launcher and documents stay at its top level, local projects live
in `Projects`, and all supporting files live in `Program`. `Termic:` points to
`SYS:Programs/Termic-Amiga/Program`. See [layout migration](installation-layout.md)
when upgrading a flat installation. The published 0.2.2 kit predates this layout.
From 0.2.7, the recipe copies application files only. Config, Prompts, Projects,
relay state and other files created during use are excluded from package
receipts. Replaceable seeds live under Program/Defaults; InstallDefaults copies
only missing settings and creates Starter only when that workspace is absent.
The post-install script assigns `Termic:`, extracts the pinned SDK
archives, installs the bundled native Git/MicroPython tools and runs
`TermicCheck`, then generates native Workbench icons using the launcher. Post-script failure is a warning in AmiPkg; read its output and
run `Termic:TermicCheck` again before launching. No User-Startup line is added;
TermicNative assigns its own program drawer when launched.

TextEditor is copied into the active `MUI:` drawer only if absent. An older
existing class is preserved and reported by TermicCheck. AmiSSL's catalog
package installs libraries; a full upstream AmiSSL installation with working
certificate configuration is still needed for verified HTTPS. The checker
verifies versions/files, not certificate validity, network connectivity, GitHub
login or API access. `TermicCheck --gui` checks only CPU, OS, MUI and TextEditor.

For an existing installation, close Termic and finish workers, then follow the
[layout migration procedure](installation-layout.md). Do not unpack over a live
installation. Preserve configuration, projects, task drawers, prompts, ENV
settings and keys. Read the one-time adoption procedure below before using
`upgrade` on an installation registered by an older recipe.

## Upgrades and existing installations

AmiPkg supports `amipkg upgrade termic-amiga`. It requires both an installed
package receipt and a catalog containing the replacement version. Downloading
termic-amiga.json alone does not configure that catalog. Termic is not currently
published in the upstream signed catalog; local catalog acceptance is distinct
from automatic repository updates.

**Do not directly upgrade a receipt created by the 0.2.6 or older recipe.**
AmiPkg 0.7.11/0.7.12 force-removes the previous receipt's files before it runs the
replacement preScript. Those older receipts include mutable starter projects
and settings. A new preScript cannot protect files already removed by AmiPkg.

Before a first managed upgrade, close Termic and its Pi Terminal normally,
finish workers, back up the installation and its package-manager database,
and verify the target path
in the replacement catalog entry. Re-register the old version against a small,
dedicated bootstrap drawer using AmiPkg's supported `adopt` command. Re-adoption
replaces ownership records without deleting the former files. For example,
after selecting a catalog entry for this exact physical installation:

```text
MakeDir Work:Termic-Amiga/Program/PackageBootstrap
Echo "Existing manual installation: 0.2.6 Beta" >Work:Termic-Amiga/Program/PackageBootstrap/version
amipkg adopt termic-amiga Work:Termic-Amiga/Program/PackageBootstrap 0.2.6-beta
amipkg upgrade termic-amiga
```

Substitute the actual installed version and path. Never adopt the entire
Termic drawer: that would claim ownership of workspaces and credentials again.
After installation, check the receipt excludes Config, Prompts and Projects,
run TermicCheck, and verify the running window version. Subsequent managed
upgrades use only application-file receipts. Obsolete files from the old manual
installation remain unowned; inspect them separately rather than deleting them
automatically. Do not edit AmiPkg's database directly.

An open Pi Terminal can hold `Program/Tools/Pi/Terminal` in use. The tested
native client can report installation success while omitting an in-use file
from its receipt. Check receipt coverage as well as `amipkg doctor`; doctor
only checks files that were recorded. Close the terminal before upgrading,
or before a subsequent `amipkg reinstall termic-amiga` to complete ownership.

For a custom location, generate the catalog entry with `--install-dir`, for
example `--install-dir Work:Termic-Amiga`. Preserve that destination when
refreshing the catalog. Upstream `amipkg dir` affects generic packages, but does
not relocate recipe destinations. The archive URL and SHA-256 remain identical
to the published GitHub package. Back up before every upgrade: upstream removes
old program files before installing replacements and does not provide an atomic
rollback if the new installation fails. User data is excluded from the new
receipt, but the application may need reinstalling after such a failure.

## Reproducible host commands

Supply original archives matching `amiga/native/sdk-lock.json`, the pinned
MicroPython files under `downloads/MicroPython`, and compiled Hunk binaries
named TermicNative, TermicAgent, TermicMCP, TermicStorage, TermicCheck and
TermicLauncher, plus validated `Termic Amiga.info` and `Termic-Amiga.info` icons.
The archive opens as `Termic-Amiga`, with one visible application icon.
README.txt and ABOUT-LICENSE.txt are generated from the main GitHub README
and project licence and installed beside the application.
The current source also requires the offline Tiny drawer built using
[the Tiny instructions](tiny.md); older release archives predate Tiny.

```sh
python3 scripts/amiga/package_native.py \
  --downloads downloads --binaries binaries --tiny /path/to/Tiny \
  --output Termic-Amiga-0.2.7-beta.lha --lha /path/to/lha

python3 scripts/amiga/package_amipkg.py \
  --archive Termic-Amiga-0.2.7-beta.lha \
  --archive-url https://github.com/SkiltonUSA/Termic-Amiga/releases/download/v0.2.7-beta/Termic-Amiga-0.2.7-beta.lha \
  --version 0.2.7-beta --output termic-amiga.json
```

These commands describe the 0.2.7 Beta release. For subsequent builds, select
a new version and its actual archive URL; never reuse a published URL for
changed bytes.
The URL must identify the exact bytes uploaded. Use a new output filename for
each build; neither script silently replaces an existing archive/entry. The kit
is built from tracked templates and verified inputs, never a live installation.
It contains an empty API key and no user tasks, queue history or job logs.

Clone the upstream authoring catalog and client separately, then validate:

```sh
python3 scripts/amiga/validate_amipkg.py \
  --archive Termic-Amiga-0.2.7-beta.lha --entry termic-amiga.json \
  --catalog /path/to/amiga-pkg --client /path/to/amipkg --lha /path/to/lha
```

This runs upstream `amigapkg.py validate`, then compiles the client's actual
JSON parser, dependency resolver, version comparison and recipe planner with
ASan/UBSan. It checks dependency order and minima, missing dependencies, CPU
requirements and the file plan. It executes that copy plan into a temporary
fresh host tree and checks binary headers, byte identity and empty credentials.
AmigaDOS scripts and installed system dependencies need separate target tests.
After publication, upstream `amigapkg.py validate termic-amiga.json
--check-archives` additionally downloads the advertised URL and verifies its pin.

Validation was developed against `amiga-pkg` commit
`434e2f992247991eb35711f6f5dfa678c2333777` and `amipkg` commit
`66cfb9888f7d6b28d1411ff254817ee14ed4e043`. Upstream sources:
[package authoring](https://github.com/thomas-luebker/amiga-pkg/blob/main/PACKAGING.md)
and [AmiPkg client](https://github.com/thomas-luebker/amipkg).


## Physical installation status

### 0.2.7 packaging validation

The 0.2.7 package separates application receipts from mutable user data and
adds an explicit catalog destination option. The portable suite ran 332 tests
(one skip). Upstream authoring validation and the actual C parser/resolver/plan
passed with ASan/UBSan. The host upgrade simulation removes all managed paths,
reinstalls them, and checks that edited settings, prompts, starter source,
another workspace and relay state survive. The plan also fits the native
client's 256-file receipt limit.

The official native AmiPkg 0.7.11 client upgraded an isolated bootstrap receipt
from 0.2.6 to 0.2.7 and then reinstalled 0.2.7 successfully. All runtime/build
dependency checks passed. The new receipt contains 191 application files;
live Config, Prompts and Projects files are excluded. Three deliberately edited
settings, prompt and starter-source files survived both operations unchanged.
A separate fresh-defaults check ran twice, verifying the empty API key, model,
starter source and nested SKILL.md guidance.

These tests used the exact GitHub draft archive, downloaded by the Pi and
copied over A314. Its SHA-256 is
`8d6e34e7d54015392db5e0802a2697a80df132e26963cad973508a15b15a3d1a`;
the native client verified it before installation. An initial slow transfer
through the control bridge timed out before any installer ran. Recovery resumed
the saved reservation after target inspection; the incomplete transfer was
replaced by the verified Pi download. Installer completion receipts prevented
replaying operations when the host monitor reconnected.

The production installation was upgraded with the same GitHub bytes on
7 December 2026. Seven component version checks, runtime dependencies,
launcher target and `amipkg doctor` passed; the 0.2.7 Beta window stayed open
and its application port remained registered. All 127 existing settings, prompt
and workspace files matched their pre-install SHA-256 hashes. Rollback copies
were retained under Program/Backup.

The production receipt contains 190 files. One additional file, the Pi Terminal
launcher, was already identical to the release but held open by the existing
Pi console. That console was preserved; its launcher remains unowned until a
reinstall with the console closed. The isolated closed-console installation
recorded all 191 files. This acceptance verifies installation and launch,
not a new manual regression pass over every application feature.

This is a location-specific local catalog, not publication in the upstream
signed catalog. Use Pi/A314 for large release downloads: the control bridge's
small file-transfer chunks are unsuitable for the complete SDK-bearing kit.

### Earlier physical installations

Termic Amiga 0.2.4 Beta was installed on the A4000TX on 3 December 2026.
The upgrade backed up existing files before replacement and verified all 82
updated files by checksum. Launcher target, Workbench icons, MUI dependencies,
native/worker version strings and the running 0.2.4 window passed verification.
The nine existing configuration files checked before and after installation
were unchanged. The application root retains its six-entry clean layout.
Backups are under `Program/Backup/beta-024-1796319266`.

The native follow-up queue and recovery features passed physical MUI acceptance.
The official AmiPkg 0.7.11 client subsequently downloaded the published 0.2.4
archive on the Amiga, verified its SHA-256, adopted the installed TextEditor
15.56 and AmiSSL 5.27 dependencies into an isolated test database, and installed
into a fresh `SYS:Programs/Termic-Amiga` drawer. SDK extraction, all TermicCheck
runtime/build dependencies, launcher target and icons passed. The fresh root
contained the six permitted entries. This used a locally seeded test catalog;
it does not claim publication to or signature verification by an upstream catalog.

**Validation caveat:** the initial fresh GUI test raised software failure
`80000004` after a shutdown signal was sent as soon as its window appeared.
The installed binary matched the release and production CRC32. After a reboot,
a diagnostic build opened its Guide and closed normally; the unchanged release
binary then passed startup, Guide interaction and normal window-close checks
with fresh workspace selection and isolated ENV settings. The revised test
waits for an interactive Guide before closing through MUI. This remains the
historical 0.2.4 installation result. Later controlled tests isolated unsafe
early Ctrl-C requests; see the 0.2.5 shutdown regression below.

The temporary installation was removed after these checks, production was
restored, and the reservation released. Evidence is host-local under
`.context/amipkg-physical-024/`. The test resumed existing completion receipts;
it did not replay the completed installer. Host readback was corrected to
accept Amiga log encodings and empty log files.

The official client archive was pinned to SHA-256
`a73057e14a9d9bc8b2b87c4fff380111bb34d838d61b1efc76b354719413334a`
(`amipkg-client.lha`, 357725 bytes). An earlier locally compiled client lost
the target during library inventory before installation; that binary was not
reused. That earlier client interruption has not been attributed to a specific
root cause.

Published archive bytes and their checksums remain unchanged. Release notes
record validation completed after publication; bundled documentation reflects
the validation status at build time.


### 0.2.5 shutdown regression

The 0.2.5 Beta GUI passed fifteen native startup/shutdown cycles, including
requests arriving before MUI finishes opening, repeated requests, and saving
unsaved editor text. The helper uses a dedicated close signal handled by the
GUI event loop. Rebuild older `CloseTermic` helpers with this release; they
previously sent Ctrl-C. See [the complete regression record](verification.md#025-cooperative-shutdown-regression)
and [the control protocol](gui-shutdown.md).

This acceptance uses a fresh isolated Program/Projects fixture. It does not
claim another complete official native AmiPkg installation of the 0.2.5 archive;
the full native installer run above tested 0.2.4. The new archive and recipe
receive upstream host validation and file-plan/dependency checks separately.

The physical 0.2.5 upgrade verified all 15 updated files, retained backups at
`SD032G:Termic-Amiga/Program/Backup/beta-025-1796337707`, passed launcher/icon and MUI dependency checks, and opened the
0.2.5 window. All nine checked configuration files remained byte-identical.
The clean six-entry application root and external project locations were retained.


### 0.2.6 package validation

The 0.2.6 kit adds Workspace/task organisation, interactive CLI, Pi Git/Python/Rust,
agent controls, paired access controls and shared MUI screen-titlebar menus.
All eight native executables were rebuilt with the 0.2.6 Beta version and checked
for Amiga Hunk headers. The portable suite completed 321 tests (one skip).
Upstream AmiPkg authoring validation and its actual client parser, dependency
resolver and recipe planner passed with ASan/UBSan. A fresh host file-copy plan
verified archive bytes, clean drawer layout, blank credentials, icons, Tiny and
the Guide. The pre/post-script warning is expected and remains visible.

Feature-specific physical Amiga acceptance is recorded in
[implementation status](implementation-status.md) and [verification](verification.md).
It exercised the implementation before this version-only release rebuild.
The full official native AmiPkg installer and external dependency installation
have not been rerun for 0.2.6. Packaging does not upgrade the live Amiga or change
its open workspace. The entry is not submitted to the upstream public catalog.
