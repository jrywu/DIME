# Test the version number that src\buildInfo.cmd makes, with dates in different years.
#
# The script sets DIME_BUILD_DATE only for the test process. It does not change the clock of the PC.
# It writes BuildInfo.h in a temporary folder, so src\BuildInfo.h stays the same.
# It checks that:
#   - each part of the version is in the limits of Windows Installer (255.255.65535) and of a file version (65535)
#   - a later date gives a higher version for the same commit
#   - each version is higher than the released versions, with the comparison of DIMEInstallerCA.cpp
#   - a date that is not valid stops the build
#
# Use: pwsh scripts\test_build_version.ps1
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
$folder = Join-Path ([IO.Path]::GetTempPath()) "dime-build-version-$PID"
$names = 'DIME_BUILD_DATE', 'GIT_DIR', 'NoDefaultCurrentDirectoryInExePath'
$saved = @{}
foreach ($name in $names) { $saved[$name] = [Environment]::GetEnvironmentVariable($name) }

function Get-BuildVersion([string]$Date) {
    $env:DIME_BUILD_DATE = $Date
    Remove-Item BuildInfo.h -ErrorAction SilentlyContinue
    $null = & cmd.exe /d /c (Join-Path $repo 'src\buildInfo.cmd') 2>&1
    if ($LASTEXITCODE) { return $null }
    $header = Get-Content -Raw BuildInfo.h
    $version = [regex]::Match($header, '#define BUILD_VERSION_STR "([\d.]+)"').Groups[1].Value
    $number = [regex]::Match($header, '#define BUILD_DATE_1 (\d+)').Groups[1].Value
    if ($version -notmatch '^\d+\.\d+\.\d+\.\d+$' -or $version.Split('.')[3] -ne $number) { throw "BuildInfo.h is not correct for ${Date}: $header" }
    return [version]$version
}

try {
    $env:GIT_DIR = git -C $repo rev-parse --absolute-git-dir
    New-Item -ItemType Directory $folder | Out-Null
    Push-Location $folder
    $previous = $null
    foreach ($case in @(
            @('2026-12-25', 26359), @('2026-12-31', 26365), @('2027-01-01', 27001), @('2027-12-31', 27365),
            @('2028-12-31', 28366), @('2030-06-15', 30166), @('2065-12-31', 65365))) {
        $version = Get-BuildVersion $case[0]
        if (-not $version) { throw "The version for $($case[0]) failed." }
        if ($version.Revision -ne $case[1]) { throw "The date part for $($case[0]) is $($version.Revision). Expected $($case[1])." }
        if ($version.Major -gt 255 -or $version.Minor -gt 255 -or $version.Build -gt 65535 -or $version.Revision -gt 65535) {
            throw "$version is out of the limits."
        }
        foreach ($released in '1.3.644.61231', '2.0.940.61224') {
            if ($version -le [version]$released) { throw "$version is not higher than $released." }
        }
        if ($previous -and $version -le $previous) { throw "$version is not higher than $previous." }
        $previous = $version
        Write-Host "$($case[0])  $version"
    }
    foreach ($date in '2066-01-01', '2027-02-30', 'tomorrow') {
        if (Get-BuildVersion $date) { throw "The date $date did not stop the build." }
        Write-Host "$date  stops the build"
    }
    $today = Get-BuildVersion ''
    $expected = [int]('{0:yy}{1:000}' -f (Get-Date), (Get-Date).DayOfYear)
    if ($today.Revision -ne $expected) { throw "The version of today is $today. Expected $expected." }
    Write-Host "today       $today"
    Write-Host 'PASS'
} finally {
    if ((Get-Location).Path -eq $folder) { Pop-Location }
    Remove-Item -LiteralPath $folder -Recurse -Force -ErrorAction SilentlyContinue
    foreach ($name in $names) { [Environment]::SetEnvironmentVariable($name, $saved[$name]) }
}
