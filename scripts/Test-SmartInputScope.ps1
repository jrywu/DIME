# 在測試環境驗證智慧選字不會寫入私人欄位或密碼欄的選字紀錄。
# 將 DIME 注音設為標準鍵盤與智慧選字，在新的 64 位元 Windows PowerShell 執行 .\scripts\Test-SmartInputScope.ps1。
# 執行時請勿操作鍵盤。每次測試以獨立的暫存詞庫接收寫入。
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Windows.Forms
Add-Type -Name ScopeProbe -Namespace DimeTest -MemberDefinition @'
[DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
[DllImport("msctf.dll")] public static extern int SetInputScope(IntPtr hwnd, int scope);
[DllImport("user32.dll")] public static extern void keybd_event(byte key, byte scan, uint flags, UIntPtr extra);
'@

# DIME 可能仍開啟詞庫，因此允許其他程式寫入。
function Get-DatabaseHash([string]$Path) {
    $stream = [IO.File]::Open($Path, 'Open', 'Read', 'ReadWrite,Delete')
    try { [BitConverter]::ToString([Security.Cryptography.SHA256]::Create().ComputeHash($stream)) } finally { $stream.Dispose() }
}

# 目前的執行緒改用 DIME 注音，不受系統的預設輸入法影響。
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
[ComImport, Guid("71C6E74C-0F28-11D8-A82A-00065B84435C"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
public interface IDimeProfiles { void ActivateProfile(uint type, ushort language, ref Guid service, ref Guid profile, IntPtr layout, uint flags); }
public static class DimePhonetic {
    public static void Activate() {
        var profiles = (IDimeProfiles)Activator.CreateInstance(Type.GetTypeFromCLSID(new Guid("33C53A50-F456-4884-B049-85FD643ECFED")));
        Guid service = new Guid("1DE68A87-FF3B-46A0-8F80-46730B2491B1"), profile = new Guid("26892981-14E3-447B-AF2C-9067CD4A4A8A");
        profiles.ActivateProfile(1, 0x0404, ref service, ref profile, IntPtr.Zero, 0x10000005);
    }
}
'@

function Wait-ProbeEvents([int]$Milliseconds) {
    $timer = [Diagnostics.Stopwatch]::StartNew()
    while ($timer.ElapsedMilliseconds -lt $Milliseconds) {
        [Windows.Forms.Application]::DoEvents()
        Start-Sleep -Milliseconds 10
    }
}

function Send-ProbeKey([int]$Code) {
    if ([DimeTest.ScopeProbe]::GetForegroundWindow() -ne $form.Handle -or !$box.Focused) {
        throw '測試欄位失去焦點，已停止輸入。'
    }
    $shift = $Code -gt 255
    if ($shift) { [DimeTest.ScopeProbe]::keybd_event(16,42,0,[UIntPtr]::Zero) }
    try {
        if ($shift) { Wait-ProbeEvents 60 }
        $key = $Code -band 255
        [DimeTest.ScopeProbe]::keybd_event($key,0,[int]$shift,[UIntPtr]::Zero)
        [DimeTest.ScopeProbe]::keybd_event($key,0,(2+[int]$shift),[UIntPtr]::Zero)
        if ($shift) { Wait-ProbeEvents 70 }
    } finally {
        if ($shift) { [DimeTest.ScopeProbe]::keybd_event(16,42,2,[UIntPtr]::Zero) }
    }
    Wait-ProbeEvents 120
}

function Test-ProbeScope([int]$Scope, [bool]$AddPhrase) {
    $env:LOCALAPPDATA = Join-Path $tempRoot "$Scope-$AddPhrase"
    $folder = Join-Path $env:LOCALAPPDATA 'DIME'
    New-Item -ItemType Directory -Path $folder -Force | Out-Null
    $db = Join-Path $folder 'lime.db'
    Copy-Item -LiteralPath $seed -Destination $db
    (Get-Item $db).IsReadOnly = $false
    $form = New-Object Windows.Forms.Form
    $form.Text = "DIME scope $Scope"
    $box = New-Object Windows.Forms.TextBox
    $box.Multiline = $true
    $box.AcceptsReturn = $true
    $box.Dock = 'Fill'
    $form.Controls.Add($box)
    try {
        $form.Show()
        $shell = New-Object -ComObject WScript.Shell
        $shell.SendKeys('%{ESC}')
        [void]$shell.AppActivate($PID)
        $form.Activate()
        [void]$box.Focus()
        Wait-ProbeEvents 400
        [DimePhonetic]::Activate()
        Wait-ProbeEvents 1000
        if ([DimeTest.ScopeProbe]::SetInputScope($box.Handle,$Scope) -ne 0) {
            throw "無法指定輸入範圍 $Scope"
        }
        Wait-ProbeEvents 200
        foreach ($key in 87,85,48,32,70,85,52) { Send-ProbeKey $key }
        if ($AddPhrase) {
            # Shift + ← 選取兩字，按 Enter 新增詞語，再按 Enter 上字。
            foreach ($key in 293,13,13) { Send-ProbeKey $key }
        } else {
            foreach ($key in 40,50,13) { Send-ProbeKey $key }
        }
        Wait-ProbeEvents 1000
        $changed = (Get-DatabaseHash $db) -ne $seedHash
        $result = $box.Text.TrimEnd([char]13,[char]10)
        $codes = ($result.ToCharArray() | ForEach-Object { '{0:X4}' -f [int]$_ }) -join ' '
        "scope=$Scope add=$AddPhrase text=$codes changed=$changed"
        if ($Scope -eq 31) {
            # 密碼欄位直接收到按鍵，DIME 不組字。Shift + ← 選取最後一字，Enter 以換行取代。
            $keys = if ($AddPhrase) { 'wu0 fu' } else { 'wu0 fu42' }
            if ($result -cne $keys) { throw '密碼欄位未直接收到按鍵。' }
        } elseif ($result.Length -ne 2 -or $result -notmatch '^[\u3400-\u9fff]{2}$') {
            throw '未輸入兩個漢字，請檢查輸入法。'
        }
        if ($changed -ne ($Scope -eq 0)) { throw "輸入範圍 $Scope 的詞庫寫入結果有誤。" }
    } finally {
        $form.Close()
        $form.Dispose()
    }
}

$seed = Join-Path $env:ProgramW6432 'DIME\lime.db'
$seedHash = Get-DatabaseHash $seed
$original = $env:LOCALAPPDATA
$tempRoot = Join-Path ([IO.Path]::GetTempPath()) ('DimeScope-' + [guid]::NewGuid())
New-Item -ItemType Directory -Path $tempRoot | Out-Null
try {
    foreach ($save in $false,$true) {
        foreach ($scope in 0,61,31) { Test-ProbeScope $scope $save }
    }
} finally {
    $env:LOCALAPPDATA = $original
    if ((Resolve-Path -LiteralPath $tempRoot).Path -eq $tempRoot -and
        (Split-Path $tempRoot -Leaf) -match '^DimeScope-[a-f0-9-]{36}$') {
        Remove-Item -LiteralPath $tempRoot -Recurse -Force
    }
}
