# protect-dime-gamemode.ps1
#
# 用途：讓「遊戲模式修改版」在你本機**獨立自保**，不依賴官方 DIME 更新行為。
#       偵測 C:\Program Files\DIME 裡的檔案被換掉（例如你安裝了官方新版 DIME），
#       就自動重跑我們的單檔安裝檔蓋回來，並寫日誌。
#
# 背景事實（2026-11-29 查證）：這台機器沒有 DIME 自動更新機制
#   （原始碼無更新器、安裝目錄無 updater、無排程工作／服務／開機啟動項），
#   所以覆蓋只會發生在「你自己安裝官方新版」時；這個守護就是為了那種情況。
#
# 用法（第一次要依序做）：
#   1) 記錄基準（裝完我們的正式版之後跑）：
#        & E:\Code\DIME\scripts\protect-dime-gamemode.ps1 -Action Init
#   2) 建立排程工作（需要系統管理員，會請你按 UAC）：
#        & E:\Code\DIME\scripts\protect-dime-gamemode.ps1 -Action Register
#   3) 之後每次登入＋每 2 小時自動檢查；被蓋掉就會自動修復。
#
# 其他：
#   -Action Check       立即檢查（-ForceRestore 可強制重跑安裝檔）
#   -Action Status      看基準、排程狀態、目前檔案雜湊
#   -Action Unregister  移除排程工作（基準檔保留）
#   -Action Remove      移除排程工作並刪除基準／日誌
#
# 不想再被自動蓋回（例如官方真的修好了、你想改用官方版）：跑 -Action Unregister。

[CmdletBinding()]
param(
    [ValidateSet('Init', 'Check', 'Register', 'Unregister', 'Remove', 'Status')]
    [string] $Action = 'Check',
    [string] $SetupExe = '',                    # 預設 = repo 的 dist\ 裡最新的安裝檔
    [switch] $ForceRestore                      # Check 時不管是否一致都重跑安裝檔
)

$ErrorActionPreference = 'Stop'

$repoRoot  = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$stateDir  = Join-Path $env:LOCALAPPDATA 'DIME-GM'
$baseFile  = Join-Path $stateDir 'baseline.json'
$logFile   = Join-Path $stateDir 'protect.log'
$taskName  = 'DIME GameMode 自我修復'
$targets   = @(
    (Join-Path $env:ProgramFiles 'DIME\amd64\DIME.dll'),
    (Join-Path $env:ProgramFiles 'DIME\DIMESettings.exe')
)

if (-not (Test-Path $stateDir)) { New-Item -ItemType Directory -Force $stateDir | Out-Null }

function Write-Log([string] $msg) {
    $line = "$(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')  $msg"
    Add-Content -Path $logFile -Value $line -Encoding utf8
    Write-Host $line
}

function Get-SetupExe {
    if ($SetupExe) {
        if (-not (Test-Path $SetupExe)) { throw "指定的安裝檔不存在：$SetupExe" }
        return (Resolve-Path $SetupExe).Path
    }
    $found = Get-ChildItem (Join-Path $repoRoot 'dist') -Filter 'DIME-GameMode-Setup-*.exe' -ErrorAction SilentlyContinue |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if (-not $found) {
        throw '找不到 dist\DIME-GameMode-Setup-*.exe（先跑 scripts\build-gamemode-setup-exe.ps1，或用 -SetupExe 指定）'
    }
    return $found.FullName
}

function Get-FileHashOrNull([string] $path) {
    if (-not (Test-Path $path)) { return '<missing>' }
    return (Get-FileHash $path -Algorithm SHA256).Hash
}

function Get-Baseline {
    if (-not (Test-Path $baseFile)) { return $null }
    return (Get-Content $baseFile -Raw -Encoding utf8 | ConvertFrom-Json)
}

# ---------------------------------------------------------------- 各動作
switch ($Action) {

    'Init' {
        $setup = Get-SetupExe
        $files = [ordered]@{}
        foreach ($t in $targets) {
            if (-not (Test-Path $t)) { throw "找不到 $t（先安裝我們的正式版，再跑 -Action Init）" }
            $files[$t] = Get-FileHashOrNull $t
        }
        $obj = [ordered]@{
            Created   = (Get-Date -Format 'yyyy-MM-dd HH:mm:ss')
            SetupExe  = $setup
            Note      = 'DIME 遊戲模式修改版的基準雜湊；被官方新版覆蓋時守護會自動重跑 SetupExe'
            Files     = $files
        }
        $obj | ConvertTo-Json -Depth 5 | Set-Content -Path $baseFile -Encoding utf8
        Write-Log "已記錄基準：$baseFile"
        foreach ($k in $files.Keys) { Write-Log "  $k = $($files[$k])" }
        Write-Log '下一步（要管理員）：& scripts\protect-dime-gamemode.ps1 -Action Register'
    }

    'Check' {
        $base = Get-Baseline
        if ($null -eq $base) {
            Write-Log '還沒有基準，先跑 -Action Init'
            return
        }

        $diff = @()
        foreach ($p in $base.Files.PSObject.Properties.Name) {
            $now = Get-FileHashOrNull $p
            if ($now -ne $base.Files.$p) {
                $diff += $p
                Write-Log "偵測到改變：$p（基準 $($base.Files.$p) → 現在 $now）"
            }
        }

        if ($diff.Count -eq 0 -and -not $ForceRestore) {
            Write-Log '檢查完成：與基準一致，無需動作'
            return
        }

        $setup = $base.SetupExe
        if (-not (Test-Path $setup)) {
            Write-Log "[錯誤] 基準記錄的安裝檔不見了：$setup（請更新 -SetupExe 或重新 -Action Init）"
            return
        }

        Write-Log "執行自我修復：$setup /silent"
        $p = Start-Process -FilePath $setup -ArgumentList '/silent' -WindowStyle Hidden -Wait -PassThru
        Write-Log "安裝檔回傳碼：$($p.ExitCode)"

        foreach ($q in $base.Files.PSObject.Properties.Name) {
            $now = Get-FileHashOrNull $q
            $ok = ($now -eq $base.Files.$q)
            Write-Log ("  復原驗證 {0} → {1}" -f $q, $(if ($ok) { 'OK' } else { "still different ($now)" }))
        }
    }

    'Register' {
        if (-not (Test-Path $baseFile)) { Write-Log '先跑 -Action Init 再註冊排程' }
        $setup = Get-SetupExe
        $ps = Join-Path $env:SystemRoot 'System32\WindowsPowerShell\v1.0\powershell.exe'
        # -Argument 必須是「單一字串」（排程工作的 CIM 介面只收 String，傳陣列會報引數轉換錯誤）
        $argLine = '-NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File "{0}" -Action Check' -f $PSCommandPath
        $taskAction = New-ScheduledTaskAction -Execute $ps -Argument $argLine
        $triggers = @(
            (New-ScheduledTaskTrigger -AtLogOn -User $env:USERNAME),
            (New-ScheduledTaskTrigger -Once -At (Get-Date).AddMinutes(2) `
                -RepetitionInterval (New-TimeSpan -Hours 2) -RepetitionDuration (New-TimeSpan -Days 3650))
        )
        $settings = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries `
            -StartWhenAvailable -MultipleInstances IgnoreNew -ExecutionTimeLimit (New-TimeSpan -Hours 1)
        $identity = New-ScheduledTaskPrincipal -UserId $env:USERNAME -LogonType Interactive -RunLevel Highest

        Register-ScheduledTask -TaskName $taskName -Action $taskAction -Trigger $triggers `
            -Settings $settings -Principal $identity `
            -Description "偵測 C:\Program Files\DIME 是否被官方新版覆蓋，若是則自動重跑 $([IO.Path]::GetFileName($setup))" -Force | Out-Null

        Write-Log "已註冊排程工作：$taskName（登入時＋每 2 小時檢查）"
        Write-Log "  用的安裝檔：$setup"
        Write-Log '  移除：& scripts\protect-dime-gamemode.ps1 -Action Unregister'
    }

    { $_ -in 'Unregister', 'Remove' } {
        $t = Get-ScheduledTask -TaskName $taskName -ErrorAction SilentlyContinue
        if ($t) { Unregister-ScheduledTask -TaskName $taskName -Confirm:$false; Write-Log '已移除排程工作' }
        else { Write-Log '沒有排程工作可移除' }
        if ($Action -eq 'Remove') {
            foreach ($f in @($baseFile, $logFile)) { if (Test-Path $f) { Remove-Item $f -Force; Write-Log "已刪除 $f" } }
        }
    }

    'Status' {
        $base = Get-Baseline
        if ($null -eq $base) { Write-Log '尚無基準（跑 -Action Init）' }
        else {
            Write-Log "基準建立時間：$($base.Created)  安裝檔：$($base.SetupExe)"
            foreach ($p in $base.Files.PSObject.Properties.Name) {
                $now = Get-FileHashOrNull $p
                $same = ($now -eq $base.Files.$p)
                Write-Log ("  {0}  {1}" -f $(if ($same) { '一致  ' } else { '被改變' }), $p)
            }
        }
        $t = Get-ScheduledTask -TaskName $taskName -ErrorAction SilentlyContinue
        if ($t) { Write-Log "排程工作：$taskName  狀態=$($t.State)" } else { Write-Log '排程工作：未註冊' }
        if (Test-Path $logFile) {
            Write-Log '最近 8 行日誌：'
            Get-Content $logFile -Tail 8 | ForEach-Object { Write-Host "    $_" }
        }
    }
}
