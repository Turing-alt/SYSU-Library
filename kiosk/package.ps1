# Run after a successful build with the Qt MinGW kit on PATH.
param([string]$BuildDir = "$PSScriptRoot/build/desktop")
$ErrorActionPreference = 'Stop'
$qt = Split-Path (Get-Command windeployqt.exe).Source
$dist = Join-Path $PSScriptRoot 'dist'
New-Item -ItemType Directory -Force -Path $dist | Out-Null
Copy-Item -LiteralPath (Join-Path $BuildDir 'LibraryKiosk.exe') -Destination $dist
$exe = Join-Path $dist 'LibraryKiosk.exe'
windeployqt.exe --release --no-translations --no-opengl-sw --no-system-dxc-compiler --no-system-d3d-compiler --no-plugins $exe
if ($LASTEXITCODE -ne 0) { throw "windeployqt failed" }
foreach ($file in 'libmysql.dll','libssl-1_1-x64.dll','libcrypto-1_1-x64.dll') {
    Copy-Item -LiteralPath (Join-Path $qt $file) -Destination $dist
}
foreach ($plugin in 'platforms/qwindows.dll','sqldrivers/qsqlmysql.dll') {
    $dest = Join-Path $dist $plugin
    New-Item -ItemType Directory -Force -Path (Split-Path $dest) | Out-Null
    Copy-Item -LiteralPath (Join-Path $qt "../plugins/$plugin") -Destination $dest
}
foreach ($file in 'sqldrivers/qsqlmysql.dll','platforms/qwindows.dll','libstdc++-6.dll','libgcc_s_seh-1.dll','libwinpthread-1.dll') {
    if (!(Test-Path -LiteralPath (Join-Path $dist $file))) { throw "Missing $file" }
}
