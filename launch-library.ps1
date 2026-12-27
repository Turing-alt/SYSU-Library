param([Parameter(Mandatory)][ValidateSet('LibraryDesk','LibraryKiosk')][string]$App)
$ErrorActionPreference = 'Stop'
$project = if ($App -eq 'LibraryKiosk') { 'kiosk' } else { 'LibraryManagementSystem' }
$dir = Join-Path $PSScriptRoot "$project\build\desktop"
$exe = Join-Path $dir "$App.exe"
$paths = Join-Path $dir "$App.path"
if (!(Test-Path -LiteralPath $exe) -or !(Test-Path -LiteralPath $paths)) {
    throw "Open $project\CMakeLists.txt in Qt Creator and build $App first."
}
$runtime = (Get-Content -LiteralPath $paths -Raw -Encoding UTF8).Trim()
$qtBin = $runtime.Split(';')[0]
if (!(Test-Path -LiteralPath "$qtBin\Qt6Core.dll")) {
    throw "Qt not found in $qtBin. Rebuild with the installed Qt kit."
}
$env:Path = "$runtime;$env:Path"
Start-Process -FilePath $exe -WorkingDirectory $dir
