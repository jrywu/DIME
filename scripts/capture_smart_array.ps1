# Capture Array 30 candidates in a disposable Windows VM with an interactive desktop.
# Run capture_smart_array.ps1 -Dll <x64 DIME.dll> -Horizontal 1 -AutoCompose 1.
# Close other input clients first. Do not run the Windows test suite during capture.
param(
    [Parameter(Mandatory)][string]$Dll,
    [ValidateSet(0,1)][int]$Horizontal = 1,
    [ValidateSet(0,1)][int]$AutoCompose = 1
)
$ErrorActionPreference = 'Stop'
if (Get-Process -Name 'testhost*','vstest.console' -ErrorAction SilentlyContinue) {
    throw 'Wait for the Windows test suite to finish.'
}
$dllPath = (Resolve-Path -LiteralPath $Dll).Path
$scratch = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
$config = Join-Path $env:APPDATA 'DIME\ArrayConfig.ini'
$hadConfig = Test-Path -LiteralPath $config
if ($hadConfig) { $previous = [IO.File]::ReadAllBytes($config) }
$settings = @"
[Config]
ActivatedKeyboardMode = 1
PreselectCandidate = 2
ArrayScope = 0
HorizontalCandidate = $Horizontal
AutoCompose = $AutoCompose
DoBeep = 0

"@
$out = Join-Path $PSScriptRoot "..\txt\array-h$Horizontal-a$AutoCompose-$(Get-Date -Format yyyyMMddHHmmss)"
$framework = "$env:windir\Microsoft.NET\Framework64\v4.0.30319"
$exe = Join-Path $scratch 'SmartArrayVisual.exe'
New-Item -ItemType Directory -Path $scratch | Out-Null
try {
    Copy-Item -LiteralPath $dllPath -Destination "$scratch\DIME.dll"
    & "$framework\csc.exe" /nologo /platform:x64 "/out:$exe" "/lib:$framework\WPF" /r:PresentationCore.dll,PresentationFramework.dll,WindowsBase.dll,System.Xaml.dll,System.Drawing.dll "/win32manifest:$PSScriptRoot\SmartArrayVisual.manifest" "$PSScriptRoot\SmartArrayVisual.cs"
    if ($LASTEXITCODE) { throw 'The WPF editor did not compile.' }
    New-Item -ItemType Directory -Path $out | Out-Null
    Push-Location $out
    try {
        $settings | Set-Content -LiteralPath settings.txt -Encoding UTF8
        Get-FileHash "$scratch\DIME.dll","$env:APPDATA\DIME\Array*.cin" | ForEach-Object {
            $_.Hash + ' ' + (Split-Path $_.Path -Leaf)
        } | Set-Content hashes.txt
        [IO.File]::WriteAllText($config, $settings, [Text.Encoding]::Unicode)
        & $exe
        if ($LASTEXITCODE) { throw 'Visual capture failed.' }
    } finally {
        if ($hadConfig) { [IO.File]::WriteAllBytes($config, $previous) }
        elseif (Test-Path -LiteralPath $config) {
            # DIME can expand the test settings when the editor closes.
            Remove-Item -LiteralPath $config
        }
        Pop-Location
    }
} finally {
    foreach ($file in @($exe, "$scratch\DIME.dll")) {
        if (Test-Path -LiteralPath $file) { Remove-Item -LiteralPath $file }
    }
    Remove-Item -LiteralPath $scratch
}
