# KidLock InputProbe P0.1
Independent native C++20 Win32 console tool. It has no production dependencies.
No arguments or --smoke-test exits unarmed without installing a hook.

Run in a visible PowerShell console:
    .\KidLock.InputProbe.exe --suppress
Observation-only mode:
    .\KidLock.InputProbe.exe --observe

Both modes start unarmed and require typing ARM, then Enter. Confirm old KidLock
instances are closed and no old hook is armed. Close Start and release Windows keys.
Default duration is 15 seconds; --seconds accepts 1 through 30.
Escape or Ctrl+C cancels. Mouse and ordinary keyboard input remain available.
Only left/right Windows logo keys are suppressed in suppression mode.
No automatic rearm, settings changes, registry changes, or persistence.

After ARM, the interval begins immediately. Press/release left Windows once,
repeat several times, then hold/release it. Start must never open.
After timeout, verify Start opens normally with the Windows key.
Repeat with the physical right Windows key if available. Report unavailable hardware.
Any Start opening during suppression is a failure. Logs alone do not prove success.
Do not run old KidLock or another input experiment simultaneously.

Logs default to %LOCALAPPDATA%/KidLock-v2/diagnostics/input-probe/.
Use --log-dir PATH to select another writable diagnostic directory.
Only Windows logo key records are stored, at most 2048 per session; excess
events are counted, not retained. No ordinary typed text or mouse history is logged.
Check hook_removed=1 and suppress/return/called_next fields after a session.
Log columns use decimal native constants; 91 and 92 mean VK_LWIN and VK_RWIN.
Do not treat injected events as physical evidence.
Cancellation/deadline behavior still requires supervised physical verification.

Independent source build:
    cmake -S tools/input-probe -B out/build/probe -G "Visual Studio 17 2022" -A x64
    cmake --build out/build/probe --config Release
## Double-click startup
Double-click Start-Probe.cmd to open the 15-second suppression confirmation
and keep the console visible after exit. This remains unarmed until ARM is typed.
Double-clicking the executable itself supplies no arguments and exits immediately.