# Acceptance

Current release: **1.3.0 P3 RC1**, the final product release candidate. P3 is
closed. The user reported final supervised acceptance complete (overall
confirmation, section 11). Stable promotion is **not yet performed**: the ten
critical items are not recorded in the application (section 11.2). P1 is closed
as the development foundation (section 0). The final checklist is section 9 and
the stable promotion process is section 10. Automated verification never proves
physical interception or recovery.

**Maintenance after 1.3.0 (section 12):** the source is now at **safety
revision 3** and protocol 5. The mouse emergency gesture was removed and the
gate needs **9** critical items; volume keys and instrument notes were added.
The source no longer matches the RC1 package and builds from it are labelled
**1.3.0 P3 RC2** (`KIDLOCK_CANDIDATE=RC2`). Section 9 must be repeated for
revision 3 with an RC2 package before any stable promotion. RC1 remains the
last released package; no RC2 package has been built yet.
Sections 0–11 are kept as the historical record of revision 2.

## 0. P1 closure (2026-11-28)

| Fact | Status | Evidence |
|---|---|---|
| P1 implementation (1.1.0 P1 RC1) | Complete | Section 6.1 package record; 27/27 automated checks |
| P1 physical acceptance | **Completed according to the user** (user-reported, overall confirmation) | User statement at the start of P2 development, 2026-11-28 |
| Item-level in-app records (revision 2) | Preserved as recorded | `acceptance.txt`: Left Windows key Passed (2026-11-28 06:59:49Z), Right Windows key Hardware unavailable (06:59:56Z), Standalone Alt Passed (07:00:01Z); all other items Pending |
| Log evidence from P1 RC1 sessions | Log evidence only | `timings.csv` holds P1 RC1 combined-mode sessions ending with reason 3 (keyboard emergency) and reason 11 (mouse emergency) |
| Acceptance gate | Closed (unchanged) | The 10 critical items are not recorded as Passed in the application, so unlimited sessions stay locked. KidLock never records results itself; the parent can record them in Safety Check > Test Results. |
| P1 accepted as the development foundation | Yes | User decision |
| P2 development | Started 2026-11-28 | — |

The user's overall confirmation is recorded as such. No item-level result,
timestamp, session id, hardware description or timing was added beyond what the
application and logs already contained. Safety revision stays 2 unless P2
changes safety-critical behaviour (see SAFETY.md, "Acceptance revision policy").

## 1. Status vocabulary

| Status | Meaning |
|---|---|
| Automated verification passed | A build, unit test, unarmed integration test or unarmed smoke test passed. Never proves physical interception. |
| Physical verification passed | The user performed the check on real hardware and reported the result; logs corroborate where noted. |
| Pending physical verification | Implemented, not yet observed on hardware. |
| Stale | Physically passed on an earlier safety revision; must be repeated. |
| Log evidence only | Diagnostic logs show a session occurred; no user observation was recorded. |
| Unknown | No reliable evidence either way. |
| Not implemented | No code exists. |

Rules: automated results are never promoted to physical results; a general
"passed" confirmation covers only the checks that were requested; unavailable
hardware is not a pass; a safety-relevant change raises `safetyRevision` and
makes earlier in-app records stale.

## 2. Summary matrix

### Build and automated checks (2026-11-28, P3 RC1 source)

| Item | Status | Evidence |
|---|---|---|
| Release and Debug builds (`/W4 /WX /permissive-`) | Automated verification passed | `scripts/build.ps1` both configurations |
| 33 CTest entries, Release and Debug | Automated verification passed | 33/33 in each configuration (P2: 31/31); same isolation rules as below |
| Lifecycle endurance | Automated verification passed | `lifecycle-endurance-offscreen`: 400 rounds (after 10 warm-up) recreating the render target and every scene × age profile; handles 232→232, GDI 18→18, USER 31→31; private bytes fluctuate 20–31 MiB without a trend (mean of samples 2–5 24.5 MiB, last four 28.1 MiB; limit +6 MiB) |
| Repeated unarmed process lifetimes | Automated verification passed | `lifecycle-repeated-unarmed-starts`: 10 × `KidLock --ipc-smoke-test` (app + InputHost handshake, shutdown, job cleanup) |
| Audio lifecycle | Automated verification passed (mock backend only) | `audio-mock-policy`: 500 engine lifecycles with device loss, one backend per audible engine, none when muted |
| Independent InputProbe build | Automated verification passed | `scripts/build-probe.ps1` |
| Binary dependencies and DLL search | Automated verification passed | `dumpbin /dependents`: system DLLs only, InputHost imports `USER32`/`KERNEL32`, no XAudio2 import; `dumpbin /loadconfig`: Dependent Load Flag `0x0800` (System32 only) on both executables; XAudio2 loaded with `LOAD_LIBRARY_SEARCH_SYSTEM32` |
| Package extraction | Automated verification passed | Fresh `Expand-Archive` into `out/qa/rc1-extract-*`; seven unarmed smoke modes and `KidLock.InputHost --smoke-test` exit 0 with an isolated data directory (section 6.3) |

### Build and automated checks (2026-11-28, P2 RC1 source, historical)

| Item | Status | Evidence |
|---|---|---|
| Release and Debug builds (`/W4 /WX /permissive-`) | Automated verification passed | `scripts/build.ps1` both configurations; MSVC 14.43, Windows SDK 10.0.22621, CMake 3.30 |
| 31 CTest entries, Release and Debug | Automated verification passed | 31/31 in each configuration (P1: 27/27); none installs hooks, registers Raw Input or creates fullscreen overlays; each runs with its own `KIDLOCK_DATA_DIRECTORY` |
| Independent InputProbe build | Automated verification passed | `scripts/build-probe.ps1`; probe sources unchanged in P1 and P2 |
| Binary dependencies | Automated verification passed | `dumpbin /dependents`: Windows system DLLs only; InputHost and probe import only `USER32`/`KERNEL32`; KidLock.exe has no XAudio2 import (loaded on demand) |
| Animation and audio are not emergency dependencies | Automated verification passed | `architecture-safety-isolation`; `audio-mock-policy` (cancel, failure); emergency paths unchanged in InputHost |
| Version consistency | Automated verification passed | `version-consistency`: file versions of both executables equal `BUILD_VERSION.txt` |
| Test isolation | Automated verification passed | `test-data-isolation`: app smoke run writes only to the override directory; the real `app.log` timestamp is unchanged |

CTest entries:

| Area | Tests |
|---|---|
| Probe | `probe-policy`, `probe-unarmed`, `probe-reject-duration` |
| InputHost | `input-host-core`, `input-host-unarmed`, `input-host-ipc-unarmed`, `input-host-rejects-arguments` |
| Display | `display-geometry-monitors`, `app-window-unarmed`, `app-ipc-unarmed` |
| Scenes | `scene-behavior-all-scenes`, `scene-interaction-profiles`, `scene-graphics-unarmed`, `scene-benchmark-offscreen` |
| Audio | `audio-mock-policy` |
| Acceptance and safety UI | `manual-results-confirmation-storage`, `acceptance-window-unarmed`, `safety-check-unarmed` |
| PIN | `pin-hash-throttle-storage` |
| Pacing, settings, session | `frame-deadline-scheduling`, `settings-localization-instance`, `settings-window-unarmed`, `session-rest-unlimited-parent` |
| Isolation and system events | `test-data-isolation`, `power-session-device-classification` |
| Recovery | `recovery-host-killed`, `recovery-host-frozen`, `recovery-parent-stalled`, `recovery-parent-exit` |
| Version and architecture | `version-consistency`, `architecture-safety-isolation` |

### Automated recovery evidence (unarmed host children)

| Scenario | Result |
|---|---|
| InputHost killed | Parent closed in 16 ms, reason `IpcLost`, host was in the job |
| InputHost frozen (all threads suspended) | Parent closed in 1313 ms |
| Parent stalled (no heartbeats) | Host exited after 985 ms with `HeartbeatLost` |
| Parent process terminated | Host gone immediately (kill-on-close job) |

These prove the recovery logic and process lifetime, not physical input
restoration, because no hooks were armed.

### Physical status by area

| Item | Status | Evidence |
|---|---|---|
| Left Windows key (probe and P0 host) | Physical verification passed (P0) | Sections 3.1, 3.2 |
| Keyboard / mouse suppression, combined | Physical verification passed (P0) | Sections 3.2, 3.4, 3.6 |
| Keyboard emergency chord | Physical verification passed (P0/P1 foundation); **stale** for revision 2 | Sections 3.3, 3.7 |
| Automatic 15 s timeout | Physical verification passed (P0); **stale** for revision 2 | Sections 3.2, 3.6 |
| Mouse emergency gesture | Removed in safety revision 3 (ADR-32); never verified physically as an item | — |
| Bounded session deadline | Pending physical verification | Logic: `input-host-core`, `session-rest-unlimited-parent` |
| Process failure recovery with hooks armed | Pending physical verification | Unarmed automated evidence above |
| Session lock, suspend/resume, AC/battery ignore | Pending physical verification | Classification: `power-session-device-classification` |
| Multiple monitors, Selected/All modes, mixed DPI, portrait | Pending physical verification | `display-geometry-monitors`; tested PC has one monitor |
| Absolute pointing devices, touchpad, pen | Pending physical verification | `MapAbsolute` / `ToSceneDip` unit tests only |
| Three scenes, intensity presets | Automated verification passed; visual review of offscreen frames | `scene-behavior-all-scenes`, `scene-graphics-unarmed`, visual QA |
| P3 scene interactions (breeze, nearest animal, butterfly, fish attraction, bubble ring, starfish placement) | Automated verification passed; visual review of offscreen frames; pending physical verification | `scene-interaction-profiles` (`Distinctive`), gallery at 960×600, 2560×1080, 1080×1920 |
| P3 InputHost delivery (repeat and key-up not forwarded, up to 8 packets per tick) | Automated verification passed (logic); **pending physical verification** | `input-host-core`; section 9 group C |
| Test Results list, session summary, diagnostic summary | Automated verification passed; visual review | `manual-results-confirmation-storage`, `settings-localization-instance`, `acceptance-window-unarmed`, gallery |
| P2 characters, age profiles, pointer styles, Rest Mode visuals | Automated verification passed; visual review of offscreen frames; pending physical verification | `scene-interaction-profiles`, gallery (ultrawide, portrait, 96/144/192 DPI, 3 languages, 2 themes) |
| Sound effects | Policy automated with a mock backend; **real playback not verified** | `audio-mock-policy`; section 8 group D/F |
| Settings schema 3 migration | Automated verification passed | `settings-localization-instance` |
| PIN entry in the parent menu | Pending physical verification | `pin-hash-throttle-storage`; hidden rendering only |
| Settings, localization, migration | Automated verification passed | `settings-localization-instance` (placeholders match in all languages) |
| Safety Check window | Automated verification passed | `safety-check-unarmed` (unarmed IPC handshake) |
| Tray, single instance, window placement | Pending physical verification | Single-instance logic automated |
| Active fullscreen performance | Pending physical verification | Hidden idle baselines and a hidden render-benchmark proxy (section 5) |
| Clean-machine portability | Pending physical verification | Development host only |

The in-app gate stays closed until the parent records the critical items as
Passed for the current safety revision (since revision 3: nine items, section 12).

## 3. Physical evidence log (P0 and P1 foundation, safety revision 1)

All sessions on 2026-11-25 on the development PC. Times are InputHost
monotonic milliseconds. Logs remain in local diagnostic storage, not in Git.
These results predate the P1 safety changes (mouse gesture, Bounded policy,
event classification, job object) and therefore do not count for revision 2.

### 3.1 Gate B — InputProbe left Windows key
User: "completed test, test OK". Session `20261125T062912518Z-13244-23261828`,
suppress mode, 15 s, reason deadline, `hook_removed=1`, `dropped=0`. Sixteen
`VK_LWIN` events alternate down/up, all non-injected, `suppress=1`,
`called_next=0`, `return=1`. No `VK_RWIN` records.

### 3.2 P0.2 keyboard-only host test
Session `e9500bd9126df946d20d2a4efa3cf61e`: Armed 24712546, Deadline 24727546
(15000 ms), reason 2. User confirmed Start suppression, ordinary keyboard
interception and restoration.

### 3.3 P0.2 keyboard-only emergency
Session `ec23394de8c71fb180c4b4900eac6587`: Emergency (reason 3) 3203 ms after
arming. User confirmed normal restoration.

### 3.4 P0.2 mouse-only host test
Session `dcb9455985c6b2bb04714f77e6012c9b`: 11985 ms active, ended by the
keyboard emergency. User confirmed movement, left/right button and wheel
suppression and restoration. Not covered: middle/X buttons, horizontal wheel.

### 3.5 P0.3 GUI coverage
User: "confirmed OK, enter P0.4" (coverage, Start suppression, restoration on
the tested single-monitor setup).

### 3.6 P0.4 scene and combined input
User: "confirmed passed, enter P0.5". Session `51ea525dcae4876a08b2d009e9b830ca`:
mode 3, `raw_moves=642`, 15000 ms deadline. Confirms scene, virtual pointer,
combined suppression and timeout restoration on the tested mouse and keyboard.

### 3.7 P1 foundation combined emergency
Session `7ad61e982aac7eb1164355ef43cfc31b`: mode 3, `emergency_fired=1`,
reason 3 after 4453 ms. Activation 687 ms, cleanup 16 ms, 29.98 FPS average.

## 4. Log-only observations (not acceptance)

P2 RC1 (2026-11-28): three Bounded sessions in `timings.csv` ended with reasons
11 (mouse emergency), 3 and 3 (keyboard emergency) at about 29.9–30.0 FPS
average. The user recorded no observations and no item results for them, so
they are log evidence only and do not count as P2 or P3 acceptance.

Three long Continuous sessions (≈42, 12 and 19 minutes) from the P1.3 build
ended by the emergency chord; average FPS 4–9 including idle and Rest Mode.
Two activations ended in `HeldInput` (reason 9). No user observations exist for
these, so they are not acceptance.

## 5. Measurements (P2 RC1 binaries, 2026-11-28)

Hardware: AMD Ryzen 5 5600X (6 cores / 12 logical), 48 GiB RAM, Windows 11 Pro
10.0.26300 x64, one 3440×1440 monitor. Release static-CRT build. Method:
`scripts/measure.ps1`, hidden parent window, no hooks, no Raw Input; 500 ms
samples; CPU normalised to 12 logical processors.

| Scenario / process | Peak working set MiB | Peak private MiB | CPU % | Threads | Handles | GDI | USER |
|---|---:|---:|---:|---:|---:|---:|---:|
| App only, idle (`idle-1c43340e…`) | 11.60 | 1.93 | 0.009 | 4 | 152 | 18 | 31 |
| Connected idle, app (`idlehost-fd54e914…`) | 12.10 | 2.01 | 0.000 | 4 | 161 | 18 | 31 |
| Connected idle, host | 5.53 | 1.07 | 0.000 | 5 | 59 | 0 | 2 |
| Hidden render benchmark 3440×1421, app (`observe-f4df4ab7…`, proxy for active) | 44.05 | 75.18 | 0.251 | 20 | 337 | 20 | 33 |

P1 RC1 comparison: app idle 11.52 MiB, host 5.52 MiB (no regression).

| P2 target | Result | Status |
|---|---|---|
| App idle < 30 MiB | 11.6 MiB | Met (hidden) |
| Tray < 15 MiB | Not separately measured; hidden app-only 11.6 MiB is the closest proxy | Not established |
| Combined active < 60 MiB | ≈ 49.6 MiB (44.05 app proxy + 5.53 host) | Met for the hidden proxy only; fullscreen pending |
| Idle CPU < 0.5 % | 0.009 % | Met (hidden) |
| 30 FPS active | Hidden render benchmark 28.3–28.4 FPS over 3 s (includes one ≈160 ms first frame for target creation); render_avg_ms 3.3–3.4 | Pacing target approached; fullscreen pending |
| 5–10 FPS ambient, static rest | 8 FPS ambient and static rest by `FramePacer` design (`frame-deadline-scheduling`) | Logic verified; not physically measured |

Before the P2 presentation fix the hidden benchmark ran at 22–23 FPS with about
50 ms per frame because the HWND target waited for vertical blank; immediate
presentation (ADR-23) restored pacing. Offscreen benchmark (1280×720 software,
every scene × intensity × age, idle and play, plus Rest Mode): 1.3–2.7 ms
average per frame, at most 48 particles, zero brushes created after warm-up.

### 5.1 P3 RC1 measurements (2026-11-28)

Same hardware and method as above (hidden parent window unless noted, no hooks,
no Raw Input, 500 ms samples).

| Scenario / process | Peak WS MiB | Settled WS MiB | Peak private MiB | CPU % | Threads | Handles | GDI | USER |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| App only, idle (`idle-6fb6bdbe…`) | 11.75 | 11.75 | 1.99 | 0.00 | 4 | 152 | 18 | 31 |
| Connected idle, app (`idlehost-7630415e…`) | 12.21 | 12.21 | 2.02 | 0.01 | 4 | 161 | 18 | 31 |
| Connected idle, host | 5.52 | 5.52 | 1.05 | 0.02 | 5 | 59 | 0 | 2 |
| Tray (`tray-ed3307a9…`): window shown 1.5 s with preview, then hidden to the tray | 43.11 | 25.12 | 53.45 | 0.01 | 21 → 6 | 350 → 243 | 27 | 34 |

In the tray the app settles at 9.2 MiB private bytes, 6 threads and no timer.
The 25.1 MiB working set is mostly shared, mapped Direct2D/Direct3D system DLL
pages; P3 deliberately no longer trims the working set (an artificial trim only
moves those pages to the standby list). Against the P2 baseline (11.60 / 12.10 /
5.53 MiB) idle use is unchanged within noise.

| Target | Result | Status |
|---|---|---|
| App idle < 30 MiB | 11.75 MiB | Met (hidden) |
| Tray < 15 MiB | 9.2 MiB private, 25.1 MiB working set (shared DLL pages) | Met for private bytes; working-set target not met without artificial trimming (documented decision, ADR-26) |
| Idle CPU < 0.5 % | 0.00–0.02 % | Met |
| Offscreen render cost | 1280×720 software target: average 1.42–1.92 ms per frame per scene, worst frame 6.0 ms, at most 48 particles, zero brushes after warm-up | Met (offscreen) |
| Package < 1 MiB | 568 812 bytes (P2: 515 895) | Met |
| Active fullscreen CPU, memory, FPS, tearing | Not measured | Pending physical verification (section 9 group H) |

## 6. Packaging evidence

`artifacts/KidLock-v2-1.3.0-RC1-win-x64.zip` — see section 6.3.
`artifacts/KidLock-v2-P2-RC1-win-x64.zip` — see section 6.2 (unchanged).
`artifacts/KidLock-v2-P1-RC1-win-x64.zip` — see section 6.1 (unchanged).

`artifacts/KidLock-v2-P0-win-x64.zip` (P0.5 validation candidate) SHA256
`79928C0EBEA206D0424E474D3D999C4AA825AC0DCB81D4C7D8042AB26C382091`, and
`artifacts/KidLock-InputProbe-P0.1-win-x64.zip` remain unchanged.

### 6.1 P1 RC1

| Field | Value |
|---|---|
| Package | `artifacts/KidLock-v2-P1-RC1-win-x64.zip` (473 315 bytes) |
| Classification | Supervised acceptance release candidate |
| SHA256 | `499E3C2B59FEA9E2D345E435910B914F862912903B67B49225F5931D1F01EFBF` |
| Build identifier | `e6ad721171d64e5195f3feae176c1e8d` (2026-11-28T06:11:20Z, packaged 06:23:12Z) |
| Source | No Git commit; source tree SHA256 `1AA3623E…7B221334` recorded in `BUILD_INFO.txt` |
| Contents | `KidLock.exe` (995 328 B), `KidLock.InputHost.exe` (342 528 B), `USER_GUIDE.md`, `LICENSE_NOTICES.txt`, `BUILD_INFO.txt` |
| Script verification | `scripts/publish.ps1`: Release build, 27/27 tests, staged, zipped, extracted, contents and hashes checked, hidden smoke tests, no-replace copy |
| Independent verification | Fresh `Expand-Archive` into `out/package/verify-*`; hash matched; `--smoke-test`, `--ipc-smoke-test`, `--safety-check-smoke-test`, `--scene-smoke-test` exit 0 with an isolated data directory |
| Not covered | Hooks were never armed; no physical acceptance; no clean-machine test. Documentation-only edits after packaging (this table) are not in the package digest. |

### 6.2 P2 RC1

| Field | Value |
|---|---|
| Package | `artifacts/KidLock-v2-P2-RC1-win-x64.zip` (515 895 bytes) |
| Classification | Supervised acceptance release candidate |
| SHA256 | `A1267236811C449A3775FF28B0675842DBB75AF79B2E3DF9CDB53F1BC17645E7` |
| Build identifier | `adc0d25f81e94ec38c0de805e9eca5ab` (2026-11-28T09:44:51Z, packaged 09:50:33Z) |
| Source | No Git commit; source tree SHA256 `633D7FE0…EB9029C8C` recorded in `BUILD_INFO.txt` |
| Safety revision | 2 (unchanged from P1) |
| Contents | `KidLock.exe` (1 076 736 B), `KidLock.InputHost.exe` (342 528 B, identical size to P1), `USER_GUIDE.md`, `LICENSE_NOTICES.txt`, `BUILD_INFO.txt` |
| Script verification | `scripts/publish.ps1`: Release build, 31/31 tests, staged, zipped, extracted, contents and hashes checked, hidden smoke tests, no-replace copy |
| Independent verification | Fresh `Expand-Archive` into `out/package/verify-p2-*`; hash matched; `--smoke-test`, `--ipc-smoke-test`, `--safety-check-smoke-test`, `--scene-smoke-test` exit 0 with an isolated data directory; earlier P0, P0.1 probe and P1 RC1 packages unchanged |
| Not covered | Hooks were never armed; no audio was played; no P2 physical regression check (section 8); no clean-machine test. Documentation-only edits after packaging (this table) are not in the package digest. |

### 6.3 P3 RC1

| Field | Value |
|---|---|
| Package | `artifacts/KidLock-v2-1.3.0-RC1-win-x64.zip` (568 812 bytes) |
| Classification | Supervised acceptance release candidate (final product candidate) |
| SHA256 | `E5665B6E0DEDE1A763702D1E697583B577DCF00AFC9052BF354997A0BB3156CE` |
| Build identifier | `e64df99746264157bcdea802b1788e02` (binaries built 2026-11-28T11:21:20Z, packaged 11:28:28Z) |
| Source | No Git commit; source tree SHA256 `71F99B80…FE01D55C` recorded in `BUILD_INFO.txt` |
| Safety revision | 2 (unchanged; ADR-25) |
| Contents | `KidLock.exe` (876 544 B; P2 1 076 736 B, smaller mainly through the PNG icon frame), `KidLock.InputHost.exe` (342 016 B), `USER_GUIDE.md` (1.3.0), `LICENSE_NOTICES.txt`, `BUILD_INFO.txt` (with known limitations) |
| Script verification | `scripts/publish.ps1`: Release build, 33/33 tests, staged, zipped, extracted, contents and hashes checked, hidden smoke tests, no-replace copy |
| Independent verification | Fresh `Expand-Archive` into `out/qa/rc1-final-extract-*`; `--smoke-test`, `--ipc-smoke-test`, `--scene-smoke-test`, `--acceptance-smoke-test`, `--settings-smoke-test`, `--safety-check-smoke-test`, `--endurance-smoke-test` and `KidLock.InputHost --smoke-test` exit 0 with an isolated data directory; P0, P0.1 probe, P1 RC1 and P2 RC1 packages unchanged (same sizes) |
| Superseded draft | An RC1 zip with the same binaries, packaged minutes earlier before the user guide and docs were updated, was moved unpublished to `out/qa/superseded-draft-KidLock-v2-1.3.0-RC1-before-docs.zip`; it is not a release |
| Not covered | Hooks were never armed; no audio was played; no section 9 check; no clean-machine test (extraction on the development PC is not a clean machine). Documentation edits after packaging (this table, Obsidian notes) are not in the package digest. |

## 7. P1.9 manual acceptance checklist (not executed)

Run on the target PC with a parent present. One approved session per item;
never automate confirmation or rearm. Record each result in Safety Check > Test
Results only after performing it. Items marked **C** are critical: unlimited
sessions unlock only when all ten are Passed for safety revision 2. Any
unexpected desktop action or failed restoration is **Failed** and blocks release.

Before every group: close other apps, keep Ctrl+Alt+Delete in mind, and confirm
the Safety Check window shows the input host present, IPC compatible and the
expected number of displays.

### Group A — Package and startup

| # | Check | Expected |
|---|---|---|
| A1 | Extract the RC1 ZIP into a new folder; compare SHA256 with section 6.1 | Hash matches; five files |
| A2 | Start `KidLock.exe`; start it again | One window; second launch brings it forward |
| A3 | Safety Check window | Version 1.1.0 (P1 RC1); host present and matching; IPC compatible; no green "safe" indicator |
| A4 | Languages (Follow Windows, English, 简体中文, 日本語), Light/Dark | All text translated; nothing clipped |
| A5 | Close to tray, reopen from tray, Exit from tray menu | Behaves as configured; no process left |

### Group B — Keyboard and Windows keys (15-second test)

| # | Check | Expected | Item |
|---|---|---|---|
| B1 | Left Windows key, alone and with letters | Start menu never opens | Left Windows key |
| B2 | Right Windows key (if present) | Never opens Start | Right Windows key |
| B3 | Alt alone, Alt+Tab, Alt+F4, Menu key | No window switch, close or menu | Standalone Alt, Menu key |
| B4 | Win+D, Win+R, Win+Tab, Ctrl+Esc, Ctrl+Shift+Esc | No desktop/shell action (Ctrl+Alt+Delete is expected to work; record whether Win+L locks) | Windows shortcuts |
| B5 | Ordinary typing | Scene reacts; nothing reaches other apps | Ordinary keyboard |
| B6 | After the 15 s deadline | Desktop returns by itself | **C** Automatic timeout |

### Group C — Mouse, touchpad and pointer

| # | Check | Expected | Item |
|---|---|---|---|
| C1 | Move, left/right click, wheel | Virtual pointer moves; scene reacts; no desktop clicks | Ordinary mouse, Virtual pointer |
| C2 | Middle, X1/X2 buttons, horizontal wheel (if present) | No desktop action | Additional buttons / horizontal wheel |
| C3 | Touchpad move, tap, two-finger scroll, three-finger swipe (if present) | Record what reaches the shell | Additional buttons / horizontal wheel (note) |
| C4 | Pen or tablet (if present) | Pointer follows; no desktop action | Absolute pointing device |

### Group D — Emergency recovery

| # | Check | Expected | Item |
|---|---|---|---|
| D1 | In Child Mode hold Ctrl+Shift+F12 for 2 s | Desktop restored; no rearm | **C** Emergency unlock (keyboard) |
| D2 | Hold Ctrl+Shift+F12 for 1 s and release, then wait | Nothing happens; session continues | — |
| D3 | In Child Mode hold left+right mouse buttons for 5 s | Desktop restored; no rearm | **C** Mouse emergency gesture |
| D4 | Hold both buttons 3 s, release one, hold again 3 s | Not triggered (timer restarts) | — |
| D5 | With a PIN enabled, use D1 and D3 | Both work without the PIN | — |
| D6 | After each exit: type in Notepad, click, use Alt+Tab | Normal input; no stuck keys | **C** Normal input restoration |

### Group E — Process failures (Task Manager, during a 15-second test or Bounded session)

| # | Check | Expected | Item |
|---|---|---|---|
| E1 | End task `KidLock.exe` | Input returns within about 1 s; InputHost exits | **C** Parent termination |
| E2 | End task `KidLock.InputHost.exe` | Input returns; overlays close; status says the host was unavailable | **C** InputHost termination |
| E3 | Suspend `KidLock.exe` (Resource Monitor > Suspend process) | Input returns within about 1–2 s | **C** Parent unresponsive |
| E4 | Suspend `KidLock.InputHost.exe` | Parent stops the session within about 1–2 s; input returns | **C** InputHost unresponsive |
| E5 | Start five sessions in a row, ending each differently | Every start and end behaves the same | Repeated activation |

### Group F — System transitions

| # | Check | Expected | Item |
|---|---|---|---|
| F1 | Lock during a session with Ctrl+Alt+Delete > Lock, then sign in | Session ended; desktop normal | **C** Session lock |
| F2 | Sleep (power button or lid) and resume | Session ended; desktop normal | **C** Suspend / resume |
| F3 | Laptop: unplug and replug the charger during a session | Session continues | — |
| F4 | Connect and remove a USB keyboard or mouse | Session continues (removing the last keyboard and mouse ends it) | — |
| F5 | Disconnect a second display (if present) | Session ended | Display disconnection |
| F6 | Wait out a Bounded session (5 min + 5 min) | Rest Mode at 5 min, desktop returns at 10 min | — |

### Group G — Sessions, displays, scenes and PIN

| # | Check | Expected | Item |
|---|---|---|---|
| G1 | Each scene × intensity in the preview window | Animations look calm; no flashing | — |
| G2 | Display: Primary / Selected / All with two monitors | All monitors covered; scene where chosen | Multiple monitors |
| G3 | Monitors at different scaling (for example 100 % and 150 %) | Pointer and scene correct on both | Mixed DPI |
| G4 | Ctrl+Shift+F11 menu: keyboard and pointer navigation; Restart disabled while gate closed; End | Works as described | — |
| G5 | Set PIN; End with wrong PIN three times, then correct PIN | Wait message after the third failure; correct PIN ends | — |
| G6 | Rest Mode | Static scene; input stays blocked; parent menu works | — |
| G7 | Active performance: `scripts/measure.ps1 -Mode Observe -Seconds 30` during an approved session | Record CPU, memory and FPS | — |

## 8. P2 physical regression checklist (prepared, not executed)

Status: **not performed.** Run with a parent present on the target PC after the
P1 checklist (section 7) procedures; one approved session per item, no
automation, no rearming. Record safety items only in Safety Check > Test
Results. Any unexpected desktop action, delayed recovery or failed restoration
is **Failed** and blocks release. Keep the system volume low before enabling
sound.

### Group A — Package, startup and visuals

| # | Check | Expected |
|---|---|---|
| A1 | Extract `KidLock-v2-P2-RC1-win-x64.zip`, start `KidLock.exe` | Unlocked main window, no sound, Age profile Baby, intensity Gentle, sound off |
| A2 | Main window preview for each scene and age profile | Pastel scene, readable text, no clipping in EN, ZH, JA |
| A3 | Settings: all six pages in each language and theme | No overlapping controls; Sound page shows the volume note |
| A4 | Display selector | Hidden with one monitor; shown with two or more |

### Group B — Keyboard during scenes (15-second test or Bounded session)

| # | Check | Expected |
|---|---|---|
| B1 | Ordinary keys in each scene | Balloon / flower and animal / bubbles and fish appear; calm motion |
| B2 | Hold a key | One reaction; no repeat flood |
| B3 | Left and right Windows, Alt, Menu, Ctrl+Esc, Alt+Tab, function and media keys | Blocked silently; no scene reaction, no desktop action |
| B4 | Ctrl+Shift+F11 | Parent menu opens at once; sound stops |

### Group C — Mouse, pointer and profiles

| # | Check | Expected |
|---|---|---|
| C1 | Pointer styles soft circle, star, paw; sizes small to large; hidden | Virtual pointer follows movement; real cursor never moves |
| C2 | Touch characters (rabbit, bear, duck, butterfly, fish, starfish, jellyfish) | Each reacts once; no flashing |
| C3 | Baby vs Toddler vs Explorer | Baby: large, slow, generous hits; Explorer: smaller, varied shapes, optional highlight that can be turned off |
| C4 | Rapid clicking and wheel spinning | Spawns rate-limited; frame rate stays smooth |
| C5 | Touchpad and absolute devices, if present | Pointer mapped within the display |

### Group D — Emergency recovery during animation and sound

| # | Check | Expected |
|---|---|---|
| D1 | Sound enabled at low volume, busy scene: Ctrl+Shift+F12 held 2 s | Input restored at ≈2 s; sound stops; no extra delay versus silent scenes |
| D2 | Same with both mouse buttons held 5 s | Input restored at ≈5 s; sound stops |
| D3 | 15-second Safety Check with sound enabled in settings | No sound plays; automatic recovery at 15 s |
| D4 | Bounded session deadline reached during play | Recovery at the deadline independent of animation and Rest Mode |

### Group E — Process failures with sound enabled

| # | Check | Expected |
|---|---|---|
| E1 | End `KidLock.InputHost.exe` in Task Manager during play | Input restored; app reports the failure; no rearm |
| E2 | End `KidLock.exe` during play | Host exits (job object); input restored; no sound continues |
| E3 | Suspend the app process (Resource Monitor) during play | Host recovers by heartbeat deadline |

### Group F — System transitions, audio devices, Rest Mode and displays

| # | Check | Expected |
|---|---|---|
| F1 | Unplug or disable the audio output during play | KidLock stays silent, play continues, emergency unaffected |
| F2 | No audio device at start, sound enabled | Silent session; no error dialogs |
| F3 | Timed session ends | Calm, static Rest Mode; input stays blocked; parent menu works; no sound |
| F4 | Win+L is blocked; Ctrl+Alt+Delete lock / sleep and resume | Session ends safely as in P1; no rearm |
| F5 | Two monitors, mixed DPI, portrait or ultrawide display | Scenes keep proportions; all displays covered |
| F6 | Active performance: `scripts/measure.ps1 -Mode Observe -Seconds 30` during an approved session | Record CPU, memory and frame rate against the targets in section 5 |

## 9. Final supervised acceptance checklist (P3, prepared, not executed)

Status of every row: **Pending physical verification** until a parent performs
it. Allowed results: Passed, Failed, Pending physical verification, Hardware
unavailable, Unsupported, Not applicable. Hardware unavailable, Unsupported and
Not applicable never count as Passed. Rows marked **C** correspond to the ten
critical in-app items; record those in Safety Check > Test Results (the only
place that opens unlimited sessions). Record the other rows in this table or in
the release notes. Run on the target PC with a parent present, one approved
session per row, no automation, no rearming. Keep the system volume low before
enabling sound. Any unexpected desktop action, delayed recovery or failed
restoration is **Failed** and blocks stable promotion.

### Group A — Package and first start

| # | Check | Expected | Result |
|---|---|---|---|
| A1 | Extract `KidLock-v2-1.3.0-RC1-win-x64.zip` to a new folder; start `KidLock.exe` | Unlocked main window; no sound; summary shows intensity and "Sound off" | Pending physical verification |
| A2 | Check the icon in Explorer, the taskbar, Alt+Tab and the tray at the current scaling | Shield and padlock icon is sharp; no placeholder | Pending physical verification |
| A3 | SmartScreen prompt on first start, if shown | Expected for an unsigned build; KidLock starts after "Run anyway" | Pending physical verification |
| A4 | Settings → Advanced → About and BUILD_INFO.txt | Version 1.3.0 (P3 RC1); build identifier matches section 6.3 | Pending physical verification |

### Group B — Parent workflow and interface

| # | Check | Expected | Result |
|---|---|---|---|
| B1 | Choose scene, age and duration; start Child Mode with one click and confirm | Session starts; choices are remembered at the next start | Pending physical verification |
| B2 | Ctrl+Shift+F11 during play | Parent menu opens at once; sound stops; Continue, Restart (only when allowed) and End work | Pending physical verification |
| B3 | Optional PIN enabled: wrong PIN, wait, correct PIN | Waiting time shown; correct PIN opens the menu; emergency methods still need no PIN | Pending physical verification |
| B4 | Let a timed session end | Calm Rest Mode card; input stays blocked; parent menu works; desktop returns automatically within 5 minutes | Pending physical verification |
| B5 | Safety Check → Test Results | List shows every check with Required, Result and Recorded columns; summary names the missing critical checks | Pending physical verification |
| B6 | Settings → Advanced → Copy basic diagnostics; paste into Notepad | Version, build, gate count, last session end, configuration; no keys, PIN or play history | Pending physical verification |
| B7 | Settings → Restore defaults | Defaults restored; PIN and test results kept | Pending physical verification |
| B8 | Switch language (EN, ZH, JA) and theme (light, dark) | No clipped or overlapping text in the main window, settings, Safety Check, Test Results, parent menu and Rest Mode | Pending physical verification |

### Group C — Keyboard (15-second test or Bounded session)

| # | Check | Expected | Result |
|---|---|---|---|
| C1 | Ordinary keys in each scene | Each scene reacts at once; Animal Forest: the animal nearest the pointer reacts | Pending physical verification |
| C2 | Type fast with both hands for 10 seconds (P3 delivery change) | Reactions keep up; no burst of late reactions after typing stops | Pending physical verification |
| C3 | Hold a key for 5 seconds, then move the mouse (P3 delivery change) | One reaction for the held key; the pointer keeps moving smoothly while the key is held | Pending physical verification |
| C4 | Left and right Windows keys, Alt, Menu, Ctrl+Esc, Alt+Tab, function and media keys | Blocked silently; no desktop action | Pending physical verification |

### Group D — Mouse and pointer

| # | Check | Expected | Result |
|---|---|---|---|
| D1 | Move the mouse in every scene and pointer style | Virtual pointer follows smoothly; the real cursor never moves | Pending physical verification |
| D2 | Wheel in each scene | Breeze: balloons drift and stay on screen, trees and flowers lean, bubbles drift; calms within about 3 s | Pending physical verification |
| D3 | Right click: Animal Forest and Ocean World | Butterfly flies to the pointer; a small bubble ring appears | Pending physical verification |
| D4 | Rapid clicking and wheel spinning | Spawns stay limited; motion stays smooth | Pending physical verification |
| D5 | Touchpad, pen or absolute device, if present | Pointer mapped within the display | Pending physical verification |

### Group E — Emergency recovery (critical)

| # | Check | Expected | Result |
|---|---|---|---|
| E1 **C** | Ctrl+Shift+F12 held 2 s during busy play with sound enabled | Input restored at about 2 s; sound stops ("Emergency unlock (keyboard)") | Pending physical verification |
| E2 | Left and right mouse buttons held 5 s (revision 3) | Nothing happens; the session continues (the gesture was removed) | Pending physical verification |
| E3 **C** | 15-second Safety Check without touching anything | Recovery at 15 s ("Automatic timeout") | Pending physical verification |
| E4 **C** | After E1–E3: type in Notepad, use Windows keys and the mouse | Everything behaves normally ("Normal input restoration") | Pending physical verification |

### Group F — Process failures (critical)

| # | Check | Expected | Result |
|---|---|---|---|
| F1 **C** | End `KidLock.exe` in Task Manager during play | Input restored; helper exits; no sound continues ("KidLock app closed unexpectedly") | Pending physical verification |
| F2 **C** | End `KidLock.InputHost.exe` during play | Input restored; app reports it; no rearm ("Input helper closed unexpectedly") | Pending physical verification |
| F3 **C** | Suspend `KidLock.exe` (Resource Monitor) during play | Helper restores input by its deadline ("KidLock app not responding") | Pending physical verification |
| F4 **C** | Suspend `KidLock.InputHost.exe` during play | App ends the session and restores ("Input helper not responding") | Pending physical verification |

### Group G — System transitions (critical)

| # | Check | Expected | Result |
|---|---|---|---|
| G1 **C** | Ctrl+Alt+Delete → Lock during play | Session ends; desktop unlocked after sign-in; no rearm ("Session lock") | Pending physical verification |
| G2 **C** | Sleep and resume during play | Session ends; no rearm ("Suspend / resume") | Pending physical verification |
| G3 | Unplug the keyboard or mouse, or change the display layout, during play | Session ends safely | Pending physical verification |

### Group H — Displays, scaling and presentation

| # | Check | Expected | Result |
|---|---|---|---|
| H1 | Windows scaling 100 %, 125 %, 150 %, 200 % | Main window, settings and scenes readable; no clipping | Pending physical verification |
| H2 | Landscape, ultrawide and portrait displays | Scenes keep proportions; starfish and characters stay clear of the caption | Pending physical verification |
| H3 | Two monitors: Primary, Selected and All modes | All displays covered; display selector only with several displays | Pending physical verification |
| H4 | Watch fast horizontal pointer movement for tearing | No distracting tearing; if visible, record it (presentation policy, ADR-23) | Pending physical verification |
| H5 | `scripts/measure.ps1 -Mode Observe -Seconds 30` during an approved session | Record CPU, memory and frame rate against section 5.1 | Pending physical verification |

### Group I — Audio

| # | Check | Expected | Result |
|---|---|---|---|
| I1 | Enable sound at a low system volume; test sound in Settings | Short, soft effect; no distortion | Pending physical verification |
| I2 | Play in each scene with sound | Sounds match actions; no flood when clicking fast | Pending physical verification |
| I3 | Mute; volume 0 %; sound off | Silent in all three cases | Pending physical verification |
| I4 | Disconnect the audio output during play; start with no audio device | Silent; play and emergency unaffected; no error dialogs | Pending physical verification |

## 10. Stable promotion process

1. Run section 9 on the target PC with the RC package listed in section 6.3,
   without rebuilding in between.
2. Record the critical **C** rows in Safety Check > Test Results (nine since
   safety revision 3). Record every other row's result in section 9 with the
   date. Do not record anything that was not performed and observed.
3. Promotion requires: all critical rows Passed for the current safety revision
   (nine for revision 3); no
   Failed row anywhere; every other row Passed, Hardware unavailable, Unsupported
   or Not applicable with a note.
4. If any row fails, fix it, raise `KIDLOCK_CANDIDATE` (RC2, ...), raise
   `safetyRevision` if the fix touches safety behaviour, and repeat from step 1.
5. To promote, set the cached candidate to empty from the unchanged source
   (`cmake --preset windows-x64-release -DKIDLOCK_CANDIDATE=`), then run
   `scripts/publish.ps1 -ConfirmSupervisedAcceptance`, which rebuilds, tests and
   refuses a stable package without that switch. This produces
   `KidLock-v2-1.3.0-win-x64.zip` beside the RC packages; earlier packages are
   never replaced.
6. Add the stable package record to section 6, mark the milestone accepted in
   README.md and CHANGELOG.md, and keep the RC record for traceability.

## 11. Final acceptance closure (2026-11-28)

### 11.1 Evidence by category

| Category | Status | Evidence |
|---|---|---|
| User-confirmed overall physical acceptance | **Reported complete by the user** | User statement at the start of release preparation, 2026-11-28: final supervised physical acceptance completed. No item-level results, timestamps, hardware details or durations were given; none are added here. |
| Individually documented physical results (in-app, revision 2) | Unchanged since P1 | `acceptance.txt` (last written 2026-11-28 07:00Z): Left Windows key Passed, Right Windows key Hardware unavailable, Standalone Alt Passed; all other 21 items Pending, including all ten critical items |
| Section 9 rows | Not individually recorded | The rows still read Pending physical verification; the overall confirmation is not converted into per-row results |
| Log evidence with the P3 RC1 build | Log evidence only | `app.log`: one `1.3.0 (P3 RC1)` Child Mode session (combined mode, about 34 s) ended by the mouse emergency (reason 11) with `input_dropped=0 stale_dropped=0`, sound started and 63 cues played, normal input restored; `timings.csv` row reason 11, about 29 FPS average |
| Automated verification | Passed | Section 11.3 |
| Unmeasured | Not measured | Active full-screen CPU, memory and frame rate; tearing; clean-machine portability |
| Unsupported | By design | Pen, touch, game controllers, remote desktop, vendor-specific devices; Ctrl+Alt+Delete and the secure desktop are never blocked |
| Hardware unavailable | Recorded by the parent | Right Windows key (in-app record; no reason was recorded) |

### 11.2 Stable promotion status

Section 10 requires all ten critical rows to be recorded as Passed in Safety
Check > Test Results for safety revision 2 before
`publish.ps1 -ConfirmSupervisedAcceptance` is run. Those in-app records are
Pending, and they are deliberately never written by tools or scripts (ADR-12,
ADR-30), so the stable package `KidLock-v2-1.3.0-win-x64.zip` has **not** been
built. The released package remains the verified RC1 (section 6.3). The
unlimited-session gate stays closed (0 of 10); every session keeps its
independent safety deadline.

To finish the promotion, the parent records the ten critical checks they
performed in Safety Check > Test Results, then follows section 10 step 5.

### 11.3 Final automated verification (2026-11-28, release preparation)

| Check | Result |
|---|---|
| Debug build and tests | Build succeeded with `/W4 /WX`; 33/33 tests passed |
| Release build and tests | Build succeeded with `/W4 /WX`; 33/33 tests passed |
| Independent InputProbe | `scripts/build-probe.ps1` succeeded |
| Architecture isolation, version consistency, lifecycle | `architecture-safety-isolation`, `version-consistency`, `lifecycle-*` passed in both configurations |
| Settings migration | `settings-localization-instance` (schemas 0-3) passed |
| Source-only build | The 107 repository candidate files (`git ls-files --others --exclude-standard`) copied to a fresh `out/qa/source-only-*` folder without caches or binaries: `scripts/build.ps1` (fresh configure, Release, no warnings) succeeded, `scripts/test.ps1` 33/33 passed, `scripts/build-probe.ps1` succeeded |

Package inventory at release closure: `artifacts/` holds
`KidLock-v2-1.3.0-RC1-win-x64.zip` (SHA256 unchanged, section 6.3) and an
expanded copy of it. The P0, P0.1 probe, P1 RC1 and P2 RC1 ZIPs and folders
recorded in section 6 were moved to the Windows Recycle Bin at 20:40 local time
on 2026-11-28, outside the project scripts. At the user's request they were
restored the same day; the P0, P1 RC1 and P2 RC1 SHA256 values match section 6
and the probe ZIP size (160 781 bytes) is unchanged.

## 12. Maintenance: safety revision 3 (2026-12-14)

Changes explicitly authorized by the repository owner after 1.3.0 (ADR-32,
ADR-33). Product version stays 1.3.0; `safetyRevision` 2 → 3; protocol 4 → 5.

### 12.1 What changed for acceptance

- The mouse emergency gesture was removed. Ctrl+Shift+F12 held for 2 s is the
  only physical emergency unlock.
- The device rule now restores input when no keyboard remains (or the device
  count is unreadable), in every mode.
- The gate requires **9** critical items: Emergency unlock (keyboard), Automatic
  timeout, Normal input restoration, KidLock app closed unexpectedly, Input
  helper closed unexpectedly, KidLock app not responding, Input helper not
  responding, Session lock, Suspend / resume. "Mouse emergency gesture
  (retired)" stays in the list (index 23) and is never required.
- Every record made before revision 3 (including the three P1 records in
  `acceptance.txt`) is shown as "earlier version" and does not count. Nothing
  was written to `acceptance.txt` by this change.
- Ctrl+Shift+Up / Down change the KidLock volume during Child Mode; key presses
  and clicks play synthesized instrument notes.

### 12.2 Revision 3 checklist additions (prepared, not executed)

Run together with section 9 (row E2 now expects nothing to happen) on an RC2
package built from the revision 3 source (`scripts/publish.ps1`, which names it
`KidLock-v2-1.3.0-RC2-win-x64.zip`). Promotion then follows section 10 with RC2
in place of RC1.

| # | Check | Expected | Result |
|---|---|---|---|
| R1 **C** | Ctrl+Shift+F12 held 2 s during busy play with sound on | Input restored at about 2 s; sound stops | Pending physical verification |
| R2 | Both mouse buttons held 10 s during Child Mode | Nothing happens; session continues | Pending physical verification |
| R3 | Unplug every keyboard during a Bounded session (USB keyboard; skip on a laptop with a built-in keyboard) | Input restored with reason "device change" when Windows reports no other keyboard device (some PCs expose built-in or virtual keyboards; record what happens) | Pending physical verification |
| R4 | Sound off, Ctrl+Shift+Up in Child Mode | Pill shows the volume one step (10 %) above the saved value for about 1.5 s; a note plays; later presses and clicks play instrument notes | Pending physical verification |
| R5 | Ctrl+Shift+Down until 0 | Pill shows "Volume: Muted"; nothing plays | Pending physical verification |
| R6 | Hold Ctrl+Shift+Up | One step only (auto-repeat ignored) | Pending physical verification |
| R7 | End the session; open Settings > Sound | Volume and sound switch match the last session | Pending physical verification |
| R8 | Volume keys in the 15-second Safety Check | Ignored; no sound | Pending physical verification |
| R9 | Rapid typing and clicking with sound on | Varied notes, never the same note twice in a row; no clipping or crackle; wheel silent | Pending physical verification |
| R10 | Safety Check window and Test Results in EN, ZH, JA | Only the keyboard emergency is listed; gate shows "0 of 9"; texts mention only Ctrl+Shift+F12 | Pending physical verification |

### 12.3 Automated verification (2026-12-14)

| Check | Result |
|---|---|
| Debug build and tests | Build succeeded with `/W4 /WX`, zero warnings; 33/33 tests passed |
| Release build and tests | Build succeeded with `/W4 /WX`, zero warnings; 33/33 tests passed |
| InputProbe build | Succeeded |
| New unit checks | Protocol 5 and reason numbering; keyboard-only `Recovery`; `ClassifyDevices` recovers without a keyboard; revision 3 and the 9-item gate; revision 2 records stale; `DiagnosticSummary` revision, gate and emergency lines; `VolumeStep`; `AdjustVolume`; `RandomInstrument`; synthesis invariants (≤400 ms, deterministic, peak 0.5, quiet edges) for all 21 sounds |
| `architecture-safety-isolation` | Passed: InputHost, `src/common` and `src/app/ipc` include no scene, rendering or audio header; InputHost links no Direct2D or XAudio2 |

No hooks were armed, no sound was played and no physical test was run for this
change. Physical status for revision 3 is **pending** in full.
