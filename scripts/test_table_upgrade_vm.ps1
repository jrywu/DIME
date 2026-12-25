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
#   lime    A backup of LIME with its own rows in array and phonetic. DIME must keep its own texts.
#   held    An upgrade while a program uses DIME, then a repair and a removal with this program still open. No program may
#           keep the installed lime.db open. Also a locked Tables\Array.cin in a removal, and a new installation after it.
#           Then a repair with a locked lime.db: the next restart must move the new file to lime.db.
#   twice   A program holds lime.db during an upgrade. Then a second upgrade without a restart, and no program holds lime.db.
#   removed The same, but a removal in place of the second upgrade. Run twice and removed one at a time, only on request.
#           Restart the VM after each of them. Then run:
#   restarted  The restart must keep the lime.db of the second upgrade. After a removal, no file may come back.
#   files   No lime.db, and a damaged lime.db. DIME must read the .cin files.
#   time    The time until the first key is complete and the memory, for the earlier 2.0 and the new DIME.
#   smart   The time of a key with 智慧選字, for the earlier 2.0 and the new DIME, and the texts of both.
# Use:
#   test_table_upgrade_vm.ps1 -Computer <VM computer name> -Work <folder> [-Only own,copies,open,v2,lime,held,files,time,smart,twice,removed,restarted]
# <folder> has old.msi (1.3.x), v2.msi (the earlier 2.0), new.msi, first.msi (a 2.0 before new.msi; only for twice and removed), TableTyping.exe (compiled from scripts\TableTyping.cs),
# lime-backup.limedb (a ZIP file with databases/lime.db; only for lime), inputs.txt with the inputs, and
# sentences.txt with inputs of complete sentences (only for smart). The code zxzv must be free in the supplied Array.cin. The report is <Work>\report.txt.
# The script stops when -Computer is not the name of this computer. This prevents a run on the host PC.
param(
    [Parameter(Mandatory)][string]$Computer,
    [Parameter(Mandatory)][string]$Work,
    [string[]]$Only = @('own', 'copies', 'open', 'v2', 'lime', 'held', 'files', 'time', 'smart')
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
function Invoke-Msi([string]$verb, [string]$item, [string]$name, [string[]]$more = @()) {
    $run = Start-Process msiexec.exe -Wait -PassThru -ArgumentList (@($verb, "`"$item`"", '/qn', '/norestart', '/l*v', "`"$out\$name.log`"") + $more)
    Test-That "msiexec $verb $name" ($run.ExitCode -in 0, 3010) "exit code $($run.ExitCode), installed $((Get-Product).DisplayVersion -join ' ')"
}
function Clear-Dime {
    foreach ($product in @(Get-Product)) { Invoke-Msi '/x' $product.PSChildName "remove-$($product.DisplayVersion)" }
    foreach ($folder in $roaming, $local, "$programs\lime.db.keep") { if (Test-Path $folder) { Remove-Item $folder -Recurse -Force } }
}
function Invoke-Typing([string]$name, [string]$inputs = 'inputs.txt') {
    $run = Start-Process "$Work\TableTyping.exe" -Wait -PassThru -ArgumentList "`"$Work\$inputs`"", "`"$out\$name.txt`""
    $lines = @(Get-Content "$out\$name.txt" -Encoding UTF8)
    Test-That "typing $name" ($run.ExitCode -eq 0) (@($lines -like '#module*DIME.dll*' | ForEach-Object { $_.Split("`t")[2] }) + @($lines -like '#error*') -join ' ')
    $lines | Where-Object { $_ -like '#first*' -or $_ -like '#keys*' } | ForEach-Object { Write-Line "        $_" }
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
function Set-Mode([int]$mode) {
    # 0 is 手動選字, and 2 is 智慧選字.
    New-Item -ItemType Directory -Force $roaming | Out-Null
    foreach ($method in 'Array', 'Phone') { [IO.File]::WriteAllText("$roaming\${method}Config.ini", "[Config]`r`nPreselectCandidate = $mode`r`nDoBeep = 0`r`n", [Text.Encoding]::Unicode) }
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
    if ('lime' -in $Only) {
        Write-Line '== lime: a restored backup of LIME'
        Clear-Dime; Invoke-Msi '/i' "$Work\new.msi" 'lime-new'; Invoke-Typing 'lime-before'
        Invoke-Settings '--restore' "$Work\lime-backup.limedb"
        Invoke-Typing 'lime-after'; Test-Same 'lime-before' 'lime-after'
        Copy-Item "$local\lime.db" "$out\lime-after.db" -Force
    }
    if ('held' -in $Only) {
        # With 手動選字, the user has no personal lime.db. With 智慧選字, the renewal adds the tables to it after the upgrade.
        foreach ($mode in 0, 2) {
            Write-Line "== held: an upgrade, a repair, and a removal with an open program that uses DIME, PreselectCandidate = $mode"
            Clear-Dime; Invoke-Msi '/i' "$Work\v2.msi" 'held-v2'; Set-Mode $mode; Invoke-Typing 'held-v2'
            if ($mode) { Test-That 'the user has a personal lime.db' (Test-Path "$local\lime.db") }
            Invoke-Msi '/i' "$Work\new.msi" 'held-new'
            $signals = "$out\signals"; Remove-Item $signals -Recurse -Force -ErrorAction SilentlyContinue; New-Item -ItemType Directory $signals | Out-Null
            # The program types at once, so the personal lime.db does not have the tables.
            $held = Start-Process "$Work\TableTyping.exe" -PassThru -ArgumentList "`"$Work\inputs.txt`"", "`"$out\held-open.txt`"", "`"$signals`"", 'open'
            for ($i = 0; $i -lt 1200 -and !(Test-Path "$signals\ready"); ++$i) { Start-Sleep -Milliseconds 100 }
            Test-Same 'held-v2' 'held-open'
            Get-Content "$out\held-open.txt" -Encoding UTF8 | Where-Object { $_ -like '#keys*' } | ForEach-Object { Write-Line "        $_" }
            Start-Sleep 30
            try { [IO.File]::Open("$programs\lime.db", 'Open', 'Read', 'None').Dispose(); $free = $true } catch { $free = $false }
            Test-That 'no program keeps the installed lime.db open' $free
            foreach ($step in 'repair', 'removal') {
                # msiexec /f ignores /norestart and restarts the computer if a file is in use.
                if ($step -eq 'repair') { Invoke-Msi '/i' @(Get-Product)[0].PSChildName "held-$step" 'REINSTALL=ALL', 'REINSTALLMODE=amus' }
                else { Invoke-Msi '/x' @(Get-Product)[0].PSChildName "held-$step" }
                $lines = @(Select-String "$out\held-$step.log" -Pattern '2329 2: 32 .*lime\.db' | ForEach-Object Line) # 32 is a sharing violation.
                Test-That "the $step does not wait for lime.db" ($lines.Count -eq 0) ($lines -join ' / ')
            }
            Test-That 'the removal deleted lime.db' (!(Test-Path "$programs\lime.db"))
            Set-Content "$signals\go" ''
            if (!$held.WaitForExit(60000)) { Stop-Process $held -Force }
        }

        Write-Line '== held: a locked Tables\Array.cin'
        Invoke-Msi '/i' "$Work\new.msi" 'locked-new'
        # This script holds the file. Without this property, Windows Installer closes the script.
        $stay = 'MSIRESTARTMANAGERCONTROL=Disable'
        $lock = [IO.File]::Open("$programs\Tables\Array.cin", 'Open', 'Read', 'Read')
        Invoke-Msi '/x' @(Get-Product)[0].PSChildName 'locked-removal' $stay
        Write-Line "        after the removal: $((Get-ChildItem $programs -Recurse -Name -ErrorAction SilentlyContinue) -join ' ')"
        # An installer without the folder Tables in its actions left such an entry.
        $manager = 'HKLM:\SYSTEM\CurrentControlSet\Control\Session Manager'
        $entries = @((Get-ItemProperty $manager).PendingFileRenameOperations) + "\??\$programs\Tables\Array.cin", ''
        Set-ItemProperty $manager PendingFileRenameOperations $entries -Type MultiString
        Invoke-Msi '/i' "$Work\new.msi" 'locked-again' $stay
        $lock.Dispose()
        $entries = @((Get-ItemProperty $manager).PendingFileRenameOperations)
        $live = @(Get-ChildItem $programs -Recurse -File | Where-Object { $_.Name -notlike '*.cin.*' -and $_.Name -notlike '*.dll.*' } | Where-Object { "\??\$($_.FullName)" -in $entries })
        Test-That 'Windows deletes no installed file at the next restart' ($live.Count -eq 0) ($live.FullName -join ' ')
        Test-That 'the folder Tables has its eight files' (@(Get-ChildItem "$programs\Tables\*.cin" | Where-Object Extension -eq '.cin').Count -eq 8)

        Write-Line '== held: a locked lime.db'
        # SQLite opens a database in this way.
        $lock = [IO.File]::Open("$programs\lime.db", 'Open', 'Read', 'ReadWrite')
        Invoke-Msi '/i' @(Get-Product)[0].PSChildName 'locked-lime' 'REINSTALL=ALL', 'REINSTALLMODE=amus', $stay
        $lock.Dispose()
        # An entry has two lines: the file, then its new name. An empty name is a deletion. New Windows versions write "*1" or "!" first.
        $entries = @((Get-ItemProperty $manager).PendingFileRenameOperations) -replace '^\*\d+' -replace '^!'
        $last = for ($i = 0; $i + 1 -lt $entries.Count; $i += 2) { if ("\??\$programs\lime.db" -in $entries[$i], $entries[$i + 1]) { $entries[$i + 1] } }
        Test-That 'the next restart puts the new lime.db in its place' (!$last -or @($last)[-1]) ($entries -match 'lime\.db|TBM' -join ' | ')
    }
    foreach ($kind in 'twice', 'removed' | Where-Object { $_ -in $Only }) {
        Write-Line "== ${kind}: lime.db is held in the first upgrade, and there is no restart"
        Clear-Dime
        Invoke-Msi '/i' "$Work\v2.msi" "$kind-start"
        # The upgrade removes the old version, and this closes each program that holds a file. With this policy, the program
        # stays open, as when the user selects "Do not close applications".
        $policy = 'HKLM:\SOFTWARE\Policies\Microsoft\Windows\Installer'
        New-Item $policy -Force | Out-Null
        Set-ItemProperty $policy DisableAutomaticApplicationShutdown 1 -Type DWord
        $lock = [IO.File]::Open("$programs\lime.db", 'Open', 'Read', 'ReadWrite')
        Invoke-Msi '/i' "$Work\first.msi" "$kind-first"
        $lock.Dispose()
        Remove-ItemProperty $policy DisableAutomaticApplicationShutdown
        $manager = 'HKLM:\SYSTEM\CurrentControlSet\Control\Session Manager'
        $moves = @((Get-ItemProperty $manager).PendingFileRenameOperations -match 'DIME\\TBM')
        Test-That 'the file of the first upgrade waits for the restart' ($moves.Count -gt 0) ($moves -join ' ')
        # A mark shows this file also if both versions have the same lime.db.
        Get-ChildItem "$programs\TBM*.tmp" | ForEach-Object { [IO.File]::AppendAllText($_.FullName, 'first') }
        if ($kind -eq 'twice') { Invoke-Msi '/i' "$Work\new.msi" "$kind-second" } else { Invoke-Msi '/x' @(Get-Product)[0].PSChildName "$kind-removal" }
        $hash = if (Test-Path "$programs\lime.db") { (Get-FileHash "$programs\lime.db").Hash } else { 'none' }
        Set-Content "$Work\restart.txt" $hash
        Write-Line "        before the restart: lime.db $hash, $((Get-ChildItem $programs -Name -ErrorAction SilentlyContinue) -join ' ')"
        Write-Line "        entries: $((Get-ItemProperty $manager).PendingFileRenameOperations -match 'lime\.db|TBM' -join ' | ')"
    }
    if ('restarted' -in $Only) {
        Write-Line '== restarted'
        $hash = if (Test-Path "$programs\lime.db") { (Get-FileHash "$programs\lime.db").Hash } else { 'none' }
        Test-That 'the restart did not change lime.db' ($hash -eq (Get-Content "$Work\restart.txt")) "lime.db $hash"
        Test-That 'no temporary file stays' (!(Test-Path "$programs\TBM*.tmp")) ((Get-ChildItem $programs -Name -ErrorAction SilentlyContinue) -join ' ')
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
    if ('smart' -in $Only) {
        # The two versions run in turns, so that a slow moment of the VM does not count for one version only.
        foreach ($round in 1..2) {
            foreach ($version in 'v2', 'new') {
                Write-Line "== smart: $version with 智慧選字, round $round"
                Clear-Dime; Invoke-Msi '/i' "$Work\$version.msi" "smart-$version"
                Set-Mode 2
                # The first run also makes the database of the user, and the renewal can work at the same time.
                foreach ($run in 1..4) {
                    Invoke-Typing "smart-$version-$round-$run" 'sentences.txt'
                    if ($run -eq 1) { Start-Sleep 30 }
                }
            }
            1..4 | ForEach-Object { Test-Same "smart-v2-$round-$_" "smart-new-$round-$_" }
        }
        Write-Line "        texts: $(@(Get-Texts 'smart-new-2-4' | ForEach-Object { $_.Split("`t")[2] }) -join ' / ')"
    }
}
catch { Test-That 'the script ran to its end' $false "$_ $($_.ScriptStackTrace)" }
Write-Line "$(Get-Date -Format s) failed: $script:failed"
exit $script:failed
