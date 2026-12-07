# Termic Amiga

**A native MUI 5 development workspace for AmigaOS.**

Write, build and run Amiga programs with an editable code view, interactive CLI,
AI agents and task tracking in one application.

![Termic Amiga: Workspace tree, code editor and CLI](docs/screenshots/workspace-overview.png)

*Captured on an Amiga A4000TX, 7 December 2026. Synthetic demonstration data.*

## Features

- **Workspaces and tasks:** expandable navigation, quick creation, descriptions,
  Hide/Archive/Trash and a Kanban board.
- **Code and commands:** syntax colours, direct editing and saving, search,
  change review, native builds, ARexx and persistent Shell sessions with Stop.
- **AI coding:** Codex or Claude through the Mac/Windows proxy, with model and
  effort selection, image attachments, hooks, conversation forks and second opinions.
  Parallel tasks can race, stopping siblings after the first success.
- **Offline tools:** Tiny for guide answers and small edits; bundled MicroPython.
  Optional Pi Python 3 provides full Python through A314.
- **Pi integration:** Git/GitHub, source synchronisation with conflict checks,
  search/indexing, and gateway discovery with authenticated pairing and revocation.
- **Native tools:** integrated processor monitoring, profile/prompt presets,
  keyboard shortcuts and a MUI Guide.

These describe the **current development build**. The published **0.2.5 Beta**
archives predate some additions. See [implementation and test status](docs/implementation-status.md)
for availability and remaining checks. ZZ9000 ARM computation is deferred.

## Downloads and setup

[Published downloads and checksums](https://github.com/SkiltonUSA/Termic-Amiga/releases/tag/v0.2.5-beta)
include the Amiga LHA, AmiPkg recipe, separate Mac and Windows proxies, and the
multi-client Amiga-MCP bridge.

Requires **AmigaOS 3.2, 68020+, MUI 5, TextEditor.mcc 15.56 and AmiSSL 5.27**.
Host agents need a supported account or API configuration; Tiny runs offline.
Follow the [installation/upgrade guide](docs/amipkg-release.md) to preserve existing work.

[User interface](docs/amiga-interface.md) · [AI setup](docs/agents-and-mcp.md) ·
[Pi/A314](docs/a314.md) · [More screenshots](docs/screenshots.md)

## Credits and licence

Amiga adaptation: Dominic Skilton, with Codex assistance.
Original Termic: Simion Agavriloaei and contributors.
[GNU AGPL v3 or later](LICENSE); dependencies retain their own licences.
