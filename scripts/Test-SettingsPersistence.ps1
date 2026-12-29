# 在保留的測試虛擬機執行 pwsh -File Test-SettingsPersistence.ps1 -Exe <獨立測試程式>。
# 用暫存設定檔測試命令列和自建詞庫視窗。測試前請關閉其他設定視窗。
param([Parameter(Mandatory)][string]$Exe)
$ErrorActionPreference = 'Stop'
$Exe = (Resolve-Path -LiteralPath $Exe).Path
if ((Get-Process DIMESettings -ErrorAction SilentlyContinue) -or $Exe.StartsWith($env:ProgramFiles)) {
    throw 'Use a separate test program and close all settings windows.'
}
$root = Join-Path $env:TEMP ("DimeSettings-" + [guid]::NewGuid())
$roam = "$root\AppData\Roaming"
$folder = "$roam\DIME"
$ini = "$folder\DayiConfig.ini"
$txt = "$folder\DAYI-Custom.txt"
$cin = "$folder\DAYI-Custom.cin"
$source = "$root\rows.txt"
$children = [Collections.Generic.List[Diagnostics.Process]]::new()
function Start-Fixture($program, $arguments) {
    $info = [Diagnostics.ProcessStartInfo]::new($program)
    $info.UseShellExecute = $false
    $info.WorkingDirectory = $root
    $info.Environment['USERPROFILE'] = $root
    $info.Environment['APPDATA'] = $roam
    $info.Environment['LOCALAPPDATA'] = "$root\AppData\Local"
    $info.Environment['TEMP'] = $info.Environment['TMP'] = "$root\Temp"
    foreach ($item in $arguments) { $info.ArgumentList.Add($item) }
    $process = [Diagnostics.Process]::Start($info)
    $children.Add($process)
    return $process
}
function Start-Dayi { Start-Fixture $Exe (@('--mode','dayi') + $args) }
function Assert-Exit($process, $expected = 0) {
    if (!$process.WaitForExit(8000) -or $process.ExitCode -ne $expected) {
        throw "Expected $expected. Got $($process.ExitCode) for $($process.StartInfo.ArgumentList)"
    }
}
function Assert-True($condition, $label) {
    if (!$condition) { throw $label }
    Write-Output "PASS $label"
}
function Get-Pair { (Get-FileHash -LiteralPath $txt,$cin).Hash -join '/' }
function Get-Rows($file) { [IO.File]::ReadAllText($file).Replace("`r",'').TrimEnd() }
try {
    New-Item -ItemType Directory $folder,"$root\AppData\Local","$root\Temp" | Out-Null
    Assert-Exit (Start-Fixture "$PSHOME\pwsh.exe" @('-NoProfile','-Command',
        'if ([Environment]::GetFolderPath("ApplicationData") -ne $env:APPDATA -or [Environment]::GetFolderPath("LocalApplicationData") -ne $env:LOCALAPPDATA) { exit 1 }'))
    Assert-Exit (Start-Dayi --set FontSize 19 --set ColorMode 1)
    $mutex = [Threading.Mutex]::new($false,'Local\DIME-profile-files')
    if (!$mutex.WaitOne(1000)) { throw 'The profile lock is busy.' }
    try {
        $first = Start-Dayi --set FontSize 16
        Start-Sleep -Milliseconds 200
        $second = Start-Dayi --set ColorMode 2
        Start-Sleep -Milliseconds 400
        Assert-True (!$first.HasExited -and !$second.HasExited) '2 writers wait'
    } finally { $mutex.ReleaseMutex(); $mutex.Dispose() }
    Assert-Exit $first
    Assert-Exit $second
    $mutex = [Threading.Mutex]::new($false,'Local\DIME-profile-files')
    if (!$mutex.WaitOne(1000)) { throw 'The profile lock is busy.' }
    try { Assert-Exit (Start-Dayi --set ColorMode 1) 2 } finally { $mutex.ReleaseMutex(); $mutex.Dispose() }
    $settings = Get-Rows $ini
    Assert-True ($settings.Contains('FontSize = 16') -and $settings.Contains('ColorMode = 2')) '2 both updates survive'
    $held = [IO.File]::Open($ini,'Open','Read','None')
    try { Assert-Exit (Start-Dayi --set FontSize 18) 2 } finally { $held.Dispose() }
    Assert-True ((Get-Rows $ini) -ceq $settings) '2 read error leaves settings unchanged'
    Set-Content -LiteralPath $source -Value "%gen_inp`na 甲"
    Assert-Exit (Start-Dayi --no-validate --import-custom $source)
    Assert-True ((Get-Rows $cin).Contains('# %gen_inp') -and (Get-Rows $cin).Contains('甲')) '6 unchecked marker'
    $rows = "a 甲`r`n b 乙`r`na 丙"
    $expected = "%chardef begin`n""a""`t""甲""`n""b""`t""乙""`n""a""`t""丙""`n%chardef end"
    foreach ($encoding in 'utf8NoBOM','bigendianunicode') {
        Set-Content -LiteralPath $source -Encoding $encoding -Value $rows -NoNewline
        Assert-Exit (Start-Dayi --import-custom $source)
        Assert-True ((Get-Rows $txt) -ceq $rows.Replace("`r",'') -and (Get-Rows $cin) -ceq $expected) "6 10 $encoding exact rows and order"
    }
    Assert-Exit (Start-Dayi --import-custom $source --no-validate)
    Assert-True ((Get-Rows $cin) -ceq $expected) '10 unchecked import'
    $before = Get-Pair
    Set-Content -LiteralPath $source -Value 'c 丁'
    (Get-Item $cin).IsReadOnly = $true
    try { Assert-Exit (Start-Dayi --import-custom $source) 2 } finally { (Get-Item $cin).IsReadOnly = $false }
    Assert-True ((Get-Pair) -eq $before) '3 CLI rollback'

    Set-Content -LiteralPath $txt -Value $rows -Encoding bigendianunicode -NoNewline
    $before = Get-Pair
    Add-Type @'
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class SettingsProbe {
    [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr h,int id);
    [DllImport("user32.dll")] public static extern IntPtr SetThreadDpiAwarenessContext(IntPtr context);
    [DllImport("user32.dll")] public static extern bool MoveWindow(IntPtr h,int x,int y,int w,int height,bool repaint);
    [DllImport("user32.dll")] public static extern uint GetDpiForWindow(IntPtr h);
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern IntPtr FindWindow(string cls,string title);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h,out uint pid);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h,int msg,int w,int l);
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern IntPtr SendMessage(IntPtr h,int msg,int w,string l);
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern IntPtr SendMessage(IntPtr h,int msg,int w,StringBuilder l);
    public static string Read(IntPtr h) {
        var text = new StringBuilder(512);
        SendMessage(h,13,512,text);
        return text.ToString();
    }
}
'@
    function Wait-Window($class, $caption) {
        for ($i=0; $i -lt 100; ++$i) {
            $handle = if ($caption) { [SettingsProbe]::FindWindow($class,$caption) } else { $gui.Refresh(); $gui.MainWindowHandle }
            [uint32]$owner = 0
            [void][SettingsProbe]::GetWindowThreadProcessId($handle,[ref]$owner)
            if ($owner -eq $gui.Id) { return $handle }
            Start-Sleep -Milliseconds 50
        }
        throw "Missing window $class $caption"
    }
    function Invoke-Click($handle,$x,$y) {
        $point = [int]($x*$scale) + ([int]($y*$scale) -shl 16)
        [void][SettingsProbe]::PostMessage($handle,513,1,$point)
        Start-Sleep -Milliseconds 450
    }
    function Send-DialogKey($caption,$key) {
        $dialog = Wait-Window DIMEThemedMsgBoxClass $caption
        [void][SettingsProbe]::PostMessage($dialog,256,$key,0)
        Start-Sleep -Milliseconds 200
    }
    $gui = Start-Dayi
    [void]$gui.WaitForInputIdle(5000)
    $main = Wait-Window DIMESettingsMainClass $null
    $previousDpi = [SettingsProbe]::SetThreadDpiAwarenessContext(-4)
    Start-Sleep -Milliseconds 750
    $scale = [SettingsProbe]::GetDpiForWindow($main)/96
    [void][SettingsProbe]::MoveWindow($main,0,0,([int](1050*$scale)),700,$true)
    $area = [SettingsProbe]::GetDlgItem($main,2000)
    Invoke-Click $area 160 235
    $held = [IO.File]::Open($txt,'Open','Read','None')
    try { Invoke-Click $area 160 305 } finally { $held.Dispose() }
    $editor = [SettingsProbe]::GetDlgItem($area,3200)
    Assert-True ([SettingsProbe]::Read($editor).Contains('無法讀取')) '1 read warning'
    [void][SettingsProbe]::SendMessage($editor,12,0,'c 丁')
    [void][SettingsProbe]::PostMessage($area,273,3201,0)
    Start-Sleep -Milliseconds 250
    Assert-True ((Get-Pair) -eq $before) '1 save blocked after unlock'
    Invoke-Click $main 345 20
    Invoke-Click $area 160 305
    $editor = [SettingsProbe]::GetDlgItem($area,3200)
    Assert-True ([SettingsProbe]::Read($editor).Contains('b 乙')) '1 10 retry loads UTF-16BE dictionary'
    [void][SettingsProbe]::SendMessage($editor,12,0,'d')
    [void][SettingsProbe]::MoveWindow($main,0,0,([int](980*$scale)),650,$true)
    Assert-True ([SettingsProbe]::Read([SettingsProbe]::GetDlgItem($area,3200)) -ceq 'd') '4 resize'
    Invoke-Click $main 345 20
    Send-DialogKey 自建詞庫未儲存 13
    Send-DialogKey 自建詞庫格式錯誤 13
    Assert-True ([SettingsProbe]::Read($editor) -ceq 'd') '4 validation blocks navigation'
    [void][SettingsProbe]::SendMessage($editor,12,0,"a 甲`r`n b 丁")
    (Get-Item $cin).IsReadOnly = $true
    try {
        Invoke-Click $main 100 112
        Send-DialogKey 自建詞庫未儲存 13
        Send-DialogKey 'DIME 自建詞庫' 13
        Assert-True ((Get-Pair) -eq $before -and [SettingsProbe]::Read($editor).Contains('b 丁')) '3 4 GUI rollback and mode switch'
    } finally { (Get-Item $cin).IsReadOnly = $false }
    Invoke-Click $main 100 112
    Send-DialogKey 自建詞庫未儲存 27
    Assert-True ([SettingsProbe]::Read($editor).Contains('b 丁')) '4 cancel mode switch'
    Invoke-Click $main 345 20
    Send-DialogKey 自建詞庫未儲存 13
    Assert-True ((Get-Rows $cin).Contains("""b""`t""丁""") -and (Get-Rows $txt).Contains(' b 丁') -and ![SettingsProbe]::GetDlgItem($area,3200).ToInt64()) '4 6 successful GUI save'
} finally {
    if ($previousDpi) { [void][SettingsProbe]::SetThreadDpiAwarenessContext($previousDpi) }
    foreach ($child in $children) {
        if (!$child.HasExited) { $child.Kill(); $child.WaitForExit() }
        $child.Dispose()
    }
    if (Test-Path -LiteralPath $root) { Remove-Item -LiteralPath $root -Recurse -Force }
}
