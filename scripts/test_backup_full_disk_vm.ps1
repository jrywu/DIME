# Purpose: test DIMESettings --backup and --restore on a real full disk.
#
# Use this script only in a disposable virtual machine, as administrator. It makes a small
# virtual disk (volume V:) and fills it. It does not fill the disk of the machine.
# Copy DIMESettings.exe, lime.db and this script to one folder. Then run
#   powershell -ExecutionPolicy Bypass -File test_backup_full_disk_vm.ps1
#
# The script gives the profile on V: less and less free space. Each restore must be complete,
# or it must keep the old database, settings and tables. The exit code is the number of failures.
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$exe = "$here\DIMESettings.exe"
$vhd = "$here\small.vhdx"
$failures = 0
if (Test-Path 'V:\') { throw 'The drive letter V: is in use.' }

function Invoke-DiskPart($lines) {
    $file = "$here\diskpart.txt"
    Set-Content $file $lines -Encoding ASCII
    $output = diskpart /s $file
    if ($LASTEXITCODE) { throw ($output -join "`n") }
}
function Invoke-Settings($root, $arguments) {
    $start = New-Object Diagnostics.ProcessStartInfo $exe, $arguments
    $start.UseShellExecute = $false
    $start.RedirectStandardOutput = $true
    $start.EnvironmentVariables['USERPROFILE'] = $root
    $start.EnvironmentVariables['APPDATA'] = "$root\AppData\Roaming"
    $start.EnvironmentVariables['LOCALAPPDATA'] = "$root\AppData\Local"
    $process = [Diagnostics.Process]::Start($start)
    $text = $process.StandardOutput.ReadToEnd()
    $process.WaitForExit()
    $result = if ($text) { ($text | ConvertFrom-Json).result } else { '' }
    [pscustomobject]@{ Code = $process.ExitCode; Result = $result }
}
function New-TestProfile($root, $table) {
    New-Item -ItemType Directory -Force "$root\AppData\Roaming\DIME", "$root\AppData\Local\DIME" | Out-Null
    Copy-Item "$here\lime.db" "$root\AppData\Local\DIME\lime.db"
    [IO.File]::WriteAllText("$root\AppData\Roaming\DIME\Generic.cin", $table, [Text.Encoding]::Unicode)
}
function Get-State($root) {
    Get-ChildItem $root -Recurse -File | Where-Object Name -ne 'BeforeRestore.limedb' |
        ForEach-Object { "$($_.FullName) $((Get-FileHash $_.FullName).Hash)" }
}
function Assert-That($condition, $message) {
    if ($condition) { "PASS $message" } else { "FAIL $message"; $script:failures++ }
}

Invoke-DiskPart "create vdisk file=""$vhd"" maximum=120 type=expandable", "select vdisk file=""$vhd""", 'attach vdisk',
    'create partition primary', 'format fs=ntfs quick', 'assign letter=V'
try {
    New-TestProfile "$here\source" 'new table'
    # A restore changes the generation, so the restored database differs from the old one.
    $package = "$here\source.limedb"
    Assert-That ((Invoke-Settings "$here\source" "--backup ""$package"" --json").Code -eq 0) 'make a package'

    New-TestProfile 'V:\p' 'old table'
    $drive = New-Object IO.DriveInfo 'V'
    foreach ($megabytes in 1, 5, 12, 18, 22, 26, 30, 35, 40, 45, 50, 60, 70) {
        $free = $drive.AvailableFreeSpace - $megabytes * 1MB
        if ($free -gt 0) { fsutil file createnew V:\filler $free | Out-Null }
        $before = Get-State 'V:\p'
        $real = [math]::Round((New-Object IO.DriveInfo 'V').AvailableFreeSpace / 1MB, 1)
        $done = Invoke-Settings 'V:\p' "--restore ""$package"" --json"
        $after = Get-State 'V:\p'
        $same = ($before -join '|') -eq ($after -join '|')
        $table = [IO.File]::ReadAllText('V:\p\AppData\Roaming\DIME\Generic.cin')
        $good = if ($done.Code -eq 0) { $table -eq 'new table' -and !$same } else { $same -and $done.Result -eq 'disk-full' }
        Assert-That $good "$real MB free: restore result '$($done.Result)', exit code $($done.Code), old data kept: $same"
        if (Test-Path V:\filler) { Remove-Item V:\filler }
        [IO.File]::WriteAllText('V:\p\AppData\Roaming\DIME\Generic.cin', 'old table', [Text.Encoding]::Unicode)
        if (Test-Path V:\p\AppData\Local\DIME\BeforeRestore.limedb) { Remove-Item V:\p\AppData\Local\DIME\BeforeRestore.limedb }
    }

    fsutil file createnew V:\filler ((New-Object IO.DriveInfo 'V').AvailableFreeSpace - 2MB) | Out-Null
    $done = Invoke-Settings "$here\source" '--backup V:\full.limedb --json'
    Assert-That ($done.Code -eq 2 -and $done.Result -eq 'disk-full' -and !(Get-ChildItem V:\ -Filter 'full*')) "a backup to a full disk: '$($done.Result)', no file stays"
} finally {
    Invoke-DiskPart "select vdisk file=""$vhd""", 'detach vdisk'
    Remove-Item $vhd, "$here\diskpart.txt" -Force
}
"Failures: $failures"
exit $failures
