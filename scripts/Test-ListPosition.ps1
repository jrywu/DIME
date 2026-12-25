# Compare the place of the DIME windows with two DLL files (issue #162).
#
# Purpose: type at the corners and the edges of each monitor with real keys, with the horizontal and the vertical list and several
# font sizes, and count the windows that leave the work area or cover the text line.
#
# Use, only in a disposable Windows VM with an interactive desktop and an installed DIME:
#   scripts\Test-ListPosition.ps1 -Program <ListPositionTyping.exe> -Before <DIME.dll> -After <DIME.dll> -OutDir <folder>
#       [-FontSizes 12,24,40]
# Compile the program from scripts\ListPositionTyping.cs with scripts\ListPositionTyping.manifest.
# The script changes ArrayConfig.ini and PhoneConfig.ini of DIME and puts the earlier files back at the end.
# The folder gets the pictures and one text file for each run. The exit code is the number of errors with -After.
param(
    [Parameter(Mandatory)][string]$Program,
    [Parameter(Mandatory)][string]$Before,
    [Parameter(Mandatory)][string]$After,
    [Parameter(Mandatory)][string]$OutDir,
    [int[]]$FontSizes = (12, 24, 40)
)
$ErrorActionPreference = 'Stop'
New-Item -ItemType Directory -Force $OutDir | Out-Null
$OutDir = (Resolve-Path $OutDir).Path
$roaming = "$env:APPDATA\DIME"
$configs = 'ArrayConfig.ini', 'PhoneConfig.ini'
$root = Join-Path $env:TEMP "dime-position-$PID"
New-Item -ItemType Directory -Force $roaming, "$root\old" | Out-Null
foreach ($name in $configs) { if (Test-Path "$roaming\$name") { Copy-Item "$roaming\$name" "$root\old" } }
# Symbols with several pages, a word with associated phrases, smart selection, and the notification of the mode.
$sets = "symbols`tarray`tw 1 + DOWN +", "phrases`tarray`tl o SPACE +", "smart`tphonetic`ts u 3 DOWN +", "mode`tarray`tSHIFT + SHIFT"
[IO.File]::WriteAllLines("$root\sets.txt", [string[]]$sets)
$errors = 0
try {
    foreach ($version in 'before', 'after') {
        New-Item -ItemType Directory -Force "$root\$version" | Out-Null
        Copy-Item -LiteralPath $Program "$root\$version\ListPositionTyping.exe"
        Copy-Item -LiteralPath $(if ($version -eq 'before') { $Before } else { $After }) "$root\$version\DIME.dll"
        foreach ($horizontal in 1, 0) {
            foreach ($size in $FontSizes) {
                foreach ($name in $configs) {
                    [IO.File]::WriteAllText("$roaming\$name", "[Config]`r`nHorizontalCandidate = $horizontal`r`nFontSize = $size`r`nMakePhrase = 1`r`nDoBeep = 0`r`n", [Text.Encoding]::Unicode)
                }
                $run = '{0}-{1}-{2}' -f $version, $(if ($horizontal) { 'horizontal' } else { 'vertical' }), $size
                $process = Start-Process "$root\$version\ListPositionTyping.exe" -Wait -PassThru -ArgumentList "`"$OutDir`"", $run, "`"$root\sets.txt`""
                "$run`: $($process.ExitCode) windows with a wrong place"
                if ($version -eq 'after') { $errors += $process.ExitCode }
            }
        }
    }
} finally {
    foreach ($name in $configs) {
        Remove-Item "$roaming\$name" -ErrorAction SilentlyContinue
        if (Test-Path "$root\old\$name") { Copy-Item "$root\old\$name" $roaming }
    }
    Remove-Item -Recurse -Force $root -ErrorAction SilentlyContinue
}
exit $errors
