@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File "%~dp0launch-library.ps1" -App LibraryKiosk
if errorlevel 1 (
    echo Failed to launch LibraryKiosk.exe.
    pause
    exit /b 1
)
