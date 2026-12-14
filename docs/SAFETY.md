# Safety

> [!WARNING]
> KidLock is intended for **supervised** use. It is not a kiosk, parental-control
> or security product and does not create a Windows security boundary. The
> user reported the final supervised acceptance of 1.3.0 complete; the per-item
> critical records and the stable promotion are still pending (see
> [ACCEPTANCE.md](ACCEPTANCE.md) section 11). KidLock is never cleared for
> unattended use. Safety revision 3 (maintenance change, ADR-32): the mouse
> emergency gesture was removed; Ctrl+Shift+F12 held for 2 s is the only
> physical emergency unlock.

## 1. Objectives

1. Never leave the user unable to restore ordinary keyboard and mouse input.
2. Keep ordinary input away from the desktop only while a parent has explicitly
   started a session and every display is covered.
3. Make every failure, ambiguity or unknown system transition end the session
   (fail open).
4. Never persist or automatically resume a locked state.

## 2. Invariants (implemented)

- Startup is always unlocked. No hooks exist until an explicit, default-No
  confirmation, a Default-desktop check and full display coverage.
- One InputHost process per activation; it exits after any recovery. Nothing
  re-arms automatically: not after deadline, emergency, failure, resume, unlock,
  reconnection or restart.
- `Prepare` (hooks installed but forwarding) and `Arm` (suppression enabled) are
  separate steps, each validated. Preparation is limited to 3 s.
- The emergency chord (Ctrl+Shift+F12 held for 2 s, the only physical emergency
  method since safety revision 3) cannot be disabled by settings, the parent
  menu, the PIN, the volume keys or visual effect switches, and runs entirely
  inside InputHost.
- Suppression is a single atomic gate (`Host::active`) that the watchdog can
  clear without the hook thread's cooperation; callbacks also check the deadline.
- InputHost runs in a kill-on-close job object owned by the parent; it is
  created suspended, assigned to the job and only then resumed, so the host
  cannot outlive the parent even if the parent is terminated.
- No `SendInput`, synthetic cursor motion, device disabling, registry key
  remapping, policy changes, services, drivers or administrator rights.
- Active state is never written to disk; ordinary input and PIN digits are never
  logged.
- Animation, scene models, rendering and audio are not emergency dependencies.
  They run only in KidLock.exe (audio and rendering on the overlay display
  thread); the emergency chord, Safety Check deadline and bounded
  session deadline run in InputHost and do not wait for them. The CTest
  `architecture-safety-isolation` fails if InputHost, `src/common` or the IPC
  layer include scenes, rendering or audio, or if the InputHost binary
  references XAudio2 or Direct2D. A blocked display thread cannot delay
  recovery; the existing health monitoring closes the app if the UI thread stalls.
- Audio is opened lazily, never retried after a failure within a session,
  silenced when the parent menu opens, in Rest Mode and at session end, and
  destroyed before the overlays close. KidLock volume is relative to the
  Windows volume and is not a hearing-safety limit.
- Default automated tests never install hooks, register Raw Input or create
  fullscreen overlays. Each test uses its own data directory
  (`KIDLOCK_DATA_DIRECTORY`), so tests never touch the user's configuration.

## 3. Fail-open design

Every detected problem leads to the same result: suppression cleared, hooks and
raw registration removed, overlays destroyed, parent status "Ready" or
"Stopped". There is no fail-closed branch. A crash, focus change or display
change can end a child's session early, which is preferable to a desktop that
cannot be recovered. P1 narrows only the *known-harmless* transitions that used
to end sessions (AC/battery status, device arrival); everything unknown still
recovers (section 8).

## 4. Staged activation

1. Parent confirms the default-No dialog. Bounded sessions state the safety
   deadline in the confirmation text.
2. `DefaultDesktop()`: the WTS session is `WTSActive`, and both the input desktop
   and the thread desktop are named `Default`.
3. Overlays are created on all monitors and must be verified (`Verify()`) within 1.5 s.
4. `DefaultDesktop()` is checked again; InputHost is launched suspended, added to
   the job, resumed, and identities are validated.
5. `Prepare` installs hooks in forwarding mode; failure of either hook rolls back.
   The physical emergency-chord state is reset.
6. After ≥300 ms the parent sends `Arm`; the host validates the session policy
   and duration, samples held input, registers Raw Input and only then sets
   `active`.

Any failure in steps 2–6 cancels without retry.

## 5. Session policies and the recovery gate

| Policy | Used for | Host safety deadline | Restart |
|---|---|---|---|
| Supervised | Safety Check test | 15 s (parent backstop 15.5 s) | — |
| Bounded | Every Child Mode session while the gate is closed | play duration + 5 min Rest allowance, clamped to 1–30 min | Disabled |
| Continuous | Child Mode after the gate opens (timed or unlimited) | none | Allowed |

Three separate durations are kept apart on purpose:

- **Interaction duration** (3/5/10/15 min): when the scene enters Rest Mode. It
  is display-thread state only and never ends suppression. Rest Mode is not a
  safety deadline.
- **Safety deadline** (Supervised and Bounded only): enforced by the InputHost
  callbacks and watchdog, with an independent parent backstop 500 ms later.
- **Watchdog timeouts** (heartbeat, IPC, readiness): failure detection, section 7.

**Recovery gate.** Continuous sessions, unlimited duration and Restart are
available only when every one of the 9 *critical* manual acceptance items
(keyboard emergency, automatic timeout, normal restoration, parent termination,
InputHost termination, parent unresponsive, InputHost unresponsive, session
lock, suspend/resume) is recorded as **Passed** for the current safety revision
(`safetyRevision = 3`). The retired "Mouse emergency gesture" item stays in the
persistent list (index 23) so stored files keep their layout, but it is never
required. Results are the parent's own
observations recorded with explicit confirmation; nothing is marked passed
automatically. Any safety-relevant change raises the revision, so older records
are shown as stale and stop counting. A missing or unreadable results file
closes the gate (`LoadGate` is `noexcept` and fails closed for availability,
which is fail-safe for input).

P2 (1.2.0) keeps safety revision 2: it changed presentation, scene input mapping
after emergency handling, optional audio and settings presets, but no
emergency, deadline, gate, activation, host or IPC behaviour (ADR-24).

P3 (1.3.0) keeps safety revision 2 after a review of every change (ADR-25).
The only InputHost change is in the cosmetic delivery channel after the
suppression decision: auto-repeat and key-up events are no longer forwarded to
the scene and the pump sends up to 8 packets per tick. Suppression decisions,
physical key and button tracking, both emergency methods, the watchdog,
heartbeats, deadlines, staged activation, the job object, the gate items and the
PIN bypass are unchanged; a failed send still requests `IpcLost` recovery.
Cosmetic P3 changes (scenes, icon, text, Test Results layout, summaries) do not
touch these paths, and `architecture-safety-isolation` still holds. Earlier
in-app records are therefore not invalidated. The new behaviour a parent can
observe (rapid typing, held keys, pointer smoothness) is added to the final
checklist (ACCEPTANCE section 9, C2/C3).

P3 safety review findings (2026-11-28): no new full-screen, hook or Raw Input
path; no automatic rearming; no new persisted state other than settings; the
diagnostic summary is built on demand and copied only to the clipboard; DLL
imports resolve from System32 only (ADR-27). No open safety defect was found;
physical acceptance remains pending.

**Safety revision 3 (maintenance, ADR-32).** The repository owner explicitly
authorized removing the mouse emergency gesture (physical left and right buttons
held for 5 s). Reasons: it was easy to trigger by accident during normal play,
needed a mouse with two separate physical buttons, and doubled the emergency
surface that has to be verified. Changes:

- InputHost no longer tracks mouse buttons for recovery; `PhysicalButtons`,
  `timing::mouseEmergencyHoldMs` and `Reason::EmergencyMouse` were removed. The
  protocol version is 5, so an app and host from different builds never pair.
  Reason value 11 is reserved and never sent again; `DeviceChange` stays 12.
- Device rule: the session recovers when the device inventory is unreadable or
  **no keyboard** remains, whatever the mode. A remaining mouse is no longer an
  emergency path.
- Gate: 9 critical items. Records from revision 2 and earlier are shown as
  "earlier version" and never count; the parent must repeat the checks.
- Ctrl+Shift+Up / Down (volume, ADR-33) are handled in KidLock.exe after the
  suppression decision and never reach InputHost logic; they cannot end a session.

## 6. Exits

| Exit | Who | How | Policy |
|---|---|---|---|
| Parent menu → End Child Mode | Parent | Ctrl+Shift+F11, then Enter or virtual-pointer click; PIN if enabled | All Child Mode sessions |
| Emergency unlock (keyboard) | Anyone with the keyboard | Hold physical Ctrl+Shift+F12 for 2 s | Always |
| Safety deadline | Automatic | Host deadline, parent backstop +500 ms | Supervised, Bounded |
| Failure recovery | Automatic | See sections 7 and 8 | Always |

**Keyboard chord**: either-side Ctrl and Shift; repeats keep the original start
time; releasing any chord key cancels; injected or zero-scan events cannot
establish the chord.

There is no mouse emergency gesture (removed in safety revision 3). Mouse
buttons never end a session; a parent who cannot reach the keyboard waits for
the safety deadline (Supervised and Bounded) or uses the parent menu.

After the emergency chord KidLock does not inject key-up events — release the
keys physically — and never re-arms.

**PIN**: optional, 4–8 digits, off by default. It guards only Restart and End in
the parent menu. Suppression stays armed while it is typed; it is never a reason
to release input. The emergency chord bypasses it. Storage: PBKDF2-HMAC-SHA256
(CNG, 120 000 iterations, 16-byte random salt), the record additionally
protected with DPAPI for the current user, compared in constant time. Wrong
attempts are throttled (three free, then 5 s doubling to 60 s), never locked out
permanently. An unreadable PIN file turns PIN protection off (the parent is
told before the session starts) rather than blocking a session. The digit buffer
is a fixed array wiped after every attempt. Reset is available on the unlocked
desktop only.

## 7. Process identity and monitoring

- The pipe DACL grants access only to the current user SID; remote clients are
  rejected; the first-instance flag prevents pipe squatting on the random name.
- InputHost verifies the parent's PID and process creation time and that the
  pipe server is that PID. The parent verifies the client PID equals its own
  child and that the child image is `KidLock.InputHost.exe` beside `KidLock.exe`.
- The host's watchdog waits on the parent process handle (exit ⇒ `ParentLost`);
  the job object kills the host if the parent's handles close.
- The parent keeps the child's process handle from `CreateProcessW`; termination
  fallback uses only that handle.

## 8. Heartbeats, timeouts and recovery deadlines

All timing uses `GetTickCount64` (monotonic, unaffected by wall-clock changes).
The constants live in `protocol.h` (`namespace timing`).

| Condition | Detected by | Threshold | Result |
|---|---|---|---|
| Parent UI thread not pumping | Host watchdog | 1000 ms without a parent packet | `HeartbeatLost` |
| Parent UI thread not pumping | Display thread | 1000 ms without `Pulse()` | Overlays destroyed |
| Parent process exit | Host watchdog / job object | Immediate | `ParentLost` / host killed |
| Host silent or frozen | Parent | 1000 ms without a host packet | Stop, then terminate retained child |
| Host process exit | Parent | Immediate | Closed, overlays removed |
| Pipe write stuck | Either side | 250 ms | `IpcLost` |
| No `Ready` | Parent | 2000 ms | Stop |
| Preparing too long | Host | 3000 ms | `Deadline` |
| Coverage proof stale | Parent | `displayPulse_` > 300 ms | Stop |
| Safety Check duration | Host / parent | 15000 / 15500 ms | `Deadline` / Stop |
| Bounded session | Host / parent | duration + 300 s / +500 ms | `Deadline` / Stop |
| Keyboard emergency | Host | 2000 ms hold | `Emergency` |
| Recovery to host exit | Host | ≤300 ms after recovery | Process exits |

The watchdog polls every 5 ms. Scheduling delays can stretch these values; they
are targets, not real-time guarantees. Automated recovery tests (unarmed host
children only) measured: host killed → parent closed in 16 ms; host frozen
(threads suspended) → parent closed in 1313 ms; parent stalled → host exited
after 985 ms; parent terminated → host gone immediately (job kill). These prove
the recovery logic, not physical input interception.

## 9. Session, power, device and display transitions

Classification is centralised in `application/system_events.h` and unit-tested.

| Event | Action |
|---|---|
| `WM_WTSSESSION_CHANGE` (any: lock, unlock, logon, logoff, connect, disconnect, remote control, user switch, unknown) | Recover |
| `WM_POWERBROADCAST` `PBT_APMPOWERSTATUSCHANGE` (AC/battery) and `PBT_POWERSETTINGCHANGE` | Ignore |
| `WM_POWERBROADCAST` suspend, resume and every other or unknown value | Recover |
| `WM_DEVICECHANGE` `DBT_DEVNODES_CHANGED`, arrival, removal, custom events | Ignore in the parent (InputHost handles input devices) |
| `WM_DEVICECHANGE` `DBT_CONFIGCHANGED`, `DBT_QUERYCHANGECONFIG`, unknown | Recover |
| `WM_DISPLAYCHANGE`, `WM_DPICHANGED`, `WM_QUERYENDSESSION`, `WM_ENDSESSION` | Recover (parent and overlays) |
| Changed monitor set, moved/hidden overlay, lost foreground | Overlays fail → recover |

InputHost registers keyboard and mouse Raw Input with `RIDEV_DEVNOTIFY`. On a
device removal it resets the physical emergency-chord state; it then counts
devices and recovers if no keyboard is left to perform the emergency chord (or
if the count is unavailable), in every mode. A device arrival is counted the
same way but otherwise leaves the session unchanged.

Secure screen savers are not blocked; a non-secure `SC_SCREENSAVE` is ignored
only on an active normal overlay. The scoped `SetThreadExecutionState` request is
released on display-thread exit. Topology handling is conservative: any display
change ends the session; the parent can start again on the new topology. A
saved "selected display" that no longer exists falls back to the primary display
before activation and the confirmation says so.

None of these transitions has been physically tested in P1; see the checklist
in ACCEPTANCE.md.

## 10. Native resource cleanup

Cleanup is idempotent and RAII-driven: `Host::Disarm` can run several times;
`~Host`, `WatchCleanup` and `TimerCleanup` cover exceptions; `HostSession`'s
destructor stops, waits ≤300 ms, terminates only its retained child and closes
the job; `Overlays`' destructor stops and joins the display thread, which
destroys all windows, wipes any PIN entry and releases the power request; COM
objects are `ComPtr`.

## 11. Windows security boundaries and limitations

- **User-mode hooks**: they run only in the interactive desktop of the current
  session and depend on the host thread pumping messages. A hook that exceeds
  `LowLevelHooksTimeout` can be removed silently by Windows; KidLock cannot detect
  that, and its heartbeat proves only process/message-loop health. The fail-open
  consequence is that input would simply reach the desktop.
- **Secure desktop and Ctrl+Alt+Delete**: Ctrl+Alt+Delete (secure attention
  sequence), UAC prompts and the lock screen run on a different desktop that
  user-mode hooks cannot intercept. Switching away is expected to cause overlay
  focus/coverage loss and recovery; this is not physically verified.
- **Unsupported input paths**: pen, touch, accessibility tools, on-screen
  keyboards, remote-desktop input, game controllers and vendor-specific devices are
  not handled or verified. Precision-touchpad gestures arrive as mouse input where
  Windows routes them through the low-level hook; system edge gestures are not
  guaranteed to be blocked.
- **Operating-system hangs and simultaneous failures**: if the kernel, window
  manager or both KidLock processes hang at once, none of the user-mode watchdogs
  can run. Power-cycling the PC remains the last resort.
- **Topmost windows**: other topmost or system windows (notifications,
  accessibility overlays) may appear above the overlays; coverage checks reduce
  but do not prevent this.
- **Manual records** in the checklist are user self-reports, not certification.
- **PIN**: protects only against a child choosing End/Restart. Anyone at the
  unlocked desktop can reset it, and the emergency chord bypasses it by design.

## 12. Diagnostics

Diagnostics are centralised in `common/utilities/log.h` (`AppendBoundedLog`):
files rotate at 64 KiB keeping one previous file. After suppression is cleared,
InputHost appends session counters (including emergency-chord holds and
releases and device arrivals/removals) to `diagnostics\input-host.log`; the app writes
`app.log` at shutdown (English state notes only) and one `timings.csv` row per
armed session. Logs contain no typed text, key sequences, pointer positions,
device identities or PIN data, and there is no telemetry. P2 adds per-session
counts only (dropped and stale input, dropped sound cues, render target
recreation, audio started / failed / played / rate limited / cancelled) and a
settings migration note; no keys, pointer paths, play behaviour or age data.
P3 adds Settings → Advanced → Copy basic diagnostics: built only when the parent
clicks it, copied to the clipboard and never written to disk or sent anywhere;
it holds version, build identifier, safety revision, protocol, Windows build,
the gate count, the last session end reason, configuration, display count and
the app working set. Diagnostic write
failure never blocks recovery. Logs corroborate observations; they are not
physical acceptance.
