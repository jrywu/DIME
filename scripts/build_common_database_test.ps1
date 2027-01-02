# Build the two programs that scripts\test_common_database.py needs.
#
# Purpose: typing_client.exe types text as DIME does and measures each key. lime_core.dll has the functions of
# LIME for Android and iOS. The script test uses them to stand for a phone. Both programs are x64 Release.
#
# Use:
#   scripts\build_common_database_test.ps1 -Output <folder> [-Baseline <folder>]
#
# -Baseline is a folder with the src folder of an earlier DIME, with its Rust core in src\rust. The script then also
# makes typing_client_baseline.exe for a comparison of the times.
# The intermediate files go to the output folder. Use a folder in %TEMP%.
param([Parameter(Mandatory)][string]$Output, [string]$Baseline = '')
$ErrorActionPreference = 'Stop'
$source = (Resolve-Path (Join-Path $PSScriptRoot '..\src')).Path
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vs) { throw 'MSVC tools are missing.' }
$target = 'x86_64-pc-windows-msvc'
$Output = (New-Item -ItemType Directory -Force $Output).FullName

function Build-Client($Source, $Name, $Flags) {
    $library = Join-Path $Output "$Name.lib"
    & "$PSScriptRoot\Write-LimeBuildHeader.ps1" -Core "$Source\rust"
    & rustc --edition 2024 --crate-name lime_core --crate-type staticlib --target $target -C opt-level=3 -C target-feature=+crt-static "$Source\rust\src\lib.rs" -o $library
    if ($LASTEXITCODE) { throw "The Rust core of $Name did not compile." }
    $code = Join-Path $PSScriptRoot '..\src\tests\RustParity\typing_client.cpp'
    $command = 'call "{0}\Common7\Tools\VsDevCmd.bat" -no_logo -arch=x64 -host_arch=x64 && cl /nologo /O2 /MT /std:c++17 /utf-8 /EHsc /DDIME_RUST_STORE /DDIME_RUST_SELECTION /DDIME_RUST_SESSION {1} /I"{2}" "{3}" /Fo"{4}\{5}.obj" /Fe"{4}\{5}.exe" "{6}" advapi32.lib shell32.lib ntdll.lib userenv.lib ws2_32.lib dbghelp.lib synchronization.lib' -f `
        $vs, $Flags, $Source, $code, $Output, $Name, $library
    & cmd.exe /d /c $command
    if ($LASTEXITCODE) { throw "$Name did not compile." }
}

Build-Client $source 'typing_client' ''
if ($Baseline) { Build-Client (Join-Path (Resolve-Path $Baseline).Path 'src') 'typing_client_baseline' '/DDIME_BASELINE' }
$env:RUSTFLAGS = '-C target-feature=+crt-static'
& cargo build --offline --release --features backup --target $target --manifest-path "$source\rust\Cargo.toml" --target-dir (Join-Path $Output 'cargo')
if ($LASTEXITCODE) { throw 'lime_core.dll did not compile.' }
Copy-Item -LiteralPath (Join-Path $Output "cargo\$target\release\lime_core.dll") -Destination $Output
