<h1><img src="docs/images/icon.png" alt="" width="40" height="40" align="top"> KidLock</h1>

**A lightweight, native Windows child-lock utility with playful interactive scenes.**

![Windows 11 x64](https://img.shields.io/badge/Windows%2011-x64-0078D4)
![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C)
![Native Win32](https://img.shields.io/badge/UI-native%20Win32-555555)
![Version 1.3.0](https://img.shields.io/badge/version-1.3.0-2E7D6E)
![Offline](https://img.shields.io/badge/network-offline-6A8F3C)

<p align="center">
  <img src="docs/images/main-window.png" width="420"
       alt="KidLock main window: Balloon Garden preview, age profile and session duration, Start Child Mode and Safety Check buttons, and the emergency unlock instructions">
</p>

## Overview

KidLock is a lightweight Windows desktop application designed for supervised
interaction with young children.

It temporarily restricts ordinary keyboard and mouse input while presenting a
calm, interactive full-screen environment. Key presses and mouse movement become
playful visual interactions instead of affecting the Windows desktop.

Blocking input safely is the hard part, so the low-level keyboard and mouse
interception lives in a small, separate helper process that also owns both
emergency exits, the session deadline and a watchdog. If the app hangs, a
process ends, or Windows locks or sleeps, input is restored rather than left
blocked.

Built entirely with native C++ and Windows APIs, KidLock prioritizes simplicity,
responsiveness, low resource consumption and independent emergency recovery.

No accounts. No advertisements. No cloud services. No telemetry.

## Features

### Interactive scenes

- **Balloon Garden** — floating balloons, a gentle breeze and a friendly rabbit.
- **Animal Forest** — a rabbit, bear, duck and butterfly in a woodland meadow.
- **Ocean World** — swimming fish, bubbles, starfish and a jellyfish.

### Interaction

- Key presses, clicks, right clicks and the mouse wheel each cause a different
  reaction.
- Virtual pointer in three styles and sizes; the real cursor never moves.
- Baby, Toddler and Explorer age profiles.
- Gentle, Normal and Lively intensity settings.
- Optional synthesized instrument notes (piano, guitar, drums, xylophone,
  music box) for key presses and clicks, off by default; no music, no audio
  files. Ctrl + Shift + Up / Down change the volume during Child Mode.
- Bounded interaction queues and object counts.

### Parent controls

- Session durations of 3, 5, 10 or 15 minutes, followed by a still Rest Mode.
- Parent menu (Ctrl + Shift + F11): Continue, Restart, End.
- Optional 4–8 digit parent PIN.
- Display modes: primary, a selected display, or all displays.
- Safety Check with a supervised 15-second test and a Test Results list.
- System tray support and single instance.
- Light, dark and system themes.
- English, Simplified Chinese and Japanese.

### Safety and recovery

- Independent native input helper inside a kill-on-close Windows job object.
- Staged activation and fail-open recovery.
- Process health monitoring in both directions.
- Independent safety deadlines.
- Emergency recovery independent of animation, audio and the PIN.
- No automatic restoration of restricted sessions.

## Scenes

| Balloon Garden | Animal Forest | Ocean World |
|---|---|---|
| ![Balloon Garden: pastel balloons over green hills with a rabbit](docs/images/balloon-garden.png) | ![Animal Forest: rabbit, duck, bear and butterfly in a meadow with trees](docs/images/animal-forest.png) | ![Ocean World: fish, a jellyfish, starfish and seaweed under water](docs/images/ocean-world.png) |
| Keys float balloons up and clicks pop them. The wheel sends a breeze that drifts the balloons while the rabbit watches and hops. | A key wakes the animal nearest the pointer; each animal reacts when touched. A right click sends the butterfly to the pointer. | Fish turn toward the pointer and dart when touched; starfish spin and the jellyfish floats. A right click releases a ring of bubbles. |

Screenshots are offscreen renders of the actual application at 96 DPI.

## Emergency recovery

KidLock provides one physical emergency exit:

| Method | Action |
|---|---|
| Keyboard | Hold **Ctrl + Shift + F12** for 2 seconds |

There is no mouse emergency gesture (removed in safety revision 3). If no
keyboard remains connected during a session, input is restored automatically.

Emergency recovery is handled by the input helper and does not require the
parent PIN. Ctrl + Alt + Delete is never blocked. KidLock also provides a
bounded 15-second Safety Check for supervised practice.

Always verify emergency recovery on the intended computer
before using Child Mode; no user-mode program can guarantee recovery from every
operating-system or hardware failure.

## Getting started

### System requirements

- Windows 11 x64 with a standard user account; no administrator rights.
- A keyboard (required for the emergency unlock) and a mouse.

### Usage

KidLock is a portable application: `KidLock.exe` and `KidLock.InputHost.exe`
in one folder, with no installer. This repository contains the source; build
the portable package as described below.

1. Extract the portable package and keep both executables together.
2. Launch `KidLock.exe`. Nothing is blocked until you start Child Mode.
3. Select a scene, age profile and session duration. Click the preview to try
   the scene in an ordinary window.
4. Open **Safety Check** and run the 15-second test to practise the emergency
   unlock.
5. Start Child Mode, confirm, and release all keys and buttons.

See the [User Guide](docs/USER_GUIDE.md) for detailed instructions.

## Architecture

KidLock uses a native dual-process architecture that separates interactive
functionality from safety-critical input handling.

```mermaid
flowchart LR
    Devices["Keyboard and mouse"] --> Hooks
    subgraph Host["KidLock.InputHost.exe — safety-critical"]
        Hooks["Low-level hooks<br/>and Raw Input"]
        Watchdog["Watchdog: emergency exits,<br/>deadline, heartbeat, parent exit"]
    end
    Hooks -- "suppress or pass through" --> Desktop["Windows desktop"]
    Hooks -- "input events" --> Pipe(["Local named pipe"])
    Pipe -- "commands and heartbeats" --> Hooks
    Pipe <--> UI
    subgraph App["KidLock.exe"]
        UI["Parent UI, settings, tray,<br/>helper supervision"]
        Display["Display thread: scenes,<br/>Direct2D rendering, optional audio"]
    end
    UI --> Display
```

**KidLock.exe** is responsible for the application interface, interactive
scenes, rendering, audio, settings, display management and parent controls.

**KidLock.InputHost.exe** is responsible for native input interception,
emergency recovery, physical input state, recovery deadlines and process
monitoring. It runs in a Windows job object that closes it with the app, and it
does not depend on scene rendering or audio. Details:
[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

### Technology stack

| Component | Technology |
|---|---|
| Language | C++20 |
| Desktop UI | Unicode Win32, common controls, per-monitor DPI v2 |
| Graphics | Direct2D, WIC |
| Text rendering | DirectWrite |
| Audio | XAudio2 2.9, loaded on demand |
| Input | `WH_KEYBOARD_LL` / `WH_MOUSE_LL` hooks and Raw Input |
| Communication | Local named pipe |
| Process lifetime | Windows job object, watchdog thread |
| Credential protection | Windows CNG (PBKDF2-SHA256) and DPAPI |
| Build | CMake, MSVC, Windows SDK, static CRT |

No third-party libraries are used.

## Performance

KidLock is designed to remain lightweight without relying on a heavyweight
application or game framework.

Representative measurements on the development PC (Ryzen 5 5600X, Windows 11,
release build, no hooks armed):

| Metric | Result | Conditions |
|---|---|---|
| Main application idle working set | 11.75 MiB | hidden window |
| Input helper working set | 5.52 MiB | connected, unarmed |
| Idle CPU usage | ≤ 0.02 % | 12 logical processors |
| Tray | 9.2 MiB private, 25.1 MiB working set | the working set is mostly shared Windows DLL pages; it is above the 15 MiB working-set target because KidLock does not trim memory artificially |
| Scene rendering | 1.4–1.9 ms per frame | offscreen 1280 × 720 software target |
| Portable archive | about 556 KiB | ZIP with both executables and docs |

Scenes are paced to 30 FPS while moving and become still in Rest Mode. Active
full-screen CPU, memory and frame rate have not been measured; they depend on
hardware, display configuration and activity. Methods and data:
[docs/ACCEPTANCE.md](docs/ACCEPTANCE.md).

## Building from source

Prerequisites: Visual Studio 2022 with **Desktop development with C++** (MSVC
v143 x64, Windows 11 SDK, C++ CMake tools), CMake 3.24 or newer (the copy bundled
with Visual Studio is found automatically) and Windows PowerShell.

```powershell
powershell -File scripts/build.ps1 -Configuration Release
powershell -File scripts/test.ps1 -Configuration Release
```

The executables are written to `out/build/windows-x64-release/bin/Release/`.
Use `-Configuration Debug` for a debug build. To create the portable ZIP in
`artifacts/`:

```powershell
powershell -File scripts/publish.ps1
```

See the [Development Guide](docs/DEVELOPMENT.md) for visual QA, measurement and
release details.

## Project structure

```text
KidLock/
├── src/
│   ├── app/          KidLock.exe: UI, scenes, rendering, audio, IPC client
│   ├── input-host/   KidLock.InputHost.exe: hooks, Raw Input, watchdog
│   └── common/       protocol, pipe, file and logging helpers
├── tools/            input probe, IPC test client, resource sampler, icon generator
├── tests/            unit tests and unarmed integration tests
├── assets/icons/     application icon
├── docs/             documentation and README images
├── scripts/          build, test, visual QA, measurement and packaging
├── CMakeLists.txt
├── CMakePresets.json
├── README.md
└── CHANGELOG.md
```

## Verification

33 automated tests pass in both Debug and Release. They cover native input
decisions, emergency recovery logic, process lifecycle and failure recovery,
configuration migration, scene interaction, audio lifecycle (mock device),
rendering resource management, repeated initialization and cleanup, and
architecture isolation. No test arms real hooks, shows a protective window or
plays sound.

Automated verification does not replace supervised physical acceptance. See
[Acceptance and Verification](docs/ACCEPTANCE.md) for the evidence and the
current release status.

## Documentation

| Document | Description |
|---|---|
| [Product Design](docs/PRODUCT.md) | Product requirements and scope |
| [Architecture](docs/ARCHITECTURE.md) | System architecture and module responsibilities |
| [Native Input](docs/INPUT.md) | Windows input handling and interception |
| [Safety](docs/SAFETY.md) | Recovery mechanisms and safety limitations |
| [Acceptance](docs/ACCEPTANCE.md) | Verification evidence and release acceptance |
| [Design Decisions](docs/DECISIONS.md) | Architectural decision records |
| [Development](docs/DEVELOPMENT.md) | Build, test and packaging workflows |
| [User Guide](docs/USER_GUIDE.md) | Application usage and troubleshooting |
| [Changelog](CHANGELOG.md) | Release history |

## Privacy

KidLock operates entirely offline and contains no network code.

It does not collect or transmit typed text, keyboard history, pointer paths,
child interaction history, personal information, usage analytics or telemetry.

Settings, the optional PIN hash and recorded test results are stored locally in
`%LOCALAPPDATA%\KidLock-v2`. Bounded local diagnostic logs record session
states, timings and counts (for example how many input events were dropped) for
troubleshooting; they never contain keys, the PIN or play behaviour.

## Limitations

KidLock is intended for supervised personal use.

It is not a Windows security boundary, a complete parental-control system or a
substitute for adult supervision.

- Ctrl + Alt + Delete, the secure desktop and power or session changes are
  outside its control; they end the session.
- Unlimited sessions stay locked until a parent records the nine critical
  recovery checks as passed on that computer.
- Pens, touch, game controllers, remote desktop and vendor-specific devices are
  not supported.
- The executables are not code-signed, so Windows SmartScreen may warn on first
  start.

Always verify compatibility and emergency recovery on the intended computer.

## Project status

Major feature development is complete with version 1.3.0.

Future development focuses on:

- Bug fixes.
- Windows compatibility.
- Safety and reliability maintenance.
- Performance regressions.
- Minor usability refinements.

## License

No license has been selected for this repository yet.
[docs/LICENSE_NOTICES.txt](docs/LICENSE_NOTICES.txt) describes the bundled
runtime and confirms that no third-party assets are included.

## Acknowledgements

KidLock was developed as a personal software engineering project exploring
native Windows development, lightweight application architecture, input
handling, fail-open recovery and AI-assisted software development.
