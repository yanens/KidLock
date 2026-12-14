# Architecture

This document describes the implementation in this repository as of the P3
RC1 milestone (version 1.3.0, final product release candidate). It distinguishes implemented behavior from planned behavior and from
physically verified behavior; see [ACCEPTANCE.md](ACCEPTANCE.md) for evidence and
[DECISIONS.md](DECISIONS.md) for the reasoning behind each choice.

## 1. Overview

KidLock is a portable, native Windows 11 x64 application that shows a calm,
interactive full-screen scene for a supervised young child while ordinary
keyboard and mouse input is kept away from the desktop. It is built from two
cooperating product processes plus independent development tools:

| Executable | Target / source | Role | Shipped |
|---|---|---|---|
| `KidLock.exe` | `KidLock` / `src/app/main.cpp` | Parent UI, settings, tray, protective display windows, scene rendering, InputHost supervision | Yes |
| `KidLock.InputHost.exe` | `KidLock.InputHost` / `src/input-host/main.cpp` | Global low-level hooks, Raw Input, emergency chord, independent safety watchdog | Yes |
| `KidLock.InputProbe.exe` | `KidLock.InputProbe` / `tools/input-probe/` | Standalone Windows-logo-key hook experiment, no production dependencies | No |
| `KidLock.InputHostTest.exe` | `KidLock.InputHostTest` / `tools/input-host-test/` | Console parent for isolated keyboard-only / mouse-only host tests | No |
| `KidLock.Measure.exe` | `KidLock.Measure` / `tools/measure/` | Read-only process resource sampler | No |
| `KidLock.IconGen.exe` | `KidLock.IconGen` (excluded from `all`) / `tools/icon-gen/` | Procedural generator for `assets/icons/kidlock.ico` | No |

All production code is header-only C++20 (`.h` files with `inline` functions)
compiled into the two product executables. There are no third-party libraries.

### Technology

- C++20, MSVC v143, `/W4 /WX /permissive- /utf-8 /EHsc`, static CRT, x64 only.
- Unicode Win32 windows, message loops and common controls (themed v6 manifest).
- Direct2D (`ID2D1HwndRenderTarget`) and DirectWrite for the scene; GDI and
  owner-drawn native controls for the parent UI; WIC only for diagnostic PNGs.
- `WH_KEYBOARD_LL` / `WH_MOUSE_LL` for suppression, Raw Input for relative motion.
- Message-mode overlapped named pipe for IPC; CNG (`BCryptGenRandom`) for session ids,
  CNG PBKDF2-HMAC-SHA256 and DPAPI (`CryptProtectData`) for the optional parent PIN.
- CMake ≥ 3.24 with presets; CTest for automated checks.

### System architecture

```mermaid
flowchart LR
    subgraph App["KidLock.exe (parent)"]
        UI["UI thread<br/>App / WindowProc<br/>HostSession::Tick"]
        DT["Display thread<br/>Overlays::Run<br/>per-monitor Scene + HwndSurface"]
        Store["SettingsStore<br/>ManualResults<br/>bounded logs"]
    end
    subgraph Host["KidLock.InputHost.exe (child)"]
        HL["Hook thread<br/>message loop, LL hooks,<br/>Raw Input window, pipe I/O"]
        WD["Watchdog thread<br/>5 ms poll"]
    end
    OS["Windows input stack<br/>(raw input thread, hooks)"]
    Disk[("LOCALAPPDATA KidLock-v2")]

    OS -- "LL hook callbacks / WM_INPUT" --> HL
    HL -- "return 1 (suppress) or CallNextHookEx" --> OS
    UI <-- "named pipe, 104-byte packets" --> HL
    UI -- "Feed(Input) via bounded queue" --> DT
    UI -- "Pulse() UI-health timestamp" --> DT
    WD -- "atomic active=false<br/>PostThreadMessage" --> HL
    WD -. "WaitForSingleObject(parent)" .-> UI
    UI -- "retained process handle" --> Host
    Store --> Disk
    HL -- "state log after recovery" --> Disk
```

## 2. Process architecture

```mermaid
flowchart TB
    User((Parent)) --> App
    App["KidLock.exe<br/>asInvoker, per-monitor-v2 DPI"] -- "CreateProcessW<br/>--session HEX --parent PID --parent-created FILETIME" --> Host["KidLock.InputHost.exe<br/>console subsystem, CREATE_NO_WINDOW"]
    App -- "listens on pipe KidLock-v2-session" --> Pipe{{"Named pipe<br/>current-user DACL<br/>first instance, reject remote"}}
    Host -- "connects" --> Pipe
    Host -. "validates parent PID + creation time" .-> App
    App -. "validates client PID + image path" .-> Host
    Test["KidLock.InputHostTest.exe<br/>(development only)"] -- "same HostSession class" --> Host
    Probe["KidLock.InputProbe.exe<br/>(independent, no IPC)"]
```

- One InputHost process is started per activation and exits after any recovery.
  It is never reused or automatically restarted.
- Ordinary startup, the scene preview, settings and the checklist start no
  InputHost and install no hooks.
- The parent identifies the child only through the handle returned by its own
  `CreateProcessW`; there is no PID-based lookup or termination of other processes.

### Executable responsibilities

**KidLock.exe** (`src/app`)
- `App` / `WindowProc` (`main.cpp`): main window, controls, tray menu, activation
  entry points (`App::Begin`), the 20 ms activation pump (`App::Tick`), system
  transition handling, aggregate timing log.
- `HostSession` (`ipc/host_session.h`): pipe server, child process launch and
  identity checks, Prepare/Arm sequencing, heartbeats, bounded shutdown.
- `Overlays` (`display/overlays.h`): display thread, one topmost popup per
  monitor, coverage verification, scene/session ownership, parent menu, scoped
  display power request.
- Scenes (`scenes/`): the `Scene` interface and `SceneId` / `Intensity`
  (`scene.h`), `BalloonGarden`, `AnimalForest`, `OceanWorld`, and the factory
  `CreateScene` (`scene_registry.h`).
- Rendering (`rendering/`): `GraphicsResources` and `Painter` (`graphics.h`),
  `RenderScene` / overlay captions and menus (`scene_renderer.h`), `HwndSurface`,
  `DcSurface`, `RenderScenePng` (`surfaces.h`), `FramePacer` / `FrameTimer` /
  `ChooseFrameRate` (`frame_pacer.h`).
- Displays (`display/`): `Monitors`, `DisplayMode`, `ToSceneDip`,
  `PlanInteractive` (`monitors.h`); `Overlays` (`overlays.h`).
- Application (`application/`): `PlaySession` / `ParentPanel` (`session.h`),
  `SettingsStore` (`settings.h`), `PinStore` / `VerifyPin` / `PinThrottle`
  (`pin.h`), `ManualResults` and the acceptance gate (`manual_results.h`),
  `ClassifyPower` / `ClassifyDevices` (`system_events.h`), `DefaultDesktop` /
  `FileVersion` (`desktop.h`), `SingleInstance` (`instance.h`).
- UI (`ui/`): `ScenePreview`, `SettingsWindow`, `SafetyWindow`,
  `AcceptanceWindow`, `PinDialog`, `TrayIcon`, display choice helpers, safety
  texts, private window messages (`messages.h`), design tokens / owner drawing
  (`design.h`), localization (`strings.h`), `SnapshotWindow` (diagnostic gallery only).

**KidLock.InputHost.exe** (`src/input-host`)
- `Host` struct and `Run` (`main.cpp`): hook installation/removal, raw-input
  window, command handling (`Command`), pipe pump, watchdog thread, diagnostics.
- Policy core (`input/core.h`): `Lifecycle`, `PhysicalKeys`, `Recovery`,
  `KeyboardDecision` / `MouseDecision`,
  `ClassifyDevices`, `MapAbsolute`, `SuppressKey`, `NormalizeKey`, `MouseMessage`, `CoalesceMove`,
  `Queue<T,N>`.

**Shared** (`src/common`)
- `protocol/protocol.h`: `Packet`, `Input`, `Kind`, `Mode`, `Reason`,
  `SessionPolicy`, `Valid`, `ValidArmPolicy`, `SafetyDeadline`, `Now`.
- `platform/pipe.h`: `Handle` (RAII), `RandomSession`, `CreateUserPipe`, `Pipe`
  (one outstanding read and write), `CreationTime`, `Message`.
- `platform/files.h`: `DataDirectory`, `ReadBoundedText`, `AtomicWrite(Text)`.
- `utilities/log.h`: `AppendBoundedLog` (64 KiB, one previous file).

## 3. Module boundaries and dependencies

```mermaid
flowchart BT
    protocol["common/protocol"]
    pipe["common/platform/pipe"] --> protocol
    files["common/platform/files"] --> pipe
    log["common/utilities/log"] --> files
    core["input-host/input/core"] --> protocol
    hostmain["input-host/main.cpp"] --> pipe
    hostmain --> core
    hostmain --> log
    session["app/application/session"] --> protocol
    scenes["app/scenes (Scene, Character, AgeTraits, Interaction, 3 scenes, registry)"]
    audio["app/audio (AudioEngine, XAudio2 on demand)"] --> scenes
    mapping["app/display/input_mapping"] --> scenes
    mapping --> protocol
    strings["app/ui/strings"]
    graphics["app/rendering/graphics + scene_renderer + surfaces"] --> scenes
    graphics --> session
    graphics --> strings
    pacer["app/rendering/frame_pacer"] --> pipe
    monitors["app/display/monitors"]
    pin["app/application/pin"] --> files
    overlays["app/display/overlays"] --> graphics
    overlays --> monitors
    overlays --> pacer
    overlays --> pin
    overlays --> core
    overlays --> audio
    overlays --> mapping
    hostsession["app/ipc/host_session"] --> pipe
    hostsession --> core
    settings["app/application/settings"] --> files
    settings --> strings
    results["app/application/manual_results"] --> files
    diag["app/application/diagnostic_summary"] --> settings
    diag --> results
    events["app/application/system_events"]
    ui["app/ui (settings, safety, results list, summary, pin dialog, preview)"] --> settings
    ui --> diag
    ui --> results
    ui --> pin
    ui --> graphics
    ui --> hostsession
    appmain["app/main.cpp"] --> ui
    appmain --> overlays
    appmain --> events
    appmain --> log
    tooltest["tools/input-host-test"] --> hostsession
    probe["tools/input-probe (no project includes)"]
```

Rules that hold in the current source:
- Scene models (`scenes/`) have no Windows dependency and no knowledge of IPC,
  hooks, DPI or monitors; they work in device-independent scene units.
- Emergency recovery lives only in InputHost (`Recovery`, `PhysicalKeys`,
  `PhysicalButtons`, `ClassifyDevices`, the watchdog) and in the app's non-UI supervision (`HostSession`, `Overlays`
  failure paths). Rendering and menus are never on the recovery path.
- Rendering never calls into InputHost or the pipe. InputHost never includes app code.
- Audio lives only in KidLock.exe (overlay display thread, preview window and the
  settings test button). `tests/architecture.cmake` (CTest
  `architecture-safety-isolation`) fails if InputHost, `src/common` or
  `app/ipc` include scenes, rendering or audio, if scene models include Windows,
  rendering, audio or IPC headers, or if the InputHost binary references XAudio2
  or Direct2D.
- InputProbe includes no project headers.
- P3 presentation helpers stay outside the safety path: `ui/summary.h`
  (main-window session summary), `ui/safety_text.h` (gate text, result labels
  including earlier-revision results), and `application/diagnostic_summary.h`
  (copyable technical summary; no input, PIN or play data). They only read
  settings and acceptance records.

Boundary weaknesses (see section 17, finding M6): the app depends on
`input-host/input/core.h` for the generic `Queue` and `CoalesceMove`, and
`platform/pipe.h` also hosts the general `Handle` RAII type and process identity
helpers that `files.h`, `instance.h` and `frame_pacer.h` reuse.

## 4. Threading model

| Process | Thread | Owns | Blocking rules |
|---|---|---|---|
| App | UI thread | `App`, all parent windows, `HostSession`, settings, tray, scene preview | `WM_TIMER` only while needed (20 ms during activation, preview or safety probe); idle has no timer; pipe I/O is overlapped and polled |
| App | Display thread (`Overlays::thread_`) | Overlay windows, one `Scene` + `HwndSurface` per monitor, `GraphicsResources`, `PlaySession`, PIN prompt state, power request | Waits with `MsgWaitForMultipleObjects` (≤100 ms); input handoff uses `TryAcquireSRWLockExclusive` only |
| Host | Hook thread (main) | Hooks, raw-input window, `Host` queues, pipe, `Lifecycle` | Hook callbacks never allocate, log, render or wait; pipe work runs on a 10 ms `WM_TIMER` |
| Host | Watchdog thread | Nothing exclusive; reads atomics | Polls every 5 ms; can only clear `active` and post a message |

Cross-thread state is limited to atomics (`active`, `recovery`, `deadline`,
`heartbeat`, `emergencyDue`, `covered_`, `failed_`, `cancelled_`, `pulse_`,
`displayPulse_`, `interacting_`, `parentToggle_`, `frames_`) and the bounded
`Overlays::input_` queue guarded by a non-blocking SRW lock attempt.

## 5. Native message loops

- **App UI loop** (`Run` in `main.cpp`): standard `GetMessageW` /
  `IsDialogMessageW` loop. `WM_TIMER` (only while an activation, preview or
  safety probe is running) drives `App::Tick`, which calls
  `Overlays::Pulse()` (UI-health proof) and `HostSession::Tick()`.
- **Display loop** (`Overlays::Run`): verifies coverage, updates the scene,
  schedules the next frame through a high-resolution waitable timer, then waits on
  `{stop, inputReady, frameTimer}` plus `QS_ALLINPUT` and drains at most 64
  window messages per iteration.
- **Host loop** (`Run` in `src/input-host/main.cpp`): `GetMessageW`. Hook
  callbacks and `WM_INPUT` are dispatched inside this loop. Only `WM_TIMER`
  (10 ms) and the private recovery message run the pipe pump, which reads up to
  16 control packets and writes up to 8 packets per tick (P3; controls first,
  then the coalesced pointer once, then queued events).
- **Watchdog**: a plain `std::thread` polling loop, independent of every message loop.

## 6. IPC design

- Transport: `\\.\pipe\KidLock-v2-<32 hex>`; `PIPE_TYPE_MESSAGE`,
  `FILE_FLAG_FIRST_PIPE_INSTANCE`, `PIPE_REJECT_REMOTE_CLIENTS`, a single
  instance, and a protected DACL granting access only to the current user SID.
- Session: 128-bit random value from `BCryptGenRandom`, passed on the child
  command line and embedded in every packet.
- Peer validation:
  - Host: `OpenProcess(parent)` and creation-time equality; pipe server PID must equal the parent PID.
  - Parent: pipe client PID must equal the launched child PID; the child's image
    path must equal `KidLock.InputHost.exe` beside `KidLock.exe`.
- Packet: fixed 104-byte trivially copyable `Packet` (`version=4`, `size`,
  `session`, `kind`, `mode`, `activation`, `durationMs`, `reason`, `Input`).
  `Valid()` rejects wrong version, size, session or kind. Version mismatches are
  rejected, so app and host must come from the same build.
- Message kinds: `Hello, Ready, Prepare, Prepared, Arm, Armed, Disarm, Disarmed,
  Heartbeat, InputEvent, Fault, Shutdown`.
- `Prepare.mode` is the input `Mode` (1 keyboard, 2 mouse, 3 combined).
  `Arm.mode` is the `SessionPolicy` (0 Supervised with `durationMs` 1000–30000,
  1 Continuous with `durationMs` 0, 2 Bounded with `durationMs` equal to the
  play duration plus the 5-minute rest allowance). Other combinations fail closed
  before arming. The app sends Continuous only when the acceptance gate is open.
- Flow control: each side keeps exactly one overlapped read and one write in
  flight. A write pending for 250 ms is an IPC failure. Control packets
  (16 slots) are sent before input events (128 slots plus one coalesced pointer slot).
- Heartbeats: both sides send `Heartbeat` every 100 ms. The host treats 1000 ms
  without any parent packet as `HeartbeatLost`; the parent treats 1000 ms without
  any host packet the same way.

## 7. Input event flow

```mermaid
flowchart LR
    HW["Keyboard / mouse"] --> RIT["Windows raw input thread"]
    RIT --> KB["Keyboard()<br/>WH_KEYBOARD_LL"]
    RIT --> MS["Mouse()<br/>WH_MOUSE_LL"]
    RIT --> RAW["RawMouse()<br/>WM_INPUT, RIDEV_INPUTSINK"]
    KB -- "PhysicalKeys::Update<br/>emergencyDue" --> WD["Watchdog"]
    MS -- "PhysicalButtons::Update<br/>mouseEmergencyDue" --> WD
    KB -- "armed: return 1<br/>else CallNextHookEx" --> RIT
    MS -- "armed: return 1<br/>else CallNextHookEx" --> RIT
    KB -- "Key event" --> EQ["events queue, 128 slots"]
    MS -- "Button / Wheel event<br/>(moves not queued)" --> EQ
    RAW -- "relative counts or<br/>absolute pixels" --> PS["pointer slot<br/>CoalesceMove"]
    EQ --> PUMP["Host pipe pump<br/>up to 8 packets per 10 ms tick"]
    PS --> PUMP
    PUMP -- "InputEvent" --> HS["HostSession::Tick<br/>(app UI thread)"]
    HS -- "SceneInput sink" --> FEED["Overlays::Feed"]
    FEED -- "Ctrl+Shift+F11" --> TOG["parentToggle_ atomic"]
    FEED -- "other events" --> IQ["input_ queue, 128 slots<br/>TryAcquireSRWLock"]
    IQ --> IF["Overlays::InputFrame<br/>(display thread)"]
    TOG --> IF
    IF --> SC["Scene / PlaySession / PIN prompt"]
```

The native suppression decision is made before, and independently of, event
delivery: a full queue increments `dropped` but never changes the return value.

## 8. Application state machine

`HostSession` exposes `ParentState`; `App::Tick` maps it to the status line.

```mermaid
stateDiagram-v2
    [*] --> Idle: startup (always unlocked)
    Idle --> Covering: Begin confirmed on the Default desktop
    Covering --> Idle: overlay failure / cancel / not covered in 1500 ms
    Covering --> Connecting: overlays covered, HostSession created
    Connecting --> Ready: Ready received
    Ready --> Preparing: coverage true, Prepare sent
    Preparing --> Armed: Armed received
    Connecting --> Closing: failure / no Ready in 2000 ms
    Preparing --> Closing: failure / coverage lost
    Armed --> Closing: Fault, Disarmed, Stop, coverage or heartbeat lost, 15.5 s backstop
    Closing --> Closed: child exited or 300 ms elapsed (Finish)
    Closed --> Idle: overlays destroyed, timing written
```

Restart is offered only under the Continuous policy. Under the Bounded policy the
host deadline ends the session 5 minutes after Rest begins.

`Idle` and `Covering` are App-level conditions (`session == nullptr`), not
`ParentState` values. Inside `Armed`, the display thread runs `PlaySession`:

```mermaid
stateDiagram-v2
    [*] --> Playing: Interactive true, Activate
    Playing --> Rest: timed duration elapsed
    Playing --> Menu: Ctrl+Shift+F11
    Rest --> Menu: Ctrl+Shift+F11
    Menu --> Pin: Restart / End with a PIN set
    Pin --> Menu: Esc or wrong PIN (throttled)
    Pin --> Playing: correct PIN, Restart
    Pin --> [*]: correct PIN, End
    Menu --> Playing: Continue (was playing) / Restart
    Menu --> Rest: Continue (was resting)
    Menu --> [*]: End Child Mode cancels coverage
```

## 9. InputHost state machine

`Lifecycle` (`input/core.h`) with the host's recovery handling:

```mermaid
stateDiagram-v2
    [*] --> Idle: process start, no hooks
    Idle --> Preparing: Prepare valid, hooks installed but forwarding
    Preparing --> Armed: Arm valid, no held input, raw registered, active set
    Preparing --> Faulted: hook failure, held input, protocol error, 3 s deadline
    Armed --> Disarming: Disarm / Shutdown command
    Armed --> Faulted: recovery reason from watchdog, raw input or IPC
    Faulted --> Disarming: Disarm(reason)
    Disarming --> Idle: raw and hooks removed, state cleared
    Idle --> [*]: exit after Disarmed or Fault is sent
```

Recovery reasons (`Reason`): 1 Requested, 2 Deadline, 3 Emergency,
4 ParentLost, 5 HeartbeatLost, 6 IpcLost, 7 Protocol, 8 HookFailure,
9 HeldInput, 10 Shutdown, 11 EmergencyMouse, 12 DeviceChange. The host exit code is 0 for a requested disarm and 2
for any recovery reason.

## 10. Activation sequence

```mermaid
sequenceDiagram
    autonumber
    actor P as Parent
    participant UI as App UI thread
    participant DT as Display thread
    participant H as InputHost
    participant W as Watchdog
    P->>UI: Start Child Mode / Safety Check
    UI->>P: MessageBox (default No)
    P->>UI: Yes
    UI->>UI: DefaultDesktop(): WTSActive, input + thread desktop "Default"
    UI->>DT: new Overlays(mode=Combined, policy, settings)
    DT->>DT: one WS_EX_TOPMOST popup per monitor, SetForegroundWindow(primary), Verify()
    DT-->>UI: ready_ + covered_
    UI->>UI: DefaultDesktop() again
    UI->>UI: HostSession: CreateUserPipe, ConnectNamedPipe
    UI->>H: CreateProcessW(--session --parent --parent-created)
    H->>H: verify parent creation time, open pipe, verify server PID
    H->>W: start watchdog (parent, heartbeat, deadline, emergency)
    UI->>UI: verify client PID and image path
    UI->>H: Hello
    H-->>UI: Ready
    UI->>H: Prepare(mode=3, activation=1)
    H->>H: SetWindowsHookExW keyboard + mouse (forwarding), deadline = now + 3 s
    H-->>UI: Prepared
    Note over UI: wait ≥ 300 ms for key/button release
    UI->>H: Arm(policy, durationMs = 15000, bounded ms or 0)
    H->>H: ValidArmPolicy, HeldInput() sample, SafetyDeadline
    H->>H: StartRaw(): message-only window, RIDEV_INPUTSINK
    H->>H: active = true
    H-->>UI: Armed
    UI->>DT: Interactive(true)
    DT->>DT: PlaySession::Activate, SetThreadExecutionState (normal mode only)
```

Both GUI entry points request `Mode::Combined`. The Safety Check 15-second test
uses the Supervised policy (15 s host deadline, 15.5 s parent backstop). Start
Child Mode uses the Bounded policy (host deadline = play duration + 5 minutes)
while the acceptance gate is incomplete, and the Continuous policy (no host
deadline) only after all critical checks are recorded as passed for the current
safety revision. Play duration itself is handled by `PlaySession`.

## 11. Deactivation sequences

### Normal parent exit

```mermaid
sequenceDiagram
    autonumber
    actor P as Parent
    participant H as InputHost
    participant UI as App UI thread
    participant DT as Display thread
    P->>H: Ctrl+Shift+F11 (suppressed key events)
    H-->>UI: InputEvent(F11, modifiers)
    UI->>DT: Feed → parentToggle_
    DT->>DT: PlaySession::ToggleMenu
    P->>H: Enter / virtual-pointer click on "End Child Mode"
    H-->>UI: InputEvent
    UI->>DT: Feed → InputFrame → ParentAction(2)
    DT->>DT: cancelled_ = true, covered_ = false, destroy overlay windows
    UI->>UI: Tick: coverage false → HostSession::Stop(Requested)
    UI->>H: Disarm
    H->>H: active = false, RemoveRaw, UnhookWindowsHookEx, reset state
    H-->>UI: Disarmed
    H->>H: exit, write input-host.log
    UI->>UI: child exited → Finish → Closed, write timings.csv, status Ready
```

The overlay windows can disappear a few milliseconds before the hooks are
removed. That interval is safe (input is still suppressed), not an exposure.

### Emergency and automatic recovery

```mermaid
sequenceDiagram
    autonumber
    actor P as Parent
    participant K as Keyboard() hook
    participant W as Watchdog
    participant H as Hook thread loop
    participant UI as App UI thread
    participant DT as Display thread
    P->>K: hold physical Ctrl+Shift+F12 (the only physical emergency method)
    K->>K: PhysicalKeys::HoldDeadline → due = start + 2000 ms
    W->>W: now ≥ emergencyDue (or deadline, parent exit, heartbeat ≥ 1 s)
    W->>H: RequestRecovery(reason): active = false (hooks forward immediately)
    W->>H: PostThreadMessageW(recoveryMessage)
    H->>H: Fault, Disarm(reason): RemoveRaw, unhook, clear
    H-->>UI: Fault(reason)
    H->>H: exit within 300 ms, exit code 2, write log
    UI->>UI: Closing → child exited → Finish → Closed
    UI->>DT: overlays.reset() → Stop, join, windows destroyed
    UI->>UI: timings.csv, status "Ready - normal input restored."
```

## 12. Recovery and error handling

```mermaid
sequenceDiagram
    autonumber
    participant UI as App UI thread
    participant DT as Display thread
    participant W as Host watchdog
    participant H as Host hook thread
    alt App UI thread stalls
        Note over UI: no Pulse(), no heartbeats
        DT->>DT: Now() - pulse_ ≥ 1000 ms → failed_, destroy windows
        W->>H: heartbeat ≥ 1000 ms → HeartbeatLost, active = false
        H->>H: unhook, exit
    else App process exits or crashes
        W->>H: WaitForSingleObject(parent) signaled → ParentLost
        H->>H: unhook, exit
    else InputHost exits or crashes
        Note over H: hooks die with the process
        UI->>UI: child handle signaled → Finish → Closed → overlays reset
    else InputHost hook thread stalls
        UI->>UI: no host packet ≥ 1000 ms → Stop(HeartbeatLost)
        UI->>UI: Closing ≥ 300 ms → TerminateProcess(retained child handle)
    else Display coverage lost (focus, monitor change, DPI, render failure)
        DT->>DT: Verify() false or exception → failed_
        UI->>UI: coverage false → Stop(Requested) → Disarm
    end
```

Additional fail-open rules:
- Every C++ exception in `WindowProc` calls `App::Fail()` → `RecoverNow()`.
- System events are classified by pure functions in
  `application/system_events.h` (see SAFETY.md for the table): session changes,
  suspend/resume, display changes, end-session and unknown events recover;
  AC/battery status and power-setting notifications continue; device arrival
  continues. In InputHost, `ClassifyDevices` resets gesture state on removal and
  recovers (`DeviceChange`) when no keyboard and no mouse remain. Overlay windows treat
  `WM_DISPLAYCHANGE`, `WM_DPICHANGED`, `WM_QUERYENDSESSION` and `WM_ENDSESSION`
  as coverage failure.
- Partial preparation rolls back: a failed mouse hook after a successful
  keyboard hook triggers `HookFailure`, and `Disarm` removes whatever exists.
  Raw registration failure during Arm does the same.
- `~Host` and `WatchCleanup` remove raw registration and hooks on every exit
  path, including C++ exceptions after the watchdog starts.
- `~HostSession` stops, ticks for at most 300 ms, then terminates only the
  retained child handle if it is still running.
- No path re-arms. Resume, unlock and reconnection only return to Idle.

## 13. Configuration, persistence and resource ownership

The data directory is `%LOCALAPPDATA%\KidLock-v2\`. Setting the environment
variable `KIDLOCK_DATA_DIRECTORY` redirects it (used by CTest and
`scripts/visual-qa.ps1` so automated runs never touch the user's real data).

| Data | Owner | Location | Format |
|---|---|---|---|
| Preferences | `SettingsStore` | `settings.ini` | `KidLockSettings 3` key/value, ≤4 KiB, strict parse, atomic replace; schemas 0, 1 and 2 migrate (a migration note goes to app.log); display monitor id hex-encoded; window placement; age profile, prompts, sound, volume, mute, pointer style and size |
| Manual checklist | `ManualResults` | `acceptance.txt` | `KidLockAcceptance 2`, 24 fixed items, each with status, UTC time and safety revision; schema 1 migrates as revision 1 (visible, never counts) |
| Parent PIN | `PinStore` | `pin.dat` (only when set) | DPAPI (`CryptProtectData`, current user, fixed entropy) around a PBKDF2-HMAC-SHA256 record: 120 000 iterations, 16-byte salt, 32-byte hash |
| Parent log | `App::~App` | `diagnostics\app.log` (+ `.previous`) | ≤64 state notes, written at shutdown |
| Session timings | `App::WriteTiming` | `diagnostics\timings.csv` | One row per armed session, written after recovery |
| Host log | `WriteDiagnostics` | `diagnostics\input-host.log` (+ `.previous`) | Aggregate counters and ≤128 state notes, written after recovery |
| Probe log | InputProbe | `diagnostics\input-probe\<session>.csv` | Windows-logo-key records only |
| UI gallery / benchmarks | `App::Gallery`, `ScenePreview::Benchmark`, `ScenePreview::OffscreenBenchmark` | `diagnostics\ui-gallery-<pid>\`, `diagnostics\render-benchmark-<pid>.txt`, `diagnostics\offscreen-benchmark-<pid>.csv` | Development modes only |
| Scene session counters | `App::NoteDiagnostics` | `diagnostics\app.log` | Per session: dropped and stale input, dropped sound cues, render targets recreated, audio started / init failed / device lost / played / rate limited / dropped / cancelled |

Active lock state is never persisted. Ordinary typed text, key sequences,
pointer histories and PIN digits are never written. PIN digits live only in a
`PinBuffer` or dialog secret that is wiped with `SecureZeroMemory` after use,
and hashes are compared in constant time. An unreadable `pin.dat` disables PIN
protection with a visible notice instead of blocking the parent.

Resource ownership is RAII throughout: `Handle` for kernel handles,
`ComPtr` for Direct2D/DirectWrite/WIC, `std::unique_ptr` for windows' owners
(`HostSession`, `Overlays`, `ScenePreview`, `SettingsWindow`, `SafetyWindow`,
`AcceptanceWindow`), and small scope guards (`TimerCleanup`, `WatchCleanup`,
`DisplayPower`, `ClipboardClose`). GDI fonts and icons are released in `~App`.
Entering the tray releases graphics resources and trims the working set.

## 14. Rendering architecture and display management

- **Scenes.** `Scene` (`scenes/scene.h`) is a pure, deterministic model with no
  Windows dependency. Its single input entry point is `Interact(Interaction)`
  (key press, pointer move, primary/secondary click, wheel; result `Object`,
  `Ambient` or `Throttled`); `Key`, `Pointer`, `Click` and `Wheel` are thin
  wrappers. `CreateScene(SceneId, SceneConfig{intensity, age, prompts})` returns
  Balloon Garden, Animal Forest or Ocean World. `IntensityProfile` (Gentle /
  Normal / Lively) bounds the spawn interval, simultaneous objects (10 / 16 / 24),
  speed and bursts; `AgeTraits` (Baby / Toddler / Explorer) set hit tolerance,
  object scale, speed, anywhere-clicks, character actions, shapes and the
  optional Explorer prompt. Fixed capacities: 64 particles, 24 balloons, 24
  flowers, 24 fish, 32 bubbles, 4 animals, 4 starfish, 1 jellyfish, 8 sound cues.
  Object size follows the shorter screen side (`unit = clamp(min(w,h)/600, 0.6,
  2.2)`), never the aspect ratio. `Update` applies gaps in steps of at most
  0.1 s and at most 2 s in total.
- **Characters.** `Character` (`scenes/character.h`) is a bounded state machine
  (Idle, Blink, Look, React, Move) with breathing, gaze toward the pointer and
  one action at a time (Hop, Wave, Walk, Fly, Spin, Float). React and Move are the
  only busy states. Hit testing uses scaled ellipses.
- **Input mapping.** `display/input_mapping.h` turns host records into
  interactions after `Overlays::Feed` has filtered the parent chord. Key, click
  and wheel records older than 250 ms are dropped as stale, auto-repeat and
  non-ordinary keys map to nothing, pointer moves are coalesced per input frame
  and applied before each discrete event. Parent menu clicks bypass the stale
  filter. `InteractionGate` rate-limits keys (0.12 s), clicks (0.08 s) and wheel
  bursts (0.15 s).
- **Drawing.** `scene_renderer.h` draws back to front: sky gradient, sun, clouds
  and hills (parallax offset by pointer), trees and seaweed, characters and
  objects, particles (dots, sparkles, petals, bubbles), click ring, virtual
  pointer (soft circle, star or paw at 0.8 / 1 / 1.4 scale), caption and parent
  panels. Rest Mode draws a dusk veil, sleeping eyes and a message card.
- **Graphics.** `GraphicsResources` owns one single-threaded `ID2D1Factory`,
  one `IDWriteFactory`, the text formats and unit path geometries (star, heart,
  leaf, tail, paw) drawn through transforms. Each surface owns a `BrushCache`
  (48 gradient brushes, round-robin, alpha-normalized keys, reset with the
  target), so steady-state frames create no brushes. HWND targets present
  immediately; `FramePacer` provides the pacing. Surfaces provide the render target that a `Painter` wraps:
  `HwndSurface` (`ID2D1HwndRenderTarget`, overlay windows and preview),
  `DcSurface` (DC render target, the main-window preview) and `RenderScenePng`
  (WIC bitmap via `BitmapSurface`, diagnostic gallery and offscreen benchmark). `D2DERR_RECREATE_TARGET` recreates the
  target lazily; any other failure throws and ends a protected session.
- **Displays.** `Monitors()` enumerates with `EnumDisplayMonitors` (1–16) and
  adds per-monitor DPI, device name, a stable DisplayConfig target id and a
  friendly name. `PlanInteractive(monitors, mode, selected)` decides which
  monitors show the interactive scene for Primary / Selected / All and falls back
  to the primary monitor when the selected one is missing (`fellBack`, shown in
  the start confirmation). Every monitor is always covered; non-interactive
  monitors draw a static scene with the emergency hint.
- **Overlays.** `Overlays::Run` (per-monitor-v2 display thread) creates one
  borderless `WS_EX_TOPMOST | WS_EX_TOOLWINDOW` popup per monitor, each with its
  own `Scene` and `HwndSurface`. The focus window (the primary, or the first
  interactive monitor) draws the virtual pointer, parent menu and PIN prompt.
  `Verify()` runs every iteration: the monitor set must be unchanged, each window
  visible at its monitor bounds, and one overlay must be foreground. `covered()`
  additionally requires `displayPulse_` to be less than 300 ms old.
  `WM_DISPLAYCHANGE` and `WM_DPICHANGED` fail coverage (conservative topology
  handling).
- **Coordinates.** Scenes work in DIPs of their own monitor. Relative raw counts
  are multiplied by the pointer sensitivity (0.2–3.0, default 0.8). Absolute
  coordinates (`MapAbsolute` in the per-monitor-v2 InputHost) are physical
  desktop pixels, converted by `ToSceneDip(x, y, bounds, dpi)`; negative origins,
  portrait and mixed-DPI layouts are unit-tested.
- **Frame pacing.** `ChooseFrameRate(playing, busy)`: Active 30 FPS while
  something moves, Ambient 8 FPS for slow background motion, Static (redraw on
  change only, at most 100 ms wait) in Rest Mode and menus. `FramePacer` anchors
  deadlines and skips missed slots; `FrameTimer` uses
  `CREATE_WAITABLE_TIMER_HIGH_RESOLUTION`; there is no process-wide timer
  resolution change.
- **Lifecycle.** Scenes are constructed with `Overlays`, resized to their
  monitor's DIP size, updated only while `PlaySession::animating()`, re-seeded on
  Restart and destroyed with the display thread. `ScenePreview` reuses the same
  scenes and surfaces in an ordinary window without hooks.
- **Audio.** `audio/audio.h`: `AudioEngine` with a `Backend` seam
  (`XAudio2Backend`, test `MockBackend`). Created on the display thread only when
  the session's settings are audible, or lazily on the first volume key; the
  device opens on the first sound. Each accepted key press or click (an `Object`
  or `Ambient` outcome, `PlaysNote`) queues one instrument note chosen by
  `RandomInstrument`; scene cues are cleared after each input frame and never
  played, and the wheel is silent. Notes play only during active play; the
  engine is cancelled when the menu opens, Rest Mode starts or the session ends
  and destroyed before the overlay windows. The Safety Check test never receives
  audio settings.
- **Volume keys.** `Overlays::Feed` checks `input_mapping::VolumeStep`
  (Ctrl+Shift+Up / Down, first press) right after the parent chord, outside the
  input queue, and adds the step to an atomic counter (ignored in the supervised
  Safety Check). The display thread applies it with `AudioEngine::AdjustVolume`
  (10 % steps, 0–100, a raise enables and unmutes), shows a "Volume" pill for
  1.5 s (`FrameView::volumeHud`) and plays a confirmation note. At the end of the
  session `OverlayDiagnostics::audioChanged` / `finalAudio` let the UI thread
  save sound, volume and mute to `settings.ini`. `ScenePreview` handles the same
  keys for its own volume only.
- **Power.** The display thread requests `ES_CONTINUOUS | ES_DISPLAY_REQUIRED |
  ES_SYSTEM_REQUIRED` only for Child Mode sessions (not the supervised test)
  after arming and clears it on thread exit. Non-secure `SC_SCREENSAVE` is
  consumed on an active Child Mode overlay.

Rendering never controls recovery: a stalled or failing renderer can only
remove coverage, which causes disarming; emergency, deadline and parent-health
checks run in InputHost regardless of rendering.

## 15. Extensibility

- A new scene implements `Scene`, adds a `SceneId`, a `CreateScene` case and
  localized title and description strings; `tests/unit/scenes.cpp` and
  `tests/unit/interaction.cpp` iterate every scene, intensity and age profile.
- A new sound adds a `SoundId`, a synthesis case and a rate limit. Instrument
  notes are appended to the contiguous instrument range (`firstInstrumentSound`,
  `instrumentSoundCount`) and described in `audio::instrument::Describe`.
- A new display mode extends `DisplayMode` and `PlanInteractive`.
- A new language extends the `Language` enum and every row of the text table;
  a unit test checks that `%u` placeholders match across languages.
- The protocol is versioned; any packet change must bump `protocolVersion`.
- A change to emergency or recovery behaviour must bump `safetyRevision`, which
  re-locks unlimited sessions until the critical checks are repeated.

## 16. Architectural limitations

- User-mode low-level hooks are the only interception mechanism; see
  [SAFETY.md](SAFETY.md) for Windows boundaries (secure desktop,
  Ctrl+Alt+Delete, hook timeouts).
- Continuous sessions (gate open only) have no host safety deadline. Bounded
  sessions end at play duration + 5 minutes regardless of the UI.
- The only physical emergency method is the keyboard chord (safety revision 3,
  ADR-32). Without a working keyboard, a session ends at its safety deadline
  (Supervised, Bounded) or through the parent menu; if no keyboard remains
  connected, InputHost restores input.
- The host sends at most 8 packets per 10 ms timer tick, shared by heartbeats,
  key presses, buttons, wheel and the coalesced pointer; auto-repeat and key-up
  events are not forwarded. This bounds scene input rate, not suppression.
- All monitors must remain unchanged during a session; any display or DPI
  change, session, suspend or end-session notification ends it.
- The acceptance gate trusts what the parent records; KidLock cannot verify
  physical results itself.

## 17. Implementation gap analysis and technical debt

Status labels follow [ACCEPTANCE.md](ACCEPTANCE.md). "Confirmed" means the
behavior is directly visible in source or logs; "potential" means a plausible
risk that has not been observed. Items from the P1.3 audit keep their IDs and
show their current status.

### Critical — safety or input restoration

| ID | Finding | Current state | Status |
|---|---|---|---|
| C1 | Parent/host termination, unresponsiveness, session lock, suspend/resume and display-disconnect recovery have not been physically exercised | Automated recovery tests cover termination, heartbeat loss, deadlines and protocol failures without hooks (ACCEPTANCE section 3); physical Groups A–G pending | Pending physical verification |
| C2 | Normal sessions had no host deadline and every parent exit required the keyboard | Bounded policy (duration + 5 min) is used until the critical checks pass; unlimited sessions and Restart are locked by the gate; the P1 mouse emergency gesture was removed in safety revision 3 (ADR-32) and losing every keyboard now restores input | Mitigated in code; physical verification pending |

### High — core functionality or reliability

| ID | Finding | Current state | Status |
|---|---|---|---|
| H1 | The Git repository has no commits | Unchanged by instruction (no Git writes in this run) | Confirmed, open |
| H2 | Preset build directories pointed at a stale path | Build trees regenerated; `scripts/build.ps1` works | Resolved |
| H3 | `scripts/publish.ps1` could only produce the P0 package name | Package name derives from version, milestone and candidate; never overwrites | Resolved |
| H4 | Activations aborted with `HeldInput` | Confirmations ask the parent to release all keys and buttons; root cause still unobserved | Open |

### Medium — maintainability, compatibility, performance

| ID | Finding | Current state | Status |
|---|---|---|---|
| M1 | Any power or device event ended Child Mode | Classified by `ClassifyPower`, `ClassifySession`, `ClassifyDeviceChange` and host `ClassifyDevices` | Resolved in code; physical confirmation pending |
| M2 | Smoke tests wrote to the real diagnostics directory | CTest sets `KIDLOCK_DATA_DIRECTORY` per test inside the build tree | Resolved |
| M3 | Host IPC sent one packet per 10 ms tick, so held keys built a stale backlog | P3: up to 8 packets per tick; repeats and key-ups not forwarded (ADR-25) | Resolved in code; physical confirmation pending |
| M4 | InputHost was DPI-unaware | Host declares per-monitor-v2; absolute mapping uses physical pixels and `ToSceneDip` | Resolved in code; absolute devices unverified |
| M5 | English-only strings remained | All UI, confirmation and status text is in `ui/strings.h` for en-US, zh-CN and ja-JP | Resolved |
| M6 | Shared utilities live in feature folders | Unchanged | Open |
| M7 | Active fullscreen performance unmeasured | Only hidden, unarmed baselines measured (ACCEPTANCE section 5) | Pending approved measurement |

### Low — polish

- InputHost writes duplicate `Disarm` state notes (recovery handler, loop exit
  and `WatchCleanup` all call `Disarm`).
- `artifacts/` holds both ZIPs and expanded copies of their contents; they are
  kept because existing release packages are never deleted.
