@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File "%~dp0launch-library.ps1" -App LibraryDesk
if errorlevel 1 (
    echo Failed to launch LibraryDesk.exe.
    pause
    exit /b 1
)
