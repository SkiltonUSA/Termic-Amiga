# Termic Amiga

**A native MUI 5 development workspace for AmigaOS.**

Write, build and run Amiga programs with an editable code view, interactive CLI,
AI agents and task tracking in one application.

![Termic Amiga: Workspace tree, code editor and CLI](docs/screenshots/workspace-overview.png)

*Captured on an Amiga A4000TX, 17 December 2026, with a sample Workspace.*

## Start here

Open **Help → Contents → First build** to edit, compile and run a counter.
Choose **Try Tiny** to read the source offline. The [quick start](docs/guide.md)
covers both exercises and explains when to use a separate task.

## New in 0.2.8 Beta

- Left-click the permanent menus, use Quick Open and switch between file
  tabs. Resize the side panels or hide them. Choose light or dark colours.
- Keep four chats per task, compare independent child agents and queue
  recurring builds. Track work in Kanban and review edits before accepting.
- Use the optional Pi for Git, GitHub reviews, indexing, scheduled checks
  and code navigation. [A314 Network](docs/a314.md#start-and-stop-a314-ethernet)
  controls the Roadshow link.

## Languages and AI models

| Language | Runs on |
| --- | --- |
| C (C89), ARexx and AmigaDOS Shell | Amiga |
| Python via bundled MicroPython | Amiga |
| Full Python 3 | Optional Pi over A314 |
| Rust with Cargo | Optional Pi over A314; Linux executables |

| Model / provider | Connection |
| --- | --- |
| Tiny 2.1 | Bundled offline model for guide answers and small edits |
| Codex | Mac/Windows proxy; account-supported model IDs |
| Claude | Mac/Windows proxy; account-supported model IDs |
| Cursor | Mac/Windows proxy; models supported by its installed CLI |
| Ollama or LM Studio | Local text chat via a [proxy account](docs/development-phases.md#host-accounts-and-models) |
| OpenAI Responses API models | Direct API profile with a configurable model ID and API key |

Choose the agent and model in Settings. Available models and reasoning effort
depend on the provider, installed CLI and account. Markdown, text and Cargo
manifests are also editable. For Rust acceptance details, see
[validation status](docs/implementation-status.md).

## Downloads and setup

[Published downloads and checksums](https://github.com/SkiltonUSA/Termic-Amiga/releases/tag/v0.2.8-beta)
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
