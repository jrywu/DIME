# 在保留的虛擬機執行 Test-CustomTableSave.ps1 -Probe <測試程式> -Exe <獨立設定程式>。
# 每次使用獨立資料夾，比對失敗前後的檔案內容，最後刪除測試資料。
# 沒有 -Exe 時，只執行測試程式，不測試匯入命令。測試程式沒有視窗。
param([Parameter(Mandatory)][string]$Probe, [string]$Exe)
$ErrorActionPreference = 'Stop'
$Probe = (Resolve-Path $Probe).Path
if ($Exe) {
    $Exe = (Resolve-Path $Exe).Path
    if ((Get-Process DIMESettings -ErrorAction SilentlyContinue) -or $Exe.StartsWith($env:ProgramFiles)) { throw 'Close settings and use a separate build.' }
}
$root = Join-Path $env:TEMP ("TableSave-" + [guid]::NewGuid())
[void](New-Item -ItemType Directory $root)
Push-Location $root
try {
    $files = 'old.txt','old.cin','export.txt','fixture.marker'
    foreach ($file in $files) { Set-Content $file "original $file" -Encoding Unicode }
    function Get-State { ((Get-FileHash $files).Hash -join ',') }
    $before = Get-State
    foreach ($case in 'interrupt','precommit','short','full','commit','header','body','collision','readonly') {
        $kind = if ($case -in 'header','body','collision','readonly') { 'export' } else { 'pair' }
        if ($case -eq 'readonly') { (Get-Item export.txt).IsReadOnly = $true }
        & $Probe $case $kind
        $expected = switch ($case) { interrupt {73} precommit {74} default {2} }
        if ($LASTEXITCODE -ne $expected -or (Get-State) -ne $before) { throw "$case exit $LASTEXITCODE or changed data" }
        if ($case -eq 'readonly') { (Get-Item export.txt).IsReadOnly = $false }
        $temps = @(Get-ChildItem -Force -Filter '*.tmp')
        if ($case -eq 'collision') {
            if ($temps.Count -ne 1 -or (Get-Content $temps[0].FullName -Raw) -cne 'keep') { throw 'Collision' }
            Remove-Item -LiteralPath $temps[0].FullName
        } elseif ($temps.Count) { throw 'Temporary file remains' }
        "PASS $case exit $LASTEXITCODE, all originals intact"
    }
    $rows = "a 甲`r`n b 乙"
    $table = "%chardef begin`r`n`"a`"`t`"甲`"`r`n`"b`"`t`"乙`"`r`n%chardef end`r`n"
    function Assert-Text($file,$value) {
        $bytes = [IO.File]::ReadAllBytes((Resolve-Path $file).Path)
        if ([Text.Encoding]::Unicode.GetString($bytes) -cne ([string][char]0xfeff + $value)) { throw "Wrong bytes in $file" }
    }
    & $Probe success pair
    if ($LASTEXITCODE) { throw 'Pair' }
    Assert-Text old.txt $rows
    Assert-Text old.cin $table
    & $Probe success export
    if ($LASTEXITCODE) { throw 'Export' }
    Assert-Text export.txt $rows
    'PASS successful pair and export, exact UTF-16LE and order'
    function Assert-NoRest { if (Get-ChildItem -Force -Filter 'old.*.dime-*') { throw 'A temporary file of the pair remains' } }
    # 沒有交易的磁碟。中斷後，下一次啟動完成新的一組檔案，或保留舊的一組。
    & $Probe unsupported pair
    if ($LASTEXITCODE) { throw 'A volume without transactions' }
    Assert-Text old.txt $rows
    Assert-Text old.cin $table
    Assert-NoRest
    'PASS a volume without transactions'
    foreach ($step in @{ name='steps-new'; code=73; new=$false }, @{ name='steps-full'; code=2; new=$false }, @{ name='steps-record'; code=74; new=$false },
        @{ name='steps-first'; code=75; new=$true }, @{ name='steps-second'; code=75; new=$true }, @{ name='steps-last'; code=75; new=$true },
        @{ name='steps-refused'; code=2; new=$false }) {
        foreach ($file in 'old.txt','old.cin') { Set-Content $file "original $file" -Encoding Unicode }
        $old = (Get-FileHash old.txt,old.cin).Hash -join ','
        & $Probe $step.name pair
        if ($LASTEXITCODE -ne $step.code) { throw "$($step.name) exit $LASTEXITCODE" }
        if ($step.code -eq 2) { Assert-NoRest }
        & $Probe recover recover
        if ($LASTEXITCODE) { throw "$($step.name) recovery" }
        Assert-NoRest
        if ($step.new) { Assert-Text old.txt $rows; Assert-Text old.cin $table }
        elseif (((Get-FileHash old.txt,old.cin).Hash -join ',') -ne $old) { throw "$($step.name) changed data" }
        "PASS $($step.name), $(if ($step.new) { 'the new pair is complete' } else { 'the old pair is complete' })"
    }
    # 還沒有任何檔案時，中斷的儲存也能完成。
    Remove-Item old.txt,old.cin
    & $Probe steps-second pair
    & $Probe recover recover
    if ($LASTEXITCODE) { throw 'Recovery of a new pair' }
    Assert-Text old.txt $rows
    Assert-Text old.cin $table
    Assert-NoRest
    'PASS the first save of a user'
    if (!$Exe) { 'SKIP the import command, no -Exe'; return }
    $folder = "$root\AppData\Roaming\DIME"
    [void](New-Item -ItemType Directory $folder,"$root\AppData\Local","$root\Temp")
    function Invoke-Import($code) {
        $info = [Diagnostics.ProcessStartInfo]::new($Exe,'--mode dayi --import-custom old.txt')
        $info.WorkingDirectory = $root
        $info.UseShellExecute = $false
        $info.EnvironmentVariables['USERPROFILE'] = $root
        $info.EnvironmentVariables['APPDATA'] = "$root\AppData\Roaming"
        $info.EnvironmentVariables['LOCALAPPDATA'] = "$root\AppData\Local"
        $info.EnvironmentVariables['TEMP'] = $info.EnvironmentVariables['TMP'] = "$root\Temp"
        $p = [Diagnostics.Process]::Start($info)
        try {
            if (!$p.WaitForExit(10000)) { $p.Kill(); $p.WaitForExit(); throw 'Timeout' }
            if ($p.ExitCode -ne $code) { throw "CLI exit $($p.ExitCode)" }
        } finally { $p.Dispose() }
    }
    $check = [Diagnostics.ProcessStartInfo]::new("$PSHOME\powershell.exe",
        '-NoProfile -Command "if ([Environment]::GetFolderPath(26) -ne $env:APPDATA -or [Environment]::GetFolderPath(28) -ne $env:LOCALAPPDATA) { exit 1 }"')
    $check.UseShellExecute = $false
    $check.EnvironmentVariables['USERPROFILE'] = $root
    $check.EnvironmentVariables['APPDATA'] = "$root\AppData\Roaming"
    $check.EnvironmentVariables['LOCALAPPDATA'] = "$root\AppData\Local"
    $child = [Diagnostics.Process]::Start($check)
    try {
        $child.WaitForExit()
        if ($child.ExitCode) { throw 'Profile isolation failed' }
    } finally { $child.Dispose() }
    Invoke-Import 0
    Assert-Text "$folder\DAYI-Custom.txt" $rows
    Assert-Text "$folder\DAYI-Custom.cin" $table
    Set-Content old.txt 'c 丁' -Encoding Unicode
    (Get-Item "$folder\DAYI-Custom.cin").IsReadOnly = $true
    Invoke-Import 2
    Assert-Text "$folder\DAYI-Custom.txt" $rows
    Assert-Text "$folder\DAYI-Custom.cin" $table
    'PASS CLI import and read-only CIN rollback'
} finally {
    Pop-Location
    Remove-Item -LiteralPath $root -Recurse -Force
}
