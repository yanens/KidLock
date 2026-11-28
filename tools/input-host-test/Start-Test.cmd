@echo off
setlocal
set "controller=%~dp0KidLock.InputHostTest.exe"
if not exist "%controller%" set "controller=%~dp0..\..\out\build\windows-x64-release\bin\Release\KidLock.InputHostTest.exe"
if not exist "%controller%" (
    echo Controller not found. Run scripts/build.ps1 -Configuration Release first.
    pause
    exit /b 1
)
echo P0.2 supervised InputHost tests
echo 1. Connection check only - no hooks
echo 2. Keyboard-only test - requires explicit approval
echo 3. Mouse-only test - requires explicit approval
set /p "mode=Select 1, 2, or 3 (anything else exits): "
if "%mode%"=="1" "%controller%" --connect-only
if "%mode%"=="2" "%controller%" --keyboard-test
if "%mode%"=="3" "%controller%" --mouse-test
echo.
echo Test controller finished.
pause