# Product

## Background

Toddlers enjoy pressing keys and moving the mouse, but doing so on a family PC
opens applications, sends messages or changes settings. KidLock turns the PC
into a calm, offline play surface for a short, supervised period: the child's
key presses and mouse movement animate a calm scene while ordinary input is
kept away from the desktop. KidLock v2 is a native rebuild of an earlier C#/WPF
application.

## Target users and scenarios

- **Parent or caregiver** (operator): starts and ends sessions, chooses duration
  and preferences, stays present.
- **Young child** (player): presses keys, moves and clicks the mouse.
- Scenarios: a few minutes of play while a parent is nearby; showing an
  always-on calm scene; letting a child "use the computer" without risk to open work.

## Functional requirements and current scope

Status for version 1.3.0 (P3, final feature set; released as the verified RC1 package until stable promotion, ACCEPTANCE section 11; the maintenance source after safety revision 3 is labelled RC2, ACCEPTANCE section 12). The user reported final supervised acceptance complete; per-item records are listed in ACCEPTANCE. "Physical verification pending" means the
behaviour is implemented and covered by automated tests, but the physical
checklist for the current safety revision (3, maintenance change ADR-32) has
not been performed on real hardware.

| Requirement | Status |
|---|---|
| Unlocked startup, parent window with live scene preview, scene, display and duration choice | Implemented |
| Full-screen protective display on every monitor | Implemented; physical verification pending for this build |
| Keyboard and mouse suppression while active | Implemented; P0 physical results stale for revision 2 |
| Scenes: Balloon Garden, Animal Forest, Ocean World | Implemented |
| Interaction intensity: Gentle (default), Normal, Lively | Implemented |
| Unified pastel visuals; animated characters (rabbit, bear, duck, butterfly, fish, starfish, jellyfish) with bounded state machines | Implemented; visual QA offscreen only, physical session pending |
| Age profiles: Baby (default), Toddler, Explorer; independent of intensity; parent reminder | Implemented |
| Optional unscored "find it" highlight (Explorer only, can be turned off) | Implemented |
| Virtual pointer styles (soft circle, star, paw) and sizes; click ring | Implemented; physical verification pending |
| Optional sound effects (off by default, 20 % relative volume, mute, test sound, no music) | Implemented; policy tested with a mock; real playback not verified automatically |
| Display modes: Primary (default), Selected, All; fallback to primary | Implemented; multi-monitor hardware pending |
| Session durations 3 / 5 (default) / 10 / 15 minutes | Implemented; physical verification pending |
| Unlimited sessions and Restart | Implemented; locked until all 9 critical checks (safety revision 3) are recorded as passed |
| Bounded safety deadline (play duration + 5 minutes) while the gate is closed | Implemented; physical verification pending |
| Rest Mode after a timed session (static scene, input still suppressed) | Implemented; physical verification pending |
| Parent controls inside the scene (Continue / Restart / End) via Ctrl+Shift+F11 | Implemented; physical verification pending |
| Optional parent PIN for Restart and End | Implemented; physical verification pending |
| Emergency unlock: hold Ctrl+Shift+F12 for 2 s | Implemented; physical verification pending for this build |
| Emergency unlock: hold left + right mouse buttons for 5 s | Removed in safety revision 3 (ADR-32) |
| Volume keys (Ctrl+Shift+Up / Down) and synthesized instrument notes | Implemented (maintenance, ADR-33); physical verification pending |
| Safety Check window and separately confirmed 15 s supervised test | Implemented; physical verification pending for this build |
| Settings (schema 3): language, theme, close behaviour, scene, age profile, prompts, intensity, display, duration, pointer visibility/style/size/sensitivity, effects, sound, volume, mute, PIN | Implemented; older schemas migrate |
| Localization: English, Simplified Chinese, Japanese | Implemented |
| Notification-area icon, close-to-tray, single instance per user session | Implemented; live tray behaviour pending |
| Manual acceptance checklist with safety revision; Test Results list with Required / Result / Recorded columns and the missing critical checks named | Implemented |
| Distinct scene interactions: wheel breeze in every scene, nearest animal reacts to keys, butterfly follows a right click, fish drift toward the pointer, bubble ring | Implemented (P3); physical verification pending |
| Main-window session summary (intensity, sound, display mode with several displays); last-used choices remembered | Implemented |
| Copyable diagnostic summary (Settings → Advanced); Restore defaults keeps PIN and test results | Implemented (P3) |

## Non-functional requirements

- **Safety**: fail open on every failure; no persisted lock state; no automatic re-arm.
- **Privacy**: offline; no network APIs; no typed text, key sequence or pointer
  history stored; diagnostics are aggregate.
- **Portability**: two executables, no installer, no administrator rights, no
  registry changes, static CRT, Windows 11 x64.
- **Resource goals** (targets → measured hidden, unarmed P3 RC1 binaries,
  ACCEPTANCE section 5.1): app idle working set < 30 MiB → 11.75 MiB; tray
  < 15 MiB → 9.2 MiB private (25.1 MiB working set of mostly shared system DLL
  pages, no artificial trimming); idle CPU < 0.5 % → 0.00–0.02 %; package
  < 1 MiB → 555 KiB. Scenes target 30 FPS while moving, 8 FPS ambient and static
  frames when resting; offscreen render cost is 1.4–1.9 ms per frame. Active
  fullscreen measurements are pending physical verification.
- **Maintainability**: C++20, minimal dependencies, one canonical implementation
  per responsibility.

## Safety requirements

See [SAFETY.md](SAFETY.md). In short: explicit default-No activation, two
emergency methods (keyboard and mouse) that cannot be disabled and never need
the PIN, independent watchdogs, a host safety deadline until physical recovery
checks are recorded, and conservative handling of every session, power and
display transition.

## Limitations

- Supervised use only; not a kiosk or security product.
- Ctrl+Alt+Delete and the secure desktop cannot be blocked.
- Anyone who knows an emergency method can exit; the PIN protects only the
  parent menu.
- Display topology or scaling changes end a session.
- Without a working keyboard there is no physical emergency unlock; the safety
  deadline or the parent menu ends the session.
- Physical acceptance of this build is pending.

## Maintenance after 1.3.0

P3 is the final feature milestone. Further work is maintenance only: physical
acceptance and stable promotion (ACCEPTANCE section 10), defect fixes found
during acceptance, Windows compatibility updates, and possibly keeping a session
across display changes. New scenes, engines, online features, scoring and music
are out of scope.

## Explicit non-goals

Network services, cloud sync, analytics, accounts, advertising, scoring or
engagement rewards, drivers, services, registry key remapping, policy changes,
automatic startup, blocking Ctrl+Alt+Delete, and unsupervised kiosk operation.
