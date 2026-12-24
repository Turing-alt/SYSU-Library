@echo off
setlocal

set "APP=%~dp0LibraryManagementSystem\build\desktop\LibraryDesk.exe"
set "QT_BIN=C:\Qt\6.12.0\mingw_64\bin"
set "MINGW_BIN=C:\Qt\Tools\mingw1310_64\bin"

if not exist "%APP%" (
    echo LibraryDesk.exe was not found. See LibraryManagementSystem\README.md for build instructions.
    pause
    exit /b 1
)
if not exist "%QT_BIN%\Qt6Core.dll" (
    echo Qt runtime was not found at %QT_BIN%.
    pause
    exit /b 1
)

set "PATH=%QT_BIN%;%MINGW_BIN%;%PATH%"
start "" "%APP%"
if errorlevel 1 (
    echo Failed to launch LibraryDesk.exe.
    pause
    exit /b 1
)
