# Remaining acceptance and distribution

The approved native feature sequence is implemented: interactive CLI and Pi
Python, MUI pairing controls, reliable processor telemetry, provider effort,
image attachments, native hooks, session forks, bounded second opinions and
profile/prompt destinations. Workspace navigation, organisation and creation
are also implemented. Detailed evidence and installation state are tracked in
[implementation status](../implementation-status.md) and
[verification](../verification.md), rather than treating source completion as
hardware acceptance.

## Remaining checks

- Verify actual Pi-to-Mac Bonjour visibility on the same LAN. Remote Tailscale
  access has passed; multicast discovery does not cross that route by default.
- Exercise the Windows proxy/adapter against the physical Pi and verify full
  machine reboot persistence. Automated Windows bundle checks are separate.
- Apply the staged Pi control-listener firewall using local administrator
  authentication. The helper's isolated kernel/network tests have passed.
- Exercise Claude with an account that permits Claude Code or an explicitly
  configured API credential. The current organization rejects subscription use.
- Run the official fresh AmiPkg native installation after the user saves and
  permits closing Termic. That test changes global assignments temporarily.
- Finish upstream catalog submission, Mac notarization and Windows signing
  when the required publishing credentials and identities are available.

Keep the 55110 gateway reservation discipline, short classic filenames,
synthetic fixtures and rollback copies. Never replay a hardware mutation after
an uncertain acknowledgment. Package screenshots separately as documentation;
PNG files must not enter installable archives or release staging. Do not alter
an existing published release's bytes or tags for a development build.

## Outside this sequence

ZZ9000 ARM computation remains parked at the maintainer's request. Existing
board/display support and honest telemetry remain available.
Automatic edits to third-party provider configuration and arbitrary desktop
SETTINGS JSON overrides are separate follow-ups. Current native controls expose
only supported fields and retain provider capability checks.
