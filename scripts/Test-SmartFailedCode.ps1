# 驗證大易智慧選字遇到錯碼時保留原文和游標。使用預設大易碼表，最長四碼。
# 開啟「錯誤組字時清除字根」，在新的 64 位元 Windows PowerShell 執行 .\scripts\Test-SmartFailedCode.ps1。
# 執行時請勿操作鍵盤。
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Windows.Forms
Add-Type -Name FailedCode -Namespace DimeTest -MemberDefinition '[DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();[DllImport("user32.dll")] public static extern void keybd_event(byte key, byte scan, uint flags, UIntPtr extra);'

function Wait-InputEvents([int]$Milliseconds) {
    $timer = [Diagnostics.Stopwatch]::StartNew()
    while ($timer.ElapsedMilliseconds -lt $Milliseconds) {
        [Windows.Forms.Application]::DoEvents()
        Start-Sleep -Milliseconds 10
    }
}

$form = New-Object Windows.Forms.Form
$box = New-Object Windows.Forms.TextBox
$box.Multiline = $true
$box.AcceptsReturn = $true
$form.Controls.Add($box)
try {
    $form.Text = 'DIME SmartFailedCode'
    $box.Dock = 'Fill'
    $form.StartPosition = 'CenterScreen'
    $form.TopMost = $true
    $form.Show()
    $shell = New-Object -ComObject WScript.Shell
    [void]$shell.AppActivate($PID)
    $form.Activate()
    [void]$box.Focus()
    for ($attempt = 0; $attempt -lt 150; ++$attempt) {
        Wait-InputEvents 100
        if ([DimeTest.FailedCode]::GetForegroundWindow() -eq $form.Handle -and $box.Focused) { break }
    }
    Wait-InputEvents 300
    # P8、AB1C 輸入「其他」。回到「其」後輸入 QZXQ 加空白鍵或第五碼，再用 6 插入「車」。
    foreach ($last in 32,81) {
        $box.Clear()
        foreach ($key in 80,56,32,65,66,49,67,32,36,81,90,88,81,$last,54,32,13) {
            if ([DimeTest.FailedCode]::GetForegroundWindow() -ne $form.Handle -or !$box.Focused) {
                throw '測試欄位失去焦點，已停止輸入。'
            }
            [DimeTest.FailedCode]::keybd_event($key,0,0,[UIntPtr]::Zero)
            [DimeTest.FailedCode]::keybd_event($key,0,2,[UIntPtr]::Zero)
            Wait-InputEvents 120
        }
        $codes = ($box.Text.ToCharArray() | ForEach-Object { '{0:X4}' -f [int]$_ }) -join ' '
        "VK=$last text=$codes"
        if ($codes -ne '5176 8ECA 4ED6') { throw '錯碼後未能在原來的位置插入「車」。' }
    }
} finally {
    $form.Dispose()
}
