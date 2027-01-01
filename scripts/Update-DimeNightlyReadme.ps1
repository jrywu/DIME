# Writes the section of the DIME 2.0 nightly build into a README.md.
#
# Purpose: build_dime2.yml uses it for README.md on jrywu/dime-2.0 and on master.
# The section is between <!-- DIME2_NIGHTLY_START --> and <!-- DIME2_NIGHTLY_END -->. The script replaces it when
# the markers exist. It inserts it when they are missing. It changes no byte outside the section. The BOM and the
# line ends of the file stay.
#
# With -Version, the section also gives the commits of the package (manifest.json of the run), the test status and
# the known issues (docs/DIME2_NIGHTLY_KNOWN_ISSUES.md), and links to the package files in the commit that holds them.
# The script stops when the file of the known issues names another source commit.
#
# Usage:
#   master:         ./scripts/Update-DimeNightlyReadme.ps1 -ReadmePath README.md -Version 2.0.950.0101 `
#                     -Date 2027-01-01 -ChecksumPath SHA256SUMS -ManifestPath manifest.json `
#                     -PackageCommit <commit> -NotesPath docs/DIME2_NIGHTLY_KNOWN_ISSUES.md
#   jrywu/dime-2.0: add -Dime2Branch. The section takes the place of the development section and has its
#                   DOWNLOAD and CHECKSUM markers, which deploy-wix-installer.ps1 and new_release.yml need.
#                   Without -Version, the section says that no nightly build is there yet.
[CmdletBinding()]
param(
    [Parameter(Mandatory)] [string] $ReadmePath,
    [string] $Version = '',
    [string] $Date = '',
    [string] $ChecksumPath = '',
    [string] $ManifestPath = '',
    [string] $PackageCommit = '',
    [string] $NotesPath = '',
    [switch] $Dime2Branch
)

$ErrorActionPreference = 'Stop'
$names = 'DIME-Universal.exe', 'DIME-Universal.zip', 'DIME-64bit.msi', 'DIME-32bit.msi'
$repo = 'https://github.com/jrywu/DIME'

# The "- " lines below the heading, with a link for each issue number.
function Get-NotesList([string[]] $notes, [string] $heading) {
    $inside = $false
    $items = foreach ($line in $notes) {
        if ($line -match '^##\s') { $inside = $line.Trim() -eq "## $heading" }
        elseif ($inside -and $line.StartsWith('- ')) {
            '   ' + [regex]::Replace($line.TrimEnd(), '#(\d+)', "[#`$1]($repo/issues/`$1)")
        }
    }
    if (-not $items) { throw "$NotesPath has no items below '## $heading'." }
    return $items
}

$hashes = @{}
if ($Version) {
    if (-not $Date -or -not $ChecksumPath) { throw '-Version needs -Date and -ChecksumPath.' }
    foreach ($line in Get-Content -LiteralPath $ChecksumPath) {
        if ($line -match '^([0-9A-Fa-f]{64})\s+(\S+)$') { $hashes[$Matches[2]] = $Matches[1].ToUpperInvariant() }
    }
    foreach ($name in $names) { if (-not $hashes[$name]) { throw "$ChecksumPath has no SHA-256 for $name." } }

    if (-not $ManifestPath -or -not $PackageCommit -or -not $NotesPath) { throw '-Version needs -ManifestPath, -PackageCommit, and -NotesPath.' }
    $manifest = Get-Content -Raw -LiteralPath $ManifestPath | ConvertFrom-Json
    $source = [string] $manifest.dimeCommit
    $limeCore = [string] $manifest.limeCoreCommit
    foreach ($commit in $source, $limeCore, $PackageCommit) {
        if ($commit -notmatch '^[0-9a-f]{40}$') { throw "'$commit' is not a full commit hash." }
    }
    $notes = @(Get-Content -LiteralPath $NotesPath -Encoding utf8)
    if (-not ($notes -match "^適用原始碼：$source\s*$")) { throw "$NotesPath is not for the source commit $source. Update it first." }
    $status = @(Get-NotesList $notes '測試狀態')
    $issues = @(Get-NotesList $notes '已知問題')
    $base = "$repo/raw/$PackageCommit/installer"
}

$path = (Resolve-Path -LiteralPath $ReadmePath).ProviderPath
$bytes = [IO.File]::ReadAllBytes($path)
$bom = $bytes.Length -ge 3 -and $bytes[0] -eq 0xEF -and $bytes[1] -eq 0xBB -and $bytes[2] -eq 0xBF
$utf8 = [Text.UTF8Encoding]::new($false, $true)
$offset = if ($bom) { 3 } else { 0 }
$text = $utf8.GetString($bytes, $offset, $bytes.Length - $offset)
$eol = if ($text.Contains("`r`n")) { "`r`n" } else { "`n" }

$title = '最新 DIME 2.0 夜間建置 (nightly build pre-release)'
$title += if ($Version) { " $Version" } else { '（尚未發布）' }
$updated = if ($Version) { " (更新日期: $Date)" } else { '' }

$section = [Collections.Generic.List[string]]::new()
function Add-Line([string[]] $lines) { foreach ($l in $lines) { $section.Add($l) } }
function Add-Marker([string] $name) { if ($Dime2Branch) { $section.Add("   <!-- $name -->") } }

Add-Line '   <!-- DIME2_NIGHTLY_START -->'
Add-Marker 'DOWNLOAD_START'
Add-Line '     <details>', "     <summary><b>$title$updated</b></summary>"
Add-Marker 'DOWNLOAD_END'
Add-Line '', ('   這是未經簽章的測試版本，適用 Windows 10 以上版本。安裝前請先備份 `%APPDATA%\DIME` 和 `%LOCALAPPDATA%\DIME`。所有問題回報請見 [GitHub](https://github.com/jrywu/DIME/issues)。'), ''
if ($Version) {
    Add-Line "   原始碼：DIME [$($source.Substring(0, 8))]($repo/commit/$source)、lime-core [$($limeCore.Substring(0, 8))](https://github.com/jrywu/lime-core/commit/$limeCore)", ''
    Add-Line "   [DIME-Universal.zip]($base/DIME-Universal.zip)",
             '     （單一安裝檔同時支援 x86/x64/ARM64 三種平台，安裝程式會自動偵測並安裝對應檔案）',
             '',
             '   或依您的平台下載對應的 MSI 安裝檔：',
             '',
             '   | 檔案 | 支援平台 |',
             '   |------|----------|',
             "   | [DIME-64bit.msi]($base/DIME-64bit.msi) | Windows x64/ARM64 (64位元) |",
             "   | [DIME-32bit.msi]($base/DIME-32bit.msi) | Windows x86（32位元） |",
             ''
    Add-Line '   **測試狀態與限制**', ''
    Add-Line $status
    Add-Line '', '   **已知問題**', ''
    Add-Line $issues
    Add-Line ''
}
Add-Line '   </details>', ''
Add-Marker 'CHECKSUM_START'
Add-Line '     <details>', "     <summary><b>$title SHA-256 CHECKSUM$updated</b></summary>", '',
         '    | 檔案 | SHA-256 CHECKSUM |', '    |------|----------------|'
if ($Version) { foreach ($name in $names) { Add-Line ('    | {0} | `{1}` |' -f $name, $hashes[$name]) } }
Add-Line ''
Add-Marker 'CHECKSUM_END'
Add-Line '     </details>', '   <!-- DIME2_NIGHTLY_END -->'

# Each element of $lines keeps its own line end, so the join gives the same bytes again.
$lines = [Collections.Generic.List[string]]::new()
foreach ($m in [regex]::Matches($text, '[^\n]*\n|[^\n]+$')) { $lines.Add($m.Value) }
$block = [Collections.Generic.List[string]]::new()
foreach ($l in $section) { $block.Add($l + $eol) }

function Find-Line([string] $pattern, [int] $from = 0) {
    for ($i = $from; $i -lt $lines.Count; $i++) { if ($lines[$i] -match $pattern) { return $i } }
    return -1
}
function Get-Marker([string] $name) { "^\s*<!-- $name -->\s*$" }
# The lines from <name>_START to the first </details> after <name>_END.
function Find-DevelopmentBlock([string] $name) {
    $start = Find-Line (Get-Marker "${name}_START")
    $end = if ($start -ge 0) { Find-Line (Get-Marker "${name}_END") $start } else { -1 }
    $close = if ($end -ge 0) { Find-Line '^\s*</details>\s*$' $end } else { -1 }
    if ($close -lt 0) { throw "$ReadmePath has no complete $name block." }
    return $start, $close
}

$first = Find-Line (Get-Marker 'DIME2_NIGHTLY_START')
if ($first -ge 0) {
    $last = Find-Line (Get-Marker 'DIME2_NIGHTLY_END') $first
    if ($last -lt 0) { throw "$ReadmePath has DIME2_NIGHTLY_START without DIME2_NIGHTLY_END." }
    $lines.RemoveRange($first, $last - $first + 1)
    $lines.InsertRange($first, $block)
} elseif ($Dime2Branch) {
    $download = Find-DevelopmentBlock 'DOWNLOAD'
    $checksum = Find-DevelopmentBlock 'CHECKSUM'
    if ($checksum[0] -le $download[1]) { throw "$ReadmePath has the CHECKSUM block before the end of the DOWNLOAD block." }
    # The later block first, so the numbers of the earlier block stay correct.
    $lines.RemoveRange($checksum[0], $checksum[1] - $checksum[0] + 1)
    $lines.RemoveRange($download[0], $download[1] - $download[0] + 1)
    $lines.InsertRange($download[0], $block)
} else {
    $download = Find-DevelopmentBlock 'DOWNLOAD'
    $block.Insert(0, $eol)
    $lines.InsertRange($download[1] + 1, $block)
}

$out = $utf8.GetBytes(($lines -join ''))
if ($bom) { $out = [byte[]](0xEF, 0xBB, 0xBF) + $out }
[IO.File]::WriteAllBytes($path, $out)
