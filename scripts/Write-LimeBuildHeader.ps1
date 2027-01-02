# Purpose: write include\lime_build.h of lime-core and print its version and commit. Do this before a rustc compile.
# Use: .\scripts\Write-LimeBuildHeader.ps1 [-Core <folder of lime-core>] [-Build <number, for a copy without .git>]
# A version of lime-core without scripts\build_number.rs needs no header. The script then does nothing.
param([string]$Core = "$PSScriptRoot\..\src\rust", [string]$Build)
$ErrorActionPreference = 'Stop'
$source = Join-Path $Core 'scripts\build_number.rs'
if (!(Test-Path -LiteralPath $source)) { return }
$folder = (New-Item -ItemType Directory (Join-Path ([IO.Path]::GetTempPath()) "lime_build_number_$([guid]::NewGuid().ToString('N'))")).FullName
$before = $env:LIME_CORE_BUILD
try {
    if ($Build) { $env:LIME_CORE_BUILD = $Build }
    & rustc --edition 2024 $source -o "$folder\lime_build_number.exe"
    if ($LASTEXITCODE) { throw 'build_number.rs did not compile.' }
    & "$folder\lime_build_number.exe" (Resolve-Path -LiteralPath $Core).Path
    if ($LASTEXITCODE) { throw 'lime_build.h was not written.' }
} finally {
    $env:LIME_CORE_BUILD = $before
    Remove-Item -LiteralPath $folder -Recurse -Force
}
