$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$cmake = 'C:\msys64\ucrt64\bin\cmake.exe'
$env:Path = "C:\Qt\6.12.0\mingw_64\bin;C:\Qt\Tools\mingw1310_64\bin;C:\Qt\Tools\Ninja;$env:Path"
# Keep non-ASCII parent folders out of moc and qmlcachegen command lines.
$drive = 'R:'
if (Test-Path "$drive\") { throw 'Drive R: is in use. Choose another drive in build-reader.ps1.' }
subst.exe $drive $root
if ($LASTEXITCODE -ne 0) { throw 'Cannot map the project directory.' }
try {
    $src = "$drive/LibraryManagementSystem"
    & $cmake -S $src -B "$src/build/reader" -G Ninja -DCMAKE_MAKE_PROGRAM=C:/Qt/Tools/Ninja/ninja.exe -DCMAKE_CXX_COMPILER=C:/Qt/Tools/mingw1310_64/bin/g++.exe -DCMAKE_PREFIX_PATH=C:/Qt/6.12.0/mingw_64 "-DCMAKE_RUNTIME_OUTPUT_DIRECTORY=$src/build/desktop" -DBUILD_TESTING=OFF
    if ($LASTEXITCODE -ne 0) { throw 'Configuration failed.' }
    & $cmake --build "$src/build/reader" -j 4
    if ($LASTEXITCODE -ne 0) { throw 'Compilation failed.' }
} finally {
    subst.exe $drive /D
}