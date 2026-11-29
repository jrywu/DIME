# restore-dime-dll.ps1
# 用途：把 swap-dime-logging.ps1 換掉的 DIME.dll 還原成原本的正式版。
# 需要：以系統管理員身分執行。

$ErrorActionPreference = 'Stop'

# 未提領時自動用系統管理員身分重新啟動自己（C:\Program Files 需要寫入權限）
$identity = [Security.Principal.WindowsIdentity]::GetCurrent()
$principal = New-Object Security.Principal.WindowsPrincipal($identity)
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    Write-Host '需要系統管理員權限，正在跳出 UAC 視窗請按〔是〕…（若沒看到視窗請注意工作列閃爍圖示）' -ForegroundColor Cyan
    Start-Process pwsh -Verb RunAs -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$PSCommandPath`""
    exit
}

$installRoot = Join-Path $env:ProgramFiles 'DIME'
if (-not (Test-Path $installRoot)) {
    throw "找不到 DIME 安裝目錄：$installRoot"
}

$restored = @()

foreach ($arch in @('amd64', 'x86')) {
    $dir = Join-Path $installRoot $arch
    if (-not (Test-Path $dir)) { continue }

    $target = Join-Path $dir 'DIME.dll'
    # 找最新的備份檔（DIME.dll.bak-yyyyMMdd-HHmmss）
    $bak = Get-ChildItem -Path $dir -Filter 'DIME.dll.bak-*' -ErrorAction SilentlyContinue |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1

    if (-not $bak) {
        Write-Host "$arch 沒有備份檔，跳過" -ForegroundColor Yellow
        continue
    }

    Copy-Item -Path $bak.FullName -Destination $target -Force
    Write-Host "已還原：$($bak.Name) -> $target" -ForegroundColor Green
    $restored += $arch

    # 順手清掉改名留下的 .old-* 檔（可能仍被執行中的程序佔用，失敗就留著）
    Get-ChildItem -Path $dir -Filter 'DIME.dll.old-*' -ErrorAction SilentlyContinue |
        Sort-Object LastWriteTime -Descending | Select-Object -Skip 1 | ForEach-Object {
            Remove-Item $_.FullName -Force -ErrorAction SilentlyContinue
        }
}

Write-Host ''
Write-Host "還原完成的架構：$($restored -join ', ')"
Write-Host '注意：執行中的程式仍使用記憶體裡的舊版 DLL；新啟動的程式才會用回正式版。'
Write-Host '若要立刻全面生效，請重新登入或重新開機。'
Write-Host ''
Read-Host '按 Enter 結束'
