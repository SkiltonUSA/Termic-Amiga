# Cooperative GUI shutdown

External controllers use `TERMIC_GUI_CLOSE_SIGNAL` (`SIGBREAKF_CTRL_F`), defined
in `amiga/native/gui_control.h`, on the `TermicWorkspaceUI` owner task. The
workspace handles this signal and normal Ctrl-C in its Exec event loop. It saves the active
editor and scratchpad, then disposes MUI objects, pending timer I/O and other
resources. It keeps `TermicWorkspaceUI` registered until cleanup is finished.
Installers must wait for both that port and the workspace window to disappear
before replacing or relaunching the executable.

Do not use Ctrl-C as an automated early-close request. A native trace reproduced
a failure inside MUI window opening when Ctrl-C arrived before the event loop.
The dedicated signal remains pending until the workspace can save and close.
Rebuild `CloseTermic` from `amiga/native/tests/close_workspace.c` alongside the
updated GUI; old helpers send Ctrl-C and old GUIs do not handle the new signal.

VBCC's default `_chkabort()` is called by buffered stdio. It consumes a pending
Ctrl-C and calls `exit(20)`. That path bypasses the workspace's cleanup, including
when the signal arrives during startup reads or an editor save. `gui_break.h`
overrides the hook for the workspace only, leaving Ctrl-C pending for `Wait()`.
The worker has its own cancellation hook; do not replace it with the GUI hook.
The VBCC manual describes the override in section 14.4.4, “CTRL-C Handling”.

The final port removal and clearing of late close/refresh signals happen under
`Forbid()`, preventing another cooperating caller from signalling the retiring
GUI between those operations. This also prevents those signals from escaping
to the Shell after the GUI returns. Unrelated signal bits are left intact.

## Native regression

Build the normal workspace with VBCC and put these helper executables beside
`TermicNative` in a host-local test directory. Use the same Amiga NDK/compiler
configuration as the workspace, `-cpu=68020 -O1`, and link `-lamiga`:

| Executable | Source | Extra compiler option |
| --- | --- | --- |
| ChromeProbe | amiga/native/tests/inspect_chrome.c | |
| BreakWorkspace | amiga/native/tests/break_workspace.c | |
| BreakDefault | amiga/native/tests/test_gui_stdio_break.c | |
| BreakHandled | amiga/native/tests/test_gui_stdio_break.c | -DTEST_GUI_BREAK |

With the Amiga idle and the production workspace open:

```sh
python3 scripts/amiga/accept_shutdown.py \
  --binaries /path/to/test-binaries \
  --output .context/shutdown-test \
  --server http://127.0.0.1:55110/mcp
```

The test compares native reads/writes with and without the override. The
unprotected console control must return 20; it creates no MUI objects or public
ports. The protected control must finish I/O, preserve Ctrl-C and an unrelated
allocated signal, and return zero. Write verification reads the persisted bytes.

The GUI runs in a separate tidy `Program`/`Projects` fixture. Three repetitions
cover a close request immediately after port registration, immediately after
window creation, repeated requests through shutdown, normal MUI window
closing, and saving directly typed source during repeated close requests. The
save case verifies the disk stays unchanged before closing and contains the
exact edited bytes afterwards. Each background process writes a completion receipt; missing receipts
are failures, never permission to replay a launch. The test checks both window
and port removal, then restores production's assignment, ENV settings and app.
Credentials are never copied to the host, and external projects are untouched.

If execution fails, inspect Workbench and the gateway before recovering. An
uncertain live GUI keeps its assignment, ENV state and reservation. After the
target is known idle, rerun with the same arguments plus `--restore`; this only
restores production and does not replay a test. Keep the local recovery pointer
and journal until restoration succeeds. See [bridge recovery](bridge-recovery.md).
