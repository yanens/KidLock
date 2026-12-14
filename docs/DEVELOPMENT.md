# Development

## Environment

- Windows 11 x64.
- Visual Studio 2022 with **Desktop development with C++**: MSVC v143 x64/x86,
  Windows 11 SDK, C++ CMake tools. Verified with MSVC 14.43.34808, SDK
  10.0.22621.0 and the Visual Studio-bundled CMake 3.30.5.
- CMake ≥ 3.24. `scripts/toolchain.ps1` finds `cmake` on `PATH` or through
  `vswhere`; scripts never install software.

## Build and test

```powershell
powershell -File scripts/build.ps1 -Configuration Release
powershell -File scripts/test.ps1 -Configuration Release
```

Use `-Configuration Debug` for Debug. Presets (`CMakePresets.json`):
`windows-x64-debug` and `windows-x64-release`, Visual Studio 17 2022 generator,
binary directory `out/build/<preset>`, `BUILD_TESTING=ON`.

Outputs: `out/build/<preset>/bin/<Config>/` holds `KidLock.exe`,
`KidLock.InputHost.exe`, `KidLock.InputHostTest.exe` and `KidLock.Measure.exe`;
test executables are in `out/build/<preset>/<Config>/`; the probe built by the
main project is in `out/build/<preset>/tools/input-probe/<Config>/`.

> [!IMPORTANT]
> If the checkout is moved or renamed, CMake rejects the existing caches
> ("CMakeCache.txt directory ... is different"). Delete the generated
> `out/build/<preset>` directory and build again.

Manual equivalent without presets:

```powershell
cmake -S . -B out/build/manual -G "Visual Studio 17 2022" -A x64 -DBUILD_TESTING=ON
cmake --build out/build/manual --config Release
ctest --test-dir out/build/manual -C Release --output-on-failure
```

The 33 CTest entries never install hooks, register Raw Input or create
fullscreen overlays. Each test runs with `KIDLOCK_DATA_DIRECTORY` pointing to
`out/build/<preset>/test-data/<test>`, so the user's real settings, results,
PIN and logs are never touched (`test-data-isolation` checks this).

| Area | Tests |
|---|---|
| Probe | `probe-policy`, `probe-unarmed`, `probe-reject-duration` |
| InputHost | `input-host-core` (decisions, gestures, devices, recovery), `input-host-unarmed`, `input-host-ipc-unarmed`, `input-host-rejects-arguments` |
| Displays | `display-geometry-monitors` |
| App windows | `app-window-unarmed`, `app-ipc-unarmed`, `acceptance-window-unarmed`, `safety-check-unarmed`, `settings-window-unarmed` |
| Scenes | `scene-behavior-all-scenes`, `scene-interaction-profiles` (mapping, easing, throttling, age profiles, characters, bounds), `scene-graphics-unarmed`, `scene-benchmark-offscreen`, `frame-deadline-scheduling` |
| Audio | `audio-mock-policy` (synthesis, no clipping, voice/queue limits, rate limits, cancel, failure handling; mock backend, never plays sound) |
| Data | `manual-results-confirmation-storage`, `pin-hash-throttle-storage`, `settings-localization-instance`, `test-data-isolation` |
| Policy | `session-rest-unlimited-parent`, `power-session-device-classification` |
| Recovery | `recovery-host-killed`, `recovery-host-frozen`, `recovery-parent-stalled`, `recovery-parent-exit` (real processes and IPC, never armed) |
| Lifecycle | `lifecycle-endurance-offscreen` (400 rounds of render-target and scene lifetimes; handle, GDI, USER and private-byte growth limits; report `endurance-<pid>.csv`), `lifecycle-repeated-unarmed-starts` (10 × `--ipc-smoke-test` via `tests/integration/repeat_starts.cmake`) |
| Build | `version-consistency`, `architecture-safety-isolation` (source include scan and InputHost binary string check) |

## Running

`out/build/windows-x64-release/bin/Release/KidLock.exe`. Keep
`KidLock.InputHost.exe` from the same build beside it (protocol v5 rejects
mismatched peers). Close other KidLock, probe and test instances first.

Unarmed diagnostic modes of `KidLock.exe` (one argument each):

| Argument | Purpose |
|---|---|
| `--smoke-test` | Create and destroy the hidden parent window |
| `--ipc-smoke-test` | Launch InputHost, handshake, shut down; never Prepare/Arm |
| `--scene-smoke-test` | Hidden Direct2D draw of every scene, intensity and language, menu, PIN prompt, rest and secondary captions, target discard/recreate |
| `--acceptance-smoke-test` | Hidden checklist window |
| `--safety-check-smoke-test` | Hidden Safety Check window including the unarmed IPC handshake |
| `--settings-smoke-test` | Hidden settings window |
| `--ui-gallery` | PNG snapshots of the main window, settings pages, Safety Check and results windows, and scene frames (play, menu, PIN, rest, secondary) for 3 languages × 2 themes at 96 and 144 DPI, plus per-scene and per-age frames with pointer styles at ultrawide (2560×1080), portrait (1080×1920) and 192 DPI into `<data>/diagnostics/ui-gallery-<pid>` |
| `--render-benchmark` | Hidden 3 s paced render benchmark into `<data>/diagnostics` (FPS, render_avg_ms, render_max_ms) |
| `--offscreen-benchmark` | Software offscreen render of every scene × intensity × age profile (idle and play) plus Rest Mode at 1280×720 into `<data>/diagnostics/offscreen-benchmark-<pid>.csv` (avg/max ms, particles, objects, brushes created); no window, no audio |
| `--endurance-smoke-test` | Offscreen lifecycle endurance run (see Lifecycle tests) into `<data>/diagnostics/endurance-<pid>.csv` |
| `--measure-idle` / `--measure-idle-host` | Hidden idle baseline, self-exits after 15 s |
| `--measure-tray` | Single-instance tray baseline: window shown without activation for 1.5 s, then hidden to the tray; self-exits after 15 s |

`KidLock.InputHost.exe` with no arguments or `--smoke-test` prints a message and exits without hooks.

## InputProbe

```powershell
powershell -File scripts/build-probe.ps1 -Configuration Release
```

Builds `tools/input-probe` alone into `out/build/probe-release/Release/`.
Usage and the physical procedure are in `tools/input-probe/README.md`;
`tools/input-probe/Start-Probe.cmd` keeps a console open. The probe also builds as
part of the main project for the `probe-*` tests.

## InputHostTest

`KidLock.InputHostTest.exe --connect-only` checks identity and handshake without
hooks. `--keyboard-test` and `--mouse-test` arm a real 15 s isolated test after
typing `ARM KEYBOARD` / `ARM MOUSE`; there are no overlays. Read
`tools/input-host-test/README.md` first. Physical tests require explicit approval
and the user's own observations.

## Visual QA

```powershell
powershell -File scripts/visual-qa.ps1 -Configuration Release
```

Runs `--ui-gallery` with an isolated data directory under
`out/qa/visual-<timestamp>/data` and checks that images exist and none is
suspiciously small (under 1 KiB). Review the PNGs by eye; the script never
arms hooks.

## Diagnostics and measurement

- Logs: `%LOCALAPPDATA%\KidLock-v2\diagnostics\` (or the
  `KIDLOCK_DATA_DIRECTORY` override) (`app.log`, `input-host.log`,
  `timings.csv`, `input-probe\*.csv`), 64 KiB rotation with one previous file.
- `scripts/measure.ps1 -Mode Idle|IdleHost|Tray [-Seconds 16]` launches an
  unarmed baseline and samples it (`LastWorkingSetMiB` is the settled value); `-Mode Observe [-Seconds 30]` only samples
  already running app/host processes from the release `bin` folder. Results go to
  `out/measurements/<mode>-<guid>/` (`metrics.csv`, `SUMMARY.json`, `METHOD.txt`,
  `HARDWARE.txt`). Observe never starts or approves a session.

## Packaging

```powershell
powershell -File scripts/publish.ps1                 # Production (default)
powershell -File scripts/publish.ps1 -Package Probe
```

The script builds and tests Release, stages the files, writes `BUILD_INFO.txt`
(source digest, timestamps, safety status), zips, extracts into a fresh
`out/package/<guid>`, verifies exact contents and hashes, runs hidden smoke
tests (including `--safety-check-smoke-test`) with an isolated data directory,
then copies to `artifacts/` with a no-replace operation. The product package name
comes from `BUILD_VERSION.txt`:
`KidLock-v2-<version>-<KIDLOCK_CANDIDATE>-win-x64.zip` (currently
`KidLock-v2-1.3.0-RC1-win-x64.zip`); with an empty candidate the stable name
`KidLock-v2-<version>-win-x64.zip` is used, and the script refuses it unless
`-ConfirmSupervisedAcceptance` is given (docs/ACCEPTANCE.md section 10).
`BUILD_INFO.txt` also lists the known limitations. If that name exists, configure a new candidate
(`cmake --preset windows-x64-release -DKIDLOCK_CANDIDATE=RC2`); existing packages
are never replaced or deleted. Probe packages need an explicit `-ProbeVersion`.

## Source organization

| Path | Contents |
|---|---|
| `src/app` | Parent application (`main.cpp` plus header modules in `application`, `display`, `ipc`, `rendering`, `scenes`, `ui`), manifest, resource template |
| `src/input-host` | InputHost (`main.cpp`, `input/core.h`) |
| `src/common` | Protocol, pipe/handle/file platform helpers, bounded log |
| `tools` | `input-probe`, `input-host-test`, `measure`, `icon-gen` (development only) |
| `tests/unit` | Deterministic unit tests and smoke-test drivers |
| `assets/icons` | `kidlock.ico` (frames 16–256, 256 as PNG), generated by `KidLock.IconGen` (`cmake --build --preset windows-x64-release --target KidLock.IconGen`, then run it with a new output path; it refuses to overwrite) |
| `scripts` | Build, test, visual QA, probe build, measurement, packaging |
| `docs` | Canonical documentation |
| `out` | Build output, measurements, packaging work (ignored) |
| `artifacts` | Release packages (ignored, never overwritten) |

## Conventions

- C++20, Unicode Win32, MSVC, `/W4 /WX`, RAII, `noexcept` on native callbacks.
- Native callbacks never allocate, log, wait, render or throw.
- One canonical implementation per responsibility; no backup or suffixed copies.
- English for code, comments, docs, scripts and commit messages.
- Never arm real hooks in automated tests; never automate physical confirmations.
- No machine-specific paths, secrets or raw input records in Git.

## Source-only repository

Git holds only what is needed to build, test and maintain KidLock: `src`,
`tools`, `tests`, `scripts`, `assets`, `docs` (including the curated README
images in `docs/images/`), `CMakeLists.txt`, `CMakePresets.json`, `README.md`,
`CHANGELOG.md`, `AGENTS.md` and `.gitignore`. Everything the scripts generate
goes to `out/` (builds, QA galleries, measurements, packaging work) or
`artifacts/` (release ZIPs); both are ignored, together with compiled files,
archives, logs and copies of local application data (`settings.ini`, `pin.dat`,
`acceptance.txt`, `timings.csv`). README images are regenerated with
`scripts/visual-qa.ps1` and copied by hand; never commit the whole gallery.

## Documentation maintenance

Update the canonical files instead of adding reports: `README.md`,
`CHANGELOG.md`, `docs/PRODUCT.md`, `docs/ARCHITECTURE.md` (including the gap
analysis), `docs/INPUT.md`, `docs/SAFETY.md`, `docs/ACCEPTANCE.md`,
`docs/DECISIONS.md`, `docs/DEVELOPMENT.md`, `docs/USER_GUIDE.md`.
`docs/USER_GUIDE.md` and `docs/LICENSE_NOTICES.txt` are copied into the product ZIP.

## Release workflow

1. Build and test Release and Debug; build the probe; run visual QA.
2. Update `CHANGELOG.md` and the version, milestone and candidate in `CMakeLists.txt`.
3. Run `scripts/publish.ps1` for the candidate package and record its SHA256 and
   build identifier in `docs/ACCEPTANCE.md` section 6.
4. Perform the supervised checklist (`docs/ACCEPTANCE.md` section 9) with that
   package; record the results.
5. Promote to stable only as described in `docs/ACCEPTANCE.md` section 10.

After 1.3.0 the project is in maintenance: defect fixes, Windows compatibility
and acceptance follow-up only.
