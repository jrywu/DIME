# Type with real keys while DIME replaces the model of an earlier profile.
#
# Purpose: check that no key is lost during the renewal, that each sent text is correct, and measure the time for each
# key before, during, and after the renewal. -Load also keeps the disk busy.
# The phase during starts again with the earlier profile until it has the number of sentences in -Sentences. A sentence
# counts only if it starts during the renewal. The last phase locks the database for the last key before each Enter.
# -TwoKey types in the 二碼模式 of Dayi. It gets the keys from the Dayi table of Windows, and it also checks that DIME
# learns no wrong text.
# The exit code is the number of errors. A sent text that is in neither reference is an error.
#
# Use, only in a disposable Windows VM with an interactive desktop, after an administrator registered the same DIME.dll:
#   scripts\Test-RenewalTyping.ps1 -Dll <x64 DIME.dll> -OldSeed <lime.db of an earlier DIME> -Seed installer\lime.db
#       -PhoneTable <Phone.cin> -OutDir <folder> [-Load] [-TwoKey] [-Sentences 200] [-Pause 30]
# Do not use the keyboard or the mouse during the test. The script uses temporary folders for the profile.
param(
    [Parameter(Mandatory)][string]$Dll,
    [Parameter(Mandatory)][string]$OldSeed,
    [Parameter(Mandatory)][string]$Seed,
    [Parameter(Mandatory)][string]$PhoneTable,
    [Parameter(Mandatory)][string]$OutDir,
    [switch]$Load,
    [switch]$TwoKey,
    [int]$Sentences = 200,
    [int]$Pause = 30
)
$ErrorActionPreference = 'Stop'
$root = Join-Path $env:TEMP "dime-typing-$PID"
$roaming = "$root\AppData\Roaming\DIME"; $personal = "$roaming\Private"; $programs = "$root\programs\DIME"
New-Item -ItemType Directory -Force $roaming, $personal, $programs, $OutDir | Out-Null
$OutDir = (Resolve-Path $OutDir).Path
$framework = "$env:windir\Microsoft.NET\Framework64\v4.0.30319"
$jobs = @()
$windows = "$env:ProgramFiles\Windows NT\TableTextService\TableTextServiceDaYi.txt"
$keys = @()
try {
    Copy-Item -LiteralPath $Dll "$root\DIME.dll"
    $manifest = (Get-Content "$PSScriptRoot\SmartArrayVisual.manifest" -Raw).Replace('DIME.SmartArrayVisual', 'DIME.RenewalTyping')
    Set-Content "$root\app.manifest" $manifest -Encoding UTF8
    & "$framework\csc.exe" /nologo /platform:x64 "/out:$root\RenewalTyping.exe" "/lib:$framework\WPF" /r:PresentationCore.dll,PresentationFramework.dll,WindowsBase.dll,System.Xaml.dll "/win32manifest:$root\app.manifest" "$PSScriptRoot\RenewalTyping.cs"
    if ($LASTEXITCODE) { throw 'The editor did not compile.' }
    Copy-Item -LiteralPath $PhoneTable "$roaming\Phone.cin"
    Copy-Item "$(Split-Path (Resolve-Path $Seed).Path)\*.cin" $programs
    [IO.File]::WriteAllText("$roaming\PhoneConfig.ini", "[Config]`r`nPreselectCandidate = 2`r`nDoBeep = 0`r`n", [Text.Encoding]::Unicode)
    Copy-Item -LiteralPath $OldSeed "$personal\lime.db"
    if ($TwoKey) {
        New-Item -ItemType Directory -Force "$root\programs\Windows NT\TableTextService" | Out-Null
        Copy-Item -LiteralPath $windows "$root\programs\Windows NT\TableTextService"
        Copy-Item -LiteralPath $windows $roaming
        [IO.File]::WriteAllText("$roaming\DayiConfig.ini", "[Config]`r`nPreselectCandidate = 2`r`nDoBeep = 0`r`nDayiTwoCode = 1`r`n", [Text.Encoding]::Unicode)
        # The two keys of a character are the first and the last key of its code. The code of one key gets a space.
        $codes = @{}
        foreach ($line in Get-Content -LiteralPath $windows -Encoding Unicode) {
            if ($line -match '^"([a-z0-9,./;]+)"="(.)"' -and !$codes[$matches[2]]) { $codes[$matches[2]] = $matches[1] }
        }
        $texts = '今天天氣很好', '我們預備去學校', '中文輸入法', '他明天要到台北開會', '我們預備'
        [IO.File]::WriteAllLines("$root\keys.txt", [string[]]@($texts | ForEach-Object {
            -join ($_.ToCharArray() | ForEach-Object {
                $code = $codes["$_"]; if (!$code) { throw "The table has no code for $_." }
                if ($code.Length -eq 1) { "$code " } else { "$($code[0])$($code[-1])" } }) }))
        $keys = @("$root\keys.txt")
    }
    $env:USERPROFILE = $root; $env:APPDATA = "$root\AppData\Roaming"; $env:LOCALAPPDATA = "$root\AppData\Local"
    $env:ProgramW6432 = "$root\programs"; $env:ProgramFiles = "$root\programs"
    if ($Load) {
        # Each process writes and flushes a file again and again.
        $jobs = 1..3 | ForEach-Object {
            Start-Process powershell.exe -WindowStyle Hidden -PassThru -ArgumentList '-NoProfile', '-Command', "`$b=New-Object byte[] 4194304; for(;;){`$f=[IO.File]::Create('$root\load$_',4096,[IO.FileOptions]::WriteThrough); 1..16|%{`$f.Write(`$b,0,`$b.Length)}; `$f.Close()}"
        }
    }
    $during = @()
    foreach ($phase in 'before', 'during', 'after', 'locked') {
        # The installed database of the earlier DIME starts no renewal.
        Copy-Item -LiteralPath $(if ($phase -eq 'before') { $OldSeed } else { $Seed }) "$programs\lime.db" -Force
        # With a busy disk, the renewal can need more time than its phase. The last phase needs a complete database.
        if ($phase -eq 'after') { Copy-Item -LiteralPath $Seed "$personal\lime.db" -Force; Remove-Item "$personal\lime.db-journal" -ErrorAction SilentlyContinue }
        if ($phase -eq 'during') {
            # The profile before the renewal, with the Dayi table and without learned words
            Copy-Item "$personal\lime.db" "$root\start.db"
            & "$root\RenewalTyping.exe" clean "$root\start.db"
            if ($LASTEXITCODE) { throw 'The profile did not lose the learned words.' }
            $count = 0
            for ($run = 1; $count -lt $Sentences; ++$run) {
                Copy-Item "$root\start.db" "$personal\lime.db" -Force
                Remove-Item "$personal\lime.db-journal" -ErrorAction SilentlyContinue
                & "$root\RenewalTyping.exe" 300 "$OutDir\during-$run.txt" $Pause renewal $keys | Out-Host
                if ($LASTEXITCODE) { throw "The run $run of the phase during failed." }
                if ($TwoKey) { Copy-Item "$personal\lime.db" "$OutDir\during-$run.db" -Force }
                $during += "$OutDir\during-$run"
                $count += @(Get-Content "$OutDir\during-$run.txt" -Encoding UTF8 | Where-Object { $_.Split("`t")[3] -eq '0' }).Count
            }
            continue
        }
        & "$root\RenewalTyping.exe" 8 "$OutDir\$phase.txt" $Pause $(if ($phase -eq 'locked') { 'lock' } else { 'none' }) $keys | Out-Host
        if ($LASTEXITCODE) { throw "The phase $phase failed." }
        Copy-Item "$personal\lime.db" "$OutDir\$phase.db" -Force
    }
}
finally {
    $jobs | Stop-Process -Force -ErrorAction SilentlyContinue
    Start-Sleep -Milliseconds 500
    Remove-Item -LiteralPath $root -Recurse -Force -ErrorAction SilentlyContinue
}

# Compare the text after each key with the text before and after the renewal.
$table = @{}
foreach ($phase in 'before', 'during', 'after', 'locked') {
    $files = @(if ($phase -eq 'during') { $during } else { "$OutDir\$phase" })
    $table[$phase] = @(foreach ($file in $files) { Get-Content "$file.txt" -Encoding UTF8 | Select-Object -Skip 1 | ForEach-Object {
        $f = $_.Split("`t"); [pscustomobject]@{ At = [double]$f[0]; Time = [double]$f[1]; Place = "$($f[2])-$($f[3])"; Text = $f[4]; Run = Split-Path $file -Leaf } } })
    $times = @($table[$phase].Time | Sort-Object)
    '{0,-7} keys {1,4}  median {2,6:F2} ms  p99 {3,6:F2} ms  longest {4,7:F2} ms  {5}' -f $phase, $times.Count,
        $times[[int]($times.Count / 2)], $times[[int][Math]::Floor($times.Count * 0.99)], $times[-1], (Get-Content "$($files[0]).txt" -TotalCount 1)
}
$known = @{}
foreach ($row in $table.before + $table.after) { $known["$($row.Place)|$($row.Text)"] = 1 }
$other = @($table.during | Where-Object { !$known["$($_.Place)|$($_.Text)"] })
"Keys during the renewal with a text that is in neither reference: $($other.Count)"
$other | ForEach-Object { "  $($_.Run), $($_.At) ms, $($_.Time) ms, key $($_.Place): $($_.Text)" }
$length = @{}
foreach ($row in $table.after) { $length[$row.Place] = $row.Text.Length }
$lost = @($table.during | Where-Object { $_.Text.Length -ne $length[$_.Place] })
"Keys during the renewal with another text length: $($lost.Count)"

$right = @{}; $ends = @{}
foreach ($row in $table.after) { $right[$row.Place] = $row.Text }
foreach ($group in $table.after | Group-Object { $_.Place.Split('-')[0] }) { $ends[$group.Name] = ($group.Group | ForEach-Object { [int]$_.Place.Split('-')[1] } | Measure-Object -Maximum).Maximum }
$isEnd = { $p = $_.Place.Split('-'); [int]$p[1] -eq $ends[$p[0]] }
$done = @($table.during | Where-Object $isEnd)
$bad = @($done | Where-Object { !$known["$($_.Place)|$($_.Text)"] })
"Sent texts during the renewal: $($done.Count) in $($during.Count) renewals, wrong: $($bad.Count), longest Enter {0:F2} ms" -f ($done.Time | Measure-Object -Maximum).Maximum
$bad | ForEach-Object { "  $($_.Run), $($_.At) ms, $($_.Time) ms: $($_.Text)" }

# The 二碼模式 learns the sent text. Each learned row must also be in a reference.
$learned = @()
if ($TwoKey) {
    Add-Type -Language CSharp -TypeDefinition @'
using System; using System.Collections.Generic; using System.Runtime.InteropServices;
public static class Learned {
    [DllImport("winsqlite3.dll", CharSet = CharSet.Unicode)] static extern int sqlite3_open16(string file, out IntPtr db);
    [DllImport("winsqlite3.dll", CharSet = CharSet.Unicode)] static extern int sqlite3_prepare16_v2(IntPtr db, string sql, int size, out IntPtr row, IntPtr rest);
    [DllImport("winsqlite3.dll")] static extern int sqlite3_step(IntPtr row);
    [DllImport("winsqlite3.dll")] static extern IntPtr sqlite3_column_text16(IntPtr row, int column);
    [DllImport("winsqlite3.dll")] static extern int sqlite3_finalize(IntPtr row);
    [DllImport("winsqlite3.dll")] static extern int sqlite3_close(IntPtr db);
    public static string[] Rows(string file) {
        IntPtr db, row; var result = new List<string>();
        if (sqlite3_open16(file, out db) != 0 || sqlite3_prepare16_v2(db, "SELECT context||' '||word FROM ngram WHERE userscore>0", -1, out row, IntPtr.Zero) != 0) throw new Exception(file);
        while (sqlite3_step(row) == 100) result.Add(Marshal.PtrToStringUni(sqlite3_column_text16(row, 0)));
        sqlite3_finalize(row); sqlite3_close(db); return result.ToArray();
    }
}
'@
    $reference = @{}
    foreach ($phase in 'before', 'after') { foreach ($row in [Learned]::Rows("$OutDir\$phase.db")) { $reference[$row] = 1 } }
    $rows = 0
    $learned = @(foreach ($file in $during) { foreach ($row in [Learned]::Rows("$file.db")) { ++$rows; if (!$reference[$row]) { "  $(Split-Path $file -Leaf): $row" } } })
    "Learned rows during the renewal: $rows, in neither reference: $($learned.Count)"
    $learned
}
$last = @($table.locked | Where-Object { $p = $_.Place.Split('-'); [int]$p[1] -eq $ends[$p[0]] - 1 -and $_.Text -ne $right[$_.Place] })
$sent = @($table.locked | Where-Object { $p = $_.Place.Split('-'); [int]$p[1] -eq $ends[$p[0]] })
$wrong = @($sent | Where-Object { $_.Text -ne $right[$_.Place] })
"Locked database: $($last.Count) wrong texts before Enter, $($wrong.Count) of $($sent.Count) wrong after Enter, longest Enter {0:F2} ms" -f ($sent.Time | Measure-Object -Maximum).Maximum
$wrong | ForEach-Object { "  key $($_.Place): $($_.Text)" }
if (!$last.Count) { 'The lock changed no text, so this phase did not test the correction.' }
exit ($lost.Count + $bad.Count + $learned.Count + $wrong.Count + [int](!$last.Count) + [int]($done.Count -lt $Sentences))
