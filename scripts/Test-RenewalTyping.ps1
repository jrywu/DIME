# Type with real keys while DIME replaces the model of an earlier profile.
#
# Purpose: check that no key is lost during the renewal, that a fallback of one key ends with the next key, and
# measure the time for each key before, during, and after the renewal. -Load also keeps the disk busy.
#
# Use, only in a disposable Windows VM with an interactive desktop, after an administrator registered the same DIME.dll:
#   scripts\Test-RenewalTyping.ps1 -Dll <x64 DIME.dll> -OldSeed <lime.db of an earlier DIME> -Seed installer\lime.db
#       -PhoneTable <Phone.cin> -OutDir <folder> [-Load] [-Pause 30]
# Do not use the keyboard or the mouse during the test. The script uses temporary folders for the profile.
param(
    [Parameter(Mandatory)][string]$Dll,
    [Parameter(Mandatory)][string]$OldSeed,
    [Parameter(Mandatory)][string]$Seed,
    [Parameter(Mandatory)][string]$PhoneTable,
    [Parameter(Mandatory)][string]$OutDir,
    [switch]$Load,
    [int]$Pause = 30
)
$ErrorActionPreference = 'Stop'
$root = Join-Path $env:TEMP "dime-typing-$PID"
$roaming = "$root\AppData\Roaming\DIME"; $local = "$root\AppData\Local\DIME"; $programs = "$root\programs\DIME"
New-Item -ItemType Directory -Force $roaming, $local, $programs, $OutDir | Out-Null
$OutDir = (Resolve-Path $OutDir).Path
$framework = "$env:windir\Microsoft.NET\Framework64\v4.0.30319"
$jobs = @()
try {
    Copy-Item -LiteralPath $Dll "$root\DIME.dll"
    $manifest = (Get-Content "$PSScriptRoot\SmartArrayVisual.manifest" -Raw).Replace('DIME.SmartArrayVisual', 'DIME.RenewalTyping')
    Set-Content "$root\app.manifest" $manifest -Encoding UTF8
    & "$framework\csc.exe" /nologo /platform:x64 "/out:$root\RenewalTyping.exe" "/lib:$framework\WPF" /r:PresentationCore.dll,PresentationFramework.dll,WindowsBase.dll,System.Xaml.dll "/win32manifest:$root\app.manifest" "$PSScriptRoot\RenewalTyping.cs"
    if ($LASTEXITCODE) { throw 'The editor did not compile.' }
    Copy-Item -LiteralPath $PhoneTable "$roaming\Phone.cin"
    Copy-Item "$(Split-Path (Resolve-Path $Seed).Path)\*.cin" $programs
    [IO.File]::WriteAllText("$roaming\PhoneConfig.ini", "[Config]`r`nPreselectCandidate = 2`r`nDoBeep = 0`r`n", [Text.Encoding]::Unicode)
    Copy-Item -LiteralPath $OldSeed "$local\lime.db"
    $env:USERPROFILE = $root; $env:APPDATA = "$root\AppData\Roaming"; $env:LOCALAPPDATA = "$root\AppData\Local"
    $env:ProgramW6432 = "$root\programs"; $env:ProgramFiles = "$root\programs"
    if ($Load) {
        # Each process writes and flushes a file again and again.
        $jobs = 1..3 | ForEach-Object {
            Start-Process powershell.exe -WindowStyle Hidden -PassThru -ArgumentList '-NoProfile', '-Command', "`$b=New-Object byte[] 4194304; for(;;){`$f=[IO.File]::Create('$root\load$_',4096,[IO.FileOptions]::WriteThrough); 1..16|%{`$f.Write(`$b,0,`$b.Length)}; `$f.Close()}"
        }
    }
    foreach ($phase in 'before', 'during', 'after') {
        # The installed database of the earlier DIME starts no renewal.
        Copy-Item -LiteralPath $(if ($phase -eq 'before') { $OldSeed } else { $Seed }) "$programs\lime.db" -Force
        # With a busy disk, the renewal can need more time than its phase. The last phase needs a complete database.
        if ($phase -eq 'after') { Copy-Item -LiteralPath $Seed "$local\lime.db" -Force; Remove-Item "$local\lime.db-journal" -ErrorAction SilentlyContinue }
        & "$root\RenewalTyping.exe" $(if ($phase -eq 'during') { 14 } else { 8 }) "$OutDir\$phase.txt" $Pause | Out-Host
        if ($LASTEXITCODE) { throw "The phase $phase failed." }
        Copy-Item "$local\lime.db" "$OutDir\$phase.db" -Force
    }
}
finally {
    $jobs | Stop-Process -Force -ErrorAction SilentlyContinue
    Start-Sleep -Milliseconds 500
    Remove-Item -LiteralPath $root -Recurse -Force -ErrorAction SilentlyContinue
}

# Compare the text after each key with the text before and after the renewal.
$table = @{}
foreach ($phase in 'before', 'during', 'after') {
    $table[$phase] = @(Get-Content "$OutDir\$phase.txt" -Encoding UTF8 | Select-Object -Skip 1 | ForEach-Object {
        $f = $_.Split("`t"); [pscustomobject]@{ At = [double]$f[0]; Time = [double]$f[1]; Place = "$($f[2])-$($f[3])"; Text = $f[4] } })
    $times = @($table[$phase].Time | Sort-Object)
    '{0,-7} keys {1,4}  median {2,6:F2} ms  p99 {3,6:F2} ms  longest {4,7:F2} ms  {5}' -f $phase, $times.Count,
        $times[[int]($times.Count / 2)], $times[[int][Math]::Floor($times.Count * 0.99)], $times[-1], (Get-Content "$OutDir\$phase.txt" -TotalCount 1)
}
$known = @{}
foreach ($row in $table.before + $table.after) { $known["$($row.Place)|$($row.Text)"] = 1 }
$other = @($table.during | Where-Object { !$known["$($_.Place)|$($_.Text)"] })
"Keys during the renewal with a text that is in neither reference: $($other.Count)"
$other | ForEach-Object { "  $($_.At) ms, $($_.Time) ms, key $($_.Place): $($_.Text)" }
$length = @{}
foreach ($row in $table.after) { $length[$row.Place] = $row.Text.Length }
$lost = @($table.during | Where-Object { $_.Text.Length -ne $length[$_.Place] })
"Keys during the renewal with another text length: $($lost.Count)"
exit $lost.Count
