# Build DIME and DIMETests, and run the full suite in an isolated temporary profile.
#
# The suite writes settings and tables below %APPDATA%\DIME. This script gives
# the test process its own USERPROFILE, APPDATA, LOCALAPPDATA, TEMP and TMP, so
# the files of the signed-in user do not change. The script deletes the
# temporary profile at the end.
#
# Use:
#   scripts\test_isolated_profile.ps1
#   scripts\test_isolated_profile.ps1 -Platforms x64 -Configurations Release
#   scripts\test_isolated_profile.ps1 -Core cpp
#
# The default is lime-core. -Core cpp builds the old C++ engine for a comparison.
# Results go to txt\TestResults\<Run>: one build log, console log, TRX report and
# test list for each configuration. The script checks each report with
# scripts\verify_rust_baseline.py.
param(
    [ValidateSet('rust','cpp')][string]$Core = 'rust',
    [ValidateSet('Win32','x64')][string[]]$Platforms = @('x64','Win32'),
    [ValidateSet('Release','Debug')][string[]]$Configurations = @('Release','Debug'),
    [string]$Run = '',
    [string]$Filter = ''
)
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
# DIME.dll needs the Spectre-mitigated libraries. Use a Visual Studio instance that has them.
$vs = & $vswhere -latest -products * -requires Microsoft.Component.MSBuild `
    Microsoft.VisualStudio.Component.VC.Runtimes.x86.x64.Spectre -property installationPath
if (!$vs) { throw 'Visual Studio with MSBuild and the Spectre-mitigated libraries is missing. See docs/HOW_TO_BUILD.md.' }
$msbuild = Join-Path $vs 'MSBuild\Current\Bin\amd64\MSBuild.exe'
if (!(Test-Path $msbuild)) { $msbuild = Join-Path $vs 'MSBuild\Current\Bin\MSBuild.exe' }
$vstest = Join-Path $vs 'Common7\IDE\Extensions\TestPlatform\vstest.console.exe'
if (!(Test-Path $msbuild) -or !(Test-Path $vstest)) { throw 'MSBuild or vstest.console.exe is missing.' }

if (!$Run) { $Run = '{0}-{1}-{2}' -f (git -C $repo rev-parse --short HEAD), $Core, (Get-Date -Format 'yyyyMMdd-HHmmss') }
$results = Join-Path $repo "txt\TestResults\$Run"
New-Item -ItemType Directory -Path $results -Force | Out-Null

$profileRoot = Join-Path ([IO.Path]::GetTempPath()) ('DimeTestProfile-' + [guid]::NewGuid())
$names = 'USERPROFILE','APPDATA','LOCALAPPDATA','TEMP','TMP'
$saved = @{}
foreach ($name in $names) { $saved[$name] = [Environment]::GetEnvironmentVariable($name) }
$isolated = @{
    USERPROFILE  = $profileRoot
    APPDATA      = Join-Path $profileRoot 'AppData\Roaming'
    LOCALAPPDATA = Join-Path $profileRoot 'AppData\Local'
    TEMP         = Join-Path $profileRoot 'Temp'
    TMP          = Join-Path $profileRoot 'Temp'
}
$failed = @()
try {
    foreach ($platform in $Platforms) {
        foreach ($configuration in $Configurations) {
            $label = "$platform-$configuration"
            # Build with the normal environment. The compiler and rustc use the real profile.
            # The settings dialog tests load resources from DIME.dll, so build DIME too.
            & $msbuild (Join-Path $repo 'src\DIME.sln') '/t:DIME;DIMETests' "/p:Platform=$platform" "/p:Configuration=$configuration" `
                "/p:DimeRustSession=$($Core -eq 'rust')" /m:3 /verbosity:minimal /nologo *> (Join-Path $results "build-$label.log")
            if ($LASTEXITCODE) { throw "Build failed. Inspect $results\build-$label.log" }

            $dll = Join-Path $repo "src\bin\$platform\$configuration\DIMETests.dll"
            $arch = if ($platform -eq 'Win32') { 'x86' } else { 'x64' }
            foreach ($value in $isolated.Values) { New-Item -ItemType Directory -Path $value -Force | Out-Null }
            # DIME copies Array.cin to %APPDATA%\DIME at first use. Three tests read that copy.
            $tables = Join-Path $isolated['APPDATA'] 'DIME'
            New-Item -ItemType Directory -Path $tables -Force | Out-Null
            Copy-Item -LiteralPath (Join-Path $repo 'installer\Array.cin') -Destination $tables -Force
            foreach ($name in $names) { [Environment]::SetEnvironmentVariable($name, $isolated[$name]) }
            try {
                if (!$Filter) {
                    & $vstest $dll "/Platform:$arch" /ListTests > (Join-Path $results "$label-list.log")
                    if ($LASTEXITCODE) { throw "Test discovery failed for $label" }
                }
                $testArgs = @($dll, "/Platform:$arch", "/ResultsDirectory:$results", "/Logger:trx;LogFileName=$label.trx")
                if ($Filter) { $testArgs += "/TestCaseFilter:$Filter" }
                $ErrorActionPreference = 'Continue'
                & $vstest @testArgs *> (Join-Path $results "$label.log")
                $exitCode = $LASTEXITCODE
                $ErrorActionPreference = 'Stop'
            } finally {
                $ErrorActionPreference = 'Stop'
                foreach ($name in $names) { [Environment]::SetEnvironmentVariable($name, $saved[$name]) }
            }
            [xml]$report = [IO.File]::ReadAllText((Join-Path $results "$label.trx"))
            $counts = $report.TestRun.ResultSummary.Counters
            Write-Output ("{0} {1}: total {2}, passed {3}, failed {4}, exit code {5}" -f $Core, $label, $counts.total, $counts.passed, $counts.failed, $exitCode)
            if ($exitCode -or [int]$counts.total -lt 1 -or [int]$counts.passed -ne [int]$counts.total) { $failed += $label }
            if (!$Filter) {
                & python (Join-Path $repo 'scripts\verify_rust_baseline.py') $results --run $label
                if ($LASTEXITCODE) { $failed += "$label (verify_rust_baseline)" }
            }
        }
    }
} finally {
    foreach ($name in $names) { [Environment]::SetEnvironmentVariable($name, $saved[$name]) }
    if (Test-Path -LiteralPath $profileRoot) { Remove-Item -LiteralPath $profileRoot -Recurse -Force -ErrorAction SilentlyContinue }
}
Write-Output "Results: $results"
if ($failed) { throw "Failed: $($failed -join ', ')" }
