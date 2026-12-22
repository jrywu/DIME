<#
Purpose: Check the hidden options of DIMESettings.exe and capture pictures of the settings page.
Use:     pwsh -File scripts/Test-SettingsHiddenOptions.ps1 -Exe src/Release/DIMESettings.exe -OutDir txt/settings-pictures
         Add -PicturesOnly to capture an older build without the checks.
Notes:   The program runs with a temporary USERPROFILE, so it does not read or write the real DIME profile.
         The script stops the process instead of closing it, so the saved window position does not change.
         Close DIMESettings before you run the script.
#>
param(
    [Parameter(Mandatory)][string]$Exe,
    [Parameter(Mandatory)][string]$OutDir,
    [switch]$PicturesOnly
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
Add-Type -AssemblyName System.Windows.Forms
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class Win {
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
    [StructLayout(LayoutKind.Sequential)] public struct SCROLLINFO { public int cbSize, fMask, nMin, nMax, nPage, nPos, nTrackPos; }
    [StructLayout(LayoutKind.Sequential)] public struct GUITHREADINFO { public int cbSize, flags; public IntPtr active, focus, capture, menu, move, caret; public RECT rc; }
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr FindWindowW(string c, string n);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr FindWindowExW(IntPtr p, IntPtr a, string c, string n);
    [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr h, int id);
    [DllImport("user32.dll")] public static extern IntPtr SendMessageW(IntPtr h, int m, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int c);
    [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr a, int x, int y, int cx, int cy, int f);
    [DllImport("user32.dll")] public static extern bool GetScrollInfo(IntPtr h, int bar, ref SCROLLINFO si);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, int f);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll")] public static extern bool GetGUIThreadInfo(uint t, ref GUITHREADINFO g);
    [DllImport("user32.dll")] public static extern bool AttachThreadInput(uint a, uint b, bool f);
    [DllImport("user32.dll")] public static extern IntPtr SetFocus(IntPtr h);
    [DllImport("user32.dll")] public static extern uint GetDpiForWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern bool SetProcessDpiAwarenessContext(IntPtr c);
    [DllImport("kernel32.dll")] public static extern uint GetCurrentThreadId();
}
'@
[void][Win]::SetProcessDpiAwarenessContext([IntPtr](-4))

# Control ids are 3000 + SettingsControlId (SettingsController.h).
$id = @{ }
$n = 0
$enum = Get-Content "$PSScriptRoot/../src/DIMESettings/SettingsController.h" -Raw
$body = [regex]::Match($enum, 'enum SettingsControlId \{(.*?)CTRL_COUNT', 'Singleline').Groups[1].Value
foreach ($m in [regex]::Matches($body, '(CTRL_\w+)(\s*=\s*(\d+))?\s*,')) {
    if ($m.Groups[3].Success) { $n = [int]$m.Groups[3].Value }
    $id[$m.Groups[1].Value] = 3000 + $n; $n++
}

if ([Win]::FindWindowW('DIMESettingsMainClass', [NullString]::Value) -ne [IntPtr]::Zero) { throw 'Close DIMESettings first.' }
New-Item -ItemType Directory -Force $OutDir | Out-Null
$OutDir = (Resolve-Path $OutDir).Path
$Exe = (Resolve-Path $Exe).Path
$profileDir = Join-Path $env:TEMP "dime-settings-test-$PID"
$failures = 0
$script:proc = $null

function Assert-That($condition, $message) {
    if ($PicturesOnly) { return }
    if ($condition) { "PASS $message" } else { "FAIL $message"; $script:failures++ }
}
function Start-Settings {
    New-Item -ItemType Directory -Force "$profileDir/AppData/Roaming", "$profileDir/AppData/Local" | Out-Null
    $start = [Diagnostics.ProcessStartInfo]::new($Exe, '--mode array')
    $start.UseShellExecute = $false
    $start.Environment['USERPROFILE'] = $profileDir
    $start.Environment['APPDATA'] = "$profileDir\AppData\Roaming"
    $start.Environment['LOCALAPPDATA'] = "$profileDir\AppData\Local"
    $script:proc = [Diagnostics.Process]::Start($start)
    for ($i = 0; $i -lt 100; $i++) {
        Start-Sleep -Milliseconds 100
        $script:main = [Win]::FindWindowW('DIMESettingsMainClass', [NullString]::Value)
        if ($script:main -ne [IntPtr]::Zero -and [Win]::IsWindowVisible($script:main)) { break }
    }
    if ($script:main -eq [IntPtr]::Zero) { throw 'The settings window did not open.' }
    $script:content = [Win]::GetDlgItem($script:main, 2000)
    $script:scale = [Win]::GetDpiForWindow($script:main) / 96.0
    Start-Sleep -Milliseconds 500
}
function Set-WindowHeight([int]$height) {
    [void][Win]::ShowWindow($main, 9)   # SW_RESTORE
    # Windows does not repaint the part of a window that is outside the screen.
    $height = [Math]::Min($height, [Windows.Forms.Screen]::PrimaryScreen.WorkingArea.Height - 20)
    [void][Win]::SetWindowPos($main, [IntPtr]::Zero, 40, 20, [int](900 * $scale), $height, 0x0014)
    Start-Sleep -Milliseconds 400
}
function Get-Control($name) { [Win]::GetDlgItem($content, $id[$name]) }
function Select-Combo($name, [int]$index) {
    $combo = Get-Control $name
    [void][Win]::SendMessageW($combo, 0x014E, [IntPtr]$index, [IntPtr]::Zero)   # CB_SETCURSEL
    $wparam = [IntPtr]($id[$name] -bor (1 -shl 16))                             # CBN_SELCHANGE
    [void][Win]::SendMessageW($content, 0x0111, $wparam, $combo)
    Start-Sleep -Milliseconds 250
}
function Get-Top($name) {
    $r = [Win+RECT]::new(); [void][Win]::GetWindowRect((Get-Control $name), [ref]$r); $r.T
}
# Click the toggle row that is $rows rows below the 反查輸入字根 combo.
function Click-RowBelowReverseLookup([int]$rows) {
    $c = [Win+RECT]::new(); [void][Win]::GetWindowRect($content, [ref]$c)
    $y = (Get-Top 'CTRL_REVERSE_CONVERSION') - $c.T + [int](12 * $scale) + $rows * ([int][Math]::Round(50 * $scale) + 1)
    $point = [IntPtr](($y -shl 16) -bor [int](200 * $scale))
    [void][Win]::SendMessageW($content, 0x0201, [IntPtr]1, $point)   # WM_LBUTTONDOWN
    Start-Sleep -Milliseconds 250
}
function Get-Scroll {
    $si = [Win+SCROLLINFO]::new(); $si.cbSize = 28; $si.fMask = 0x17
    [void][Win]::GetScrollInfo($content, 1, [ref]$si); $si
}
function Get-Focus {
    $processId = [uint32]0
    $thread = [Win]::GetWindowThreadProcessId($main, [ref]$processId)
    $g = [Win+GUITHREADINFO]::new(); $g.cbSize = [Runtime.InteropServices.Marshal]::SizeOf($g)
    [void][Win]::GetGUIThreadInfo($thread, [ref]$g); $g.focus
}
function Set-RemoteFocus($window) {
    $processId = [uint32]0
    $thread = [Win]::GetWindowThreadProcessId($main, [ref]$processId)
    [void][Win]::AttachThreadInput([Win]::GetCurrentThreadId(), $thread, $true)
    [void][Win]::SetFocus($window)
    [void][Win]::AttachThreadInput([Win]::GetCurrentThreadId(), $thread, $false)
}
function Get-StoredSettings {
    Get-Content "$profileDir/AppData/Roaming/DIME/ArrayConfig.ini" -Encoding unicode |
        Where-Object { $_ -match '^(AutoCompose|MakePhrase|SmartBufferMode|ArraySingleQuoteCustomPhrase|ArrayAutoCommit|PreselectCandidate|ArrayScope)\b' } |
        Sort-Object
}
function Save-Picture($file) {
    $r = [Win+RECT]::new(); [void][Win]::GetWindowRect($main, [ref]$r)
    $bitmap = [Drawing.Bitmap]::new($r.R - $r.L, $r.B - $r.T)
    $g = [Drawing.Graphics]::FromImage($bitmap)
    $dc = $g.GetHdc(); [void][Win]::PrintWindow($main, $dc, 2); $g.ReleaseHdc($dc); $g.Dispose()
    $bitmap.Save((Join-Path $OutDir $file), [Drawing.Imaging.ImageFormat]::Png); $bitmap.Dispose()
    "Picture: $(Join-Path $OutDir $file)"
}

# One picture of the top of the page and one of the end of the page.
function Save-Pictures($name) {
    Set-Scroll 0
    Save-Picture "$name-top.png"
    Set-Scroll 100000
    Save-Picture "$name-bottom.png"
}
function Set-Scroll([int]$position) {
    $direction = if ($position -eq 0) { 0 } else { 1 }   # SB_LINEUP or SB_LINEDOWN
    1..60 | ForEach-Object { [void][Win]::SendMessageW($content, 0x0115, [IntPtr]$direction, [IntPtr]::Zero) }
    Start-Sleep -Milliseconds 250
}

try {
    Start-Settings
    "DPI scale: $scale"
    Set-WindowHeight ([int](1500 * $scale))
    # 重碼選字方式: 0 手動選字, 1 聯想預選, 2 智慧選字. 字集 index 0 is Big5, 1 is Unicode Ext-A.
    Select-Combo 'CTRL_PRESELECT_CANDIDATE' 0
    Select-Combo 'CTRL_ARRAY_SCOPE' 1
    Save-Pictures 'manual-array-unicode'
    Set-Scroll 0
    Assert-That (-not [Win]::IsWindowVisible((Get-Control 'CTRL_SMART_BUFFER'))) 'manual selection hides the smart buffer combo'
    $manualTop = Get-Top 'CTRL_IME_SHIFT_MODE'

    Select-Combo 'CTRL_PRESELECT_CANDIDATE' 2
    Save-Pictures 'smart-array-unicode'
    Set-Scroll 0
    Assert-That ([Win]::IsWindowVisible((Get-Control 'CTRL_SMART_BUFFER'))) 'smart selection shows the smart buffer combo'
    Assert-That ((Get-Top 'CTRL_IME_SHIFT_MODE') -lt $manualTop) 'two rows hide and one row shows, so lower rows move up'

    Select-Combo 'CTRL_PRESELECT_CANDIDATE' 0
    Select-Combo 'CTRL_ARRAY_SCOPE' 0
    Save-Pictures 'manual-array-big5'
    $before = Get-StoredSettings
    Click-RowBelowReverseLookup 4      # 打滿四碼自動上字
    Save-Pictures 'manual-array-big5-autocommit'
    $on = Get-StoredSettings
    Assert-That ($PicturesOnly -or ($on -match '^ArrayAutoCommit = 1')) '打滿四碼自動上字 is on'
    Click-RowBelowReverseLookup 3      # the same row, one place higher
    Assert-That (((Get-StoredSettings) -join ';') -eq ($before -join ';')) 'a second click restores every stored value'

    # 行列40 (index 5) hides two rows, 特別碼提示 and 以'鍵查詢自建詞庫. The stored values stay.
    Set-Scroll 0
    $array30 = (Get-Scroll).nMax
    Select-Combo 'CTRL_ARRAY_SCOPE' 5
    Save-Pictures 'manual-array40'
    Set-Scroll 0
    Assert-That (($array30 - (Get-Scroll).nMax) -eq 2 * ([int][Math]::Round(50 * $scale) + 1)) '行列40 hides two rows'
    Assert-That ((Get-StoredSettings) -match '^ArrayScope = 4') '行列40 is selected'
    Assert-That (((Get-Content "$profileDir/AppData/Roaming/DIME/ArrayConfig.ini" -Encoding unicode) -match '^ArrayNotifySP = 1').Count -eq 1) 'the hidden option keeps its stored value'
    Select-Combo 'CTRL_ARRAY_SCOPE' 0

    # Focus: hide the focused combo.
    Select-Combo 'CTRL_PRESELECT_CANDIDATE' 2
    Set-RemoteFocus (Get-Control 'CTRL_SMART_BUFFER')
    Assert-That ((Get-Focus) -eq (Get-Control 'CTRL_SMART_BUFFER')) 'the smart buffer combo can take the focus'
    Select-Combo 'CTRL_SMART_BUFFER' 3
    Select-Combo 'CTRL_PRESELECT_CANDIDATE' 0
    Assert-That ((Get-Focus) -eq (Get-Control 'CTRL_PRESELECT_CANDIDATE')) 'the focus moves to 重碼選字方式 when its control hides'
    Assert-That ((Get-StoredSettings) -match '^SmartBufferMode = 3') 'the hidden combo keeps its stored value'
    Select-Combo 'CTRL_PRESELECT_CANDIDATE' 2
    $selection = [Win]::SendMessageW((Get-Control 'CTRL_SMART_BUFFER'), 0x0147, [IntPtr]::Zero, [IntPtr]::Zero)
    Assert-That ($selection -eq [IntPtr]3) 'the combo returns with its earlier value'

    # Scroll: a short window, then change the mode in the middle of the page and at the end.
    Select-Combo 'CTRL_PRESELECT_CANDIDATE' 0
    Set-WindowHeight ([int](650 * $scale))
    Set-Scroll 0
    $step = [IntPtr]1   # SB_LINEDOWN
    1..3 | ForEach-Object { [void][Win]::SendMessageW($content, 0x0115, $step, [IntPtr]::Zero) }
    $middle = Get-Scroll
    Select-Combo 'CTRL_PRESELECT_CANDIDATE' 2
    $after = Get-Scroll
    Assert-That ($after.nPos -eq $middle.nPos) "the scroll position stays at $($middle.nPos) in the middle of the page"
    Assert-That ($after.nMax -lt $middle.nMax) "the scroll range shrinks from $($middle.nMax) to $($after.nMax)"
    Save-Picture 'smart-array-scrolled.png'
    Set-Scroll 100000
    Select-Combo 'CTRL_PRESELECT_CANDIDATE' 0
    Select-Combo 'CTRL_PRESELECT_CANDIDATE' 2
    $end = Get-Scroll
    Assert-That ($end.nPos -le ($end.nMax - $end.nPage)) "the position $($end.nPos) stays inside the new range"
}
finally {
    if ($script:proc -and -not $script:proc.HasExited) { $script:proc.Kill(); $script:proc.WaitForExit() }
    if (Test-Path $profileDir) { Remove-Item -Recurse -Force $profileDir -Confirm:$false }
}
"Failures: $failures"
exit $failures
