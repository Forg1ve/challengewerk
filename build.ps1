# Builds Challengewerk (native Win32) with MSYS2 / MinGW-w64 (UCRT64) and runs the core tests.
#   .\build.ps1              -> build\Challengewerk.exe + tests
#   .\build.ps1 -Installer   -> additionally dist\Challengewerk-Setup-<version>.exe (needs NSIS / makensis)
param([switch]$Installer)
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
foreach ($p in @('C:\msys64\ucrt64\bin')) { if (Test-Path $p) { $env:PATH = "$p;$env:PATH" } }

New-Item -ItemType Directory -Force build | Out-Null
$flags = @('-std=c++17', '-O2', '-DUNICODE', '-D_UNICODE', '-Wall', '-Wextra', '-Wno-unused-parameter', '-Wno-missing-field-initializers')
$libs  = @('-ld2d1', '-ldwrite', '-lwindowscodecs', '-lwinhttp', '-lole32', '-ldwmapi', '-luuid', '-lgdi32', '-luser32')

windres -O coff -i src/app.rc -o build/app.res
if ($LASTEXITCODE) { throw 'windres failed' }
g++ @flags -municode -mwindows -static -s -o build/Challengewerk.exe src/main.cpp src/core.cpp build/app.res @libs
if ($LASTEXITCODE) { throw 'compile failed' }
g++ @flags -static -o build/core_test.exe test/core_test.cpp src/core.cpp -lwinhttp -lole32
if ($LASTEXITCODE) { throw 'test compile failed' }
& .\build\core_test.exe
if ($LASTEXITCODE) { throw 'tests failed' }
Copy-Item test\sample.json build\sample.json -Force
"build\Challengewerk.exe: {0:N0} KB" -f ((Get-Item build\Challengewerk.exe).Length / 1KB)

if ($Installer) {
  $nsis = Get-ChildItem "$env:LOCALAPPDATA\electron-builder\Cache\nsis-3*\*\makensis.exe", 'C:\Program Files*\NSIS\makensis.exe' -ErrorAction SilentlyContinue | Select-Object -First 1
  if (-not $nsis) { throw 'makensis.exe not found (install NSIS)' }
  New-Item -ItemType Directory -Force dist | Out-Null
  & $nsis.FullName /V2 installer\challengewerk.nsi
  if ($LASTEXITCODE) { throw 'makensis failed' }
}
