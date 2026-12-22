# Measure the Dayi shortcut import time, memory use and lookup latency before and after the change.
#
# Create the package folder with scripts\compare_dayi_shortcuts.ps1 -Package <folder>.
# Copy the folder to the test VM. Run this script in the copy. It uses temporary profiles
# in the package folder. Windows PowerShell 5.1 or later is sufficient.
#
# Use: measure_dayi_shortcuts.ps1 [-Runs 10]
# Output: results.csv with one row for each process, and a table of median values.
#   new        The profile folder is empty. DIME copies the seed.
#   existing   The profile has lime.db without the dayi table.
#   reuse      The profile has the generated table.
param([int]$Runs = 10)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$rows = @()
$saved = @{}
$names = 'USERPROFILE','APPDATA','LOCALAPPDATA','ProgramW6432','ProgramFiles'
foreach ($name in $names) { $saved[$name] = [Environment]::GetEnvironmentVariable($name) }
try {
    for ($run = 0; $run -le $Runs; ++$run) {
        # Alternate the order so that background load affects both variants.
        $variants = if ($run % 2) { 'after','before' } else { 'before','after' }
        foreach ($variant in $variants) {
            $user = Join-Path $root "profile-$variant"
            foreach ($state in 'new','existing','reuse') {
                if ($state -ne 'reuse') {
                    if (Test-Path $user) { Remove-Item $user -Recurse -Force }
                    New-Item -ItemType Directory "$user\AppData\Roaming\DIME","$user\AppData\Local" -Force | Out-Null
                    Copy-Item "$root\programs\Windows NT\TableTextService\TableTextServiceDaYi.txt" "$user\AppData\Roaming\DIME"
                    if ($state -eq 'existing') {
                        New-Item -ItemType Directory "$user\AppData\Local\DIME" | Out-Null
                        Copy-Item "$root\programs\DIME\lime.db" "$user\AppData\Local\DIME"
                    }
                }
                $env:USERPROFILE = $user
                $env:APPDATA = "$user\AppData\Roaming"
                $env:LOCALAPPDATA = "$user\AppData\Local"
                $env:ProgramW6432 = "$root\programs"
                $env:ProgramFiles = "$root\programs"
                $output = & "$root\$variant.exe" bench "$root\shortcut-codes.txt"
                $code = $LASTEXITCODE
                foreach ($name in $names) { [Environment]::SetEnvironmentVariable($name, $saved[$name]) }
                if ($code) { throw "$variant $state failed with exit code $code" }
                if ($run -eq 0) { continue } # The first round warms the file cache.
                $row = [ordered]@{ run = $run; variant = $variant; state = $state }
                foreach ($line in $output) { $pair = $line.Split('='); $row[$pair[0]] = [double]$pair[1] }
                $rows += [pscustomobject]$row
            }
        }
    }
} finally {
    foreach ($name in $names) { [Environment]::SetEnvironmentVariable($name, $saved[$name]) }
    foreach ($variant in 'before','after') { Remove-Item (Join-Path $root "profile-$variant") -Recurse -Force -ErrorAction SilentlyContinue }
}
$rows | Export-Csv (Join-Path $root 'results.csv') -NoTypeInformation -Encoding UTF8
$metrics = $rows[0].PSObject.Properties.Name | Where-Object { $_ -notin 'run','variant','state' }
foreach ($group in $rows | Group-Object state,variant) {
    foreach ($metric in $metrics) {
        $values = @($group.Group.$metric | Sort-Object)
        '{0,-18} {1,-24} median {2,12:N2}  min {3,12:N2}  max {4,12:N2}' -f $group.Name, $metric,
            $values[[int][Math]::Floor($values.Count / 2)], $values[0], $values[-1]
    }
}
