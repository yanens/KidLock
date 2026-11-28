# Native input subsystem

This document explains how KidLock observes and suppresses input on Windows,
how the independent InputProbe was used to validate the core assumption, and
what is and is not verified. Process and IPC structure is in
[ARCHITECTURE.md](ARCHITECTURE.md); recovery guarantees are in [SAFETY.md](SAFETY.md).

## 1. Windows input fundamentals

Physical keyboard and mouse reports are read by the Windows raw input thread
(RIT) in the window manager. For each event the system (ordering between the
first two items is an internal detail):

1. Produces `WM_INPUT` data for Raw Input registrants.
2. Calls every installed low-level hook (`WH_KEYBOARD_LL`, `WH_MOUSE_LL`) in
   order, on the thread that installed it, through that thread's message loop.
3. If no hook suppresses the event, converts it into window messages
   (`WM_KEYDOWN`, `WM_MOUSEMOVE`, …) for the foreground thread and lets the shell
   act on hotkeys such as the Windows logo key.

KidLock relies on Raw Input data continuing to arrive while its low-level mouse
hook suppresses the corresponding events. This was observed on the tested mouse
(raw movement counters were non-zero during suppressed combined sessions); it is
not verified for every device class.

### Observation, suppression, Raw Input and window messages

| Mechanism | Sees input of | Can block delivery? | KidLock use |
|---|---|---|---|
| `WH_KEYBOARD_LL` / `WH_MOUSE_LL` | Whole desktop session | Yes, by returning non-zero | Suppression and emergency chord |
| Raw Input (`WM_INPUT`) | Registered device classes, optionally in background | No | Relative/absolute pointer motion for the virtual pointer |
| Window messages (`WM_KEYDOWN`, `WM_SYSCOMMAND`, …) | Only the owning window/thread | Only for that window | Overlay housekeeping, screensaver command |

Raw Input therefore cannot replace low-level suppression: it is a parallel
read-only feed. Likewise, handling `WM_SYSCOMMAND` or `WM_KEYDOWN` in an
application window only affects that window. Shell hotkeys (Start, Win+D,
Win+Tab, Alt+Tab) are processed outside the application and are unaffected by
what the application window does with its own messages.

## 2. Low-level hooks

```cpp
// Installed on the InputHost main thread, which must pump messages.
HHOOK keyboard = SetWindowsHookExW(WH_KEYBOARD_LL, Keyboard, GetModuleHandleW(nullptr), 0);

LRESULT CALLBACK Keyboard(int code, WPARAM message, LPARAM data) noexcept {
    if (code < 0 || code != HC_ACTION) return CallNextHookEx(nullptr, code, message, data);
    const auto& key = *reinterpret_cast<const KBDLLHOOKSTRUCT*>(data);
    if (ShouldSuppress(key, message)) return 1;          // swallow: never forwarded
    return CallNextHookEx(nullptr, code, message, data); // observe only
}
// Removed on the same thread:
UnhookWindowsHookEx(keyboard);
```

Callback return semantics:
- `code < 0`: must return `CallNextHookEx` without processing.
- Returning a non-zero value for `HC_ACTION` prevents the system from passing the
  event to the rest of the hook chain and to the target window.
- Returning `CallNextHookEx(...)` passes the event on unchanged.

Hook lifetime and timing:
- The hook is called in the context of the installing thread; if that thread does
  not pump messages, input stalls system-wide until the timeout below.
- `LowLevelHooksTimeout` bounds each call; since Windows 10 version 1709 the
  system caps it at 1000 ms. Microsoft documents that on Windows 7 and later a hook that times
  out is silently removed without notification. A user-mode application cannot
  detect this removal reliably; KidLock's heartbeat proves process and message
  loop health, not continued hook delivery.
- Hooks are removed automatically when the installing thread or process exits.

### KBDLLHOOKSTRUCT fields used

| Field | Meaning | KidLock use |
|---|---|---|
| `vkCode` | Virtual key (layout-dependent, generic for some modifiers) | Event delivery; normalized with `NormalizeKey` |
| `scanCode` | Hardware scan code | Physical-state tracking; `0` events ignored for the chord; right Shift is scan `0x36` |
| `flags & LLKHF_EXTENDED` | Extended key (right Ctrl/Alt, arrows, …) | Distinguishes `VK_RCONTROL`/`VK_RMENU` |
| `flags & LLKHF_INJECTED`, `LLKHF_LOWER_IL_INJECTED` | Synthesized by `SendInput`/lower integrity | Injected events cannot establish emergency state |
| `message` (`wParam`) | `WM_KEYDOWN/UP`, `WM_SYSKEYDOWN/UP` | Down/up; `SYS` variants occur with Alt and F10 |

Key repeat produces additional key-down events without key-up; KidLock detects
repeats from its own physical state table (`PhysicalKeys::Update`).

### MSLLHOOKSTRUCT fields used

`pt` (per-monitor-aware screen coordinates), `mouseData` (wheel delta in the
high word, X button number), `flags` (injected markers). Button codes in
`Input.button`: 1 left, 2 right, 3 middle, 4 X1, 5 X2.

## 3. InputHost implementation

Source: `src/input-host/main.cpp`, policy in `src/input-host/input/core.h`.

### Suppression policy

- No shortcut blacklist. While armed in keyboard or combined mode, every
  `HC_ACTION` key message (`KeyMessage`) is suppressed: ordinary keys, Windows
  logo keys, Alt, Menu, function/media/browser keys, and the emergency chord itself.
- In combined or mouse mode, `WM_MOUSEMOVE`, all button messages and both
  wheels (`MouseMessage`) are suppressed.
- Suppression requires all of: `active`, the selected mode bit, no recovery
  reason, and `now < deadline` — the callback checks the deadline itself so a
  delayed watchdog cannot extend suppression.
- In mouse-only mode (diagnostic controller only) the keyboard hook forwards
  everything and exists only to recognize the emergency chord.
- Negative codes and non-key/non-mouse messages always forward.

### Callback constraints

`Keyboard`, `Mouse` and `RawMouse` are `noexcept`, allocate nothing, write no
files, never wait on IPC or locks, and never touch rendering. They push fixed-size
`Input` records into `Queue<Input,128>` (drop on full, counted in `dropped`) or
the coalesced pointer slot. The return value is computed before, and independent
of, queueing.

### Physical state and the emergency chord

`PhysicalKeys` keeps a 256-entry down table updated only by events with a
non-zero scan code and no injected flag. Generic `VK_CONTROL`/`VK_MENU`/`VK_SHIFT`
are normalized to left/right codes. `Chord()` is true when either Ctrl, either
Shift and F12 are down. `HoldDeadline` records the start on the first chord
event and keeps it across repeats; releasing any chord key clears it. The
watchdog fires `Emergency` when `now ≥ start + 2000 ms`. No toggle (Caps/Num/Scroll)
or IME state is ever read.

### Mouse emergency gesture

`PhysicalButtons::Update(message, flags)` is called in the low-level mouse
callback *before* the suppression decision, for `WM_LBUTTONDOWN/UP` and
`WM_RBUTTONDOWN/UP` only. Events carrying `LLMHF_INJECTED` or
`LLMHF_LOWER_IL_INJECTED` are ignored, so `SendInput`, remote tools or other
software cannot start or complete the gesture. When both buttons become down the
start time is recorded (`HoldDeadline = start + 5000 ms`); releasing either
button cancels. The watchdog fires `EmergencyMouse` (reason 11) at the deadline.
State is reset on every `Prepare` and on every Raw Input device removal
(`GIDC_REMOVAL`), so a button whose up-event was lost with a device cannot
complete the gesture later. The gesture is evaluated in every armed mode that
installs the mouse hook and bypasses the PIN.

### Decision functions

The keyboard and mouse callbacks delegate the suppress/forward choice to pure
functions in `core.h` (`KeyboardDecision`, `MouseDecision` over a `HookState`
snapshot: active, mode, recovery pending, now, deadline). They are unit-tested
for every mode, including the Windows logo keys, the emergency chord itself,
expired deadlines and pending recovery, without installing a hook.

### Modifier state delivered to the scene

`Input.modifiers` bit 1 = Ctrl, 2 = Shift, 4 = Alt, derived from the same
physical table. The app uses `modifiers & 3 == 3` with F11 to toggle the parent menu.

### Held-input check before arming

`HeldInput()` samples `GetAsyncKeyState` high bits for a finite allowlist
(digits, letters, F1–F24, numpad, modifiers, Windows/Apps, navigation, OEM
keys, five mouse buttons). Any held key aborts activation with `HeldInput`
(reason 9). It deliberately does not enumerate all 256 virtual keys, so toggle,
IME and layout-specific virtual keys cannot cause a false "held" state. The
parent waits at least 300 ms after `Prepared` before sending `Arm`; there is no retry.

### IME

The host never reads IME or input-language state. While armed, all key
messages are suppressed before IME processing, so no composition reaches any
window. After recovery the IME state of the previously focused application is
whatever it was; KidLock does not change it.

## 4. Raw Input and the virtual pointer

```cpp
RAWINPUTDEVICE devices[2]{
    {0x01, 0x06 /*keyboard*/, RIDEV_INPUTSINK | RIDEV_DEVNOTIFY, rawWindow},
    {0x01, 0x02 /*mouse*/,    RIDEV_INPUTSINK | RIDEV_DEVNOTIFY, rawWindow}};
RegisterRawInputDevices(devices, HasMouse(mode) ? 2 : 1, sizeof(RAWINPUTDEVICE)); // only while arming
// ... WM_INPUT → GetRawInputData(..., RID_INPUT, &raw, ...)
// ... WM_INPUT_DEVICE_CHANGE (GIDC_ARRIVAL / GIDC_REMOVAL) → DeviceChanged
// RIDEV_REMOVE for each registered usage on every disarm
```

- `StartRaw` creates a message-only window (`HWND_MESSAGE`) during `Arm` in
  every mode. The keyboard usage is registered only for device notifications;
  keyboard `WM_INPUT` reports are ignored (the hook is the only key source).
  Registration failure aborts activation (`HookFailure`).
- Device notifications drive `ClassifyDevices`: removal resets physical state;
  if no keyboard and no mouse remain for an emergency path, or the inventory
  cannot be read, the host recovers (`DeviceChange`, reason 12).
- `RawMouse` copies into a fixed `RAWINPUT` buffer. Relative reports
  (`MOUSE_MOVE_RELATIVE`) produce `coordinateMode = 1` deltas that accumulate in
  one saturating slot (`CoalesceMove`, clamp ±1,000,000). Absolute reports are
  clamped to 0–65535 and mapped by the pure `MapAbsolute` to primary-monitor or
  virtual-desktop physical pixels (`MOUSE_VIRTUAL_DESKTOP`; negative origins
  supported), `coordinateMode = 0`, replacing any pending relative motion. The
  display thread converts them with `ToSceneDip` to the DIPs of the monitor that
  contains the point, so mixed DPI and portrait monitors map correctly.
- Raw buttons and wheel are ignored; the low-level hook is the only source for
  those, so nothing is processed twice. Hook `WM_MOUSEMOVE` is suppressed but not
  forwarded as movement because hook coordinates freeze while suppressed.
- The display thread multiplies relative counts by the sensitivity setting
  (default 0.8 DIP/count) and clamps the virtual pointer to the scene. The real
  system cursor is never moved; no `SendInput` or `SetCursorPos` is used. The
  overlay hides the system cursor with `SetCursor(nullptr)`.
- InputHost declares Per-Monitor-V2 DPI awareness in its manifest and verifies
  it at startup (a normal run refuses to continue otherwise; `--smoke-test`
  reports `dpi_awareness=per-monitor-v2`). `GetSystemMetrics` therefore returns
  physical pixels. Absolute devices remain physically unverified.

Pointer acceleration: raw relative counts are pre-acceleration device counts,
so the virtual pointer does not follow the "Enhance pointer precision" curve.

### Mouse and touchpad behaviour (review)

| Input | Path while armed | Scene effect | Verified |
|---|---|---|---|
| Relative mouse motion | Raw Input deltas | Virtual pointer × sensitivity | Physically (P0.4) on one mouse |
| Left / right buttons | LL hook, suppressed | Click actions; both held 5 s = emergency | Buttons yes; gesture not yet |
| Middle, X1, X2 buttons | LL hook, suppressed | None | Not physically |
| Vertical / horizontal wheel | LL hook, suppressed | Wheel actions | Vertical only |
| Precision touchpad pointer and tap | Arrive as mouse input; Raw Input relative deltas | As mouse | Not physically |
| Touchpad multi-finger gestures, edge swipes | Delivered by Windows shell; not guaranteed to pass through the LL hook | None | Not physically; may reach the shell |
| Pen / touch digitizer | Absolute Raw Input when reported as a mouse; otherwise pointer messages not handled | Pointer jumps to position | Not physically |
| Remote desktop input | Injected; never counted for emergency | Suppressed as ordinary input | Not physically |

The display thread routes absolute points to the interactive monitor that
contains them; relative motion moves the pointer of the monitor last used. The
parent menu keeps its pointer on the focus monitor.

## 5. Event queues and delivery

| Queue | Owner thread | Size | Overflow |
|---|---|---|---|
| `Host::events` | Host hook thread | 128 `Input` | Drop, count `dropped_animation_events` |
| `Host::pointer` | Host hook thread | 1 coalesced slot | Merge |
| `Host::controls` | Host hook thread | 16 `Packet` | `IpcLost` recovery |
| `HostSession::controls_` | App UI thread | 16 `Packet` | `IpcLost` stop |
| `Overlays::input_` | UI → display thread | 128 `Input` | Drop (lock busy or full) |

Only new key presses are queued for the scene (`ForwardKey`: down and not
auto-repeat); key-ups and repeats are never forwarded, while the suppression
decision and physical key tracking still see every event. The host pump sends
up to `packetsPerTick` (8) packets per 10 ms tick while the pipe is idle:
controls first, then the coalesced pointer slot once, then queued events. A send
failure stops the tick and requests `IpcLost` recovery (P3, ADR-25; before P3 it
sent one packet per tick). Ctrl+Shift+F11 bypasses `Overlays::input_` through
an atomic flag so the parent menu opens even when visual effects are disabled.

### Scene-side mapping (P2)

InputHost delivers the same record types as in P1; P2 added no host changes
(P3 changed only delivery, see above). In
KidLock.exe the display thread processes each input frame as follows:

1. `Overlays::Feed` handles the parent chord first (`IsParentChord`: F11 with
   Ctrl and Shift); the parent menu never depends on scenes or audio.
2. Pointer moves are coalesced (`CoalesceMove`) into one pending move, applied
   before the next discrete event and at the end of the frame.
3. `input_mapping::ToInteraction` maps a key press of an ordinary key to
   `KeyPress`, left/right clicks to primary/secondary clicks and wheel records to
   `Wheel`. Auto-repeat and non-ordinary keys map to nothing. Discrete records
   older than 250 ms are dropped and counted as stale (`stale_input` in app.log).
   Parent menu clicks are routed before the stale filter.
4. The scene's `InteractionGate` rate-limits spawns; throttled interactions
   still move the pointer but do not add objects or sounds.

Emergency handling is untouched by these steps: it completes inside InputHost
before any record is sent to the app.

## 6. Hook callback performance

The callbacks do constant work: a table update, a few atomic loads, one ring
buffer push. The probe measured callback duration per Windows-key event
(`callback_ns` column in its CSV); the values are retained only in the local
diagnostic log, and no production-host callback timing is recorded. No callback
latency target is claimed as measured.

## 7. Independent InputProbe

### Why it exists

A Windows logo key leak was reported in the previous KidLock generation (a
C#/WPF application). Before writing any production input code, v2 built a minimal, independent native tool to answer one question on real
hardware: does a `WH_KEYBOARD_LL` hook returning `1` for `VK_LWIN` keep Start
from opening? AGENTS.md made production InputHost work conditional on this answer.

### How it differs from InputHost

| | InputProbe | InputHost |
|---|---|---|
| Source | `tools/input-probe/main.cpp`, `policy.h`; no project includes | `src/input-host`, `src/common` |
| Scope | Windows logo keys only (`--suppress`) or observe-only (`--observe`) | All keys and mouse |
| Arming | Type `ARM` in a visible console; 1–30 s (default 15) | IPC from validated parent |
| Exit | Deadline timer, Esc, Ctrl+C, console close | Watchdog, IPC, emergency chord |
| Logging | Up to 2048 Windows-key records (vk, scan, flags, injected, suppress, called_next, return, callback time) written after unhooking | Aggregate counters and state notes only |
| Build | Also standalone (`scripts/build-probe.ps1`) | Main CMake project |

Isolating the probe removed every application variable (UI, IPC, overlays,
focus, rendering, managed runtime) so that the result describes Windows
behavior on this machine, not KidLock's.

### What was verified

- Left Windows logo key, suppress mode, 15 s, session
  `20261125T062912518Z-13244-23261828`: user observed that Start never opened and
  normal behavior returned; the log shows 16 non-injected `VK_LWIN` down/up
  records with `return=1`, `called_next=0`, `reason=deadline`, `hook_removed=1`.
- The same suppression was then observed through the production InputHost
  keyboard test and the combined GUI sessions (Start did not open).

### What remains unverified

- Right Windows logo key (no `VK_RWIN` records; hardware availability unconfirmed).
- Probe observation mode and Esc/Ctrl+C cancellation.
- Individual Alt, Menu and Windows-combination coverage in production.

### What this does not establish

The probe confirms that the technique works on the tested configuration. It
does not identify the root cause of the previous generation's leak; that
project's source is not available in this repository, and no causal analysis was recorded.

### Reproducing future input regressions

1. Build the probe alone: `powershell -File scripts/build-probe.ps1`.
2. Close every KidLock, probe and test instance.
3. Run `tools/input-probe/Start-Probe.cmd` (or `KidLock.InputProbe.exe --observe`
   first, then `--suppress`), type `ARM`, perform the key sequence, and record what
   the screen actually did.
4. Inspect `%LOCALAPPDATA%\KidLock-v2\diagnostics\input-probe\<session>.csv`:
   `hook_removed=1`, per-event `suppress`, `called_next`, `return`, `injected`.
5. If the probe passes but the product fails, the regression is in product
   integration (state, deadline, mode bits, focus), not in the Windows mechanism.
6. Use `KidLock.InputHostTest.exe --keyboard-test` / `--mouse-test` to isolate the
   host from the GUI and overlays.

Logs alone never prove suppression; record the physical observation.

## 8. Historical issues kept separate

- **Windows logo key leakage (previous generation)**: observed by the user;
  root cause not established. v2 status: technique verified with the probe and
  production host on the tested keyboard (left key only).
- **Legacy IME / toggle-state misclassification (previous generation)**: the
  v2 design explicitly avoids enumerating logical, toggle or IME virtual-key
  states in the held-input check (`HeldInput` comment and allowlist). Details of
  the original defect are not recorded in this repository.

## 9. References

- [LowLevelKeyboardProc](https://learn.microsoft.com/windows/win32/winmsg/lowlevelkeyboardproc)
- [LowLevelMouseProc](https://learn.microsoft.com/windows/win32/winmsg/lowlevelmouseproc)
- [KBDLLHOOKSTRUCT](https://learn.microsoft.com/windows/win32/api/winuser/ns-winuser-kbdllhookstruct)
- [MSLLHOOKSTRUCT](https://learn.microsoft.com/windows/win32/api/winuser/ns-winuser-msllhookstruct)
- [SetWindowsHookExW](https://learn.microsoft.com/windows/win32/api/winuser/nf-winuser-setwindowshookexw)
- [CallNextHookEx](https://learn.microsoft.com/windows/win32/api/winuser/nf-winuser-callnexthookex)
- [Raw Input overview](https://learn.microsoft.com/windows/win32/inputdev/about-raw-input)
- [RegisterRawInputDevices](https://learn.microsoft.com/windows/win32/api/winuser/nf-winuser-registerrawinputdevices)
- [RAWMOUSE](https://learn.microsoft.com/windows/win32/api/winuser/ns-winuser-rawmouse)
- [Keyboard input overview (scan codes, extended keys)](https://learn.microsoft.com/windows/win32/inputdev/about-keyboard-input)
- [GetAsyncKeyState](https://learn.microsoft.com/windows/win32/api/winuser/nf-winuser-getasynckeystate)
