param([string]$QtRoot = $env:QT_ROOT)
$ErrorActionPreference = 'Stop'

# Locate Qt Online Installer kits without assuming a drive or installation folder.
function Get-QtLocations {
    if ($QtRoot) { return $QtRoot }
    if ($env:QTDIR) { $env:QTDIR }
    $settings = Join-Path $env:APPDATA 'QtProject\qtcreator\qtversion.xml'
    if (Test-Path -LiteralPath $settings -ErrorAction SilentlyContinue) {
        Select-Xml -LiteralPath $settings -XPath '//value[@key="QMakePath"]' -ErrorAction SilentlyContinue |
            ForEach-Object { Split-Path (Split-Path $_.Node.InnerText) }
    }
    Get-Command qmake.exe -All -ErrorAction SilentlyContinue |
        ForEach-Object { Split-Path (Split-Path $_.Source) }
    $uninstall = 'Software\Microsoft\Windows\CurrentVersion\Uninstall\*'
    Get-ItemProperty -Path "HKCU:\$uninstall","HKLM:\$uninstall","HKLM:\Software\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall\*" -ErrorAction SilentlyContinue |
        Where-Object { $_.DisplayName -eq 'Qt' -and $_.InstallLocation } |
        Select-Object -ExpandProperty InstallLocation
}

function Get-QtKits {
    foreach ($location in (Get-QtLocations | Select-Object -Unique)) {
        if ((Split-Path $location -Leaf) -eq 'mingw_64') {
            Get-Item -LiteralPath $location -ErrorAction SilentlyContinue
        } else {
            Get-ChildItem -LiteralPath $location -Directory -Filter '6.*' -ErrorAction SilentlyContinue |
                ForEach-Object { Get-Item -LiteralPath "$($_.FullName)\mingw_64" -ErrorAction SilentlyContinue }
        }
    }
}

# Prefer a complete kit with the database driver, then the tested Qt release.
$kits = Get-QtKits | Sort-Object FullName -Unique | Where-Object {
    $_.Parent.Name -match '^6\.\d+\.\d+$' -and [version]$_.Parent.Name -ge [version]'6.8.0' -and
    (Test-Path -LiteralPath "$($_.FullName)\bin\Qt6Core.dll")
} | Sort-Object -Descending -Property {
    Test-Path -LiteralPath "$($_.FullName)\plugins\sqldrivers\qsqlmysql.dll"
}, { $_.Parent.Name -eq '6.12.0' }, { [version]$_.Parent.Name }

$kit = $null
foreach ($candidate in $kits) {
    $tools = Join-Path $candidate.Parent.Parent.FullName 'Tools'
    $cmake = "$tools\CMake_64\bin\cmake.exe"
    $ninja = "$tools\Ninja\ninja.exe"
    $compiler = Get-ChildItem -LiteralPath $tools -Directory -Filter 'mingw*_64' -ErrorAction SilentlyContinue |
        Where-Object { $_.Name -match '^mingw\d+_64$' -and (Test-Path -LiteralPath "$($_.FullName)\bin\g++.exe") } |
        Sort-Object { [int]($_.Name -replace '^mingw|_64$','') } -Descending | Select-Object -First 1
    if ($compiler -and (Test-Path -LiteralPath $cmake) -and (Test-Path -LiteralPath $ninja)) {
        $kit = $candidate.FullName
        $mingw = "$($compiler.FullName)\bin"
        break
    }
}
if (!$kit) { throw 'Qt 6 MinGW 64 with CMake and Ninja not found. Use Qt Creator or pass -QtRoot with the Qt installation folder.' }
Write-Host "Qt: $kit   Compiler: $mingw"
if (!(Test-Path -LiteralPath "$kit\plugins\sqldrivers\qsqlmysql.dll")) {
    Write-Warning "Install the QMYSQL plugin in $kit\plugins\sqldrivers before connecting to MySQL."
}
$oldPath = $env:Path
try {
    $env:Path = "$kit\bin;$mingw;$oldPath"
    $build = Join-Path $PSScriptRoot 'build\reader'
    & $cmake -S $PSScriptRoot -B $build -G Ninja "-DCMAKE_MAKE_PROGRAM=$ninja" "-DCMAKE_CXX_COMPILER=$mingw\g++.exe" "-DCMAKE_PREFIX_PATH=$kit" -DCMAKE_BUILD_TYPE=Release
    if ($LASTEXITCODE -ne 0) { throw 'Configuration failed.' }
    & $cmake --build $build --parallel 4
    if ($LASTEXITCODE -ne 0) { throw 'Compilation failed.' }
} finally {
    $env:Path = $oldPath
}
