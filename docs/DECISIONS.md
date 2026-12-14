# Decisions

Compact architecture decision records. "Status" reports the current
implementation, not the strength of the decision. Proposed, unimplemented
directions are listed separately at the end.

## ADR-01 Rebuild natively instead of extending the C#/WPF application
- **Context**: The previous KidLock generation (C#/WPF) had a reported Windows
  logo key leak, input-state misclassification and repository/documentation
  fragmentation. Its source is not part of this repository.
- **Decision**: Rebuild from an empty repository in C++20/Win32. Do not copy or
  modify the previous repository; do not import its settings.
- **Alternatives**: Patch the WPF application; port gradually behind interop.
- **Rationale**: Input interception and recovery must be small, deterministic and
  free of managed-runtime pauses; a clean start avoids inheriting unclear behavior.
- **Consequences**: All features are rebuilt and re-accepted; no migration of old state.
- **Status**: Implemented. `Settings::Parse` accepts only native schemas 0 and 1.

## ADR-02 Win32 + Direct2D/DirectWrite, no frameworks
- **Context**: A single calm scene and a small parent UI; low memory and startup goals.
- **Decision**: Native Win32 windows and common controls with owner drawing for the
  parent UI; Direct2D/DirectWrite for the scene; WIC only for diagnostic snapshots.
- **Alternatives**: WPF, WinUI, Qt, a game engine, Direct3D.
- **Rationale**: Ships no runtime, uses Windows-supplied DLLs, keeps resource
  ownership explicit.
- **Consequences**: More hand-written layout and drawing code; procedural graphics only.
- **Status**: Implemented. Hidden idle baseline ≈10.3 MiB working set for the P0 app.

## ADR-03 Validate the core assumption with an independent InputProbe first
- **Context**: Whether a `WH_KEYBOARD_LL` hook can keep the Windows logo key from
  reaching the shell decides whether the product is feasible.
- **Decision**: Build a standalone probe with no production dependencies, gate all
  production input work on physical left-Windows-key acceptance (AGENTS.md).
- **Alternatives**: Build the product and debug in place.
- **Rationale**: Separates Windows behavior from application integration.
- **Consequences**: A second hook tool is kept; it must stay independent.
- **Status**: Implemented; Gate B passed 2026-11-25 (left key only).

## ADR-04 Separate InputHost process
- **Context**: Hooks must keep running if the UI stalls, and the UI must be able to
  recover if the hook owner stalls.
- **Decision**: Hooks, Raw Input and the emergency chord live in
  `KidLock.InputHost.exe`, one process per activation, with its own watchdog thread.
- **Alternatives**: Hooks on a dedicated thread inside the app; a third guardian process.
- **Rationale**: Process isolation lets each side detect and outlive the other;
  process exit removes hooks automatically.
- **Consequences**: IPC, identity validation and two binaries that must be deployed together.
- **Status**: Implemented; failure-recovery branches pending physical verification.

## ADR-05 Local named-pipe IPC with fixed packets
- **Context**: A small command set plus input events between two same-user processes.
- **Decision**: One message-mode overlapped pipe per activation, current-user DACL,
  remote rejection, first instance, random 128-bit session, fixed 104-byte
  versioned packets, bounded queues, one coalesced pointer slot.
- **Alternatives**: Shared memory, window messages, COM, sockets.
- **Rationale**: Built-in access control, peer PID APIs, no serialization library.
- **Consequences**: Strict version lock between app and host (protocol v4 since P1 RC1,
  v5 since the mouse emergency removal, ADR-32).
- **Status**: Implemented.

## ADR-06 Raw Input only for movement
- **Context**: Suppressed low-level mouse events freeze the cursor position, so hook
  coordinates cannot drive a virtual pointer.
- **Decision**: Register mouse Raw Input (`RIDEV_INPUTSINK`) only while armed;
  use it only for movement; buttons and wheel come only from the low-level hook.
- **Alternatives**: Move the real cursor (`SetCursorPos`/`SendInput`); keyboard Raw Input.
- **Rationale**: No synthetic input, no duplicate events, no background collection when idle.
- **Consequences**: Depends on raw delivery during suppression (observed on the tested mouse).
- **Status**: Implemented; absolute devices pending.

## ADR-07 Fail-open recovery with independent paths
- **Context**: A locked desktop is worse than an early session end.
- **Decision**: Any failure clears suppression; emergency hold, deadline, parent
  and heartbeat checks run in the host watchdog independent of IPC and rendering;
  the display thread independently removes coverage when the UI stalls; nothing re-arms.
- **Alternatives**: Fail closed with a recovery UI; auto-restart after resume.
- **Rationale**: Each check needs only its own thread to be alive.
- **Consequences**: Benign system events (power status, device change) also end sessions.
- **Status**: Implemented; emergency and deadline branches physically verified.

## ADR-08 Supervised and Continuous session policies
- **Context**: Bounded 15 s tests were needed for acceptance; daily play needs longer sessions.
- **Decision**: `Arm.mode` selects Supervised (1–30 s host deadline; app uses 15 s)
  or Continuous (no host deadline). Play duration and Rest Mode run on the display
  thread and never affect recovery.
- **Alternatives**: A long host deadline for normal sessions.
- **Rationale**: Rest Mode keeps the desktop covered; a hidden hard deadline would
  expose the desktop to the child.
- **Consequences**: Normal sessions end only by parent action, emergency chord or failure.
- **Status**: Superseded in part by ADR-14: Continuous is now used only after the
  acceptance gate opens.

## ADR-09 Minimal dependencies and header-only modules
- **Decision**: Windows SDK only (WRL `ComPtr` included); header-only production modules
  compiled into each executable.
- **Rationale**: No package manager, no redistributables, static CRT.
- **Consequences**: Long headers; generic helpers currently live in feature folders.
- **Status**: Implemented.

## ADR-10 Portable package, no installer
- **Decision**: ZIP containing exactly the two product executables, guide, build
  information and notices; staged, extracted and verified before a no-replace copy.
- **Consequences**: No auto-start, no registry. The package name derives from
  version metadata (`KidLock-v2-<milestone>-<candidate>-win-x64.zip`); an existing
  name is never overwritten, so a new build needs a new candidate label.
- **Status**: Implemented; P0 and P1 RC packages produced.

## ADR-11 Repository hygiene and canonical documents
- **Decision**: Fixed top-level layout (`src`, `tools`, `tests`, `assets`, `docs`,
  `scripts`, `out`, `artifacts`); one implementation per responsibility; Git
  history instead of backup copies; update the canonical documents instead of
  adding reports; no raw input records or machine paths in Git.
- **Status**: Layout followed. Git history is not yet started (no commits).

## ADR-12 Manual acceptance records
- **Decision**: A fixed checklist (24 items since P1) where each saved result
  needs its own default-No confirmation; strict, atomic local storage; nothing is
  inferred. Each result records the safety revision it was made under.
- **Status**: Implemented; records are self-reports.

## ADR-13 Strict versioned INI settings
- **Decision**: Small `key value` file, strict parsing, range validation, atomic
  replacement, corrupt files fall back to defaults without being overwritten.
  Only preferences are stored, never session state.
- **Status**: Implemented; schema 2 since P1; schema 3 since P2 (schemas 0, 1 and 2 migrate).

## ADR-14 Bounded policy and conservative acceptance gate
- **Context**: Continuous sessions had no host deadline, while their recovery paths
  were not physically verified for the current build.
- **Decision**: Add the Bounded policy: the host deadline is the play duration
  plus a 5-minute rest allowance, and Restart is disabled. Unlimited sessions,
  Restart and the Continuous policy are unlocked only when all critical
  checklist items are recorded as Passed under the current `safetyRevision`
  (10 items at revision 2; 9 items at revision 3, ADR-32). Bumping the revision
  re-locks them.
- **Alternatives**: Leave Continuous enabled with warnings; a fixed short cap.
- **Rationale**: A timed fail-open bound in the independent host does not depend
  on the UI, renderer or keyboard; the gate cannot open by itself.
- **Consequences**: In the default state the desktop returns 5 minutes after Rest
  Mode begins. The gate trusts parent records and is not a certification.
- **Status**: Implemented (P1 RC1); physical verification pending.

## ADR-15 Mouse emergency gesture
- **Context**: Every parent exit required a working keyboard (finding C2).
- **Decision**: Physical left and right buttons held together for 5 seconds
  trigger recovery (`EmergencyMouse`) in InputHost, using the same watchdog path
  as the keyboard chord. Injected events are ignored; releasing either button
  cancels.
- **Alternatives**: A clickable on-screen exit (reachable by a child); corner
  gestures (unreliable across monitors).
- **Rationale**: A two-button 5-second hold is unlikely for a young child and
  independent of the scene.
- **Consequences**: Touchpads without separate buttons may not produce it.
- **Status**: Superseded by ADR-32 (removed in safety revision 3).

## ADR-16 Classified system events
- **Context**: Any power or device notification ended Child Mode (finding M1).
- **Decision**: Pure classifiers decide per event: session changes, suspend,
  resume, display changes, end-session and unknown events recover; AC/battery
  status and power-setting notifications continue; device arrival continues;
  device removal resets gesture state and recovers when no keyboard and no
  mouse remain.
- **Rationale**: Keep every security- or visibility-relevant transition fail-open
  while removing false stops from charger and USB events.
- **Status**: Implemented and unit-tested; physical verification pending.

## ADR-17 Optional parent PIN
- **Decision**: 4–8 digit PIN for Restart and End. PBKDF2-HMAC-SHA256 through CNG
  (120 000 iterations, 16-byte random salt), wrapped with DPAPI for the current
  user in `pin.dat`. Constant-time comparison; throttle of 3 free attempts then 5 s
  doubling to 60 s, no permanent lockout. Digits are wiped after use and never
  logged. Both emergency methods bypass the PIN. An unreadable PIN file disables
  PIN protection with a notice.
- **Alternatives**: Plain hash in settings (copyable); permanent lockout (could
  trap the parent).
- **Rationale**: Prevents casual ending by an older child without ever weakening
  the recovery paths.
- **Status**: Implemented and unit-tested.

## ADR-18 Scene abstraction and intensity
- **Decision**: A `Scene` base class (pure model, template-method hooks) with a
  `CreateScene` registry; three scenes (Balloon Garden, Animal Forest, Ocean
  World); shared `IntensityProfile` (Gentle default, Normal, Lively) bounding
  objects, speed and particles. Drawing stays in `scene_renderer.h` behind a
  `Painter` that supports HWND, DC and WIC surfaces.
- **Rationale**: One deterministic, testable model per scene; the same code
  renders overlays, the preview and the diagnostic gallery.
- **Status**: Implemented; replaced `GardenRenderer`.

## ADR-19 Display modes with full coverage
- **Decision**: Primary (default), Selected or All decides only where the
  interactive scene appears; every monitor is always covered. A missing selected
  monitor falls back to the primary and the confirmation says so. Topology or DPI
  changes during a session end it. Monitor identity uses the DisplayConfig target
  path, stored hex-encoded in settings.
- **Status**: Implemented; mixed-DPI coordinate mapping unit-tested; multi-monitor
  hardware verification pending.

## ADR-20 Kill-on-close job object for InputHost
- **Decision**: The app places the host in a job with
  `JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE`, in addition to the host's own parent
  watchdog. Failure to create the job is tolerated (the watchdog remains).
- **Rationale**: A second, kernel-enforced path that removes hooks if the app dies.
- **Status**: Implemented.

## ADR-21 Semantic interactions and age profiles (P2)
- **Decision**: Scenes receive only `Interaction` values (key press, pointer
  move, primary/secondary click, wheel) produced by `display/input_mapping.h`
  after the parent chord and InputHost's emergency handling. Age profiles (Baby
  default, Toddler, Explorer) are centralized `AgeTraits` (hit tolerance, object
  scale, speed, anywhere-clicks, character actions, shapes, prompts) and are
  independent of intensity. Profiles are parent-chosen and never adapt.
- **Rationale**: Scenes stay pure and testable; profiles change presentation, not
  safety; no behaviour tracking is needed or possible.
- **Status**: Implemented and unit-tested.

## ADR-22 Optional audio in KidLock.exe only
- **Decision**: Short effects are synthesized at run time and played through
  XAudio2 2.9, loaded from System32 with `LoadLibraryExW` on the first sound of an
  enabled session. Off by default; 20 % relative volume; 4 voices, 8 queued cues,
  per-sound rate limits, per-voice gain of volume/4 so the mix cannot clip. The
  engine lives on the overlay display thread and is cancelled on menu, rest and
  session end and destroyed when that thread exits. Failures are counted and
  never retried within a session. InputHost never loads audio.
- **Rationale**: No asset licensing, no static audio dependency, no audio thread
  while disabled, and nothing on the emergency path.
- **Status**: Implemented; policy tested with a mock backend; physical playback
  not verified by automated tests.

## ADR-23 Brush cache and paced presentation
- **Decision**: Gradient brushes are cached per render target (48 entries,
  round-robin) keyed by alpha-normalized stops; overall alpha uses brush opacity.
  HWND targets present with `D2D1_PRESENT_OPTIONS_IMMEDIATELY` because FramePacer
  already paces frames.
- **Rationale**: Zero steady-state brush creation; measured hidden benchmark
  render time fell from about 50 ms (vsync-blocked present) to about 3.4 ms per
  frame, keeping the display thread responsive.
- **Status**: Implemented. P3 review kept it (see ADR-28): DWM composes the
  borderless windows, but tearing-free output on the target displays is
  pending physical verification (ACCEPTANCE section 9, H4).

## ADR-24 Safety revision unchanged in P2
- **Decision**: Safety revision stays 2. P2 changed only presentation, input
  mapping after emergency handling, optional audio and settings presets.
- **Rationale**: Emergency recovery, deadlines, gate items and InputHost are
  unchanged; an architecture test enforces that safety-path sources do not
  include scenes, rendering or audio.
- **Status**: Decided.

## ADR-25 InputHost cosmetic delivery fix; safety revision stays 2 (P3)
- **Context**: The host sent one packet per pump tick and queued auto-repeat
  and key-up events. Held keys or fast typing built a backlog that the app then
  dropped as stale (250 ms) and that delayed pointer packets.
- **Decision**: Forward only new key presses (`ForwardKey`: down and not
  repeat); send up to 8 packets per tick (controls first, then the coalesced
  pointer once, then queued events), stopping at the first send failure, which
  still requests `IpcLost` recovery. Safety revision stays 2.
- **Rationale**: The change is confined to the cosmetic event channel after the
  suppression decision. The suppression result, physical key tracking, both
  emergency methods, watchdog, heartbeat and deadlines, the job object and the
  gate are unchanged, so no critical acceptance item is affected. The ordinary
  keyboard and pointer behaviour that a parent observes did change, so the final
  checklist adds rapid typing and held-key rows (section 9, C2/C3); those items
  had no current-revision results to invalidate.
- **Status**: Implemented; `input-host-core` covers the logic; physical
  confirmation pending.

## ADR-26 No artificial working-set trimming in the tray (P3)
- **Decision**: Hiding to the tray closes secondary windows and releases the
  preview's graphics resources, and no longer calls `SetProcessWorkingSetSize`.
- **Rationale**: Trimming only moved pages to the standby list, made the next
  restore slower and hid the real private-memory footprint. Measured tray state:
  9.2 MiB private, 25.1 MiB working set (shared system DLL pages), 6 threads,
  no timer.
- **Status**: Implemented; `scripts/measure.ps1 -Mode Tray`.

## ADR-27 System32-only DLL resolution (P3)
- **Decision**: Link both shipped executables with `/DEPENDENTLOADFLAG:0x800`;
  keep `LoadLibraryExW(..., LOAD_LIBRARY_SEARCH_SYSTEM32)` for XAudio2.
- **Rationale**: The portable package is typically extracted into Downloads,
  where a planted DLL next to the executable would otherwise be preferred for
  non-KnownDLL imports such as `d2d1.dll` or `dwrite.dll`.
- **Status**: Implemented; verified with `dumpbin /loadconfig`.

## ADR-28 Presentation policy confirmed (P3)
- **Decision**: Keep immediate presentation with FramePacer deadlines (ADR-23);
  no flip-model swap chain, no waitable objects, no exclusive fullscreen.
- **Rationale**: Offscreen render cost is 1.4–1.9 ms per frame; P2 log evidence
  shows about 30 FPS in Bounded sessions; a swap-chain rewrite would add risk
  late in the release for an unobserved problem.
- **Status**: Decided; tearing check pending physical verification.

## ADR-29 Release candidate naming and stable promotion (P3)
- **Decision**: Version 1.3.0; `KIDLOCK_CANDIDATE` (RC1) is part of the package
  name, the displayed version and BUILD_INFO. A stable package needs an empty
  candidate and `publish.ps1 -ConfirmSupervisedAcceptance`.
- **Rationale**: The stable name must never appear before supervised physical
  acceptance (ACCEPTANCE section 10).
- **Status**: Implemented.

## ADR-30 Overall acceptance does not replace in-app critical records (release closure)
- **Context**: The user reported the final supervised acceptance complete as an
  overall confirmation; the in-app records for the ten critical items were still
  Pending.
- **Decision**: Record the overall confirmation in ACCEPTANCE section 11, keep
  the RC1 package as the release, and build the stable package only after the
  parent records the ten critical checks in Safety Check > Test Results. Tools
  and scripts never write `acceptance.txt`.
- **Rationale**: The gate and the stable label must rest on the same per-item
  evidence; writing those records on someone's behalf would weaken the gate that
  protects unlimited sessions.
- **Status**: Decided; promotion pending the parent's in-app records.

## ADR-31 Source-only repository
- **Decision**: The repository holds sources, scripts, tests, documentation,
  the icon and curated README images (`docs/images/`). Build output, packages,
  measurements, QA galleries and local application data stay ignored (`out/`,
  `artifacts/`, compiled and archive types, local data file names).
- **Rationale**: Every package is reproducible from source with
  `scripts/publish.ps1`; packages are kept locally and can be attached to a
  release separately.
- **Status**: Implemented; verified by a clean build from a source-only copy.

## ADR-32 Remove the mouse emergency gesture (safety revision 3, protocol 5)
- **Context**: Maintenance after 1.3.0. The repository owner explicitly
  authorized this change. Holding both mouse buttons happened by accident during
  normal play, the gesture needed a mouse with two separate physical buttons,
  and it doubled the emergency surface that must be verified physically.
- **Decision**: Ctrl+Shift+F12 held for 2 s is the only physical emergency
  unlock. InputHost no longer tracks mouse buttons for recovery
  (`PhysicalButtons`, `timing::mouseEmergencyHoldMs`, `Reason::EmergencyMouse`
  and the `mouse_emergency_*` counters are removed). `Reason` value 11 is
  reserved and `DeviceChange` stays 12, so old logs still decode ("legacy mouse
  emergency"). The device rule recovers when the inventory is unreadable or no
  keyboard remains, in every mode. `protocolVersion` 4 → 5; `safetyRevision`
  2 → 3; the gate needs 9 critical items (8, 9, 10, 12, 13, 14, 15, 18, 19).
  Item 23 keeps its index as "Mouse emergency gesture (retired)" and is never
  required.
- **Alternatives**: Lengthen the hold time (still accidental and still
  hardware-dependent); keep it optional in settings (a setting must never weaken
  or vary the emergency path).
- **Rationale**: One emergency method that is hard to trigger by accident and
  independent of the pointing device is simpler to explain and to verify.
- **Consequences**: Every earlier in-app record (revision 2 and older) shows as
  "earlier version" and no longer counts; the parent repeats the 9 critical
  checks. A parent without a keyboard relies on the safety deadline (Supervised,
  Bounded) or the parent menu. An app and host from different builds never pair.
- **Status**: Implemented; unit-tested logic; physical verification pending.
  The candidate label moved to RC2 so these builds are never mistaken for RC1.

## ADR-33 Volume keys and synthesized instrument notes (KidLock.exe only)
- **Context**: Maintenance request authorized by the repository owner: change
  the volume without leaving Child Mode, and give key presses and clicks a
  musical response.
- **Decision**: Ctrl+Shift+Up / Down change KidLock's own gain in 10 % steps
  (0–100). A raise enables sound, clears mute and lifts 0 to 10 %; a lowering
  never enables sound. The keys are handled on the overlay display thread
  (`input_mapping::VolumeStep`) and never reach a scene; a "Volume: N%" pill shows
  for 1.5 s; the final value is saved to settings when a Child Mode session
  ends. The supervised Safety Check ignores them and stays silent; the preview
  window changes only its own volume. Each accepted key press or click plays one
  of 16 instrument notes (piano, guitar, drums, xylophone, music box) chosen by a
  deterministic LCG that never repeats the previous note; scene cues are no
  longer played and the wheel is silent. Notes are synthesized at run time
  (harmonics, Karplus-Strong plucks, pitch-swept drums), at most 400 ms,
  normalized to the 0.5 peak.
- **Alternatives**: Recorded instrument samples (asset files and licensing);
  system volume control (changes other applications).
- **Rationale**: Everything stays inside the existing bounded audio engine
  (4 voices, 8-entry queue, per-sound rate limits, worst case 0.5 peak). No
  assets, no new dependency, and nothing in InputHost, `src/common` or the IPC
  layer changes for audio (`architecture-safety-isolation`).
- **Status**: Implemented; unit-tested logic and synthesis invariants; audible
  playback not verified automatically.

## Proposed, not decided or implemented
- Moving generic helpers (`Handle`, `Queue`, `CoalesceMove`) into `src/common`.
- Keeping a session across display topology changes instead of ending it.
