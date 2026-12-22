param(
    [string] $OutputDir = ""
)

$ErrorActionPreference = "Stop"
$deployScript = Join-Path $PSScriptRoot "deploy-wix-installer.ps1"

if ($OutputDir -eq "") {
    $OutputDir = Join-Path $PSScriptRoot "logging-output"
}
New-Item -ItemType Directory -Force $OutputDir | Out-Null
$OutputDir = (Resolve-Path $OutputDir).Path

Push-Location $PSScriptRoot
try {
    & $deployScript -OutputDir $OutputDir -NonInteractive -SkipChecksumUpdate -DiagnosticLogging
    if ($LASTEXITCODE -ne 0) {
        throw "WiX packaging failed with exit code $LASTEXITCODE."
    }
}
finally {
    Pop-Location
}

$standardExe = Join-Path $OutputDir "DIME-Universal.exe"
$loggingExe = Join-Path $OutputDir "DIME-Universal-logging.exe"
$loggingZip = Join-Path $OutputDir "DIME-Universal-logging.zip"
if (-not (Test-Path $standardExe)) {
    throw "Expected Burn bundle was not produced: $standardExe"
}

Move-Item -Path $standardExe -Destination $loggingExe -Force
Compress-Archive -Path $loggingExe -DestinationPath $loggingZip -Force

Write-Host "" 
Write-Host "Diagnostic logging installer built successfully:" -ForegroundColor Green
Write-Host "  $loggingExe"
Write-Host "  $loggingZip"
