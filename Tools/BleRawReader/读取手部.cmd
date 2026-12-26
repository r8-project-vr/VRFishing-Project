@echo off
setlocal
if not exist "%~dp0Binaries\BleRawReader.exe" (
    powershell.exe -NoProfile -File "%~dp0Build.ps1"
    if errorlevel 1 goto done
)
"%~dp0Binaries\BleRawReader.exe" --hand
:done
pause
