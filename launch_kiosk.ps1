$env:Path = "C:\Qt\6.12.0\mingw_64\bin;C:\Qt\Tools\mingw1310_64\bin;$env:Path"
$kiosk = Join-Path $PSScriptRoot 'LibraryManagementSystem\build\desktop\LibraryKiosk.exe'
if (-not (Test-Path -LiteralPath $kiosk)) {
    Write-Host "LibraryKiosk.exe was not found: $kiosk"
    exit 1
}
Start-Process -FilePath $kiosk -WorkingDirectory (Split-Path -Parent $kiosk)
