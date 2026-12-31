# 將九份來源文件合併為安裝版的 Phrase-LICENSE.txt。獨立散布的來源檔不變。
# 直接建置 MSI 時，先以 -OutputPath 指定新的暫存檔，再將其完整路徑傳給 WiX 的 DimeNotice。
# -HashOnly 只計算同一份安裝文件的 SHA-256。
# lime-core 版本依序取自 -CoreRevision、installer/lime-core-revision.txt、Git。
# 沒有 Git 資料的原始碼副本必須用前兩者之一提供 40 位數的提交編號。
[CmdletBinding()]
param(
    [Parameter(Mandatory, ParameterSetName='File')][string]$OutputPath,
    [Parameter(Mandatory, ParameterSetName='Hash')][switch]$HashOnly,
    [string]$CoreRevision
)
$ErrorActionPreference = 'Stop'

function New-DimeNoticeBytes([string]$Root, [string]$CoreRevision) {
    if ($CoreRevision -notmatch '^[a-f0-9]{40}$') { throw '無法確認 lime-core 版本。' }
    $sections = [ordered]@{
        'DIME 程式' = 'LICENSE.md'
        'lime-core' = 'src/rust/LICENSE'
        'Microsoft 輸入法範例程式' = 'installer/Microsoft-SampleIME-LICENSE.txt'
        '智慧選字、碼表與備份功能' = 'installer/Phrase-LICENSE.txt'
        '表情符號' = 'installer/Emoji-LICENSE.txt'
        'GPL 第 3 版' = 'installer/GPL-3.0.txt'
        'lime-core 第三方聲明' = 'src/rust/THIRD_PARTY_NOTICES.md'
        '備份用聯想詞資料與例句作者' = 'src/rust/src/merge/related_d9466e7_LICENSE.txt'
        'Rust 標準函式庫' = 'installer/Rust-Runtime-LICENSE.txt'
    }
    $utf8 = [Text.UTF8Encoding]::new($true, $true)
    $parts = foreach ($section in $sections.Keys) {
        $path = $sections[$section]
        $text = [IO.File]::ReadAllText((Join-Path $Root $path), $utf8)
        if ([string]::IsNullOrWhiteSpace($text)) { throw "空白的授權文件：$path" }
        # 僅調整封裝後的檔案指引。保留各來源的署名、條款及修改紀錄。
        if ($path -eq 'installer/Phrase-LICENSE.txt') {
            foreach ($name in 'GPL-3.0.txt', 'Emoji-LICENSE.txt') {
                $text = $text.Replace("同一資料夾的 $name", "本文件的「installer/$name」一節")
            }
        } elseif ($path -eq 'src/rust/THIRD_PARTY_NOTICES.md') {
            $url = "https://github.com/jrywu/lime-core/blob/$CoreRevision/"
            $text = $text -replace '\]\(((?:src|scripts|txt)/[^)]+)\)', ('](' + $url + '$1)')
            if ($text -match '\]\((?!https?://)') { throw '請核對核心聲明的相對連結。' }
        } elseif ($path -like '*/related_d9466e7_LICENSE.txt') {
            # 例句作者名單就在本節，不使用網址。
            $text = $text -replace 'https://github\.com/jrywu/DIME/blob/[^/\s]+/docs/TATOEBA_CONTRIBUTORS\.txt', '見本節的「Tatoeba 例句作者名單」'
            if ($text -notmatch '(?m)^Tatoeba 例句作者名單') { throw "缺少例句作者名單：$path" }
        }
        "===== $section | $path ====="
        $text.Replace("`r`n", "`n").Replace("`n", "`r`n")
    }
    $body = $parts -join "`r`n`r`n"
    if ($body -match 'TATOEBA_CONTRIBUTORS') { throw '授權文件仍指向套件以外的例句作者名單。' }
    return ,([byte[]]($utf8.GetPreamble() + $utf8.GetBytes($body)))
}

$root = Split-Path -Parent $PSScriptRoot
$given = $CoreRevision
$recorded = Join-Path $root 'installer/lime-core-revision.txt'
if (!$given -and (Test-Path -LiteralPath $recorded -PathType Leaf)) {
    $given = [IO.File]::ReadAllText($recorded).Trim()
}
$gitPin = $null
if (Test-Path -LiteralPath (Join-Path $root '.git')) {
    $gitPin = git -C $root rev-parse --verify HEAD:src/rust
    if ($LASTEXITCODE -ne 0) { throw '找不到 DIME 指定的 lime-core 版本。' }
    $current = git -C (Join-Path $root 'src/rust') rev-parse --verify HEAD
    if ($LASTEXITCODE -ne 0 -or $current -ne $gitPin) { throw 'lime-core 版本與 DIME 指定的版本不符。' }
    if ($given -and $given -ne $gitPin) { throw "指定的 lime-core 版本 $given 與 Git 記錄的 $gitPin 不符。" }
}
$pin = if ($given) { $given } else { $gitPin }
if (!$pin) {
    throw '沒有 Git 資料，也沒有指定 lime-core 版本。請加上 -CoreRevision <40 位數提交編號>，或建立 installer/lime-core-revision.txt。'
}
$bytes = New-DimeNoticeBytes $root $pin
if ($HashOnly) {
    $sha = [Security.Cryptography.SHA256]::Create()
    try { return [BitConverter]::ToString($sha.ComputeHash($bytes)).Replace('-', '') }
    finally { $sha.Dispose() }
}
$file = [IO.File]::Open($OutputPath, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write)
try { $file.Write($bytes, 0, $bytes.Length) }
finally { $file.Dispose() }
