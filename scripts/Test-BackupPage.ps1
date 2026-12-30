<#
Purpose: Check the page 備份與還原 of DIMESettings.exe in the real window and capture pictures.
Use:     pwsh -File scripts/Test-BackupPage.ps1 -Exe src/Release/DIMESettings.exe -Seed installer/lime.db -OutDir txt/backup-pictures
Notes:   The script also checks 合併 and the choice of the table of 自建.
         Build DIMESettings.
         The program runs with a temporary USERPROFILE, so it does not read or write the real DIME profile.
         The script stops the process instead of closing it, so the saved window position does not change.
         The script tests a temporary copy with a different single-instance name. Thus an open settings window stays as it is.
         -Lime takes backup files of LIME. The script restores each one and captures the question and the result.
         Do not use the keyboard or the mouse in the test window.
         Use a computer without an installed DIME. An installed DIME.dll loads in the window and keeps lime.db open.
         The last part of the test then cannot damage the database.
#>
param(
    [Parameter(Mandatory)][string]$Exe,
    [Parameter(Mandatory)][string]$Seed,
    [Parameter(Mandatory)][string]$OutDir,
    [string[]]$Lime = @()
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;
public static class BackupWin {
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
    public delegate bool Visit(IntPtr h, IntPtr l);
    [DllImport("user32.dll")] static extern bool EnumWindows(Visit v, IntPtr l);
    [DllImport("user32.dll")] static extern bool EnumChildWindows(IntPtr p, Visit v, IntPtr l);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetClassNameW(IntPtr h, StringBuilder b, int n);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr h, int id);
    [DllImport("user32.dll")] public static extern IntPtr SendMessageW(IntPtr h, int m, IntPtr w, IntPtr l);
    [DllImport("user32.dll", CharSet=CharSet.Unicode, EntryPoint="SendMessageW")] public static extern IntPtr SendText(IntPtr h, int m, IntPtr w, string l);
    [DllImport("user32.dll")] public static extern bool PostMessageW(IntPtr h, int m, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] public static extern bool IsWindowEnabled(IntPtr h);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr a, int x, int y, int cx, int cy, int f);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, int f);
    [DllImport("kernel32.dll")] public static extern bool LockFileEx(Microsoft.Win32.SafeHandles.SafeFileHandle h, int flags, int reserved, int low, int high, ref System.Threading.NativeOverlapped place);
    [DllImport("user32.dll")] public static extern uint GetDpiForWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern bool SetProcessDpiAwarenessContext(IntPtr c);
    static string Name(IntPtr h) { var b = new StringBuilder(256); GetClassNameW(h, b, 256); return b.ToString(); }
    public static IntPtr Top(uint pid, string name) {
        IntPtr found = IntPtr.Zero;
        EnumWindows((h, l) => { uint p; GetWindowThreadProcessId(h, out p);
            if (p == pid && IsWindowVisible(h) && Name(h) == name) { found = h; return false; } return true; }, IntPtr.Zero);
        return found;
    }
    // The visible edit box for the file name in the file dialog.
    public static IntPtr Edit(IntPtr dialog) {
        IntPtr found = IntPtr.Zero;
        EnumChildWindows(dialog, (h, l) => { if (Name(h) == "Edit" && IsWindowVisible(h)) { found = h; return false; } return true; }, IntPtr.Zero);
        return found;
    }
}
'@
[void][BackupWin]::SetProcessDpiAwarenessContext([IntPtr](-4))
$zero = [IntPtr]::Zero
New-Item -ItemType Directory -Force $OutDir | Out-Null
$OutDir = (Resolve-Path $OutDir).Path
$Exe = (Resolve-Path $Exe).Path
$profileDir = Join-Path $env:TEMP "dime-backup-page-$PID"
$roaming = "$profileDir\AppData\Roaming\DIME"
$personal = "$profileDir\AppData\Roaming\DIME\Private"
$package = "$profileDir\我的備份.limedb"
$failures = 0
$proc = $null

function Assert-That($condition, $message) {
    if ($condition) { "PASS $message" } else { "FAIL $message"; $script:failures++ }
}
function Wait-Top($class, $tries = 200) {
    for ($i = 0; $i -lt $tries; $i++) {
        $window = [BackupWin]::Top($proc.Id, $class)
        if ($window -ne $zero) { Start-Sleep -Milliseconds 300; return $window }
        Start-Sleep -Milliseconds 100
    }
    throw "The window $class did not open."
}
function Wait-NoTop($class) {
    for ($i = 0; $i -lt 200 -and [BackupWin]::Top($proc.Id, $class) -ne $zero; $i++) { Start-Sleep -Milliseconds 50 }
}
function Save-Picture($window, $file) {
    $r = [BackupWin+RECT]::new(); [void][BackupWin]::GetWindowRect($window, [ref]$r)
    $bitmap = [Drawing.Bitmap]::new($r.R - $r.L, $r.B - $r.T)
    $g = [Drawing.Graphics]::FromImage($bitmap)
    $dc = $g.GetHdc(); [void][BackupWin]::PrintWindow($window, $dc, 2); $g.ReleaseHdc($dc); $g.Dispose()
    $bitmap.Save((Join-Path $OutDir $file), [Drawing.Imaging.ImageFormat]::Png); $bitmap.Dispose()
    "Picture: $(Join-Path $OutDir $file)"
}
function Send-Click($window, [int]$x, [int]$y) {
    [void][BackupWin]::PostMessageW($window, 0x0201, [IntPtr]1, [IntPtr](($y -shl 16) -bor $x))
    Start-Sleep -Milliseconds 400
}
# Click a sidebar item. SettingsGeometry.h has the positions.
function Open-Page([int]$index) {
    $geometry = Get-Content "$PSScriptRoot/../src/DIMESettings/SettingsGeometry.h" -Raw
    $start = [int][regex]::Match($geometry, 'sidebarStartY\s*=\s*(\d+)').Groups[1].Value
    $height = [int][regex]::Match($geometry, 'sidebarItemH\s*=\s*(\d+)').Groups[1].Value
    Send-Click $main ([int](60 * $scale)) ([int](($start + $height * ($index + 0.5)) * $scale))
}
# Control ids are 3000 + SettingsControlId: 400 is CTRL_BACKUP, 401 is CTRL_RESTORE and 402 is CTRL_MERGE.
function Push-Button([int]$id) {
    $button = [BackupWin]::GetDlgItem($content, 3000 + $id)
    if ($button -eq $zero) { throw "Button $id is missing." }
    [void][BackupWin]::PostMessageW($button, 0x00F5, $zero, $zero)   # BM_CLICK
}
function Select-File($path) {
    $dialog = Wait-Top '#32770'
    Start-Sleep -Milliseconds 700
    # Type the path. The dialog can keep the suggested name after WM_SETTEXT.
    $edit = [BackupWin]::Edit($dialog)
    [void][BackupWin]::SendMessageW($edit, 0x00B1, $zero, [IntPtr](-1))              # EM_SETSEL
    foreach ($ch in $path.ToCharArray()) { [void][BackupWin]::SendMessageW($edit, 0x0102, [IntPtr][int]$ch, $zero) }   # WM_CHAR
    Start-Sleep -Milliseconds 300
    [void][BackupWin]::PostMessageW($dialog, 0x0111, [IntPtr]1, $zero)              # IDOK
    Wait-NoTop '#32770'
}
# Button 0 is the first button from the right.
function Close-Message($window, [int]$button) {
    $r = [BackupWin+RECT]::new(); [void][BackupWin]::GetClientRect($window, [ref]$r)
    Send-Click $window ([int]($r.R - (20 + 44 + $button * 96) * $scale)) ([int]($r.B - 30 * $scale))
    Wait-NoTop 'DIMEThemedMsgBoxClass'
}
function Get-Value($mode, $key) {
    $file = @{ dayi = 'DayiConfig.ini'; array = 'ArrayConfig.ini' }[$mode]
    ((Get-Content "$roaming\$file" -Encoding unicode) -match "^$key\b") -replace '.*=\s*', ''
}
function Start-Settings($arguments) {
    $start = [Diagnostics.ProcessStartInfo]::new($Exe, $arguments)
    $start.UseShellExecute = $false
    $start.Environment['USERPROFILE'] = $profileDir
    $start.Environment['APPDATA'] = "$profileDir\AppData\Roaming"
    $start.Environment['LOCALAPPDATA'] = "$profileDir\AppData\Local"
    [Diagnostics.Process]::Start($start)
}

try {
    # The file dialog needs the folders Desktop and Documents.
    New-Item -ItemType Directory -Force $roaming, $personal, "$profileDir\Desktop", "$profileDir\Documents" | Out-Null
    Copy-Item $Seed "$personal\lime.db"
    $code = [IO.File]::ReadAllBytes($Exe)
    $text = [Text.Encoding]::Latin1.GetString($code)
    $name = [Text.Encoding]::Latin1.GetString([Text.Encoding]::Unicode.GetBytes('{B11F1FB2-3ECC-409E-A036-4162ADCEF1A3}'))
    $place = $text.IndexOf($name, [StringComparison]::Ordinal)
    if ($place -lt 0) { throw 'The single-instance name is not in the program.' }
    for (; $place -ge 0; $place = $text.IndexOf($name, $place + 1, [StringComparison]::Ordinal)) {
        $code[$place + 2] = [byte][char]'0'
    }
    $Exe = "$profileDir\DIMESettings.exe"
    [IO.File]::WriteAllBytes($Exe, $code)
    [IO.File]::WriteAllText("$roaming\Generic.cin", "%chardef begin`r`na 人`r`n%chardef end`r`n", [Text.Encoding]::Unicode)
    [IO.File]::WriteAllText("$roaming\DAYI-CUSTOM.txt", "a 自訂`r`n", [Text.Encoding]::Unicode)
    foreach ($mode in 'dayi', 'array') { (Start-Settings "--mode $mode --set FontSize 22").WaitForExit() }

    $proc = Start-Settings '--mode dayi'
    $main = Wait-Top 'DIMESettingsMainClass'
    $content = [BackupWin]::GetDlgItem($main, 2000)
    $scale = [BackupWin]::GetDpiForWindow($main) / 96.0
    [void][BackupWin]::SetWindowPos($main, $zero, 40, 20, [int](900 * $scale), [int](620 * $scale), 0x0014)
    Open-Page 7
    Save-Picture $main '1-page.png'

    Push-Button 400
    Select-File $package
    $message = Wait-Top 'DIMEThemedMsgBoxClass'
    Save-Picture $message '2-backup-done.png'
    Assert-That (Test-Path $package) 'the page writes the backup'
    Close-Message $message 0

    # Change the profile. The restore must bring back the earlier values.
    foreach ($mode in 'dayi', 'array') { (Start-Settings "--mode $mode --set FontSize 40").WaitForExit() }
    [IO.File]::WriteAllText("$roaming\Generic.cin", 'changed', [Text.Encoding]::Unicode)
    [IO.File]::WriteAllText("$roaming\Phone.cin", 'a table of the user', [Text.Encoding]::Unicode)

    Push-Button 401
    Select-File $package
    $message = Wait-Top 'DIMEThemedMsgBoxClass'
    Save-Picture $message '3-restore-question.png'
    [void][BackupWin]::PostMessageW($message, 0x0100, [IntPtr]13, $zero)   # Enter selects the default button.
    Wait-NoTop 'DIMEThemedMsgBoxClass'
    Start-Sleep -Milliseconds 300
    Assert-That ((Get-Value dayi FontSize) -eq '40') 'Enter in the question does not restore'

    Push-Button 401
    Select-File $package
    $message = Wait-Top 'DIMEThemedMsgBoxClass'
    Close-Message $message 1
    $message = Wait-Top 'DIMEThemedMsgBoxClass'
    Save-Picture $message '4-restore-done.png'
    Assert-That (-not [BackupWin]::IsWindowEnabled($main)) 'the window waits for the message'
    Close-Message $message 0
    Assert-That ([BackupWin]::IsWindowEnabled($main)) 'the window accepts input again'
    Assert-That ((Get-Value dayi FontSize) -eq '22' -and (Get-Value array FontSize) -eq '22') 'the restore brings back the settings of each input method'
    Assert-That ((Get-Content "$roaming\Generic.cin" -Encoding unicode -Raw) -match '人') 'the restore brings back the table'
    $safety = @(Get-ChildItem $personal -Filter 'BeforeRestore*')
    Assert-That ($safety.Count -eq 1 -and $safety[0].Name -match '^BeforeRestore-\d{8}-\d{6}\.limedb$') 'the safety backup has the date and time in its name'

    # 合併 keeps the settings and the table of this computer.
    [IO.File]::WriteAllText("$roaming\DAYI-CUSTOM.txt", "b 這裡`r`n", [Text.Encoding]::Unicode)
    [IO.File]::WriteAllText("$roaming\Generic.cin", "%chardef begin`r`na 火`r`n%chardef end`r`n", [Text.Encoding]::Unicode)
    Push-Button 402
    Select-File $package
    $message = Wait-Top 'DIMEThemedMsgBoxClass'
    Save-Picture $message '11-merge-question.png'
    [void][BackupWin]::PostMessageW($message, 0x0100, [IntPtr]13, $zero)   # Enter selects the default button.
    Wait-NoTop 'DIMEThemedMsgBoxClass'
    Start-Sleep -Milliseconds 300
    Assert-That ((Get-Content "$roaming\DAYI-CUSTOM.txt" -Encoding unicode -Raw) -notmatch '自訂') 'Enter in the question does not merge'
    Push-Button 402
    Select-File $package
    $message = Wait-Top 'DIMEThemedMsgBoxClass'
    Close-Message $message 1
    $message = Wait-Top 'DIMEThemedMsgBoxClass'
    Save-Picture $message '12-merge-done.png'
    Close-Message $message 0
    $lines = Get-Content "$roaming\DAYI-CUSTOM.txt" -Encoding unicode -Raw
    Assert-That ($lines -match '(?s)這裡.*自訂') 'the merge adds the missing line at the end'
    Assert-That ((Get-Content "$roaming\Generic.cin" -Encoding unicode -Raw) -match '火') 'the merge keeps the present table'
    Assert-That ((Get-Value dayi FontSize) -eq '22') 'the merge keeps the settings'
    Assert-That (@(Get-ChildItem $personal -Filter 'BeforeRestore*').Count -eq 2) 'the merge writes a safety backup first'
    # The later checks count from one safety backup.
    Get-ChildItem $personal -Filter 'BeforeRestore*' | Sort-Object Name | Select-Object -Skip 1 | Remove-Item

    # The command must not restore while this window keeps the current settings.
    $command = Start-Settings "--restore ""$package"""
    $command.WaitForExit()
    Assert-That ($command.ExitCode -eq 2 -and @(Get-ChildItem $personal -Filter 'BeforeRestore*').Count -eq 1) 'the command --restore stops while the window is open'

    # A change in the open window must keep the restored values.
    Open-Page 0

    $combos = 1..60 | Where-Object { [BackupWin]::GetDlgItem($content, 3000 + $_) -ne $zero }
    $id = $combos | Where-Object { [int64][BackupWin]::SendMessageW([BackupWin]::GetDlgItem($content, 3000 + $_), 0x0146, $zero, $zero) -gt 1 } | Select-Object -First 1
    $combo = [BackupWin]::GetDlgItem($content, 3000 + $id)
    $selection = [int64][BackupWin]::SendMessageW($combo, 0x0147, $zero, $zero)
    $written = (Get-Item "$roaming\DayiConfig.ini").LastWriteTimeUtc
    [void][BackupWin]::SendMessageW($combo, 0x014E, [IntPtr]([int]($selection -eq 0)), $zero)
    [void][BackupWin]::SendMessageW($content, 0x0111, [IntPtr]((3000 + $id) -bor (1 -shl 16)), $combo)
    Start-Sleep -Milliseconds 300
    Assert-That ((Get-Item "$roaming\DayiConfig.ini").LastWriteTimeUtc -gt $written) 'a later change writes the settings'
    Assert-That ((Get-Value dayi FontSize) -eq '22') 'a later change keeps the restored settings'

    # The page of 自建 has the choice of the table. The supplied database has no other table with rows, so the list has one item.
    # Control 48 is CTRL_GENERIC_TABLE.
    Open-Page 4
    $choice = [BackupWin]::GetDlgItem($content, 3048)
    Assert-That ($choice -ne $zero) 'the page of 自建 has the choice of the table'
    Assert-That ([int64][BackupWin]::SendMessageW($choice, 0x0146, $zero, $zero) -eq 1) 'the choice has only Generic.cin'
    Save-Picture $main '13-generic-table.png'

    Open-Page 7
    $number = 0
    foreach ($file in $Lime) {
        $number++
        Push-Button 401
        Select-File (Resolve-Path $file).Path
        $message = Wait-Top 'DIMEThemedMsgBoxClass'
        Save-Picture $message "8-lime-$number-question.png"
        Close-Message $message 1
        $message = Wait-Top 'DIMEThemedMsgBoxClass'
        Save-Picture $message "8-lime-$number-result.png"
        Close-Message $message 0
        Assert-That ((Get-Value dayi FontSize) -eq '22') 'the restore of a LIME backup keeps the settings'
        Get-ChildItem $personal -Filter 'BeforeRestore*' | Sort-Object Name | Select-Object -Skip 1 | Remove-Item
    }

    # A file that is not a backup.
    $bad = "$profileDir\bad.limedb"; Set-Content $bad 'not a backup'
    Push-Button 401
    Select-File $bad
    $message = Wait-Top 'DIMEThemedMsgBoxClass'
    Save-Picture $message '5-refused.png'
    Close-Message $message 0

    # A failed restore also shows the name of its safety backup. This lock imitates an application.
    $busy = [IO.File]::Open("$personal\lime.db", 'Open', 'ReadWrite', 'ReadWrite')
    try {
        # SQLite readers lock 510 bytes at this place. A reader permits the safety backup but blocks the restore.
        $place = [Threading.NativeOverlapped]::new(); $place.OffsetLow = 0x40000002
        Assert-That ([BackupWin]::LockFileEx($busy.SafeFileHandle, 1, 0, 510, 0, [ref]$place)) 'the test locks the database'
        Push-Button 401
        Select-File $package
        $message = Wait-Top 'DIMEThemedMsgBoxClass'
        Close-Message $message 1
        $message = Wait-Top 'DIMEThemedMsgBoxClass'
        Save-Picture $message '6-restore-busy.png'
        Assert-That (@(Get-ChildItem $personal -Filter 'BeforeRestore*').Count -eq 2) 'a failed restore keeps both safety backups'
        Close-Message $message 0
    } finally { $busy.Dispose() }

    # A program that shares nothing stops the safety backup. The message must name this cause. The data stays.
    $before = (Get-FileHash "$personal\lime.db").Hash
    $busy = [IO.File]::Open("$personal\lime.db", 'Open', 'ReadWrite', 'None')
    try {
        Push-Button 401
        Select-File $package
        $message = Wait-Top 'DIMEThemedMsgBoxClass'
        Close-Message $message 1
        $message = Wait-Top 'DIMEThemedMsgBoxClass'
        Save-Picture $message '10-no-safety-backup.png'
        Close-Message $message 0
    } finally { $busy.Dispose() }
    Assert-That ((Get-FileHash "$personal\lime.db").Hash -eq $before -and @(Get-ChildItem $personal -Filter 'BeforeRestore*').Count -eq 2) 'a restore without a safety backup changes no data'

    # DIME updates the word database in another process. The restore waits 20 seconds.
    $locks = 'maintenance.lock', 'database-update.lock'
    $update = $locks | ForEach-Object { [IO.File]::Open("$personal\$_", 'OpenOrCreate', 'Write', 'None') }
    try {
        Push-Button 401
        Select-File $package
        $message = Wait-Top 'DIMEThemedMsgBoxClass'
        Close-Message $message 1
        $message = Wait-Top 'DIMEThemedMsgBoxClass' 400
        Save-Picture $message '9-restore-during-update.png'
        Close-Message $message 0
    } finally { $update | ForEach-Object Dispose; $locks | ForEach-Object { Remove-Item "$personal\$_" -ErrorAction SilentlyContinue } }

    # A damaged database and a table that another program holds.
    [IO.File]::WriteAllBytes("$personal\lime.db", [byte[]]::new(8192))
    $held = [IO.File]::Open("$roaming\Generic.cin", 'Open', 'Read', 'Read')
    try {
        Push-Button 401
        Select-File $package
        $message = Wait-Top 'DIMEThemedMsgBoxClass'
        Close-Message $message 1
        $message = Wait-Top 'DIMEThemedMsgBoxClass'
        Save-Picture $message '7-restore-incomplete.png'
        Close-Message $message 0
    } finally { $held.Dispose() }
    Assert-That ((Get-Item "$personal\lime.db").Length -gt 1MB) 'the restore replaces a database without a header'
    Assert-That (-not $proc.HasExited) 'the program still runs'
}
finally {
    if ($proc -and -not $proc.HasExited) { $proc.Kill(); $proc.WaitForExit() }
    if (Test-Path $profileDir) { Remove-Item -Recurse -Force $profileDir -Confirm:$false }
}
"Failures: $failures"
exit $failures
