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
The preflight
refuses an existing drawer so that a reinstall cannot overwrite configuration
or tasks. The post-install script assigns `Termic:`, extracts the pinned SDK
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
settings and keys. The fresh-install recipe refuses populated destinations.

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
  --output Termic-Amiga-0.2.4-beta.lha --lha /path/to/lha

python3 scripts/amiga/package_amipkg.py \
  --archive Termic-Amiga-0.2.4-beta.lha \
  --archive-url https://github.com/SkiltonUSA/Termic-Amiga/releases/download/v0.2.4-beta/Termic-Amiga-0.2.4-beta.lha \
  --version 0.2.4-beta --output termic-amiga.json
```

These commands describe the 0.2.4 Beta release. For subsequent builds, select
a new version and its actual archive URL; never reuse a published URL for
changed bytes.
The URL must identify the exact bytes uploaded. Use a new output filename for
each build; neither script silently replaces an existing archive/entry. The kit
is built from tracked templates and verified inputs, never a live installation.
It contains an empty API key and no user tasks, queue history or job logs.

Clone the upstream authoring catalog and client separately, then validate:

```sh
python3 scripts/amiga/validate_amipkg.py \
  --archive Termic-Amiga-0.2.4-beta.lha --entry termic-amiga.json \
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
waits for an interactive Guide before closing through MUI. The crash's cause
has not been established, so this is not a claim that an application defect
was fixed. Preserve this caveat when reporting acceptance.

The temporary installation was removed after these checks, production was
restored, and the reservation released. Evidence is host-local under
`.context/amipkg-physical-024/`. The test resumed existing completion receipts;
it did not replay the completed installer. Host readback was corrected to
accept Amiga log encodings and empty log files.

The official client archive was pinned to SHA-256
`a73057e14a9d9bc8b2b87c4fff380111bb34d838d61b1efc76b354719413334a`
(`amipkg-client.lha`, 357725 bytes). An earlier locally compiled client lost
the target during library inventory before installation; that binary was not
reused. Neither interruption has been attributed to a specific root cause.

Published archive bytes and their checksums remain unchanged. Release notes
record validation completed after publication; bundled documentation reflects
the validation status at build time.
