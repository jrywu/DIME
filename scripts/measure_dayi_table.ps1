# Measure several DIME versions of the Dayi lookup in the same session: setup time, lookup time, memory and database size.
#
#   A  25fbdaf   The shortcuts stay in memory. The database has no Dayi table.
#   B  64faca2   The database holds the generated shortcuts only.
#   C  8720e72   The database holds the full Dayi table and the shortcuts.
#   D  dca89d1   The table also has the two-key code in code3r and an index for it.
#   E  current   A user Dayi.cin also builds the table.
#   M  620f859   Version B with the exact-character rule for duplicates in wildcard lookups.
#
# Create the package folder with scripts\compare_dayi_table.ps1 -Package <folder>.
# Copy the folder to the test VM. Run this script in the copy. It uses temporary profiles
# in the package folder. Windows PowerShell 5.1 or later is sufficient.
# Do not build or render on the computer during the measurement.
#
# Use: measure_dayi_table.ps1 [-Rounds 30] [-Versions A,B,C] [-UpgradeFrom B,C] [-UserCin]
# The script changes the order of the versions in each round. It measures these profiles:
#   new        The profile folder is empty. DIME copies the seed and builds its table.
#   existing   The profile has lime.db without a dayi table. DIME builds its table.
#   ready      The profile has the table of this version. This process also runs the lookups.
#   upgrade-X  The profile has the table of version X. DIME replaces it. Use -UpgradeFrom to select X.
# -UserCin puts a user Dayi.cin in each profile and measures only the setup. The state `ready` is a later activation.
# Output: summary.csv with the count, median, 95th percentile, minimum and maximum of each metric.
# The script puts the values of all rounds together before it calculates the percentiles.
param([int]$Rounds = 30, [string[]]$Versions = @('A','B','C'), [string[]]$UpgradeFrom = @(), [switch]$UserCin)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$values = [ordered]@{}
$saved = @{}
$names = 'USERPROFILE','APPDATA','LOCALAPPDATA','ProgramW6432','ProgramFiles'
foreach ($name in $names) { $saved[$name] = [Environment]::GetEnvironmentVariable($name) }

function Add-Value([string]$Key, [double]$Value) {
    if (!$values.Contains($Key)) { $values[$Key] = New-Object System.Collections.Generic.List[double] }
    $values[$Key].Add($Value)
}

try {
    # Round 0 warms the file cache. Its values are not used.
    for ($round = 0; $round -le $Rounds; ++$round) {
        # Each version is in each position. Odd rounds use the reverse order.
        $order = @(for ($i = 0; $i -lt $Versions.Count; ++$i) { $Versions[($i + [Math]::Floor($round / 2)) % $Versions.Count] })
        if ($round % 2) { [Array]::Reverse($order) }
        foreach ($variant in $order) {
            $user = Join-Path $root "profile-$variant"
            $upgrades = @($UpgradeFrom | Where-Object { $_ -lt $variant } | ForEach-Object { "upgrade-$_" })
            foreach ($state in $upgrades + 'new','existing','ready') {
                if ($state -ne 'ready') {
                    if (Test-Path $user) { Remove-Item $user -Recurse -Force }
                    New-Item -ItemType Directory "$user\AppData\Roaming\DIME","$user\AppData\Local" -Force | Out-Null
                    Copy-Item "$root\programs\Windows NT\TableTextService\TableTextServiceDaYi.txt" "$user\AppData\Roaming\DIME"
                    if ($UserCin) { Copy-Item "$root\Dayi.cin" "$user\AppData\Roaming\DIME" }
                    if ($state -ne 'new') {
                        New-Item -ItemType Directory "$user\AppData\Local\DIME" | Out-Null
                        Copy-Item "$root\programs\DIME\lime.db" "$user\AppData\Local\DIME"
                    }
                }
                $env:USERPROFILE = $user
                $env:APPDATA = "$user\AppData\Roaming"
                $env:LOCALAPPDATA = "$user\AppData\Local"
                $env:ProgramW6432 = "$root\programs"
                $env:ProgramFiles = "$root\programs"
                # The former version builds its table first. The measurement does not include this step.
                if ($state -like 'upgrade-*') { $null = & "$root\$($state.Substring(8)).exe" setup }
                $output = if ($state -eq 'ready' -and !$UserCin) { & "$root\$variant.exe" bench "$root\bench.txt" } else { & "$root\$variant.exe" setup }
                $code = $LASTEXITCODE
                foreach ($name in $names) { [Environment]::SetEnvironmentVariable($name, $saved[$name]) }
                if ($code) { throw "$variant $state failed with exit code $code" }
                if ($round -eq 0) { continue }
                foreach ($line in $output) { $pair = $line.Split(' '); Add-Value "$state,$($pair[0]),$variant" ([double]$pair[1]) }
                # Version A does not open the database during the setup of a new profile.
                $files = @(Get-ChildItem "$user\AppData\Local\DIME\lime.db*" -ErrorAction SilentlyContinue)
                if ($files) { Add-Value "$state,database_bytes,$variant" ($files | Measure-Object Length -Sum).Sum }
            }
        }
    }
} finally {
    foreach ($name in $names) { [Environment]::SetEnvironmentVariable($name, $saved[$name]) }
    foreach ($variant in $Versions) { Remove-Item (Join-Path $root "profile-$variant") -Recurse -Force -ErrorAction SilentlyContinue }
}
$summary = foreach ($key in $values.Keys) {
    $sorted = $values[$key].ToArray()
    [Array]::Sort($sorted)
    $part = $key.Split(',')
    $n = $sorted.Count
    $median = ($sorted[[int][Math]::Floor(($n - 1) / 2)] + $sorted[[int][Math]::Floor($n / 2)]) / 2
    [pscustomobject]@{ state = $part[0]; metric = $part[1]; version = $part[2]; rounds = $Rounds; count = $n
        median = [Math]::Round($median, 3); p95 = $sorted[[int][Math]::Ceiling($n * 0.95) - 1]; min = $sorted[0]; max = $sorted[$n - 1] }
}
$summary = $summary | Sort-Object state, metric, version
$summary | Export-Csv (Join-Path $root 'summary.csv') -NoTypeInformation -Encoding UTF8
foreach ($row in $summary) {
    '{0,-9} {1,-24} {2} n={3,-6} median {4,14:N2}  p95 {5,14:N2}' -f $row.state, $row.metric, $row.version, $row.count, $row.median, $row.p95
}
