# Purpose: test the upgrade from an earlier DIME to a DIME that reads the 行列 and 注音 tables from lime.db.
# Run it only in a disposable VM, in an elevated PowerShell with an interactive desktop. It installs and removes DIME.
# It moves the DIME folders of the signed-in user to <Work>\saved-profile and does not put them back.
# The checks:
#   own     1.3.x with an own Array.cin. A program keeps the old DLL loaded during the upgrade and starts it again after it.
#   copies  1.3.x with its own copies of the supplied files.
#   open    A program keeps the DLL of 1.3.x. After the upgrade, it starts DIME again: with the copies of 1.3.x, and without them.
#   v2      The earlier 2.0 with an own Array.cin, which it saves as Array.old.cin, then the new DIME.
#           Backup and restore in both directions. The open programs start again first: old code of 1.3.x in Explorer or in
#           SearchHost can write over the own file before the earlier 2.0 saves it.
#   files   No lime.db, and a damaged lime.db. DIME must read the .cin files.
#   time    The time until the first key is complete and the memory, for the earlier 2.0 and the new DIME.
# Use:
#   test_table_upgrade_vm.ps1 -Computer <VM computer name> -Work <folder> [-Only own,copies,open,v2,files,time]
# <folder> has old.msi (1.3.x), v2.msi (the earlier 2.0), new.msi, TableTyping.exe (compiled from scripts\TableTyping.cs),
# and inputs.txt with the inputs. The code zxzv must be free in the supplied Array.cin. The report is <Work>\report.txt.
# The script stops when -Computer is not the name of this computer. This prevents a run on the host PC.
param(
    [Parameter(Mandatory)][string]$Computer,
    [Parameter(Mandatory)][string]$Work,
    [string[]]$Only = @('own', 'copies', 'open', 'v2', 'files', 'time')
)
$ErrorActionPreference = 'Stop'
if ($env:COMPUTERNAME -ne $Computer) { throw "This computer is $env:COMPUTERNAME. Run the script only in the test VM." }
$Only = $Only | ForEach-Object { $_ -split ',' }
$roaming = "$env:APPDATA\DIME"; $local = "$env:LOCALAPPDATA\DIME"; $programs = "$env:ProgramW6432\DIME"
$out = "$Work\results"; New-Item -ItemType Directory -Force $out | Out-Null
$report = "$Work\report.txt"; $script:failed = 0
$own = [string][char]0x9F98

function Write-Line([string]$text) { [IO.File]::AppendAllText($report, "$text`r`n", (New-Object Text.UTF8Encoding $true)) }
function Test-That([string]$text, [bool]$ok, [string]$detail = '') {
    if (!$ok) { ++$script:failed }
    Write-Line ("{0}  {1}{2}" -f $(if ($ok) { 'ok    ' } else { 'FAILED' }), $text, $(if ($detail) { ": $detail" }))
}
function Get-Product { Get-ItemProperty HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\* -ErrorAction SilentlyContinue | Where-Object { $_.DisplayName -like 'DIME*' -and $_.PSChildName -like '{*' } }
function Invoke-Msi([string]$verb, [string]$item, [string]$name) {
    $run = Start-Process msiexec.exe -Wait -PassThru -ArgumentList $verb, "`"$item`"", '/qn', '/norestart', '/l*v', "`"$out\$name.log`""
    Test-That "msiexec $verb $name" ($run.ExitCode -in 0, 3010) "exit code $($run.ExitCode), installed $((Get-Product).DisplayVersion -join ' ')"
}
function Clear-Dime {
    foreach ($product in @(Get-Product)) { Invoke-Msi '/x' $product.PSChildName "remove-$($product.DisplayVersion)" }
    foreach ($folder in $roaming, $local, "$programs\lime.db.keep") { if (Test-Path $folder) { Remove-Item $folder -Recurse -Force } }
}
function Invoke-Typing([string]$name) {
    $run = Start-Process "$Work\TableTyping.exe" -Wait -PassThru -ArgumentList "`"$Work\inputs.txt`"", "`"$out\$name.txt`""
    $lines = @(Get-Content "$out\$name.txt" -Encoding UTF8)
    Test-That "typing $name" ($run.ExitCode -eq 0) (@($lines -like '#module*DIME.dll*' | ForEach-Object { $_.Split("`t")[2] }) + @($lines -like '#error*') -join ' ')
    $lines | Where-Object { $_ -like '#first*' } | ForEach-Object { Write-Line "        $_" }
}
function Get-Texts([string]$name) { @(Get-Content "$out\$name.txt" -Encoding UTF8 | Where-Object { $_ -notlike '#*' }) }
function Test-Same([string]$one, [string]$other, [switch]$ArrayOnly, [switch]$WithoutOwn) {
    $rows = foreach ($name in $one, $other) { ,@(Get-Texts $name | Where-Object { (!$ArrayOnly -or $_ -like 'array*') -and (!$WithoutOwn -or $_ -notlike "array`tzxzv*") }) }
    $different = @(for ($i = 0; $i -lt [Math]::Max($rows[0].Count, $rows[1].Count); ++$i) { if (![string]::Equals($rows[0][$i], $rows[1][$i], [StringComparison]::Ordinal)) { "$($rows[0][$i]) / $($rows[1][$i])" } })
    Test-That "$other gives the texts of $one ($($rows[0].Count))" ($different.Count -eq 0) ($different | Select-Object -First 5 | Out-String).Trim()
}
function Test-Own([string]$name, [bool]$expected) {
    $text = @(Get-Texts $name | Where-Object { $_ -like "array`tzxzv*" })[0].Split("`t")[2]
    Test-That "$name $(if ($expected) { 'uses' } else { 'does not use' }) the own table" ($text.Contains($own) -eq $expected) $text
}
function Get-Files { Get-ChildItem $roaming -File -ErrorAction SilentlyContinue | Sort-Object Name | ForEach-Object { "$($_.Name) $((Get-FileHash $_.FullName).Hash.Substring(0, 12)) $($_.LastWriteTimeUtc.ToString('yyyy-MM-dd'))" } }
function Test-Files([string]$text, $before) {
    # New files are correct. Each earlier file must stay as it is, except the settings.
    $after = @(Get-Files); $lost = @($before | Where-Object { $_ -notlike '*.ini *' -and $_ -notin $after })
    Test-That $text ($lost.Count -eq 0) $(if ($lost) { "lost $($lost -join ', ')" } else { "$(@($before).Count) files" })
    $new = @($after | Where-Object { $_ -notin $before -and $_ -notlike '*.ini *' }); if ($new) { Write-Line "        new files: $($new -join ', ')" }
}
function Add-OwnTable {
    # 1.3.x keeps an own file only when it is newer than the installed file.
    New-Item -ItemType Directory -Force $roaming | Out-Null
    $text = [IO.File]::ReadAllText("$programs\Array.cin", [Text.Encoding]::Unicode)
    $changed = $text -replace '(\r?\n)(%chardef end)', "`$1`"zxzv`"`t`"$own`"`$1`$2"
    if ($changed -ceq $text) { throw 'The own table has no new row.' }
    [IO.File]::WriteAllText("$roaming\Array.cin", $changed, [Text.Encoding]::Unicode)
    (Get-Item "$roaming\Array.cin").LastWriteTimeUtc = (Get-Item "$programs\Array.cin").LastWriteTimeUtc.AddDays(1)
    (Get-FileHash "$roaming\Array.cin").Hash
}
function Write-Loaded([string]$text) {
    # An open program with the DLL of 1.3.x can still copy a newer installed file.
    $found = foreach ($process in Get-Process) { foreach ($module in $process.Modules) { if ($module.ModuleName -like 'DIME.dll*') { $process.Name } } }
    Write-Line "        programs with DIME.dll ${text}: $(@($found | Sort-Object | Get-Unique) -join ', ')"
}
function Get-Hash([string]$name) { if (Test-Path "$roaming\$name") { (Get-FileHash "$roaming\$name").Hash } }
function Invoke-Settings([string]$verb, [string]$file) {
    $run = Start-Process "$programs\DIMESettings.exe" -Wait -PassThru -WindowStyle Hidden -ArgumentList $verb, "`"$file`"", '--json' -RedirectStandardOutput "$out\settings.json"
    Test-That "$((Get-Product).DisplayVersion) $verb $(Split-Path $file -Leaf)" ($run.ExitCode -eq 0) "exit code $($run.ExitCode) $((Get-Content "$out\settings.json" -Raw -Encoding UTF8))"
}

if (Test-Path $report) { Remove-Item $report }
Write-Line "$(Get-Date -Format s) $($Only -join ' ')"
$saved = "$Work\saved-profile"
if (!(Test-Path $saved)) {
    New-Item -ItemType Directory $saved | Out-Null
    if (Test-Path $roaming) { Move-Item $roaming "$saved\Roaming" }
    if (Test-Path $local) { Move-Item $local "$saved\Local" }
}
try {
    if ('own' -in $Only) {
        Write-Line '== own: an own Array.cin of 1.3.x, with a program that keeps the old DLL'
        Clear-Dime; Invoke-Msi '/i' "$Work\old.msi" 'own-old'
        $hash = Add-OwnTable
        $signals = "$out\signals"; Remove-Item $signals -Recurse -Force -ErrorAction SilentlyContinue; New-Item -ItemType Directory $signals | Out-Null
        $held = Start-Process "$Work\TableTyping.exe" -PassThru -ArgumentList "`"$Work\inputs.txt`"", "`"$out\own-old.txt`"", "`"$signals`""
        for ($i = 0; $i -lt 1200 -and !(Test-Path "$signals\ready"); ++$i) { Start-Sleep -Milliseconds 100 }
        Test-That 'the program keeps the old DLL' (Test-Path "$signals\ready") (Get-Content "$signals\ready" -ErrorAction SilentlyContinue)
        Test-Own 'own-old' $true
        $files = @(Get-Files)
        Invoke-Msi '/i' "$Work\new.msi" 'own-new'
        Set-Content "$signals\go" ''
        if (!$held.WaitForExit(120000)) { Stop-Process $held -Force }
        Copy-Item "$out\own-old.txt.again" "$out\own-again.txt"
        Write-Line "        second start in this program: $(@(Get-Content "$out\own-again.txt" -Encoding UTF8 | Where-Object { $_ -like '#module*DIME.dll*' -or $_ -like '#error*' }) -join ' ')"
        Test-Own 'own-again' $true
        Test-That 'the old DLL did not change the own table' ((Get-Hash 'Array.cin') -eq $hash)
        Test-Files 'the old DLL kept the files of the user' $files
        Invoke-Typing 'own-new'; Test-Own 'own-new' $true
        Test-That 'the new DLL did not change the own table' ((Get-Hash 'Array.cin') -eq $hash)
        Test-Files 'the new DLL kept the files of the user' $files
        Test-That 'the folder of DIME has no Array*.cin for old code' (!(Test-Path "$programs\Array*.cin")) ((Get-ChildItem $programs -Recurse -Name) -join ' ')
    }
    if ('copies' -in $Only) {
        Write-Line '== copies: the copies of the supplied files from 1.3.x'
        Clear-Dime; Invoke-Msi '/i' "$Work\old.msi" 'copies-old'; Invoke-Typing 'copies-old'
        $files = @(Get-Files)
        Invoke-Msi '/i' "$Work\new.msi" 'copies-new'; Invoke-Typing 'copies-new'; Test-Own 'copies-new' $false
        Test-Files 'the copies stay' $files
    }
    if ('open' -in $Only) {
        foreach ($case in 'copies', 'nothing') {
            Write-Line "== open: a program with the DLL of 1.3.x after the upgrade. In the folder of the user: $case"
            Clear-Dime; Invoke-Msi '/i' "$Work\old.msi" "open-$case-old"
            $signals = "$out\signals"; Remove-Item $signals -Recurse -Force -ErrorAction SilentlyContinue; New-Item -ItemType Directory $signals | Out-Null
            $held = Start-Process "$Work\TableTyping.exe" -PassThru -ArgumentList "`"$Work\inputs.txt`"", "`"$out\open-$case.txt`"", "`"$signals`""
            $null = $held.Handle # Without this line, the exit code is empty.
            for ($i = 0; $i -lt 1200 -and !(Test-Path "$signals\ready"); ++$i) { Start-Sleep -Milliseconds 100 }
            Invoke-Msi '/i' "$Work\new.msi" "open-$case-new"
            Write-Loaded 'after the upgrade'
            if ($case -eq 'nothing') { Remove-Item "$roaming\*.cin" }
            Set-Content "$signals\go" ''
            if (!$held.WaitForExit(120000)) { Stop-Process $held -Force }
            Test-That 'the program with the old DLL did not stop with an error' ($held.ExitCode -eq 0) "exit code $($held.ExitCode)"
            Copy-Item "$out\open-$case.txt.again" "$out\open-$case-again.txt"
            $rows = @(Get-Texts "open-$case"), @(Get-Texts "open-$case-again")
            foreach ($method in 'array', 'phonetic') {
                $one = @($rows[0] -like "$method*"); $two = @($rows[1] -like "$method*")
                $equal = @(for ($i = 0; $i -lt $one.Count; ++$i) { if ([string]::Equals($one[$i], $two[$i], [StringComparison]::Ordinal)) { $i } }).Count
                Write-Line "        ${method}: $equal of $($one.Count) texts as before the upgrade, for example $($two[1..4] -join ' / ')"
            }
            Invoke-Typing "open-$case-new"
        }
    }
    if ('v2' -in $Only) {
        Write-Line '== v2: the earlier 2.0 with an own Array.cin, the new DIME'
        Clear-Dime; Invoke-Msi '/i' "$Work\v2.msi" 'v2-first'
        Stop-Process -Name explorer, Widgets, msedgewebview2, SearchHost, TextInputHost -Force -ErrorAction SilentlyContinue; Start-Sleep 5
        $hash = Add-OwnTable
        (Get-Item "$roaming\Array.cin").LastWriteTimeUtc = (Get-Item "$programs\Array.cin").LastWriteTimeUtc.AddDays(-30)
        Invoke-Typing 'v2-first'; Test-Own 'v2-first' $false
        Test-That 'the earlier 2.0 saved the own table as Array.old.cin' ((Get-Hash 'Array.old.cin') -eq $hash)
        Invoke-Settings '--backup' "$out\from-v2.limedb"
        $files = @(Get-Files)
        Invoke-Msi '/i' "$Work\new.msi" 'v2-new'; Invoke-Typing 'v2-new'; Test-Own 'v2-new' $false
        Test-That 'the new DIME did not change Array.old.cin' ((Get-Hash 'Array.old.cin') -eq $hash)
        Test-Files 'the new DIME kept the files of the user' $files
        Test-Same 'v2-first' 'v2-new'
        Remove-Item "$out\from-new.limedb" -ErrorAction SilentlyContinue
        Invoke-Settings '--backup' "$out\from-new.limedb"
        Invoke-Settings '--restore' "$out\from-v2.limedb"
        Invoke-Typing 'v2-restored'; Test-Same 'v2-first' 'v2-restored'
        Test-That 'the restore did not change Array.old.cin' ((Get-Hash 'Array.old.cin') -eq $hash)
        Clear-Dime; Invoke-Msi '/i' "$Work\v2.msi" 'v2-back'
        Invoke-Settings '--restore' "$out\from-new.limedb"
        Invoke-Typing 'v2-back'; Test-Same 'v2-first' 'v2-back'
    }
    if ('files' -in $Only) {
        Write-Line '== files: no lime.db, then a damaged lime.db'
        Clear-Dime; Invoke-Msi '/i' "$Work\new.msi" 'files-new'; Invoke-Typing 'files-database'
        Move-Item "$programs\lime.db" "$programs\lime.db.keep"; Remove-Item "$local\*" -Recurse -Force -ErrorAction SilentlyContinue
        Invoke-Typing 'files-none'; Test-Same 'files-database' 'files-none' -ArrayOnly
        Remove-Item "$local\*" -Recurse -Force -ErrorAction SilentlyContinue; New-Item -ItemType Directory -Force $local | Out-Null
        foreach ($file in "$programs\lime.db", "$local\lime.db") { [IO.File]::WriteAllText($file, 'This file is not a database. ' * 400) }
        Invoke-Typing 'files-damaged'; Test-Same 'files-database' 'files-damaged' -ArrayOnly
        Remove-Item "$programs\lime.db"; Move-Item "$programs\lime.db.keep" "$programs\lime.db"
        Remove-Item "$local\*" -Recurse -Force -ErrorAction SilentlyContinue
        Invoke-Typing 'files-again'; Test-Same 'files-database' 'files-again'
    }
    if ('time' -in $Only) {
        foreach ($version in 'v2', 'new') {
            Write-Line "== time: $version. The first run also makes the database of the user."
            Clear-Dime; Invoke-Msi '/i' "$Work\$version.msi" "time-$version"
            1..6 | ForEach-Object {
                Invoke-Typing "time-$version-$_"
                Write-Line "        $(@(Get-Content "$out\time-$version-$_.txt" -Encoding UTF8 | Where-Object { $_ -like '#memory*' }) -join ' ')"
            }
        }
    }
}
catch { Test-That 'the script ran to its end' $false "$_ $($_.ScriptStackTrace)" }
Write-Line "$(Get-Date -Format s) failed: $script:failed"
exit $script:failed
