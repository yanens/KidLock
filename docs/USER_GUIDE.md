# KidLock user guide (1.3.0)

> [!WARNING]
> For supervised use only. Stay with the child. KidLock is not kiosk or
> security software. This build is a **supervised acceptance release
> candidate**: its physical recovery acceptance is not complete.

## Emergency unlock / 紧急解锁 / 緊急解除

This method always works, never needs the PIN, and is handled by the separate
`KidLock.InputHost.exe` process, independently of the scene and menus. There is
no mouse emergency gesture (it was removed in safety revision 3).

**English**

- Keyboard: hold **Ctrl + Shift + F12** for **2 seconds**, then release.
- If no keyboard remains connected, KidLock restores input by itself.
- Ctrl + Alt + Delete always remains available from Windows.

**简体中文**

- 键盘：同时按住 **Ctrl + Shift + F12** **2 秒**，然后松开。
- 如果没有任何键盘保持连接，KidLock 会自动恢复输入。
- Windows 的 Ctrl + Alt + Delete 始终可用。

**日本語**

- キーボード：**Ctrl + Shift + F12** を **2 秒間**押し続けてから離します。
- キーボードが 1 台も接続されていない状態になると、KidLock は自動で入力を元に戻します。
- Windows の Ctrl + Alt + Delete は常に使用できます。

After an emergency unlock, check that keyboard and mouse behave normally.
KidLock never locks again by itself.

## Requirements

Windows 11 x64, a normal interactive desktop and a standard (non-administrator)
account. No installer, network access, driver, service, startup entry or
registry change is used.

## Start

1. Close any other KidLock, probe or test window.
2. Open `KidLock.exe`. Keep `KidLock.InputHost.exe` from the same package in the
   same folder.
3. The main window opens unlocked. Nothing is blocked until you start Child Mode.
   A second launch only brings the existing window forward.

## Main window

- **Preview**: a still picture of the selected scene. Click it to try the scene
  in an ordinary window. The preview window does **not** block the desktop.
- **< >**: choose the scene: Balloon Garden, Animal Forest or Ocean World.
- **Age profile**: Baby 6-12 months (default), Toddler 1-2 years or Explorer
  2-4 years. Profiles are optional presets chosen by you, not an assessment of
  your child. They never change by themselves and nothing about how your child
  plays is recorded. Always supervise your child.
- **Display** (shown only when more than one display is connected): Primary
  display (default), a specific display, or All displays.
  Every display is always covered during Child Mode; this choice only decides
  where the playful scene appears. If a chosen display is no longer connected,
  the primary display is used and the start confirmation says so.
- **Session duration**: 3, 5 (default), 10 or 15 minutes. **Unlimited** is
  listed but stays locked until all critical recovery checks are recorded as
  passed (see *Unlimited sessions* below).
- **Summary** under the title: the interaction intensity, whether sound is on
  (with its volume) and, with several displays, the display mode, so you can
  check the session before starting. Your last choices are remembered.
- **Start Child Mode** and **Safety Check**.
- The footer repeats the emergency unlock, the version and why unlimited
  sessions are or are not available.

## Scenes

Every scene uses the same soft pastel style with rounded characters, gentle
gradients and slow background motion. Pictures keep their proportions on wide,
ultrawide and portrait displays and at every display scaling.

| Scene | Keys | Left click | Right click | Wheel |
|---|---|---|---|---|
| Balloon Garden | a balloon floats up | pops the balloon under the pointer; the rabbit hops when touched | a balloon at the pointer | a breeze: balloons drift sideways (they stay on screen), petals blow |
| Animal Forest | a flower blooms and the animal nearest the pointer reacts | touch the rabbit (hops), bear (waves), duck (short walk) or butterfly (flies); elsewhere a flower blooms | the butterfly flies to the pointer and a flower blooms | a breeze: trees and flowers lean, petals drift |
| Ocean World | bubbles rise and a fish swims in | touch a fish (it darts ahead), a starfish (spins) or the jellyfish (floats up); elsewhere bubbles | a small ring of bubbles at the pointer | a current: fish, bubbles and seaweed drift |

Characters breathe, blink and look toward the virtual pointer; fish slow down,
look at it and drift a little toward it when it comes close. The breeze or
current calms down by itself within a few seconds. Only ordinary keys animate the scene.
Windows, Menu, modifier, function and media keys are blocked silently, and
holding a key does not repeat the effect.

**Interaction intensity** (Gentle by default, Normal, Lively) controls how many
objects appear and how fast they move. **Age profile** controls how precise and
how varied interaction is:

| Age profile | What changes |
|---|---|
| Baby (default) | larger objects, slower motion, generous touch areas, a near miss still answers, every animal simply hops |
| Toddler | medium objects; animals wave, walk and fly |
| Explorer | normal touch areas, heart and star balloons, and optional gentle "find it" highlights (Settings > Child Mode). Highlights are never scored and nothing is counted. |

The default combination is **Baby + Gentle + sound off**.

## Sound

Sound is **off by default**. Settings > Sound > *Play soft sound effects* turns
it on. In Child Mode each key press or click then plays one short note from a
small set of synthesized instruments (piano, guitar, drums, xylophone, music
box), picked at random and never the same note twice in a row. The mouse wheel
is silent. There is no background music, no audio file and nothing plays at
startup.

- **KidLock volume** starts at 20 %. It is relative to the Windows volume and
  is **not** a hearing-safety limit: set a low system volume first.
- **Mute** silences KidLock without changing the other settings.
- **Ctrl + Shift + Up / Down** during Child Mode raise or lower the KidLock
  volume by 10 % (0–100 %). A small "Volume" label appears for a moment. Raising
  the volume turns sound on and unmutes it. The new volume is saved when the
  session ends. The 15-second Safety Check ignores these keys; in the preview
  window they change only the preview's volume.
- **Play test sound** plays one chime at the chosen volume.
- Sounds stop immediately when a session ends, when the parent menu opens and in
  Rest Mode. Sound never affects emergency unlock, and the Safety Check test
  never plays sound. If no audio device is available, KidLock stays silent.

## Virtual pointer

Settings > Input: show or hide the virtual pointer, choose its style (soft
circle, star or paw) and size (small, medium, large), and its sensitivity. A
click shows a gentle ring. The real Windows cursor is never moved.

## Child Mode

1. Click **Start Child Mode** and read the confirmation. The default answer is No.
2. Choose Yes, then immediately release all keys and mouse buttons. If something
   is still held, the start is cancelled; try again.
3. Every monitor is covered. Keyboard and mouse no longer reach the desktop. A
   virtual pointer moves inside the scene. The screen is kept awake.

At the end of a timed session the scene enters **Rest Mode**: a calm, dimmed,
still picture with sleeping characters and a rest message. Nothing moves, spawns
or plays sound. Rest Mode does not change the safety deadline below.

**While the recovery checks are incomplete** (the default), every session also
has a fixed safety deadline: the desktop returns automatically **5 minutes after
Rest Mode begins** (for example 10 minutes after the start of a 5-minute
session). Restart is not available in these sessions; start a new one instead.

## Parent controls

Press **Ctrl + Shift + F11** during Child Mode:

- **Continue**: close the menu (Rest Mode stays resting).
- **Restart session**: start a new play interval (only when unlimited sessions
  are available).
- **End Child Mode**: restore the desktop.

Use Up/Down (or Tab) and Enter, Esc to close the menu, or move the virtual
pointer and left-click.

### Optional parent PIN

Settings > Safety > **Set PIN...** (4 to 8 digits). When a PIN is set, Restart
and End ask for it; type the digits and press Enter. Input stays blocked while
you type. After three wrong attempts each further attempt waits 5 seconds,
doubling up to 60 seconds; there is no permanent lockout. Emergency unlock never
needs the PIN.

The PIN is stored only as a salted PBKDF2-SHA256 hash, protected with Windows
DPAPI for your user account (`pin.dat`). If you forget it, use **Reset forgotten
PIN...** on the unlocked desktop. If the PIN file cannot be read, PIN protection
turns itself off and KidLock tells you before a session starts.

## Unlimited sessions

Unlimited sessions (and Restart) unlock only after **all 9 critical recovery
checks** are recorded as **Passed** in Safety Check > Test Results for the
current safety revision (3). KidLock never marks a check passed by itself.
Results recorded before safety revision 3 must be repeated. The retired
"Mouse emergency gesture (retired)" row is kept for reference and is not
required.

**Test Results** lists every check with its **Required** mark (critical checks),
its **Result** and the date it was **Recorded**. The summary at the top names
the critical checks that are still needed. Select a check, choose the result
you observed and click **Record**; KidLock asks you to confirm. Results recorded
for an earlier version are labelled "earlier version, repeat" and do not count.
"Hardware unavailable" never counts as passed.

## Safety Check

**Safety Check** opens a window that shows the version, whether the input
helper (`KidLock.InputHost.exe`) is present and the same version, whether the
connection to it works (tested without blocking input), how many displays will
be covered, the keyboard emergency method with your recorded physical result,
and the unlimited-session status. Nothing in it is a
certification.

**Run 15-second test** starts a separately confirmed supervised test of
combined keyboard and mouse blocking on all displays. The desktop returns
automatically after 15 seconds. Use it to practise the emergency unlock.

## What ends Child Mode automatically

By design, these restore the desktop immediately: locking or switching the
Windows session, remote connect/disconnect, sleep, hibernate, resume, display
configuration or scaling changes, another window taking focus, KidLock or
KidLock.InputHost closing, stopping or freezing, and any unknown system event.

Not interrupting: plugging or unplugging a laptop charger and battery level
changes. Connecting a keyboard or mouse does not end the session. Removing a
keyboard or mouse resets the emergency gesture state; if no keyboard and no
mouse remains, the session ends.

## Settings

- **General**: language (Follow Windows, English, 简体中文, 日本語; unknown
  Windows languages fall back to English), appearance (Follow Windows, Light,
  Dark), close button behaviour (exit or keep in the notification area).
- **Child Mode**: scene, age profile, Explorer highlights, interaction
  intensity, display, session duration.
- **Input**: virtual pointer, pointer style and size, pointer sensitivity
  (0.2×–3.0×), keyboard animations, mouse interactions.
- **Sound**: enable sound effects, KidLock volume, mute, play test sound.
- **Safety**: emergency methods, unlimited-session status, Safety Check, Test
  Results, parent PIN.
- **Advanced**: open log folder, copy basic diagnostics, restore defaults
  (test results and PIN are kept), about. **Copy basic diagnostics** copies a
  short technical summary to the clipboard for a problem report: version, build
  identifier, Windows build, how many critical checks are recorded, how the last
  session ended and your settings. It contains no typed keys, PIN, pointer
  movement or play history, and it is never saved or sent anywhere.

The window position is remembered and restored only onto a display that still
exists.

## Data

`%LOCALAPPDATA%\KidLock-v2\` contains `settings.ini`, `acceptance.txt`,
`pin.dat` (only when a PIN is set) and `diagnostics\` (bounded state and timing
logs). No typed text, key sequences, mouse paths, PIN digits, play history or
personal information are stored, and the age profile is only the preset you
chose. Settings from earlier versions are upgraded automatically. Active lock state is never saved. A damaged settings
file is ignored and not overwritten until you save.

## Known limitations

- Supervised physical acceptance was completed on the development computer.
  Behaviour depends on hardware: verify the emergency unlock on your own
  computer with the 15-second Safety Check before the first session.
- Unlimited sessions stay locked on each computer until you record the ten
  critical recovery checks as passed in Safety Check > Test Results.
- Multiple monitors with mixed scaling, pens and tablets have not been
  individually verified.
- Touchpad gestures and pen input are only as reliable as the Windows
  low-level mouse hook; system edge gestures are not guaranteed to be blocked.
- Not tested on a separate clean Windows installation.
- Active full-screen performance and tearing have not been measured.
- The executables are not code-signed; Windows SmartScreen may ask before the
  first start.

## Troubleshooting

| Symptom | What to do |
|---|---|
| "Stopped - the session was cancelled before it started." | Close other KidLock windows, make sure no key or button is held and no other full-screen app is in front; try again. |
| "An active, unlocked standard desktop is required." | Start from your normal unlocked desktop, not over Remote Desktop or a locked screen. |
| "Stopped - the input host was unavailable" | Keep `KidLock.InputHost.exe` from the same package beside `KidLock.exe`. Safety Check shows whether it matches. |
| Child Mode ended unexpectedly | Expected after session, power, display or focus changes. Logs: Settings > Advanced > Open log folder. |
| Unlimited is greyed or locked | Record the critical recovery checks in Safety Check > Test Results after performing them. |
| Keys seem stuck after unlock | Press and release Ctrl, Shift and Alt once. |
| KidLock does not respond | Use an emergency method; if needed press Ctrl+Alt+Delete and end KidLock in Task Manager. |
