# Build VoiceConnect P2P for Windows and produce an MSI (WiX v3) plus a portable ZIP.
# Requires: Visual Studio 2022 (C++ workload), CMake >= 3.20, WiX Toolset v3.14.
param(
    [string]$BuildDir = "build-windows",
    [string]$Config = "Release",
    [switch]$SkipTests
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)

cmake -S $root -B "$root/$BuildDir" -G "Visual Studio 17 2022" -A x64 `
      -DVOICECONNECT_BUILD_APP=ON -DCMAKE_BUILD_TYPE=$Config
if ($LASTEXITCODE -ne 0) { throw "configure failed" }

cmake --build "$root/$BuildDir" --config $Config
if ($LASTEXITCODE -ne 0) { throw "build failed" }

if (-not $SkipTests) {
    ctest --test-dir "$root/$BuildDir" -C $Config --output-on-failure
    if ($LASTEXITCODE -ne 0) { throw "tests failed" }
}

Push-Location "$root/$BuildDir"
cpack -C $Config -G ZIP
if (Get-Command candle.exe -ErrorAction SilentlyContinue) {
    cpack -C $Config -G WIX
} else {
    Write-Warning "WiX not found on PATH; ZIP produced. Install WiX v3.14 to emit the MSI."
}
Pop-Location

Get-ChildItem "$root/$BuildDir" -Include *.msi,*.zip -File | ForEach-Object {
    Write-Host "artifact: $($_.FullName)"
}
