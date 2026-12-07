# Clean Code review — 7 December 2026

Reviewed the Amiga fork, concentrating on native UI structure and the Python
proxy, reservation client and Pi worker. The approach follows single
responsibility, one owner for each policy, boundary validation and behavioural
tests. This is a focused review and cleanup, not a complete correctness audit.
Authorship cannot be determined from coding style; reducing generated-looking
code is useful only when it improves behaviour or clarity.

## Correctness and duplication fixed

| Finding | Change and evidence |
| --- | --- |
| A file containing the literal `[STILL RUNNING]` could be classified as a failed transfer and leave a reservation uncertain. Legacy error handling was repeated in the bridge wrapper. | Shared reply classification in `scripts/amiga/bridge_client.py` recognises status lines rather than arbitrary substrings. It distinguishes ordinary command errors from uncertain operations; only the latter prevent idle release. Tests cover real failures, recovered checksum errors and literal markers in file data. |
| `Bridge.call` applied a second timeout before acquiring the session queue lock. A request could time out while waiting behind a healthy transfer. | Removed the outer timeout in `scripts/amiga/codex_relay.py`. `ClientSession._request` owns the RPC deadline after serialization. A queued-call regression failed before the fix; another test proves a submitted request still times out without replay. |
| Normal session exit queried gateway status and worker ports twice before release. | `_finish` delegates directly to `release_if_idle` when no cleanup callback exists: three gateway calls instead of five. Callback cleanup still checks before and after its hardware work. This is a call-count improvement, not a measured end-to-end speedup. |
| `RelayLock` duplicated the platform-specific locking already implemented by `FileLease`. | Reused `FileLease`, preserving the `relay.lock` filename and the proxy's user-facing error. Tests cover exclusion, reacquisition, independent state directories and compatibility with the existing lock file. |

The production change is deliberately small. The benefit is fewer competing
policies and unnecessary RPCs, not a large line-count reduction. Regression tests
replace a mock-only assertion about the old timeout constant. Packaged mailbox
acceptance caught an over-broad first attempt at error classification; a new
session-level regression now pins recovery without retaining the reservation.

## Remaining structural findings

These are maintainability findings and recommended follow-up work, not newly
proven runtime defects or commitments to a redesign.

1. **Native UI mixes construction, dispatch and application operations.**
   `amiga/native/gui.c` has 2,149 lines and includes 20 UI implementation headers.
   `build_ui` and `main` coordinate MUI objects, task lifecycle and shared state.
   Moving text into more headers would not separate responsibilities. The useful
   boundary is between workspace/job operations and MUI event routing, with
   explicit state ownership and tests for the operations before extraction.
2. **Pi Git operations have too many reasons to change.**
   `Worker.git` in `scripts/pi/worker.py` spans about 180 lines, handling checkout
   setup, branches, synchronization, merge recovery and GitHub operations.
   Extract complete use cases, keeping conflict checks immediately before
   mutations. Do not replace it with dozens of one-line forwarding methods.
3. **Proxy presentation owns process lifecycle.**
   `gui` in `scripts/proxy/app.py` spans about 309 lines including nested handlers.
   Configuration, recovery and child-process control belong behind a controller
   that the Start/Stop/restart acceptance flow can exercise independently of Qt.
4. **Agent orchestration mixes protocol and lifecycle.**
   `run_job` in `scripts/amiga/codex_relay.py` spans about 140 lines. Provider
   events, tool dispatch, heartbeat and final cleanup share one function. Extract
   event interpretation first, retaining one owner for cancellation and cleanup.

Function length guided inspection; it is not a complexity or defect score.
The skill's crapper, dryer and mutator tools were unavailable. No formal CRAP,
duplication threshold, mutation score or whole-repository coverage is claimed.

## Checks deliberately retained

- Reservation ownership, paused/uncertain outcomes and process exclusion protect
  a shared machine; they are not redundant defensive programming.
- Checksums and atomic file publication protect data crossing the A314/network
  boundary. Commands with uncertain outcomes must not be automatically replayed.
- Input paths, permissions and model capabilities are checked at external
  boundaries. A second check is justified when intervening I/O can change state.
- Cleanup callbacks still receive bounded post-action verification. Removing
  their second idle check would change the safety contract.

## Validation and delivery boundary

The portable suite ran 328 tests with one skip. The focused transport/relay
suite passed 105 tests, including regressions first observed failing. A fresh
Mac proxy bundle built successfully; packaged smoke, Pi adapter, mailbox and
desktop lifecycle checks use synthetic backends, not the Amiga.

CI also exposed a race in mailbox acceptance: the fixture stopped the proxy on
server receipt of the final frame, before acknowledgement and idle release.
A delayed final reply reproduced the failure. The harness now waits for the
observed release before testing idle Stop; interrupted-operation safeguards are
unchanged.

This review changes source and local verification builds. It does not replace
the published 0.2.6 Beta downloads or the installed Amiga application. Hardware
acceptance and a new release are separate work.
