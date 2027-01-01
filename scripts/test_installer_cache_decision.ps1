# ==============================================================================
# Purpose: test the decision that finds DIME leftovers in the package cache (#269).
#          It compiles a console program in %TEMP%. It reads no registry and no cache.
# Use:     pwsh -File scripts/test_installer_cache_decision.ps1
# ==============================================================================
$ErrorActionPreference = "Stop"
$source = Join-Path $PSScriptRoot "..\installer\wix\DIMEInstallerCA\tests\PackageCacheDecisionTest.cpp"
$vsWhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vcvars = & $vsWhere -latest -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
    -find "VC\Auxiliary\Build\vcvars64.bat" | Select-Object -First 1
if (-not $vcvars) { throw "Visual C++ is not installed." }

$work = Join-Path $env:TEMP ("dime-cache-decision-" + [guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory $work | Out-Null
try {
    cmd /c "`"$vcvars`" >nul && cl /nologo /W4 /EHsc /utf-8 /Fo`"$work\\`" /Fe`"$work\test.exe`" `"$source`""
    if ($LASTEXITCODE -ne 0) { throw "The test does not compile." }
    & "$work\test.exe"
    $result = $LASTEXITCODE
} finally {
    Remove-Item -Recurse -Force $work
}
exit $result
