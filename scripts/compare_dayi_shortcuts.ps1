# Compare the Dayi candidate lists of the current tree with a baseline commit, and build the benchmark clients.
#
# The script builds src\tests\RustParity\dayi_parity.cpp two times. One build uses the sources
# of the baseline commit. The other build uses the current sources. Both builds use the Rust session.
# Each client runs with a temporary profile and a copy of installer\lime.db. The script reads the
# installed Windows Dayi table. It does not change the profile of the signed-in user.
#
# Use:
#   scripts\compare_dayi_shortcuts.ps1
#   scripts\compare_dayi_shortcuts.ps1 -Baseline 25fbdaf -Package C:\path\to\folder
#
# -Package copies the two clients, the tables and the inputs for a run on another PC or VM.
# There, run scripts\measure_dayi_shortcuts.ps1.
param(
    [string]$Baseline = '25fbdaf',
    [string]$Package = '',
    [switch]$SkipComparison
)
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
Remove-Item Env:NoDefaultCurrentDirectoryInExePath -ErrorAction SilentlyContinue
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vs) { throw 'MSVC tools are missing.' }
$work = Join-Path $env:TEMP ('DimeDayi-' + [guid]::NewGuid())
New-Item -ItemType Directory $work | Out-Null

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
    git -C $repo worktree add --detach "$work\baseline" $Baseline | Out-Null
    if ($LASTEXITCODE) { throw 'The baseline worktree failed.' }
    $core = (git -C $repo ls-tree $Baseline src/rust).Split()[2]
    git -C "$repo\src\rust" archive --format=zip -o "$work\core.zip" $core
    if ($LASTEXITCODE) { throw 'The baseline core is missing.' }
    Expand-Archive "$work\core.zip" "$work\baseline\src\rust" -Force

    [xml]$project = [IO.File]::ReadAllText("$repo\src\tests\DIMETests.vcxproj")
    $sources = $project.Project.ItemGroup.ClCompile.Include | Where-Object { $_ -like '..\*' } |
        ForEach-Object { $_ -replace '^\.\.\\+', '' }
    # Build both clients at the same time.
    $builds = @()
    foreach ($variant in 'before','after') {
        $tree = if ($variant -eq 'before') { "$work\baseline" } else { $repo }
        $out = "$work\$variant"
        New-Item -ItemType Directory $out | Out-Null
        $response = @('/nologo /O2 /MT /MP8 /std:c++17 /EHsc /utf-8 /W3 /DUNICODE /D_UNICODE /DNDEBUG /DDIME_UNIT_TESTING',
            '/DLIME_UNIT_TESTING /DDIME_RUST_STORE /DDIME_RUST_SELECTION /DDIME_RUST_SESSION',
            "/I`"$tree\src`"")
        $response += $sources | ForEach-Object { "`"$tree\src\$_`"" }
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
    # Every code, every prefix, every shortcut code, and wildcard forms of the shortcut and four-key codes.
    & python "$PSScriptRoot\make_dayi_inputs.py" $table $work
    if ($LASTEXITCODE) { throw 'The input list failed.' }

    if ($Package) {
        New-Item -ItemType Directory $Package -Force | Out-Null
        Copy-Item "$work\programs","$work\shortcut-codes.txt" $Package -Recurse -Force
        foreach ($variant in 'before','after') { Copy-Item "$work\$variant\dayi_parity.exe" "$Package\$variant.exe" -Force }
        Copy-Item "$PSScriptRoot\measure_dayi_shortcuts.ps1" $Package -Force
        Write-Output "Package: $Package"
    }
    if ($SkipComparison) { return }

    $jobs = @()
    $limit = [Math]::Max(1, [Environment]::ProcessorCount - 3)
    $lines = [IO.File]::ReadAllLines("$work\inputs.txt")
    $shards = 4
    for ($shard = 0; $shard -lt $shards; ++$shard) {
        [IO.File]::WriteAllLines("$work\inputs-$shard.txt", [string[]]@(for ($i = $shard; $i -lt $lines.Count; $i += $shards) { $lines[$i] }))
    }
    # The sort runs after the list is complete. One configuration covers it.
    $settings = @(foreach ($custom in 0,1,2) { foreach ($big5 in 0,1) { ,@($custom,$big5,0) } }) + ,@(1,0,1)
    foreach ($setting in $settings) { for ($shard = 0; $shard -lt $shards; ++$shard) { foreach ($variant in 'before','after') {
        $custom,$big5,$sort = $setting
        $name = "custom$custom-big5$big5-sort$sort-part$shard"
        $root = "$work\profiles\$variant-$name"
        New-Item -ItemType Directory "$root\AppData\Roaming\DIME","$root\AppData\Local\DIME" -Force | Out-Null
        Copy-Item "$repo\installer\lime.db" "$root\AppData\Local\DIME"
        if ($custom) { Copy-Item "$work\DAYI-CUSTOM.cin" "$root\AppData\Roaming\DIME" }
        while (@($jobs | Where-Object { !$_.Process.HasExited }).Count -ge $limit) { Start-Sleep -Milliseconds 200 }
        $process = Invoke-Client "$work\$variant\dayi_parity.exe" $root @('dump',"$work\$variant-$name.txt","$custom","$big5","$sort","$work\inputs-$shard.txt")
        $jobs += [pscustomobject]@{ Name = $name; Variant = $variant; Process = $process; Root = $root }
    }}}
    $failed = 0
    foreach ($job in $jobs) {
        $text = $job.Process.StandardOutput.ReadToEnd().Trim()
        $job.Process.WaitForExit()
        if ($job.Process.ExitCode) { throw "$($job.Variant) $($job.Name) failed with exit code $($job.Process.ExitCode)." }
        if ($job.Variant -eq 'after') {
            # A missing table means that the client used the scan and did not test the database.
            $rows = & python -c "import sqlite3,sys;print(sqlite3.connect(sys.argv[1]).execute('select count(*) from dayi').fetchone()[0])" "$($job.Root)\AppData\Local\DIME\lime.db"
            if ($LASTEXITCODE -or [int]$rows -lt 1) { throw "$($job.Name) did not generate the dayi table." }
            $same = (Get-FileHash "$work\before-$($job.Name).txt").Hash -eq (Get-FileHash "$work\after-$($job.Name).txt").Hash
            if (!$same) { $failed++ }
            Write-Output "$($job.Name): $text dayi_rows=$rows $(if ($same) { 'identical' } else { 'DIFFERENT' })"
            if (!$same) {
                $a = [IO.File]::ReadAllLines("$work\before-$($job.Name).txt"); $b = [IO.File]::ReadAllLines("$work\after-$($job.Name).txt")
                for ($i = 0; $i -lt $a.Count; ++$i) { if ($a[$i] -cne $b[$i]) { Write-Output "before $($a[$i])"; Write-Output "after  $($b[$i])"; break } }
            }
        }
    }
    if ($failed) { throw "$failed configurations differ." }
} finally {
    if (Test-Path "$work\baseline") { git -C $repo worktree remove --force "$work\baseline" }
    Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
}
