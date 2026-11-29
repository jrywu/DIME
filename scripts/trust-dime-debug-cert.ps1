# trust-dime-debug-cert.ps1
# 用途：把「DIME Debug」自簽憑證加入「本機電腦的信任根」，讓簽過章的 DIME.dll
#       經 WinVerifyTrust 驗證為 Valid（用来驗證《魔獸世界》是否因為 DIME.dll
#       未簽章／憑證不受信任而拒絕載入這個輸入法 DLL）。
# 需要：系統管理員（會寫「本機電腦」憑證區）。

$ErrorActionPreference = 'Stop'

# 未提領時自動請求 UAC
$identity = [Security.Principal.WindowsIdentity]::GetCurrent()
$principal = New-Object Security.Principal.WindowsPrincipal($identity)
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    Write-Host '需要系統管理員權限，正在跳出 UAC 視窗請按〔是〕…' -ForegroundColor Cyan
    Start-Process pwsh -Verb RunAs -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$PSCommandPath`""
    exit
}

$cer = Join-Path $PSScriptRoot 'DIME-Debug.cer'
if (-not (Test-Path $cer)) {
    throw "找不到憑證檔：$cer"
}

Write-Host '加入「本機電腦 → 信任的根憑證授權單位」：' -ForegroundColor Cyan
# 機器層憑證區用 certutil 加入不會跳出確認 UI（使用者層會跳 UI 而卡住）
& certutil.exe -addstore 'Root' $cer
if ($LASTEXITCODE -ne 0) { Write-Warning "certutil 回傳 $LASTEXITCODE（若顯示「已存在」属正常）" }

Write-Host '加入「本機電腦 → 受信任的發行者」：' -ForegroundColor Cyan
& certutil.exe -addstore 'TrustedPublisher' $cer
if ($LASTEXITCODE -ne 0) { Write-Warning "certutil 回傳 $LASTEXITCODE（若顯示「已存在」属正常）" }

Write-Host ''
Write-Host '=== 簽章驗證結果 ===' -ForegroundColor Cyan
foreach ($p in @(
        'E:\Code\DIME\src\Release\x64\DIME.dll',
        'C:\Program Files\DIME\amd64\DIME.dll'
    )) {
    if (Test-Path $p) {
        $s = Get-AuthenticodeSignature $p
        Write-Host ("{0}`n    狀態 = {1}`n    說明 = {2}" -f $p, $s.Status, $s.StatusMessage)
    }
}
Write-Host ''
Write-Host '若要移除這份信任：certutil -delstore Root "DIME Debug"（需管理員）'
Write-Host ''
Read-Host '按 Enter 結束'
