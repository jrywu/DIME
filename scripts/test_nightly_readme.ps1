# Tests scripts/Update-DimeNightlyReadme.ps1 with sample files in %TEMP%. It opens no window.
# Usage: ./scripts/test_nightly_readme.ps1
$ErrorActionPreference = 'Stop'
$script = Join-Path $PSScriptRoot 'Update-DimeNightlyReadme.ps1'
$work = Join-Path ([IO.Path]::GetTempPath()) "dime_nightly_readme_$PID"
New-Item -ItemType Directory -Force $work | Out-Null
$failed = 0

function Assert([bool] $ok, [string] $name) {
    if ($ok) { Write-Host "PASS $name" } else { Write-Host "FAIL $name"; $script:failed++ }
}
function New-Sums([char] $digit) {
    $file = Join-Path $work "SHA256SUMS_$digit"
    'DIME-Universal.exe', 'DIME-Universal.zip', 'DIME-64bit.msi', 'DIME-32bit.msi' |
        ForEach-Object { "$([string]::new($digit, 64))  $_" } | Set-Content -LiteralPath $file
    return $file
}
$sample = @(
    '# T', '', '   <!-- DOWNLOAD_START -->     ', '     <details>', '     <summary><b>OLD</b></summary>',
    '   <!-- DOWNLOAD_END -->', '   old link', '', '   </details>', '', '2. step', '',
    '   <!-- CHECKSUM_START -->', '     <details>', '    | old |', '   <!-- CHECKSUM_END -->', '     </details>', '   end  ')

function New-Readme([string] $eol, [bool] $bom) {
    $file = Join-Path $work 'README.md'
    [IO.File]::WriteAllText($file, ($sample -join $eol), [Text.UTF8Encoding]::new($bom))
    return $file
}
function Read-Raw($file) { [Text.Encoding]::UTF8.GetString([IO.File]::ReadAllBytes($file)) }
function Remove-Section([string] $s) {
    [regex]::Replace($s, '(?s)[ ]*<!-- DIME2_NIGHTLY_START -->.*?<!-- DIME2_NIGHTLY_END -->\r?\n', '')
}

try {
    $a = New-Sums 'a'
    $b = New-Sums 'b'
    foreach ($case in @(@("`r`n", $true), @("`n", $false))) {
        $eol, $bom = $case
        $label = if ($bom) { 'CRLF+BOM' } else { 'LF' }
        foreach ($dime2 in $false, $true) {
            $mode = if ($dime2) { "$label dime-2.0" } else { "$label master" }
            $f = New-Readme $eol $bom
            $before = Read-Raw $f
            & $script -ReadmePath $f -Version 2.0.1.0101 -Date 2027-01-01 -ChecksumPath $a -Dime2Branch:$dime2
            $one = Read-Raw $f
            $raw = [IO.File]::ReadAllBytes($f)
            Assert (($raw[0] -eq 0xEF) -eq $bom) "$mode keeps the BOM state"
            Assert (($one -match "(?<!`r)`n") -ne ($eol -eq "`r`n")) "$mode keeps the line ends"
            Assert ($one.Contains('2.0.1.0101') -and $one.Contains('A' * 64)) "$mode inserts the values"
            Assert (-not $one.Contains('只通過自動測試')) "$mode does not say that only automatic tests passed"
            Assert ($one.Contains('](https://github.com/jrywu/DIME/issues)')) "$mode links to the known issues"
            if ($dime2) {
                Assert (-not $one.Contains('OLD') -and -not $one.Contains('old link') -and -not $one.Contains('| old |')) "$mode replaces the development section"
                Assert (([regex]::Matches($one, 'DOWNLOAD_START').Count -eq 1) -and ([regex]::Matches($one, 'CHECKSUM_START').Count -eq 1)) "$mode keeps one marker pair of each kind"
            } else {
                Assert ((Remove-Section $one).Replace("$eol$eol$eol", "$eol$eol") -ceq $before) "$mode leaves the other text"
                $at = $one.IndexOf("$eol   <!-- DIME2_NIGHTLY_START")
                $end = $one.IndexOf('DIME2_NIGHTLY_END -->') + 'DIME2_NIGHTLY_END -->'.Length + $eol.Length
                Assert (($one.Substring(0, $at) + $one.Substring($end)) -ceq $before) "$mode is byte-exact outside the section"
                Assert ([regex]::Matches($one, '<!-- (DOWNLOAD|CHECKSUM)_START').Count -eq 2) "$mode adds no old marker"
            }
            & $script -ReadmePath $f -Version 2.0.2.0102 -Date 2027-01-02 -ChecksumPath $b -Dime2Branch:$dime2
            $two = Read-Raw $f
            $expected = $one.Replace('2.0.1.0101', '2.0.2.0102').Replace('2027-01-01', '2027-01-02').Replace('A' * 64, 'B' * 64)
            Assert ($two -ceq $expected) "$mode second run changes only the values"
        }
    }

    $f = New-Readme "`n" $false
    & $script -ReadmePath $f -Dime2Branch
    $text = Read-Raw $f
    Assert ($text.Contains('尚未發布') -and -not $text.Contains('/raw/')) 'no version: no download link'

    # The sed and grep commands of new_release.yml keep only the table. The same selection here:
    & $script -ReadmePath $f -Version 2.0.1.0101 -Date 2027-01-01 -ChecksumPath $a -Dime2Branch
    $text = Read-Raw $f
    $inside = [regex]::Match($text, '(?s)<!-- CHECKSUM_START -->\n(.*?)\n\s*<!-- CHECKSUM_END -->').Groups[1].Value
    $rows = @($inside -split "`n" | Where-Object { $_ -notmatch '最新開發版本|<details|</details|<summary|</summary|^\s*$' })
    Assert ($rows.Count -eq 6 -and -not ($rows | Where-Object { $_ -notmatch '^\s*\|' })) 'new_release.yml gets only the table'

    # The two replacements of deploy-wix-installer.ps1 find their markers.
    Assert ($text -match '(?s)(   <!-- DOWNLOAD_START -->).*?(   <!-- DOWNLOAD_END -->)' -and
            $text -match '(?s)(   <!-- CHECKSUM_START -->).*?(   <!-- CHECKSUM_END -->)') 'deploy-wix-installer.ps1 finds its markers'

    foreach ($bad in @('no markers here', "   <!-- DIME2_NIGHTLY_START -->`n")) {
        [IO.File]::WriteAllText($f, $bad)
        $threw = $false
        try { & $script -ReadmePath $f -Version 2.0.1.0101 -Date 2027-01-01 -ChecksumPath $a } catch { $threw = $true }
        Assert ($threw -and (Read-Raw $f) -ceq $bad) 'a bad README stops the script and stays'
    }
} finally {
    Remove-Item -Recurse -Force -LiteralPath $work
}
if ($failed) { Write-Host "$failed test(s) failed."; exit 1 }
Write-Host 'All tests passed.'
exit 0
