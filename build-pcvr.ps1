# Builds DeusExXR for PC headsets with Visual Studio 2022 and CMake. The result is in build-pcvr\bin\Release.
param([string]$CMake = 'cmake', [switch]$Package)
$ErrorActionPreference = 'Stop'
if (-not (Get-Command $CMake -ErrorAction SilentlyContinue)) {
    throw 'CMake was not found. Install it, or give its path: build-pcvr.ps1 -CMake "C:\...\cmake.exe"'
}
$out = Join-Path $PSScriptRoot 'build-pcvr'
& $CMake -S $PSScriptRoot -B $out -G 'Visual Studio 17 2022' -A x64 -DDEUSEXXR_PCVR=ON '-DDEUSEX_GAME_DATA:STRING=game-data' -DSKIP_UT=ON -DSKIP_QA=ON
if ($LASTEXITCODE) { throw 'CMake failed' }
& $CMake --build $out --config Release --target deusex --parallel
if ($LASTEXITCODE) { throw 'The build failed' }
$bin = Join-Path $out 'bin\Release'
if ($Package) {
    $zip = Join-Path $out 'DeusExXR-PCVR.zip'
    Compress-Archive -Path (Get-ChildItem $bin -Exclude *.pdb, *.exp, *.lib) -DestinationPath $zip -Force
    "Package: $zip"
}
"Ready: $bin\DeusExXR.exe"
