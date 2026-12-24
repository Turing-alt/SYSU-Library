@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File "%~dp0launch_kiosk.ps1"
if errorlevel 1 (
    echo Failed to launch LibraryKiosk.exe.
    pause
    exit /b 1
)
