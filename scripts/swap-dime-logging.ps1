# swap-dime-logging.ps1
# 用途：把「帶 DEBUG_PRINT 日誌」的 DIME.dll 換進已安裝的 DIME，方便在《魔獸世界：永恆》
#       等遊戲內收集輸入法行為日誌（%APPDATA%\DIME\debug-<exe>-<pid>.txt）。
# 需要：以系統管理員身分執行（C:\Program Files 需要寫入權限）。
# 還原：scripts\restore-dime-dll.ps1

$ErrorActionPreference = 'Stop'

# 未提領時自動用系統管理員身分重新啟動自己（C:\Program Files 需要寫入權限）
$identity = [Security.Principal.WindowsIdentity]::GetCurrent()
$principal = New-Object Security.Principal.WindowsPrincipal($identity)
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    Write-Host '需要系統管理員權限，正在跳出 UAC 視窗請按〔是〕…（若沒看到視窗請注意工作列閃爍圖示）' -ForegroundColor Cyan
    Start-Process pwsh -Verb RunAs -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$PSCommandPath`""
    exit
}

$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
# 各架構的日誌版建置輸出與安裝位置對照
$map = @(
    @{ Arch = 'amd64'; Build = Join-Path $repoRoot 'src\Release\x64\DIME.dll' },
    @{ Arch = 'x86';   Build = Join-Path $repoRoot 'src\Release\Win32\DIME.dll' }
)

$installRoot = Join-Path $env:ProgramFiles 'DIME'
if (-not (Test-Path $installRoot)) {
    throw "找不到 DIME 安裝目錄：$installRoot（請先安裝 DIME）"
}

$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$swapped = @()

foreach ($m in $map) {
    $target = Join-Path (Join-Path $installRoot $m.Arch) 'DIME.dll'
    if (-not (Test-Path $target)) {
        Write-Host "跳過 $($m.Arch)：找不到 $target" -ForegroundColor Yellow
        continue
    }
    if (-not (Test-Path $m.Build)) {
        Write-Host "跳過 $($m.Arch)：找不到日誌版 $($m.Build)" -ForegroundColor Yellow
        continue
    }

    $backup = "$target.bak-$stamp"
    Copy-Item -Path $target -Destination $backup -Force
    Write-Host "備份：$target -> $backup" -ForegroundColor Green

    # DIME.dll 會被所有 GUI 程序載入，常見情況是「檔案被佔用但可重新命名」。
    # 先把舊檔改名（讓新程序不再佔用原檔名），再把日誌版複製到原檔名。
    $lockedOld = "$target.old-$stamp"
    try {
        Move-Item -Path $target -Destination $lockedOld -Force -ErrorAction Stop
        Copy-Item -Path $m.Build -Destination $target -Force
        Write-Host "替換完成：$($m.Arch)  $($m.Build) -> $target" -ForegroundColor Green
        $swapped += $target
    } catch {
        Write-Host "$($m.Arch) 直接替換失敗（$($_.Exception.Message)），改用重啟後生效" -ForegroundColor Yellow
        # 用 P/Invoke 排定重開機後取代（LoadedModule 通常不允許即時覆寫）
        if (-not ('Win32.MoveFileExType' -as [type])) {
            Add-Type -Namespace 'Win32' -Name 'MoveFileExType' -MemberDefinition @'
[System.Runtime.InteropServices.DllImport("kernel32.dll", SetLastError=true, CharSet=System.Runtime.InteropServices.CharSet.Unicode)]
public static extern bool MoveFileEx(string lpExistingFileName, string lpNewFileName, int dwFlags);
'@
        }
        # MOVEFILE_REPLACE_EXISTING(0x1) | MOVEFILE_DELAY_UNTIL_REBOOT(0x4)
        [Win32.MoveFileExType]::MoveFileEx($m.Build, $target, 5) | Out-Null
        Write-Host "已排定重開機後取代：$target（請重新開機讓日誌版生效）" -ForegroundColor Cyan
    }
}

Write-Host ''
Write-Host '=== 換檔後驗證 ===' -ForegroundColor Cyan
foreach ($m in $map) {
    $target = Join-Path (Join-Path $installRoot $m.Arch) 'DIME.dll'
    if (-not (Test-Path $target)) { continue }
    $item = Get-Item $target
    $expect = if (Test-Path $m.Build) { (Get-Item $m.Build).Length } else { 0 }
    $mark = if ($expect -eq 0) { '（此架構沒有日誌版輸出，維持原版）' }
            elseif ($item.Length -eq $expect) { 'OK：已是日誌版，請重新啟動要測試的程式（例如 Wow.exe）' }
            else { '尚未生效：DIME.dll 被執行中程序鎖住，已排定重開機後取代 → 請重新開機' }
    Write-Host ("{0}：{1} bytes，{2} → {3}" -f $m.Arch, $item.Length, $item.LastWriteTime, $mark)
}

Write-Host ''
Write-Host '完成的架構：' ($swapped -join ', ')
Write-Host '說明：已經在執行中的程式仍使用記憶體裡的舊版 DIME.dll；'
Write-Host '　　　新啟動的程式（例如 WoW.exe）才會載入日誌版。'
Write-Host '日誌位置：%APPDATA%\DIME\debug-<程式名稱>-<pid>.txt'
Write-Host ''
Read-Host '按 Enter 結束'
