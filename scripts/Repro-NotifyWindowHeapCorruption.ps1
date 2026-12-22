# Repro-NotifyWindowHeapCorruption.ps1
#
# Purpose: reproduce the Notepad heap corruption crash (0xc0000374) that occurs
# after Notepad loses focus while DIME holds a notify window.
# The script runs inside the test VM, in the session of the signed-in user.
# DIME must be the active input method of Notepad, in Chinese mode.
#
# Each iteration does these steps:
#   1. Start Notepad if it does not run. Move it to the foreground.
#   2. Type one Array character and commit it with Enter.
#   3. Wait (-WaitSeconds) until the Chinese/English notify window shows and hides.
#   4. Open a File Explorer window (or DIMESettings.exe) to take the focus.
#   5. Watch the Notepad process for -WatchSeconds seconds.
#   6. Close the window that took the focus.
#
# Use:
#   powershell -NoProfile -ExecutionPolicy Bypass -File Repro-NotifyWindowHeapCorruption.ps1 `
#       -Iterations 10 -WaitSeconds 5.5 -OutFile C:\dimeheap\run.csv
#
# Parameters:
#   -Iterations    Number of iterations. The default is 10.
#   -WaitSeconds   Delay between the last key and the focus loss. The default is 5.5.
#   -WatchSeconds  Time to watch Notepad after the focus loss. The default is 8.
#   -FocusTaker    "Explorer", "Settings" or "None". The default is "Explorer".
#                  "None" opens no window. Use it to show that Notepad stays alive without a focus loss.
#   -Folder        The folder that File Explorer opens. The default is C:\dimeheap.
#   -DumpFolder    The WER LocalDumps folder of Notepad. The default is C:\dimeheap\dumps.
#   -OutFile       Optional CSV file for the results.
#
# Output: one line for each iteration, then a summary line "CRASHED x / n".
# The script changes no system setting. It writes only the optional CSV file.

param(
    [int]$Iterations = 10,
    [double]$WaitSeconds = 5.5,
    [double]$WatchSeconds = 8,
    [ValidateSet('Explorer', 'Settings', 'None')][string]$FocusTaker = 'Explorer',
    [string]$Folder = 'C:\dimeheap',
    [string]$DumpFolder = 'C:\dimeheap\dumps',
    [string]$OutFile = ''
)

Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;

public static class ReproInput
{
    [StructLayout(LayoutKind.Sequential)]
    struct KEYBDINPUT { public ushort wVk; public ushort wScan; public uint dwFlags; public uint time; public IntPtr dwExtraInfo; }
    [StructLayout(LayoutKind.Sequential)]
    struct MOUSEINPUT { public int dx; public int dy; public uint mouseData; public uint dwFlags; public uint time; public IntPtr dwExtraInfo; }
    [StructLayout(LayoutKind.Explicit)]
    struct INPUTUNION { [FieldOffset(0)] public KEYBDINPUT ki; [FieldOffset(0)] public MOUSEINPUT mi; }
    [StructLayout(LayoutKind.Sequential)]
    struct INPUT { public uint type; public INPUTUNION u; }

    [DllImport("user32.dll", SetLastError = true)]
    static extern uint SendInput(uint count, INPUT[] inputs, int size);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr hwnd);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hwnd, out uint pid);
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr hwnd, int cmd);
    [DllImport("user32.dll")] public static extern bool IsIconic(IntPtr hwnd);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr hwnd);

    public static void Key(ushort vk)
    {
        INPUT[] inputs = new INPUT[2];
        inputs[0].type = 1; inputs[0].u.ki.wVk = vk;
        inputs[1].type = 1; inputs[1].u.ki.wVk = vk; inputs[1].u.ki.dwFlags = 2;
        SendInput(1, new INPUT[] { inputs[0] }, Marshal.SizeOf(typeof(INPUT)));
        System.Threading.Thread.Sleep(40);
        SendInput(1, new INPUT[] { inputs[1] }, Marshal.SizeOf(typeof(INPUT)));
    }

    public static uint ForegroundPid()
    {
        uint pid;
        GetWindowThreadProcessId(GetForegroundWindow(), out pid);
        return pid;
    }

    [StructLayout(LayoutKind.Sequential)]
    public struct RECT { public int left, top, right, bottom; }
    [DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr hwnd, out RECT rect);
    [DllImport("user32.dll")] static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] static extern bool SetProcessDPIAware();

    // A click in the text area gives Notepad the focus as a user does.
    // The script sends no Alt key, because Alt moves the focus to the menu of Notepad.
    public static bool Activate(IntPtr hwnd)
    {
        SetProcessDPIAware();
        if (IsIconic(hwnd)) ShowWindow(hwnd, 9);
        if (GetForegroundWindow() != hwnd)
        {
            RECT rect;
            GetWindowRect(hwnd, out rect);
            SetCursorPos((rect.left + rect.right) / 2, (rect.top + rect.bottom) / 2);
            INPUT[] click = new INPUT[2];
            click[0].type = 0; click[0].u.mi.dwFlags = 0x0002;
            click[1].type = 0; click[1].u.mi.dwFlags = 0x0004;
            SendInput(2, click, Marshal.SizeOf(typeof(INPUT)));
            System.Threading.Thread.Sleep(500);
        }
        return GetForegroundWindow() == hwnd;
    }
}
'@

function Get-NotepadProcess {
    Get-Process -Name Notepad -ErrorAction SilentlyContinue |
        Where-Object { $_.MainWindowHandle -ne [IntPtr]::Zero -and [ReproInput]::IsWindowVisible($_.MainWindowHandle) } |
        Sort-Object StartTime | Select-Object -Last 1
}

function Close-FocusTaker {
    if ($FocusTaker -eq 'Explorer') {
        $shell = New-Object -ComObject Shell.Application
        foreach ($window in @($shell.Windows())) {
            try {
                if ($window.Document.Folder.Self.Path -eq $Folder) { $window.Quit() }
            } catch { }
        }
    } elseif ($FocusTaker -eq 'Settings') {
        Get-Process -Name DIMESettings -ErrorAction SilentlyContinue | Stop-Process -Force
    }
}

$results = @()
$crashes = 0
for ($i = 1; $i -le $Iterations; $i++) {
    $notepad = Get-NotepadProcess
    if (-not $notepad) {
        # Start Notepad through the shell. A direct start from a hidden agent process gives a hidden window.
        Start-Process explorer.exe 'shell:AppsFolder\Microsoft.WindowsNotepad_8wekyb3d8bbwe!App'
        Start-Sleep -Seconds 5
        $notepad = Get-NotepadProcess
    }
    if (-not $notepad) { Write-Output "$i ERROR no Notepad window"; continue }

    $active = [ReproInput]::Activate($notepad.MainWindowHandle)
    Start-Sleep -Milliseconds 700
    $dumpsBefore = @(Get-ChildItem $DumpFolder -ErrorAction SilentlyContinue).Count

    # "T" then Space selects the first Array candidate. Enter commits the composition.
    [ReproInput]::Key(0x54); Start-Sleep -Milliseconds 150
    [ReproInput]::Key(0x20); Start-Sleep -Milliseconds 150
    [ReproInput]::Key(0x0D)

    # Notepad must stay alive until the focus loss. An earlier exit is a different failure.
    $keysDone = Get-Date
    $exitedBeforeFocusLoss = $false
    while (((Get-Date) - $keysDone).TotalSeconds -lt $WaitSeconds) {
        Start-Sleep -Milliseconds 100
        if (-not (Get-Process -Id $notepad.Id -ErrorAction SilentlyContinue)) { $exitedBeforeFocusLoss = $true; break }
    }

    $foregroundBefore = [ReproInput]::ForegroundPid()
    $start = Get-Date
    if (-not $exitedBeforeFocusLoss) {
        if ($FocusTaker -eq 'Explorer') { Start-Process explorer.exe $Folder }
        elseif ($FocusTaker -eq 'Settings') { Start-Process 'C:\Program Files\DIME\DIMESettings.exe' }
    }

    $exitedAfter = $null
    while (((Get-Date) - $start).TotalSeconds -lt $WatchSeconds) {
        Start-Sleep -Milliseconds 200
        if (-not (Get-Process -Id $notepad.Id -ErrorAction SilentlyContinue)) {
            $exitedAfter = [math]::Round(((Get-Date) - $start).TotalSeconds, 1)
            break
        }
    }
    # WER keeps the process until the dump is complete. Count a new dump as a crash too.
    Start-Sleep -Milliseconds 500
    $dumpsAfter = @(Get-ChildItem $DumpFolder -ErrorAction SilentlyContinue).Count
    $crashed = ($null -ne $exitedAfter) -or ($dumpsAfter -gt $dumpsBefore)
    if ($crashed) { $crashes++ }

    $row = [pscustomobject]@{
        Iteration        = $i
        NotepadPid       = $notepad.Id
        Activated        = $active
        ForegroundWasNotepad = ($foregroundBefore -eq $notepad.Id)
        ExitedBeforeFocusLoss = $exitedBeforeFocusLoss
        WaitSeconds      = $WaitSeconds
        FocusTaker       = $FocusTaker
        Crashed          = $crashed
        ExitedAfterSec   = $exitedAfter
        NewDumps         = $dumpsAfter - $dumpsBefore
    }
    $results += $row
    Write-Output ("{0} pid={1} activated={2} fgNotepad={3} exitedBeforeFocusLoss={4} crashed={5} exitedAfter={6} newDumps={7}" -f `
        $i, $notepad.Id, $active, $row.ForegroundWasNotepad, $exitedBeforeFocusLoss, $crashed, $exitedAfter, $row.NewDumps)

    Close-FocusTaker
    if ($crashed) {
        # Let WER finish the dump and let Notepad start again.
        Start-Sleep -Seconds 6
    } else {
        Start-Sleep -Seconds 1
    }
}

Write-Output "CRASHED $crashes / $Iterations"
if ($OutFile) { $results | Export-Csv -NoTypeInformation -Path $OutFile }
