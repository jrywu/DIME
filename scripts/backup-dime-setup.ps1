# backup-dime-setup.ps1
#
# 用途：把「換新機需要的所有東西」一次收到一個資料夾，之後重灌 Windows 只要拿這個資料夾。
#       收集內容：
#         1) 最新單檔安裝檔  dist\DIME-GameMode-Setup-*.exe   （已簽章、自包含）
#         2) 個人化設定      %APPDATA%\DIME\*.ini 與自订 *.cin（排除 debug-*.txt 日誌）
#         3) 簽章憑證        CN=DIME Debug 含私鑰的 PFX ＋ 公鑰 cer
#         4) BACKUP-INFO.txt （內容清單與 SHA256，方便日後確認）
#
# 使用：
#   & E:\Code\DIME\scripts\backup-dime-setup.ps1 -BackupDir 'D:\DIME-Backup'
#   & E:\Code\DIME\scripts\backup-dime-setup.ps1 -NoPfx        # 不需要重新簽章時可跳過 PFX
#
# 提示：PFX 含私鑰，請把整個 BackupDir 放到雲端／USB，**不要** commit 進 git（*.pfx 已被 .gitignore 排除）。

param(
    [string] $BackupDir = (Join-Path ([Environment]::GetFolderPath('Desktop')) 'DIME-Backup'),
    [switch] $NoPfx,
    [string] $CertThumbprint = '1A2E872731E1BE20815FC8A154B11FB8F142465C'
)

$ErrorActionPreference = 'Stop'

$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
New-Item -ItemType Directory -Force $BackupDir | Out-Null
$BackupDir = (Resolve-Path $BackupDir).Path
$lines = @()
$lines += "DIME 遊戲模式修改版 - 備份時間：$(Get-Date -Format 'yyyy/MM/dd HH:mm:ss')"
$lines += "備份資料夾：$BackupDir"
$lines += ''

# ---------------------------------------------------------------- 1. 單檔安裝檔
$distDir = Join-Path $repoRoot 'dist'
$setup = Get-ChildItem $distDir -Filter 'DIME-GameMode-Setup-*.exe' -ErrorAction SilentlyContinue |
    Sort-Object LastWriteTime -Descending | Select-Object -First 1
if (-not $setup) {
    Write-Host "[警告] $distDir 找不到 DIME-GameMode-Setup-*.exe，先跑：scripts\build-gamemode-setup-exe.ps1" -ForegroundColor Yellow
} else {
    Copy-Item $setup.FullName (Join-Path $BackupDir $setup.Name) -Force
    $hash = (Get-FileHash (Join-Path $BackupDir $setup.Name) -Algorithm SHA256).Hash
    $lines += "[A] 安裝檔  : $($setup.Name)  $([math]::Round($setup.Length/1MB,2)) MB"
    $lines += "    SHA256  : $hash"
    Write-Host "[A] 已複製安裝檔：$($setup.Name)" -ForegroundColor Green
}

# ---------------------------------------------------------------- 2. 個人化設定與自订字典
$appDime = Join-Path $env:APPDATA 'DIME'
if (Test-Path $appDime) {
    $dest = Join-Path $BackupDir 'APPDATA-DIME'
    New-Item -ItemType Directory -Force $dest | Out-Null
    $count = 0
    Get-ChildItem $appDime -File | Where-Object { $_.Name -notlike 'debug-*' } | ForEach-Object {
        Copy-Item $_.FullName (Join-Path $dest $_.Name) -Force
        $count++
    }
    $lines += "[B] 個人設定: APPDATA-DIME\（$count 個檔案，已排除 debug-*.txt）"
    Write-Host "[B] 已複製 %APPDATA%\DIME（$count 個檔案）" -ForegroundColor Green
} else {
    $lines += '[B] 個人設定: 找不到 %APPDATA%\DIME（跳過）'
}

# ---------------------------------------------------------------- 3. 簽章憑證（含私鑰 PFX）
$lines += '[C] 簽章憑證:'
if ($NoPfx) {
    $lines += '    依指示跳過 PFX'
} else {
    $cert = Get-ChildItem "Cert:\CurrentUser\My\$CertThumbprint" -ErrorAction SilentlyContinue
    if (-not $cert) {
        $lines += "    Cert:\CurrentUser\My\$CertThumbprint 不存在（這台機器沒有簽章憑證？）"
        Write-Host "[警告] 找不到憑證 $CertThumbprint" -ForegroundColor Yellow
    } else {
        $pfxPath = Join-Path $BackupDir 'DIME-Debug.pfx'
        $pwd = Read-Host '請輸入 PFX 保護密碼（之後 Import-PfxCertificate 要用）'
        $sec = ConvertTo-SecureString $pwd -AsPlainText -Force
        Export-PfxCertificate -Cert $cert -FilePath $pfxPath -Password $sec -FriendlyName 'DIME Debug' | Out-Null
        $lines += "    PFX     : DIME-Debug.pfx（含私鑰，thumbprint $CertThumbprint）"

        $cerSrc = Join-Path $repoRoot 'scripts\DIME-Debug.cer'
        if (Test-Path $cerSrc) {
            Copy-Item $cerSrc (Join-Path $BackupDir 'DIME-Debug.cer') -Force
            $lines += '    公鑰 cer: DIME-Debug.cer（安裝檔內嵌的就是這張）'
        }
        Write-Host '[C] 已匯出 PFX 與 cer' -ForegroundColor Green
    }
}

# ---------------------------------------------------------------- 4. 說明檔與清單
$lines += ''
$lines += '換新機步驟（詳見 repo 的 MD\2026-11-29-換新機與備份步驟.md）：'
$lines += '  1. 執行 DIME-GameMode-Setup-*.exe（系統管理員）'
$lines += '  2. 重新登入或重開電腦'
$lines += '  3. 還原 APPDATA-DIME\ 到 %APPDATA%\DIME\'
$lines += '  4. Windows 設定 → 時間與語言 → 語言及地區 → 中文(繁體) → 鍵盤 → 新增：DIME 大易／DIME 注音'
$lines += '  5. 驗證：記事本打注音正常；WoW 聊天框可輸入大易／注音並選字'
$lines += ''
$lines += '要重新建置並簽章時：Import-PfxCertificate 匯入 DIME-Debug.pfx 後跑 scripts\build-gamemode-setup-exe.ps1'
Set-Content -Path (Join-Path $BackupDir 'BACKUP-INFO.txt') -Value ($lines -join "`r`n") -Encoding utf8

Write-Host ''
Write-Host "備份完成：$BackupDir" -ForegroundColor Cyan
Get-ChildItem $BackupDir -Recurse | Select-Object @{n='檔案';e={$_.FullName.Substring($BackupDir.Length + 1)}}, @{n='KB';e={ if ($_.PSIsContainer) { '' } else { [math]::Round($_.Length / 1KB, 1) } }} | Format-Table -AutoSize
Write-Host '請把這個資料夾複製到雲端／USB（PFX 含私鑰，別留在會遺失的機器上）。'
