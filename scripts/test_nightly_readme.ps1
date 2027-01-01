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

$source = '1' * 40
$limeCore = '2' * 40
$package = '3' * 40
$manifest = Join-Path $work 'manifest.json'
$notesFile = Join-Path $work 'notes.md'
@{ dimeCommit = $source; limeCoreCommit = $limeCore } | ConvertTo-Json | Set-Content -LiteralPath $manifest
'# n', '- developer note', "適用原始碼：$source", '## 測試狀態', '', '- 只有 #288、#289 失敗。', '## 已知問題', '- #296 甲', '- #154 #155 乙' |
    Set-Content -LiteralPath $notesFile -Encoding utf8BOM
$extra = @{ ManifestPath = $manifest; PackageCommit = $package; NotesPath = $notesFile }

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
            & $script -ReadmePath $f -Version 2.0.1.0101 -Date 2027-01-01 -ChecksumPath $a @extra -Dime2Branch:$dime2
            $one = Read-Raw $f
            $raw = [IO.File]::ReadAllBytes($f)
            Assert (($raw[0] -eq 0xEF) -eq $bom) "$mode keeps the BOM state"
            Assert (($one -match "(?<!`r)`n") -ne ($eol -eq "`r`n")) "$mode keeps the line ends"
            Assert ($one.Contains('2.0.1.0101') -and $one.Contains('A' * 64)) "$mode inserts the values"
            Assert (-not $one.Contains('只通過自動測試')) "$mode does not say that only automatic tests passed"
            Assert ($one.Contains('](https://github.com/jrywu/DIME/issues)')) "$mode links to the known issues"
            Assert ($one.Contains("[11111111](https://github.com/jrywu/DIME/commit/$source)") -and
                    $one.Contains("[22222222](https://github.com/jrywu/lime-core/commit/$limeCore)")) "$mode links the source commits"
            Assert (([regex]::Matches($one, "/raw/$package/installer/DIME-").Count -eq 3) -and -not $one.Contains('refs/heads')) "$mode pins the three package links"
            $inDetails = $one.Substring(0, $one.IndexOf('</details>', $one.IndexOf('DIME2_NIGHTLY_START')))
            foreach ($number in 288, 289, 296, 154, 155) {
                Assert ($inDetails.Contains("[#$number](https://github.com/jrywu/DIME/issues/$number)")) "$mode links issue $number in the collapsed part"
            }
            Assert (-not $one.Contains('developer note')) "$mode copies only the two lists"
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
            & $script -ReadmePath $f -Version 2.0.2.0102 -Date 2027-01-02 -ChecksumPath $b @extra -Dime2Branch:$dime2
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
    & $script -ReadmePath $f -Version 2.0.1.0101 -Date 2027-01-01 -ChecksumPath $a @extra -Dime2Branch
    $text = Read-Raw $f
    $inside = [regex]::Match($text, '(?s)<!-- CHECKSUM_START -->\n(.*?)\n\s*<!-- CHECKSUM_END -->').Groups[1].Value
    $rows = @($inside -split "`n" | Where-Object { $_ -notmatch '最新開發版本|<details|</details|<summary|</summary|^\s*$' })
    Assert ($rows.Count -eq 6 -and -not ($rows | Where-Object { $_ -notmatch '^\s*\|' })) 'new_release.yml gets only the table'

    # The two replacements of deploy-wix-installer.ps1 find their markers.
    Assert ($text -match '(?s)(   <!-- DOWNLOAD_START -->).*?(   <!-- DOWNLOAD_END -->)' -and
            $text -match '(?s)(   <!-- CHECKSUM_START -->).*?(   <!-- CHECKSUM_END -->)') 'deploy-wix-installer.ps1 finds its markers'

    $f = New-Readme "`n" $false
    $before = Read-Raw $f
    foreach ($case in @(
            @{ Name = 'notes for another commit'; Change = @{ NotesPath = (Join-Path $work 'old.md') } },
            @{ Name = 'no package commit'; Change = @{ PackageCommit = '' } },
            @{ Name = 'notes without issues'; Change = @{ NotesPath = (Join-Path $work 'empty.md') } })) {
        (Get-Content -LiteralPath $notesFile) -replace $source, ('4' * 40) | Set-Content (Join-Path $work 'old.md') -Encoding utf8BOM
        Get-Content -LiteralPath $notesFile | Where-Object { $_ -notmatch '^- #(296|154)' } | Set-Content (Join-Path $work 'empty.md') -Encoding utf8BOM
        $arguments = $extra.Clone()
        foreach ($key in $case.Change.Keys) { $arguments[$key] = $case.Change[$key] }
        $threw = $false
        try { & $script -ReadmePath $f -Version 2.0.1.0101 -Date 2027-01-01 -ChecksumPath $a @arguments -Dime2Branch } catch { $threw = $true }
        Assert ($threw -and (Read-Raw $f) -ceq $before) "$($case.Name) stops the script, and README stays"
    }

    # The file in the repository renders.
    $real = Join-Path $PSScriptRoot '..\docs\DIME2_NIGHTLY_KNOWN_ISSUES.md'
    $commit = [regex]::Match((Get-Content -Raw -LiteralPath $real), '適用原始碼：([0-9a-f]{40})').Groups[1].Value
    @{ dimeCommit = $commit; limeCoreCommit = $limeCore } | ConvertTo-Json | Set-Content -LiteralPath $manifest
    $f = New-Readme "`n" $false
    & $script -ReadmePath $f -Version 2.0.1.0101 -Date 2027-01-01 -ChecksumPath $a -ManifestPath $manifest -PackageCommit $package -NotesPath $real -Dime2Branch
    Assert ((Read-Raw $f).Contains('/issues/297)') -eq $false -and (Read-Raw $f).Contains('/issues/296)')) 'the repository file renders'

    foreach ($bad in @('no markers here', "   <!-- DIME2_NIGHTLY_START -->`n")) {
        [IO.File]::WriteAllText($f, $bad)
        $threw = $false
        try { & $script -ReadmePath $f -Version 2.0.1.0101 -Date 2027-01-01 -ChecksumPath $a @extra } catch { $threw = $true }
        Assert ($threw -and (Read-Raw $f) -ceq $bad) 'a bad README stops the script and stays'
    }
} finally {
    Remove-Item -Recurse -Force -LiteralPath $work
}
if ($failed) { Write-Host "$failed test(s) failed."; exit 1 }
Write-Host 'All tests passed.'
exit 0
