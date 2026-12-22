# Compare bpmf-ext.cin with "%sorted 1" and with "%sorted 0" in the DIME load and query code.
#
# Build DIMETests for Release x64 first, for example:
#   scripts\test_isolated_profile.ps1 -Core rust -Platforms x64 -Configurations Release
# Then run this script on an idle PC:
#   scripts\benchmark_bpmf_sorted_index.ps1 [-Rounds 5] [-MaxCpu 20]
#
# The script makes a temporary copy of the table that differs only in the sorted key.
# Each process measures one table and one character set. The order of the two tables
# alternates between rounds. The script waits while the CPU load is above -MaxCpu or a
# build or test process runs. Results go to txt\bpmf-sorted-index\.
param([int]$Rounds = 5, [int]$MaxCpu = 20, [int]$MaxWaitMinutes = 30)
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$dll = Join-Path $repo 'src\bin\x64\Release\DIMETests.dll'
if (!(Test-Path $dll)) { throw "Build DIMETests Release x64 first. Missing $dll" }
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products * -requires Microsoft.Component.MSBuild -property installationPath
$vstest = Join-Path $vs 'Common7\IDE\Extensions\TestPlatform\vstest.console.exe'

$out = Join-Path $repo ('txt\bpmf-sorted-index\' + (Get-Date -Format 'yyyyMMdd-HHmmss'))
New-Item -ItemType Directory -Path $out -Force | Out-Null
$source = Join-Path $repo 'installer\bpmf-ext.cin'
$copy = Join-Path ([IO.Path]::GetTempPath()) "DimeBench-bpmf-unsorted-$PID.cin"
$text = [IO.File]::ReadAllText($source, [Text.Encoding]::Unicode)
if ([regex]::Matches($text, "%sorted`t1").Count -ne 1) { throw 'The table must have one "%sorted 1" line.' }
[IO.File]::WriteAllText($copy, $text.Replace("%sorted`t1", "%sorted`t0"), [Text.Encoding]::Unicode)
$tables = @{ sorted = $source; unsorted = $copy }

# The hypervisor counter includes the load of virtual machines. A PC without Hyper-V uses the host counter.
$counter = '\Hyper-V Hypervisor Logical Processor(_Total)\% Total Run Time'
try { $null = Get-Counter $counter } catch { $counter = '\Processor(_Total)\% Processor Time' }
function Get-CpuLoad { [Math]::Round((Get-Counter $counter -SampleInterval 3).CounterSamples[0].CookedValue, 1) }
function Wait-Quiet {
    $deadline = (Get-Date).AddMinutes($MaxWaitMinutes)
    while ($true) {
        $busy = @(Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.Name -match '^(msbuild|cl|link|rustc|cargo|testhost.*|vstest\.console|ffmpeg|blender|before|after|.*bench.*)$' -and $_.CPU -ne $null })
        # Idle MSBuild nodes stay resident. Count only processes that use CPU time now.
        $first = @{}; foreach ($p in $busy) { $first[$p.Id] = $p.CPU }
        $load = Get-CpuLoad
        $active = @($busy | Where-Object { $_.Refresh(); !$_.HasExited -and ($_.CPU - $first[$_.Id]) -gt 0.2 })
        if ($load -le $MaxCpu -and !$active) { return $load }
        if ((Get-Date) -gt $deadline) { Write-Warning "The PC stayed busy (CPU $load%). The numbers are noisy."; return $load }
        Start-Sleep -Seconds 10
    }
}

$values = @{}
$loads = @()
try {
    for ($round = 1; $round -le $Rounds; ++$round) {
        foreach ($scope in 0,1,2) {
            $order = if ($round % 2) { 'sorted','unsorted' } else { 'unsorted','sorted' }
            foreach ($variant in $order) {
                $load = Wait-Quiet
                $loads += $load
                $result = Join-Path $out "round$round-scope$scope-$variant.csv"
                $env:DIME_BENCH_TABLE = $tables[$variant]
                $env:DIME_BENCH_OUT = $result
                $env:DIME_BENCH_SCOPE = "$scope"
                & $vstest $dll /Platform:x64 "/TestCaseFilter:Name=BenchmarkTableFromEnvironment" *> (Join-Path $out 'vstest.log')
                if ($LASTEXITCODE -or !(Test-Path $result)) { throw "Benchmark failed. Inspect $out\vstest.log" }
                foreach ($line in Get-Content $result) {
                    $split = $line.LastIndexOf(',')
                    $key = "$scope`t$variant`t$($line.Substring(0, $split))"
                    if (!$values.ContainsKey($key)) { $values[$key] = [Collections.Generic.List[double]]::new() }
                    $values[$key].Add([double]$line.Substring($split + 1))
                }
            }
        }
        Write-Output "Round $round of $Rounds complete"
    }
} finally {
    Remove-Item Env:DIME_BENCH_TABLE, Env:DIME_BENCH_OUT, Env:DIME_BENCH_SCOPE -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath $copy -Force -ErrorAction SilentlyContinue
}

function Get-Percentile($list, [double]$fraction) {
    $sorted = @($list | Sort-Object)
    $sorted[[Math]::Max(0, [int][Math]::Ceiling($fraction * $sorted.Count) - 1)]
}
# Median over the rounds for each case. Then statistics over the cases of one group.
$cases = foreach ($key in $values.Keys) {
    $scope, $variant, $metric = $key.Split("`t")
    $group, $case = $metric.Split('|', 2)
    [pscustomobject]@{ scope = [int]$scope; variant = $variant; group = $group; case = $case
        value = Get-Percentile $values[$key] 0.5 }
}
$cases | Sort-Object scope,group,case,variant | Export-Csv (Join-Path $out 'cases.csv') -Encoding utf8BOM
$rows = foreach ($set in $cases | Group-Object scope,group) {
    $scope = $set.Group[0].scope; $group = $set.Group[0].group
    $statistics = if ($set.Group[0].case) { 'median','p95','worst' } else { 'median' }
    foreach ($statistic in $statistics) {
        $row = [ordered]@{ scope = @('Standard','ExtA','ExtAB')[$scope]; metric = $group; statistic = $statistic; cases = 0 }
        foreach ($variant in 'sorted','unsorted') {
            $list = @($set.Group | Where-Object variant -eq $variant | ForEach-Object value)
            $row.cases = $list.Count
            $fraction = @{ median = 0.5; p95 = 0.95; worst = 1.0 }[$statistic]
            $row[$variant] = [Math]::Round((Get-Percentile $list $fraction), 3)
        }
        [pscustomobject]$row
    }
}
$rows | Export-Csv (Join-Path $out 'summary.csv') -Encoding utf8BOM
$rows | Format-Table -AutoSize | Out-String -Width 200
"Rounds: $Rounds. CPU load before each process: median $(Get-Percentile $loads 0.5)%, max $(Get-Percentile $loads 1.0)%."
"Results: $out"
