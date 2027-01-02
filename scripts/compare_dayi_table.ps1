# Compare the Dayi lookups of the current tree with a baseline commit, and build the benchmark clients.
#
# The script builds src\tests\RustParity\dayi_parity.cpp one time for each DIME version. Each build uses
# the Rust session. Each client runs with a temporary profile and a copy of installer\lime.db. The script
# reads the installed Windows Dayi table. It does not change the profile of the signed-in user.
#
# Use (PowerShell 7):
#   scripts\compare_dayi_table.ps1
#   scripts\compare_dayi_table.ps1 -Baseline 64faca2 -Quick
#   scripts\compare_dayi_table.ps1 -Package C:\path\to\folder
#
# The comparison covers every code, every prefix, every wildcard form with one ? or one *, a reverse lookup
# for each character of the basic plane, symbols, phrases, a user Dayi.cin, and the lookup without a database.
# -Quick skips the wildcard forms and the reverse lookups.
# -Package does not compare. It builds a client for each version in measure_dayi_table.ps1, and copies them with their inputs for a benchmark here or in a VM. There, run measure_dayi_table.ps1.
param(
    [string]$Baseline = '64faca2',
    [string]$Package = '',
    [switch]$Quick
)
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
Remove-Item Env:NoDefaultCurrentDirectoryInExePath -ErrorAction SilentlyContinue
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vs) { throw 'MSVC tools are missing.' }
$work = Join-Path $env:TEMP ('DimeDayi-' + [guid]::NewGuid())
New-Item -ItemType Directory $work | Out-Null
$versions = if ($Package) { [ordered]@{ A = '25fbdaf'; B = '64faca2'; C = '8720e72'; D = 'dca89d1'; E = ''; M = '620f859' } } else { [ordered]@{ before = $Baseline; after = '' } }

function Invoke-Client([string]$Client, [string]$ProfileRoot, [string[]]$Arguments) {
    $info = [Diagnostics.ProcessStartInfo]::new($Client)
    foreach ($argument in $Arguments) { $info.ArgumentList.Add($argument) }
    $info.UseShellExecute = $false
    $info.RedirectStandardOutput = $true
    $info.Environment['USERPROFILE'] = $ProfileRoot
    $info.Environment['APPDATA'] = "$ProfileRoot\AppData\Roaming"
    $info.Environment['LOCALAPPDATA'] = "$ProfileRoot\AppData\Local"
    $info.Environment['ProgramW6432'] = "$work\programs"
    $info.Environment['ProgramFiles'] = "$work\programs"
    [Diagnostics.Process]::Start($info)
}

try {
    foreach ($variant in $versions.Keys) {
        if (!$versions[$variant]) { continue }
        git -C $repo worktree add --detach "$work\tree-$variant" $versions[$variant] | Out-Null
        if ($LASTEXITCODE) { throw "The worktree for $variant failed." }
        $core = (git -C $repo ls-tree $versions[$variant] src/rust).Split()[2]
        git -C "$repo\src\rust" archive --format=zip -o "$work\core-$variant.zip" $core
        if ($LASTEXITCODE) { throw "The core for $variant is missing." }
        Expand-Archive "$work\core-$variant.zip" "$work\tree-$variant\src\rust" -Force
    }

    [xml]$project = [IO.File]::ReadAllText("$repo\src\tests\DIMETests.vcxproj")
    $sources = $project.Project.ItemGroup.ClCompile.Include | Where-Object { $_ -like '..\*' } |
        ForEach-Object { $_ -replace '^\.\.\\+', '' }
    # Build the clients at the same time.
    $builds = @()
    foreach ($variant in $versions.Keys) {
        $tree = if ($versions[$variant]) { "$work\tree-$variant" } else { $repo }
        $out = "$work\$variant"
        # A copy of an earlier lime-core has no .git, so the number of its commit comes from the submodule.
        $number = if ($versions[$variant]) { git -C "$repo\src\rust" rev-list --count (git -C $repo ls-tree $versions[$variant] src/rust).Split()[2] }
        & "$PSScriptRoot\Write-LimeBuildHeader.ps1" -Core "$tree\src\rust" -Build $number
        New-Item -ItemType Directory $out | Out-Null
        $response = @('/nologo /O2 /MT /MP8 /std:c++17 /EHsc /utf-8 /W3 /DUNICODE /D_UNICODE /DNDEBUG /DDIME_UNIT_TESTING',
            '/DLIME_UNIT_TESTING /DDIME_RUST_STORE /DDIME_RUST_SELECTION /DDIME_RUST_SESSION /DDIME_TWO_CODE',
            "/I`"$tree\src`"")
        # An older version does not have every source file of the current project.
        $response += $sources | Where-Object { Test-Path "$tree\src\$_" } | ForEach-Object { "`"$tree\src\$_`"" }
        $response += "`"$repo\src\tests\RustParity\dayi_parity.cpp`""
        $response += "/Fo`"$out\\`"", "/Fe`"$out\dayi_parity.exe`"", '/link /SUBSYSTEM:CONSOLE', "`"$out\lime_core.lib`"",
            'user32.lib gdi32.lib advapi32.lib shell32.lib ole32.lib oleaut32.lib uuid.lib comdlg32.lib comctl32.lib shlwapi.lib ntdll.lib userenv.lib ws2_32.lib dbghelp.lib synchronization.lib'
        [IO.File]::WriteAllLines("$out\build.rsp", [string[]]$response, [Text.UTF8Encoding]::new($true))
        [IO.File]::WriteAllLines("$out\build.cmd", [string[]]@('@echo off',
            "rustc --edition 2024 --crate-name lime_core --crate-type staticlib --target x86_64-pc-windows-msvc --cfg feature=\`"model-tests\`" -C opt-level=3 -C target-feature=+crt-static `"$tree\src\rust\src\lib.rs`" -o `"$out\lime_core.lib`" || exit /b 1",
            "call `"$vs\Common7\Tools\VsDevCmd.bat`" -no_logo -arch=x64 -host_arch=x64 || exit /b 1",
            "cl @`"$out\build.rsp`""))
        $build = Start-Process "$out\build.cmd" -RedirectStandardOutput "$out\build.log" -RedirectStandardError "$out\errors.log" -PassThru -WindowStyle Hidden
        $null = $build.Handle # Keep the handle so that ExitCode stays available.
        $builds += [pscustomobject]@{ Variant = $variant; Process = $build; Log = "$out\build.log" }
    }
    foreach ($build in $builds) {
        $build.Process.WaitForExit()
        if ($build.Process.ExitCode) {
            Get-Content $build.Log, ($build.Log -replace 'build.log$', 'errors.log') -Tail 20 | Write-Output
            throw "The $($build.Variant) client did not compile."
        }
    }

    $table = "$env:SystemDrive\Program Files\Windows NT\TableTextService\TableTextServiceDaYi.txt"
    New-Item -ItemType Directory "$work\programs\DIME","$work\programs\Windows NT\TableTextService" -Force | Out-Null
    Copy-Item $table "$work\programs\Windows NT\TableTextService"
    Copy-Item "$repo\installer\lime.db" "$work\programs\DIME"
    & python "$PSScriptRoot\make_dayi_inputs.py" $table $work
    if ($LASTEXITCODE) { throw 'The input list failed.' }

    if ($Package) {
        New-Item -ItemType Directory $Package -Force | Out-Null
        Copy-Item "$work\programs","$work\bench.txt","$work\Dayi.cin","$PSScriptRoot\measure_dayi_table.ps1" $Package -Recurse -Force
        foreach ($variant in $versions.Keys) { Copy-Item "$work\$variant\dayi_parity.exe" "$Package\$variant.exe" -Force }
        Write-Output "Package: $Package"
        return
    }

    # Custom table: 0 none, 1 first, 2 last. The sort runs after the list is complete.
    $tests = @(foreach ($custom in 0,1,2) { foreach ($big5 in 0,1) {
        @{ Name = "custom$custom-big5$big5"; Custom = $custom; Big5 = $big5; Sort = 0; Inputs = 'inputs'; Source = 'table' } } })
    $tests += @{ Name = 'custom1-sort'; Custom = 1; Big5 = 0; Sort = 1; Inputs = 'inputs'; Source = 'table' }
    $tests += @{ Name = 'no-database'; Custom = 1; Big5 = 0; Sort = 0; Inputs = 'inputs'; Source = 'file' }
    $tests += @{ Name = 'no-database-big5'; Custom = 1; Big5 = 1; Sort = 0; Inputs = 'inputs'; Source = 'file' }
    $tests += @{ Name = 'user-cin'; Custom = 1; Big5 = 0; Sort = 0; Inputs = 'inputs'; Source = 'cin' }
    if (!$Quick) {
        $tests += @{ Name = 'wildcards'; Custom = 0; Big5 = 0; Sort = 0; Inputs = 'wildcards'; Source = 'table' }
        $tests += @{ Name = 'wildcards-custom1-big5'; Custom = 1; Big5 = 1; Sort = 0; Inputs = 'wildcards'; Source = 'table' }
        $tests += @{ Name = 'reverse'; Custom = 0; Big5 = 0; Sort = 0; Inputs = 'words'; Source = 'table' }
    }
    $jobs = @()
    $limit = [Math]::Max(1, [Environment]::ProcessorCount - 3)
    # The baseline scans the complete text for each lookup. Keep its output for the next run.
    $key = Get-FileHash -InputStream ([IO.MemoryStream]::new([Text.Encoding]::UTF8.GetBytes((@(
        "$repo\src\tests\RustParity\dayi_parity.cpp","$PSScriptRoot\make_dayi_inputs.py",$table | ForEach-Object { (Get-FileHash $_).Hash }) -join ''))))
    $cache = Join-Path $repo "txt\TestResults\dayi-baseline-$Baseline-$($key.Hash.Substring(0,12))"
    New-Item -ItemType Directory $cache -Force | Out-Null
    $shards = 8
    foreach ($name in 'inputs','wildcards','words') {
        $lines = [IO.File]::ReadAllLines("$work\$name.txt")
        for ($shard = 0; $shard -lt $shards; ++$shard) {
            [IO.File]::WriteAllLines("$work\$name-$shard.txt", [string[]]@(for ($i = $shard; $i -lt $lines.Count; $i += $shards) { $lines[$i] }))
        }
    }
    foreach ($test in $tests) { for ($shard = 0; $shard -lt $shards; ++$shard) { foreach ($variant in 'before','after') {
        $name = "$($test.Name)-part$shard"
        if ($variant -eq 'before' -and (Test-Path "$cache\$name.txt")) { continue }
        $root = "$work\profiles\$variant-$name"
        New-Item -ItemType Directory "$root\AppData\Roaming\DIME","$root\AppData\Local\DIME" -Force | Out-Null
        # A profile with Phrase.db does not use the database for Dayi.
        $database = "$root\AppData\Local\DIME\$(if ($test.Source -eq 'file' -and $variant -eq 'after') { 'Phrase.db' } else { 'lime.db' })"
        Copy-Item "$repo\installer\lime.db" $database
        if ($test.Custom) { Copy-Item "$work\DAYI-CUSTOM.cin" "$root\AppData\Roaming\DIME" }
        if ($test.Source -eq 'cin') { Copy-Item "$work\Dayi.cin" "$root\AppData\Roaming\DIME" }
        while (@($jobs | Where-Object { !$_.Process.HasExited }).Count -ge $limit) { Start-Sleep -Milliseconds 200 }
        $process = Invoke-Client "$work\$variant\dayi_parity.exe" $root @('dump',"$work\$variant-$name.txt","$($test.Custom)","$($test.Big5)","$($test.Sort)","$work\$($test.Inputs)-$shard.txt")
        $jobs += [pscustomobject]@{ Name = $name; Variant = $variant; Process = $process; Database = $database; Source = $test.Source }
    }}}
    $failed = 0
    $lists = 0
    $seedHash = (Get-FileHash "$repo\installer\lime.db").Hash
    foreach ($job in $jobs) {
        $text = $job.Process.StandardOutput.ReadToEnd().Trim()
        $job.Process.WaitForExit()
        if ($job.Process.ExitCode) { throw "$($job.Variant) $($job.Name) failed with exit code $($job.Process.ExitCode)." }
        if ($job.Variant -ne 'after') { Copy-Item "$work\before-$($job.Name).txt" "$cache\$($job.Name).txt"; continue }
        if ($job.Source -ne 'file') { # A user Dayi.cin also builds the table.
            # A missing table means that the client used the scan and did not test the database.
            $version = & python -c "import sqlite3,sys;print(sqlite3.connect(sys.argv[1]).execute('select desc from im where code=? and title=?',('dayi','version')).fetchone()[0])" $job.Database
            if ($LASTEXITCODE -or !$version.StartsWith('dime-dayi-')) { throw "$($job.Name) did not import the Dayi table." }
        } elseif ((Get-FileHash $job.Database).Hash -ne $seedHash) { throw "$($job.Name) changed the database." }
        $same = (Get-FileHash "$cache\$($job.Name).txt").Hash -eq (Get-FileHash "$work\after-$($job.Name).txt").Hash
        if ($text -match 'lists=(\d+)') { $lists += [int]$Matches[1] }
        Write-Output "$($job.Name): $text $(if ($same) { 'identical' } else { 'DIFFERENT' })"
        if (!$same) {
            $failed++
            $a = [IO.File]::ReadAllLines("$cache\$($job.Name).txt"); $b = [IO.File]::ReadAllLines("$work\after-$($job.Name).txt")
            $shown = 0
            for ($i = 0; $i -lt $a.Count -and $shown -lt 3; ++$i) { if ($a[$i] -cne $b[$i]) { Write-Output "before $($a[$i])"; Write-Output "after  $($b[$i])"; ++$shown } }
        }
    }
    Write-Output "Compared $lists lists."
    if ($failed) { throw "$failed parts differ." }
} finally {
    foreach ($variant in $versions.Keys) {
        if (Test-Path "$work\tree-$variant") { git -C $repo worktree remove --force "$work\tree-$variant" }
    }
    Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
}
