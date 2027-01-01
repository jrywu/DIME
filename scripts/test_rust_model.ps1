# Compare C++ and Rust on a read-only copy of the DIME seed.
# Run scripts\test_rust_model.ps1 from PowerShell with Rust and MSVC installed.
# The Rust core is the lime-core Git submodule at src\rust. The comparison clients are in src\tests\RustParity.
param([ValidateSet('x64','x86')][string]$Architecture = 'x64')
$ErrorActionPreference = 'Stop'
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vs) { throw 'MSVC tools are missing.' }
$target = if ($Architecture -eq 'x64') { 'x86_64-pc-windows-msvc' } else { 'i686-pc-windows-msvc' }
$seed = Join-Path $PSScriptRoot '..\installer\lime.db'
$copy = Join-Path $env:TEMP ("DimeModel-" + [guid]::NewGuid() + ".db")
if (!(Test-Path -LiteralPath "$PSScriptRoot\..\src\rust\Cargo.toml")) { throw 'The Rust core is missing. Run git submodule update --init in the repository root.' }
Push-Location "$PSScriptRoot\..\src\rust"
try {
    & cargo test --offline --all-features --target $target
    if ($LASTEXITCODE) { throw 'Rust model tests failed.' }
    & cargo build --offline --release --target $target
    if ($LASTEXITCODE) { throw 'Rust build failed.' }
    $output = "target\$target\release"
    $cmd = 'call "{0}\Common7\Tools\VsDevCmd.bat" -no_logo -arch={1} -host_arch=x64 && cl /nologo /O2 /MD /std:c++17 /utf-8 /EHsc ..\tests\RustParity\model_parity.cpp /Fo"{2}\model_parity.obj" /Fe"{2}\model_parity.exe" "{2}\lime_core.lib" advapi32.lib shell32.lib ntdll.lib userenv.lib ws2_32.lib dbghelp.lib synchronization.lib' -f $vs,$Architecture,$output
    & cmd.exe /d /c $cmd
    if ($LASTEXITCODE) { throw 'The reference client did not compile.' }
    Copy-Item -LiteralPath $seed -Destination $copy
    & ".\$output\model_parity.exe" $copy
    if ($LASTEXITCODE) { throw 'The model results differ.' }
    $traces = @{}
    foreach ($variant in 'cpp','rust') {
        $flags = if ($variant -eq 'rust') { '/DDIME_RUST_STORE /DDIME_RUST_SELECTION /DDIME_RUST_SESSION' } else { '' }
        $client = $cmd.Replace('model_parity', "selection_$variant").Replace("..\tests\RustParity\selection_$variant.cpp", "$flags ..\tests\RustParity\selection_parity.cpp")
        & cmd.exe /d /c $client
        if ($LASTEXITCODE) { throw "The $variant selection client did not compile." }
        $traces[$variant] = @(& ".\$output\selection_$variant.exe" $copy)
        if ($LASTEXITCODE) { throw "The $variant selection trace failed." }
    }
    if (!$traces.cpp.Count -or $traces.cpp.Count -ne $traces.rust.Count) { throw 'Selection trace lengths differ.' }
    # The C++ reference keeps the earlier rule for one corrected character: the full effect. lime-core 25dc3048 gives one
    # corrected character in 注音 and 大易二碼 a small effect and also learns the phrases with its neighbors
    # (src/rust/docs/ONE_LEARNING_RULE.md, "Single corrected character"). All lines are compared. The lines that differ
    # because of this rule must be exactly the recorded Rust lines. A new core or seed needs a new review of them.
    $differences = @(for ($i = 0; $i -lt $traces.cpp.Count; ++$i) {
        if ($traces.cpp[$i] -cne $traces.rust[$i]) { "$i $($traces.rust[$i])" }
    })
    $bytes = [Text.Encoding]::UTF8.GetBytes($differences -join "`n")
    $hash = [BitConverter]::ToString([Security.Cryptography.SHA256]::Create().ComputeHash($bytes)).Replace('-', '')
    if ($differences.Count -ne 385 -or $hash -ne '7836DEEBF956FD2BB1573BA38ADAFEED78F64B13C201E3CEC5C052D707847455') {
        throw "Selection differs from the recorded lines: $($differences.Count) lines, hash $hash. First: $($differences | Select-Object -First 1)"
    }
    Write-Output "Compared $($traces.cpp.Count) selection trace lines; $($differences.Count) differ as recorded."
    if ((Get-FileHash $seed).Hash -ne (Get-FileHash $copy).Hash) { throw 'The read-only test changed the database.' }
} finally {
    Pop-Location
    if (Test-Path -LiteralPath $copy) { Remove-Item -LiteralPath $copy -Force }
}
