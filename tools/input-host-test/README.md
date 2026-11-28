# P0.2 supervised InputHost tests
This is a development-only console parent. It is not Child Mode or a fullscreen UI.
Build with scripts/build.ps1 -Configuration Release.
Double-click Start-Test.cmd to keep a visible console.
In a terminal beside the binaries:
    .\KidLock.InputHostTest.exe --connect-only
This checks parent/child identity, handshake, and graceful exit without any hooks.
No arguments on InputHost or InputHostTest also installs no hooks.

## Explicitly approved keyboard test
Close old KidLock and all probes/tests; close Start. Obtain physical-test approval.
Select Keyboard, or run:
    .\KidLock.InputHostTest.exe --keyboard-test
Type ARM KEYBOARD and press Enter, then immediately release all keys/buttons.
Any detected held input aborts activation. There is no automatic retry.
After approximately half a second, ordinary keyboard input is suppressed for 15 s.
Mouse stays available. This is a global hook experiment without protective overlays.
Do not click or interact with unrelated applications during the test.
1. Verify first/repeated left Windows presses and hold/release never open Start.
2. Check ordinary keys, Alt, Menu, and supported Windows combinations.
3. First session: wait for automatic 15-second recovery, then confirm normal input.
4. Separate explicitly confirmed session: hold Ctrl+Shift+F12 for 2 seconds and
   confirm early recovery and normal keyboard operation after releasing the chord.
5. Report Start behavior, normal restoration, recovery reason, and any failures.
   Reason 2 is Deadline, 3 Emergency, 9 HeldInput; other failures need investigation.
Do not mark right Windows as passed unless physically tested on available hardware.
The controller event count is not proof of input suppression.

## Mouse test, only after keyboard recovery passes
Obtain separate approval. Select Mouse, or run:
    .\KidLock.InputHostTest.exe --mouse-test
Type ARM MOUSE and release keys/buttons. Check movement, all available buttons,
vertical/horizontal wheel. Keyboard remains normal, including Windows keys.
Use Ctrl+Shift+F12 hold or wait 15 s; confirm normal pointer/button restoration.
P0.4 now registers Raw Input only during mouse/combined arming. Its pointer
behavior and hook interaction still need new physical verification; no synthetic motion is used.
This console tool exposes no combined mode. The app's Safety Check is the
separate default-No, explicitly approved 15-second combined test; Start Child
Mode runs a normal (timed or unlimited) session.

No process kill, frozen-process, session, suspend, or display-change test runs
automatically. Those need a separately approved supervised experiment.
InputHost's production state log contains no ordinary raw input.
The controller's counters and numeric recovery result do not mark manual acceptance.