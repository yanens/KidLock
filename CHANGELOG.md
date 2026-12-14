# Changelog
## P0.0 / P0.1 — 2026-11-25
- Created independent C++20 Win32 x64 foundation, CMake presets, and CTest checks.
- Added standalone observation and Windows-logo-only suppression probe.
- Added bounded diagnostic sessions, deadline, and explicit arming confirmation.
- Production work is blocked on physical left Windows logo key acceptance.
## P0.2 — 2026-11-25
- Recorded user-confirmed physical left Windows key probe acceptance with log evidence.
- Added independent native InputHost, explicit activation state, keyboard/mouse hooks,
  emergency hold, bounded queues, authenticated local IPC, and fail-open recovery.
- Added main-loop-health test parent and unarmed IPC integration verification.
- Added supervised isolated input test entry points; physical acceptance is pending.
- Deferred real UI, overlays, Raw Input, scenes, and production packaging to later gates.
## P0.3 - 2026-11-25
- Added native parent controls, themed UI, original lock icon and static preview.
- Added independent-thread monitor coverage with UI-health expiry and focus checks.
- Integrated canonical parent IPC/process ownership and system-transition recovery.
- Added hidden-window and real UI-pump unarmed integration checks; Debug/Release pass.
- Fullscreen physical integration remains pending; full Child Mode stays disabled.
## P0.4 - 2026-11-25
- Recorded the user's basic P0.3 confirmation without expanding hardware coverage.
- Added original Balloon Garden Direct2D/DirectWrite rendering and unarmed preview.
- Added bounded balloon/particle lifecycle, input rate limiting and virtual pointer.
- Added active-only Raw Input movement and versioned coordinate semantics.
- Added a separately confirmed 15-second combined-input entry, not automatically run.
- Debug/Release builds and eleven unarmed checks passed; physical combined/raw
  acceptance and full P0 release remain pending.
## P0.5 validation candidate - 2026-11-25
- Recorded confirmed combined input/virtual pointer/15-second recovery evidence.
- Added manually confirmed acceptance records with strict parsing and atomic saves.
- Added native read-only resource sampling and aggregate post-recovery timing.
- Measured hidden unarmed idle baselines; retained active/failure tests as pending.
- Added non-overwriting product ZIP staging/extraction verification and user guide.
- Debug/Release builds and thirteen unarmed checks passed; full safety acceptance
  remains incomplete and this milestone is not an unsupervised-use release.
## P1 foundation in progress - 2026-11-25
- Added native parent UI, design tokens, appearance modes and original icon.
- Added localized main/settings/tray strings, strict atomic settings, per-user
  single-instance ownership and native notification-area lifecycle.
- Added pointer sensitivity and visual-effect preferences without changing
  input suppression or emergency policy.
- Replaced coarse render waits with anchored high-resolution frame deadlines.
- Centralized bounded file/log helpers and aggregate emergency diagnostics.
- Added hidden UI gallery, frame scheduling and settings regression checks;
  Release and Debug each pass 16 unarmed tests.
- Preserve 15-second supervised activation, pending combined emergency evidence.
  Normal sessions/PIN/rest/additional scenes/displays and final P1 release remain
  unimplemented; no prior artifact is replaced.

## P1.3 sessions and always-displayed mode - 2026-11-25
- Recorded confirmed early combined emergency unlock with reason=3 log evidence.
- Enabled 3/5/10/15-minute and unlimited normal sessions, keeping 5 minutes default.
- Added scoped display/system idle wakefulness and static Rest Mode on expiry.
- Added localized Ctrl+Shift+F11 parent overlay with continue/restart/end actions,
  keyboard navigation and virtual-pointer clicks, independent of effect switches.
- Preserved independent Ctrl+Shift+F12 recovery and separate 15-second Safety Check.
- Bumped protocol to v3 with strict explicit session policy validation.
- Added unarmed timer/policy tests and hidden multilingual parent/rest rendering.
- Optional PIN and remaining P1 scenes/displays/final acceptance are still pending.

## Documentation audit - 2026-11-28
- Rewrote README and all canonical documents against the current P1.3 source;
  removed stale P0.3 keyboard-only Safety Test descriptions.
- Added Mermaid architecture, state and sequence diagrams and an implementation
  gap analysis with technical debt to docs/ARCHITECTURE.md.
- Consolidated docs/ACCEPTANCE.md into one status matrix plus evidence log,
  preserving all recorded session evidence; added log-only normal-session observations.
- Converted docs/DECISIONS.md to compact ADRs.
- Release and Debug builds and 17/17 unarmed tests passed in a fresh build tree;
  the preset build tree is stale after the folder rename. No source code changed.

## 1.1.0 P1 RC1 (supervised acceptance release candidate) - 2026-11-28
- Engineering: version 1.1.0 with milestone/candidate metadata and a version
  consistency test; package names derive from it and never overwrite; tests use
  an isolated `KIDLOCK_DATA_DIRECTORY`; obsolete `GardenRenderer` and its test removed.
- Safety: Bounded session policy (play duration + 5-minute rest allowance) until
  the conservative acceptance gate (10 critical items, safety revision 2) is
  recorded as passed; unlimited sessions and Restart locked until then; mouse
  emergency gesture (left + right buttons for 5 seconds); InputHost in a
  kill-on-close job; classified power, session and device events; protocol v4.
- Automated recovery tests: host killed, host frozen, parent stalled, parent exit.
- Scenes: Balloon Garden, Animal Forest and Ocean World behind a `Scene`
  abstraction with Gentle / Normal / Lively intensity; 30 / 8 FPS / static pacing.
- Displays: Primary / Selected / All with full coverage, fallback notice and
  per-monitor DPI coordinate mapping; per-monitor-v2 InputHost.
- UI: redesigned main window with live scene preview, five-page settings, Safety
  Check window with unarmed IPC handshake, localized test results with stale
  revision markers, remembered window placement; complete en-US / zh-CN / ja-JP.
- Optional parent PIN: PBKDF2-HMAC-SHA256 (CNG) wrapped with DPAPI, constant-time
  comparison, bounded throttle; both emergency methods bypass it.
- Settings schema 2 with migration from schemas 0 and 1; acceptance schema 2.
- Offscreen visual QA script; hidden idle measurements recorded.
- Release and Debug builds pass 27/27 unarmed tests. Physical acceptance of this
  build (ACCEPTANCE.md section 7, Groups A–G) has not been performed; not ready
  for unsupervised use.
## 1.2.0 P2 RC1 (supervised acceptance release candidate) - 2026-11-28
- P1 closed: the user reported P1 physical acceptance complete (overall
  confirmation). Item-level in-app records were not changed and the acceptance
  gate was not bypassed; safety revision stays 2 because only presentation code
  changed.
- Visuals: one pastel, rounded art direction for all scenes; shared Direct2D
  primitives (gradients, radial shading, glows, soft shadows, cached unit
  geometries for stars, hearts, leaves, tails and paws) with a fixed-capacity
  gradient brush cache; layered backgrounds with subtle pointer parallax; layouts
  that keep proportions on ultrawide and portrait displays at any DPI.
- Scenes: Balloon Garden balloons ease in, drift and pop with a ring; a rabbit
  breathes, blinks, wiggles its ears and hops. Animal Forest rabbit, bear, duck
  and butterfly each run a bounded state machine (hop, wave, walk, fly). Ocean
  World fish with wagging tails look at and slow near the pointer and dart when
  touched; starfish spin; a jellyfish floats; seaweed sways. All object counts
  remain explicitly bounded.
- Interaction: semantic interactions (key press, pointer move, primary and
  secondary click, wheel; object vs ambient outcomes); ellipse hit testing with
  age-profile tolerance; time-based easing with capped catch-up (2 s, 0.1 s
  steps); pointer coalescing, stale-event dropping (250 ms), auto-repeat ignored,
  rate-limited spawns; parent menu clicks are never dropped.
- Virtual pointer styles (soft circle, star, paw), three sizes and click ring.
- Optional audio: five synthesized original effects through XAudio2 2.9 loaded
  on demand in KidLock.exe only; off by default, 20 % relative volume when
  enabled, mute, test sound; at most 4 voices and 8 queued cues, per-sound rate
  limits, mixing that cannot clip; cancelled on menu, rest and session end;
  graceful device and initialization failure without retry.
- Age profiles: Baby (default), Toddler, Explorer; separate from intensity;
  Explorer's unscored "find it" highlight can be turned off; parent reminder.
- Parent UI: age profile selector on the main window (display selector only with
  multiple monitors), six settings pages with a new Sound page, redesigned parent
  menu card and calm Rest Mode, subtle bottom session hint for unsupervised play.
- Settings schema 3 (age profile, prompts, sound, volume, mute, pointer style and
  size) with migration from schemas 0-2 and a diagnostic migration note.
- Performance: steady-state rendering creates no new brushes; presentation no
  longer waits for vertical blank (frames are paced by FramePacer). Offscreen
  benchmark of every scene x intensity x age profile plus Rest Mode.
- Diagnostics: per-session counts of dropped and stale input, dropped sound cues,
  render target recreation and audio state; never keys, PINs or behaviour.
- Tests: 31 CTest entries (adds scene interaction and profiles, audio policy with
  a mock backend, architecture safety isolation, offscreen benchmark). Release
  and Debug pass 31/31 unarmed. The P2 physical regression checklist (Groups
  A-F) is prepared and has not been performed.

## Maintenance — safety revision 3 — 2026-12-14
Maintenance changes explicitly authorized by the repository owner. Product
version stays 1.3.0; the release candidate label is now RC2 (`KIDLOCK_CANDIDATE`),
so builds from this source show "1.3.0 (P3 RC2)" and are never confused with the
RC1 package; safety revision 2 → 3; protocol 4 → 5 (ADR-32, ADR-33). No RC2
package has been built yet.
- Removed the mouse emergency gesture (left + right buttons held 5 s). Hold
  Ctrl+Shift+F12 for 2 s is the only physical emergency unlock. InputHost no
  longer tracks mouse buttons for recovery; reason 11 is reserved and shown as
  "legacy mouse emergency" in old logs.
- Device rule: input is restored when the device inventory is unreadable or no
  keyboard remains, in every mode.
- Acceptance gate: 9 critical items (the retired mouse gesture item stays
  listed but is never required). Records from revision 2 and earlier show as
  "earlier version" and must be repeated.
- Ctrl+Shift+Up / Down change KidLock's volume in 10 % steps (0–100) during Child
  Mode, with a short on-screen "Volume" pill; a raise turns sound on and unmutes.
  The new value is saved when the session ends. The Safety Check ignores the
  keys; the preview window changes only its own volume.
- Key presses and clicks play one random note from 16 synthesized instruments
  (piano, guitar, drums, xylophone, music box), never the same note twice in a
  row. Scene cues are no longer played; the wheel is silent. No audio files.
- Updated English, Chinese and Japanese texts for the keyboard-only emergency
  and the volume keys.
- Tests: Debug and Release 33/33 unarmed; new checks for protocol 5, the device
  rule, revision 3 and the 9-item gate, stale revision-2 records, volume steps,
  the instrument picker and synthesis invariants for all 21 sounds. Physical
  verification of revision 3 is pending.

## 1.3.0 release closure — 2026-11-28
- P3 closed. The user reported final supervised acceptance complete (overall
  confirmation, recorded in docs/ACCEPTANCE.md section 11). The ten critical
  in-app records are still Pending, so the stable package has not been built
  yet; `KidLock-v2-1.3.0-RC1-win-x64.zip` remains the verified release package.
- Release preparation: Debug and Release 33/33 tests, InputProbe build, and a
  clean build and test run from a source-only copy of the repository.
- Repository: grouped `.gitignore` for a source-only repository; curated README
  screenshots in `docs/images/`; public-facing README; maintenance-oriented
  AGENTS.md. No source behaviour changed.

## 1.3.0 P3 RC1 — final product release candidate — 2026-11-28
Release candidate for supervised acceptance. Safety revision stays 2 (see
ADR-25); no recovery, deadline, gate or emergency behaviour changed. Supervised
physical acceptance (final checklist Groups A–I) has not been performed, so the
package keeps the `-RC1` name.
- InputHost delivery fix (cosmetic channel only): auto-repeat and key-up events
  are no longer queued for the scene, and the pipe pump sends up to 8 packets per
  tick (controls first, then the coalesced pointer, then events) instead of one.
  Before this, held keys and fast typing could build a backlog that the app
  dropped as stale and that delayed pointer updates. Suppression decisions,
  emergency tracking, watchdog and deadlines are unchanged.
- Scenes: wheel-driven breeze shared by all scenes (balloons drift and stay on
  screen, trees, grass and flowers lean, petals and bubbles drift with it).
  Animal Forest gains a distant tree row and an irregular near row; a key press
  wakes the animal nearest the pointer; a secondary click sends the butterfly to
  the pointer. Ocean World: attentive fish drift toward the pointer, a secondary
  click releases a bounded bubble ring, starfish sit above the caption band at
  every aspect ratio, rocks are shaded and seaweed sways with the current. Baby
  balloons have uniform sizes.
- Parent workflow: the main window shows a compact session summary (intensity,
  sound, display mode with several displays); wider Rest Mode card with a
  two-line message; Test Results window rebuilt as a list of every check with
  Required / Result / Recorded columns, a summary naming the critical checks
  still needed, and results from an earlier safety revision labelled as such.
- Diagnostics: Settings → Advanced → Copy basic diagnostics copies version,
  build identifier, safety revision, protocol, Windows build, gate count, last
  session end, configuration and working set; never input, PIN or play data.
- Plain wording: the Safety Check says "Input helper" and "Helper connection"
  instead of host / IPC / protocol terms; acceptance items for process failures
  use plain names in all three languages.
- Icon: refined original shield-and-padlock icon (gradient shield, rounded
  padlock, keyhole from 32 px), frames 16–256, the 256 frame stored as PNG
  (icon 381 KB → 119 KB).
- Tray: hiding to the tray releases preview graphics and no longer trims the
  working set artificially; new `--measure-tray` baseline.
- Hardening: KidLock.exe and KidLock.InputHost.exe resolve DLL imports from
  System32 only (`/DEPENDENTLOADFLAG:0x800`).
- Release metadata: version 1.3.0, candidate naming from CMake, stable package
  only with `publish.ps1 -ConfirmSupervisedAcceptance`; BUILD_INFO lists known
  limitations.
- Removed four unused UI strings.
- Tests: 33 CTest entries (adds lifecycle endurance: 400 rounds of scene and
  render-target lifetimes with handle/GDI/USER/private-bytes limits; 10 repeated
  unarmed app + InputHost starts; 500 mock audio engine lifecycles with device
  loss). Release and Debug pass 33/33 unarmed.
