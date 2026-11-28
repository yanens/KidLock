@echo off
setlocal
set "probe=%~dp0KidLock.InputProbe.exe"
if not exist "%probe%" set "probe=%~dp0..\..\out\build\probe-release\Release\KidLock.InputProbe.exe"
if not exist "%probe%" (
    echo Probe executable not found. Run scripts/build-probe.ps1 first.
    pause
    exit /b 1
)
echo Starting unarmed. No input hook is installed until you type ARM.
"%probe%" --suppress --seconds 15
set "result=%errorlevel%"
echo.
echo Probe exited with code %result%.
pause
exit /b %result%