# build-gamemode-setup-exe.ps1
#
# 用途：把「遊戲模式（Game Mode）修改版」的 DIME 元件打包成【單一 exe 安裝檔】，
#       給自己日常使用（不需要 WiX／NSIS，只用 Windows 內建的 .NET Framework 編譯器 csc）。
#
# 流程：
#   1. 組裝載入檔（payload）：amd64／x86 的 DIME.dll、DIMESettings.exe、*.cin 字典、自簽憑證
#   2. 壓成 payload.zip
#   3. 用 C:\Windows\Microsoft.NET\Framework64\v4.0.30319\csc.exe 編譯
#      installer\gamemode\SetupGameMode.cs（把 zip 當資源嵌入）→ dist\DIME-GameMode-Setup-<版本>.exe
#   4. 以 DIME Debug 自簽憑證簽章 exe 與所有 DLL
#
# 使用：
#   & E:\Code\DIME\scripts\build-gamemode-setup-exe.ps1              # 正式版（不含除錯日誌）
#   & E:\Code\DIME\scripts\build-gamemode-setup-exe.ps1 -UseLogging  # 打包含日誌的版本
#
# 注意：正式版建置指令（不要加 DiagnosticLogging）：
#   MSBuild src\DIME.sln /t:DIME:Rebuild /p:Configuration=Release /p:Platform=x64 /p:SpectreMitigation=
#   MSBuild src\DIME.sln /t:DIME:Rebuild /p:Configuration=Release /p:Platform=Win32 /p:SpectreMitigation=
#   MSBuild src\DIME.sln /t:DIMESettings:Rebuild /p:Configuration=Release /p:Platform=Win32 /p:SpectreMitigation=

param(
    [switch] $UseLogging,          # 打包含除錯日誌的版本（預設打包正式版）
    [switch] $SkipBuild,           # 只用現成產出打包，不重新建置
    [switch] $NoSign,              # 不簽章（不建議：WoW 只載入已簽章的 TIP）
    [string] $CertThumbprint = '1A2E872731E1BE20815FC8A154B11FB8F142465C'
)

$ErrorActionPreference = 'Stop'

$repoRoot   = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$srcDir     = Join-Path $repoRoot 'src'
$gmDir      = Join-Path $repoRoot 'installer\gamemode'
$installerDir = Join-Path $repoRoot 'installer'
$distDir    = Join-Path $repoRoot 'dist'
$payloadDir = Join-Path $gmDir 'payload'
$zipPath    = Join-Path $gmDir 'payload.zip'
$csc        = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
$signtool   = 'C:\Program Files (x86)\Windows Kits\10\bin\10.0.26100.0\x64\signtool.exe'

function Get-BuildVersion {
    # 優先：直接讀正式 build 的 DIME.dll 檔案版本（最準確，不會因 BuildInfo.h 被還原而錯亂）
    param([string] $DllPath)
    try {
        if ($DllPath -and (Test-Path $DllPath)) {
            $vi = (Get-Item $DllPath).VersionInfo
            foreach ($cand in @($vi.ProductVersion, $vi.FileVersion)) {
                if ($cand -match '^(\d+)\.(\d+)\.(\d+)') { return "$($matches[1]).$($matches[2]).$($matches[3])" }
            }
        }
    } catch { }
    # 退備：BuildInfo.h 的 BUILD_VERSION_STR_SHORT
    $h = Join-Path $srcDir 'BuildInfo.h'
    if (Test-Path $h) {
        $m = (Get-Content $h -Raw) | Select-String -Pattern 'BUILD_VERSION_STR_SHORT\s+"([^"]+)"'
        if ($m) { return $m.Matches[0].Groups[1].Value }
    }
    return 'unknown'
}

Write-Host '=============================================================================' -ForegroundColor Cyan
Write-Host " DIME 遊戲模式修改版 - 單檔安裝程式打包（logging = $UseLogging）" -ForegroundColor Cyan
Write-Host '=============================================================================' -ForegroundColor Cyan

# ---------------------------------------------------------------- 0. 建置（必要時）
if (-not $SkipBuild) {
    $msb = (Get-ChildItem 'C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\MSBuild\Current\Bin\MSBuild.exe' -ErrorAction SilentlyContinue).FullName
    if (-not $msb) { $msb = 'msbuild' }

    $targets = @(
        @{ T = 'DIME';         P = 'x64' },
        @{ T = 'DIME';         P = 'Win32' },
        @{ T = 'DIMESettings'; P = 'Win32' }
    )
    foreach ($t in $targets) {
        $buildArgs = @(
            (Join-Path $srcDir 'DIME.sln'),
            "/t:$($t.T):Rebuild",
            '/p:Configuration=Release',
            "/p:Platform=$($t.P)",
            '/p:SpectreMitigation=',
            '/p:RunCodeAnalysis=false',
            '/m', '/v:m'
        )
        if ($UseLogging -and $t.T -eq 'DIME') { $buildArgs += '/p:DiagnosticLogging=true' }
        Write-Host "建置 Release|$($t.P) $($t.T) …" -ForegroundColor Yellow
        & $msb @buildArgs | Out-Null
        if ($LASTEXITCODE -ne 0) { throw "建置失敗：$($t.T) Release|$($t.P)（exit $LASTEXITCODE）" }
    }
}

# ---------------------------------------------------------------- 1. 組裝 payload
$flavor = if ($UseLogging) { 'logging' } else { 'release' }
$dll64  = Join-Path $srcDir 'Release\x64\DIME.dll'
$dll32  = Join-Path $srcDir 'Release\Win32\DIME.dll'
$settings = Join-Path $srcDir 'Release\DIMESettings.exe'
$cer    = Join-Path $repoRoot 'scripts\DIME-Debug.cer'

foreach ($f in @($dll64, $dll32, $settings, $cer)) {
    if (-not (Test-Path $f)) { throw "缺少檔案：$f" }
}

if (Test-Path $payloadDir) { Remove-Item $payloadDir -Recurse -Force }
New-Item -ItemType Directory -Force (Join-Path $payloadDir 'amd64') | Out-Null
New-Item -ItemType Directory -Force (Join-Path $payloadDir 'x86') | Out-Null
New-Item -ItemType Directory -Force (Join-Path $payloadDir 'dictionaries') | Out-Null

Copy-Item $dll64   (Join-Path $payloadDir 'amd64\DIME.dll') -Force
Copy-Item $dll32   (Join-Path $payloadDir 'x86\DIME.dll') -Force
Copy-Item $settings (Join-Path $payloadDir 'DIMESettings.exe') -Force
Copy-Item $cer     (Join-Path $payloadDir 'DIME-Debug.cer') -Force
Get-ChildItem $installerDir -Filter '*.cin' | ForEach-Object { Copy-Item $_.FullName (Join-Path $payloadDir "dictionaries\$($_.Name)") -Force }

$version = Get-BuildVersion -DllPath $dll64
$info = @(
    "  版本         : $($version)-gamemode-$flavor",
    "  打包時間     : $(Get-Date -Format 'yyyy/MM/dd HH:mm:ss')",
    "  amd64 DIME.dll   : $((Get-Item $dll64).Length) bytes  $((Get-Item $dll64).LastWriteTime.ToString('yyyy/MM/dd HH:mm:ss'))",
    "  x86   DIME.dll   : $((Get-Item $dll32).Length) bytes  $((Get-Item $dll32).LastWriteTime.ToString('yyyy/MM/dd HH:mm:ss'))",
    "  DIMESettings.exe : $((Get-Item $settings).Length) bytes",
    "  含除錯日誌   : $flavor",
    "  遊戲模式     : 已包含（空 text store 自繪字根列 + WM_CHAR 注入）",
    "  簽章         : 自簽憑證 CN=DIME Debug（thumbprint $CertThumbprint）"
) -join "`r`n"
Set-Content -Path (Join-Path $payloadDir 'INSTALL-INFO.txt') -Value $info -Encoding utf8

if (Test-Path $zipPath) { Remove-Item $zipPath -Force }
Compress-Archive -Path (Join-Path $payloadDir '*') -DestinationPath $zipPath -CompressionLevel Optimal
Write-Host "載入檔 compressed: $((Get-Item $zipPath).Length) bytes" -ForegroundColor Green

# ---------------------------------------------------------------- 2. 簽章 DLL（先簽再打包進去已太遲，這裡簽 dist 用的 DLL）
if (-not $NoSign -and (Test-Path $signtool)) {
    foreach ($d in @((Join-Path $payloadDir 'amd64\DIME.dll'), (Join-Path $payloadDir 'x86\DIME.dll'), (Join-Path $payloadDir 'DIMESettings.exe'))) {
        & $signtool sign /fd SHA256 /sha1 $CertThumbprint /d 'DIME Input Method' $d | Out-Null
    }
    # 載入檔改過（簽章）→ 重新壓縮
    Remove-Item $zipPath -Force
    Compress-Archive -Path (Join-Path $payloadDir '*') -DestinationPath $zipPath -CompressionLevel Optimal
    Write-Host '已簽章 payload 內的 DLL／DIMESettings.exe' -ForegroundColor Green
}

# ---------------------------------------------------------------- 3. 編譯安裝程式
New-Item -ItemType Directory -Force $distDir | Out-Null
$flavorSuffix = if ($UseLogging) { '-logging' } else { '' }
$exeName = "DIME-GameMode-Setup-$version$flavorSuffix.exe"
$exePath = Join-Path $distDir $exeName

# SetupGameMode.cs 必須是 UTF-8 with BOM（csc 沒有 BOM 時會沿用系統 codepage，繁體字會錯亂）
$csPath = Join-Path $gmDir 'SetupGameMode.cs'
$csBytes = [IO.File]::ReadAllBytes($csPath)
if (-not ($csBytes.Length -ge 3 -and $csBytes[0] -eq 239 -and $csBytes[1] -eq 187 -and $csBytes[2] -eq 191)) {
    $text = [IO.File]::ReadAllText($csPath, [Text.UTF8Encoding]::new($false))
    [IO.File]::WriteAllText($csPath, $text, [Text.UTF8Encoding]::new($true))
    Write-Host '已為 SetupGameMode.cs 補上 UTF-8 BOM' -ForegroundColor Yellow
}

if (-not (Test-Path $csc)) { throw "找不到 csc.exe：$csc" }

# 注意：路徑一律不手動加引號，交給 PowerShell 為原生程式自動加上（避免出現雙重引號）
$cscArgs = @(
    '/nologo', '/target:exe', '/platform:x64', '/optimize+',
    '/codepage:65001',
    "/win32manifest:$(Join-Path $gmDir 'app.manifest')",
    "/win32icon:$(Join-Path $srcDir 'image\DIMESettings.ico')",
    "/resource:$zipPath,payload.zip",
    '/r:System.IO.Compression.dll',
    '/r:System.IO.Compression.FileSystem.dll',
    "/out:$exePath",
    $csPath,
    (Join-Path $gmDir 'SetupProfiles.cs')
)
Write-Host '編譯安裝程式 …' -ForegroundColor Yellow
& $csc @cscArgs
if ($LASTEXITCODE -ne 0 -or -not (Test-Path $exePath)) { throw "csc 編譯失敗（exit $LASTEXITCODE）" }

# ---------------------------------------------------------------- 4. 簽章 exe 並驗證
if (-not $NoSign -and (Test-Path $signtool)) {
    & $signtool sign /fd SHA256 /sha1 $CertThumbprint /d 'DIME Game Mode Setup' $exePath | Out-Null
}

$ver = if (Test-Path $exePath) { Get-AuthenticodeSignature $exePath } else { $null }
Write-Host ''
Write-Host '===================== 完成 =====================' -ForegroundColor Green
Write-Host "安裝檔：$exePath"
Write-Host "  大小  : $((Get-Item $exePath).Length) bytes"
Write-Host "  簽章  : $($ver.Status)"
Write-Host "  SHA256: $((Get-FileHash $exePath -Algorithm SHA256).Hash)"
Write-Host ''
Write-Host '用法：右鍵「以系統管理員身分執行」，或從 PowerShell 直接執行（會跳 UAC）。'
Write-Host '安裝內容：C:\Program Files\DIME\{amd64,x86}\DIME.dll、DIMESettings.exe、字典、憑證信任、regsvr32 註冊。'
