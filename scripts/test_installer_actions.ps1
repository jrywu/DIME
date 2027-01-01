# Tests custom actions of the installer without an installation.
#   Log: the actions write their lines to the log of Windows Installer, and they open no other file for it.
#   The tables in the folder Tables: the same work as for the DLL. MoveLockedDimeDll is not a part of this test.
#   DeleteDirectoryRecursive: it deletes a link in the folder, and the target of the link keeps its files.
#   EarlyRenameForValidate: no thread runs after Windows Installer unloads the DLL.
#   CleanupDimeDllBakUninstall: Windows deletes a DLL that is in use at the next restart.
#   CleanupDimeDllBak: Windows deletes a DLL backup that is in use at the next restart.
#   RollbackMoveLockedDimeDll: the same for the backups that are left. Without a DIME.dll, the backups stay.
#   MoveLockedDimeDll in a repair: the move of the earlier installation stays.
#   CleanupDimeDllBak: an installation keeps its new files at the next restart, also if an earlier removal could not delete
#     a file with the same name. A removal keeps the entries of the files that Windows must delete.
#   MoveLockedDimeDll and CleanupDimeDllBak: a second installation without a restart removes the move of the first one,
#     and a failed installation keeps it. A removal removes all moves into the folder.
#   ConfirmAndRemoveNsisInstall and CleanupDimeDllBak: no usable uninstaller of the old version stays. A small NSIS
#     program stands for the old version. This part needs NSIS. Without NSIS, the test skips it.
#
# Use: pwsh -NoProfile -File scripts\test_installer_actions.ps1 -Msi <DIME-64bit.msi>
#   -Msi     A DIME package. The test reads a copy of it, because the first action needs an MSI session.
#   -Source  The source file of the custom actions. Use it to test another version.
#   -MakeNsis  The compiler of NSIS.
#
# The test compiles the source file in a folder in %TEMP% and removes the folder.
# The NSIS program uses temporary keys in HKEY_CURRENT_USER, one for each registry view. The list of the files that
# Windows changes at the next restart is in a third temporary key, and the state of the installer is in a fourth one.
# The test removes these keys.
# The test replaces the registry functions, the system and program folders, and the deletion at restart.
# It refuses each change of a file outside its folder, so it cannot change an installed DIME.
param(
    [Parameter(Mandatory)][string]$Msi,
    [string]$Source = (Join-Path $PSScriptRoot '..\installer\wix\DIMEInstallerCA\DIMEInstallerCA.cpp'),
    [string]$MakeNsis = "${env:ProgramFiles(x86)}\NSIS\makensis.exe"
)
$ErrorActionPreference = 'Stop'
$env:NoDefaultCurrentDirectoryInExePath = $null
$include = (Resolve-Path (Join-Path $PSScriptRoot '..\installer\wix\DIMEInstallerCA')).Path
$Source = (Resolve-Path $Source).Path
$work = Join-Path $env:TEMP ('DimeActions-' + [guid]::NewGuid())
$testKey = 'Software\' + (Split-Path $work -Leaf)
$restartKey = "HKCU:\$testKey-restart"
$keys = @{ 64 = "HKCU:\$testKey-64"; 32 = "HKCU:\$testKey-32" }
New-Item -ItemType Directory $work | Out-Null
try {
    Copy-Item $Msi "$work\package.msi"
    Set-Content "$work\actions.cpp" @"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <msi.h>
#include <msiquery.h>
static HANDLE pending = CreateFileW(L"pending.txt", FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, 0, nullptr);
static bool Inside(LPCWSTR path)
{
    wchar_t full[1024], work[1024];
    if (!GetFullPathNameW(path, 1024, full, nullptr) || !GetCurrentDirectoryW(1024, work)) return false;
    return !_wcsnicmp(full, work, lstrlenW(work)) && full[lstrlenW(work)] == L'\\';
}
static BOOL WINAPI TestDelete(LPCWSTR path) { return Inside(path) && DeleteFileW(path); }
static BOOL WINAPI TestRemove(LPCWSTR path) { return Inside(path) && RemoveDirectoryW(path); }
static DWORD WINAPI TestVariable(LPCWSTR name, LPWSTR value, DWORD size) { return GetEnvironmentVariableW(wcsstr(name, L"(x86)") ? L"DIME_TEST_X86" : L"DIME_TEST_PROGRAMS", value, size); }
static BOOL WINAPI TestMove(LPCWSTR from, LPCWSTR to, DWORD flags)
{
    if (!Inside(from)) return FALSE;
    if (!(flags & MOVEFILE_DELAY_UNTIL_REBOOT)) return MoveFileExW(from, to, flags);
    char line[1024];
    const int size = WideCharToMultiByte(CP_UTF8, 0, from, -1, line, 1022, nullptr, nullptr);
    line[size - 1] = '\n';
    DWORD written;
    return WriteFile(pending, line, size, &written, nullptr);
}
static HANDLE WINAPI TestCreate(LPCWSTR name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES security, DWORD how, DWORD flags, HANDLE like)
{
    if (Inside(name)) return CreateFileW(name, access, share, security, how, flags, like);
    static HANDLE outside = CreateFileW(L"outside.txt", FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, 0, nullptr);
    DWORD written;
    WriteFile(outside, name, lstrlenW(name) * sizeof(wchar_t), &written, nullptr);
    return INVALID_HANDLE_VALUE;
}
// The parts that need the state of the installer set the variable DIME_TEST_STATE.
static const wchar_t stateKey[] = L"$($testKey -replace '\\', '\\')-state";
static bool HasState() { return GetEnvironmentVariableW(L"DIME_TEST_STATE", nullptr, 0) != 0; }
static LSTATUS WINAPI TestOpen(HKEY, LPCWSTR path, DWORD, REGSAM access, PHKEY key)
{
    if (wcsstr(path, L"InstallerState") && HasState()) return RegOpenKeyExW(HKEY_CURRENT_USER, stateKey, 0, access, key);
    if (!wcsstr(path, L"Session Manager")) return ERROR_FILE_NOT_FOUND;
    return RegOpenKeyExW(HKEY_CURRENT_USER, L"$($testKey -replace '\\', '\\')-restart", 0, access, key);
}
static LSTATUS WINAPI TestCreateKey(HKEY, LPCWSTR path, DWORD, LPWSTR, DWORD, REGSAM access, const LPSECURITY_ATTRIBUTES, PHKEY key, LPDWORD)
{
    if (!wcsstr(path, L"InstallerState") || !HasState()) return ERROR_ACCESS_DENIED;
    return RegCreateKeyExW(HKEY_CURRENT_USER, stateKey, 0, nullptr, 0, access, nullptr, key, nullptr);
}
static LSTATUS WINAPI TestDeleteState(HKEY, LPCWSTR path) { return wcsstr(path, L"InstallerState") && HasState() ? RegDeleteKeyW(HKEY_CURRENT_USER, stateKey) : ERROR_FILE_NOT_FOUND; }
static UINT WINAPI TestSystem(LPWSTR name, UINT) { lstrcpyW(name, L"system"); return 6; }
// The entries of the old version are in the temporary keys.
static LPCWSTR TestKey(bool narrow) { return narrow ? L"$($testKey -replace '\\', '\\')-32" : L"$($testKey -replace '\\', '\\')-64"; }
static LSTATUS WINAPI TestValue(HKEY, LPCWSTR, LPCWSTR value, DWORD flags, LPDWORD type, PVOID data, LPDWORD size)
{
    return RegGetValueW(HKEY_CURRENT_USER, TestKey(flags & RRF_SUBKEY_WOW6432KEY), value, flags & ~(RRF_SUBKEY_WOW6464KEY | RRF_SUBKEY_WOW6432KEY), type, data, size);
}
static LSTATUS WINAPI TestDeleteKey(HKEY, LPCWSTR, REGSAM view, DWORD) { return RegDeleteKeyW(HKEY_CURRENT_USER, TestKey(view & KEY_WOW64_32KEY)); }
static HRESULT WINAPI TestFolder(HWND, int, HANDLE, DWORD, LPWSTR path) { return GetEnvironmentVariableW(L"DIME_TEST_MENU", path, MAX_PATH) ? S_OK : E_FAIL; }
// The limit of 2 minutes is 2 seconds here.
static DWORD WINAPI TestWait(HANDLE process, DWORD time) { return WaitForSingleObject(process, time == 120000 ? 2000 : time); }
#define RegGetValueW TestValue
#define RegDeleteKeyExW TestDeleteKey
#define SHGetFolderPathW TestFolder
#define WaitForSingleObject TestWait
#define MoveFileExW TestMove
#define CreateFileW TestCreate
#define DeleteFileW(path) TestDelete(path) // DeleteFile is also the name of a structure member.
#define RemoveDirectoryW TestRemove
#define GetEnvironmentVariableW TestVariable
#define RegOpenKeyExW TestOpen
#define RegCreateKeyExW TestCreateKey
#define RegDeleteKeyW TestDeleteState
#define GetSystemDirectoryW TestSystem
#define GetSystemWow64DirectoryW TestSystem
#include "$($Source -replace '\\', '/')"
extern "C" __declspec(dllexport) void __stdcall DeleteFolder(LPCWSTR path) { DeleteDirectoryRecursive(path); }
"@
    Set-Content "$work\driver.cpp" @'
#include <windows.h>
#include <msi.h>
#include <msiquery.h>
#include <stdio.h>
#pragma comment(lib, "msi.lib")
typedef UINT (__stdcall *Action)(MSIHANDLE);
static LONG WINAPI Crash(EXCEPTION_POINTERS* error)
{
    TerminateProcess(GetCurrentProcess(), error->ExceptionRecord->ExceptionCode);
    return EXCEPTION_EXECUTE_HANDLER;
}
int wmain(int, wchar_t** argv)
{
    SetUnhandledExceptionFilter(Crash);
    HMODULE actions = LoadLibraryW(L"actions.dll");
    if (!actions) return 10;
    if (!wcscmp(argv[1], L"folder"))
    {
        reinterpret_cast<void (__stdcall*)(LPCWSTR)>(GetProcAddress(actions, "DeleteFolder"))(argv[2]);
        return 0;
    }
    if (!wcscmp(argv[1], L"thread"))
    {
        MsiSetInternalUI(INSTALLUILEVEL_NONE, nullptr);
        MsiEnableLogW(INSTALLLOGMODE_INFO, L"thread.log", 0);
        MSIHANDLE session = 0;
        wchar_t package[MAX_PATH];
        GetFullPathNameW(L"package.msi", MAX_PATH, package, nullptr);
        const UINT opened = MsiOpenPackageExW(package, MSIOPENPACKAGEFLAGS_IGNOREMACHINESTATE, &session);
        if (opened) { printf("MsiOpenPackageEx %u\n", opened); return 11; }
        wchar_t list[600] = L"1.0|", file[MAX_PATH];
        GetFullPathNameW(L"files\\amd64\\DIME.dll", MAX_PATH, file, nullptr);
        wcscat_s(list, file);
        MsiSetPropertyW(session, L"REMOVE", L"ALL");
        MsiSetPropertyW(session, L"MoveLockedDimeDllUninstall", list);
        if (reinterpret_cast<Action>(GetProcAddress(actions, "EarlyRenameForValidate"))(session)) return 12;
        // Windows Installer unloads the DLL when the action returns.
        FreeLibrary(actions);
        Sleep(1500);
        MsiCloseHandle(session);
        return 0;
    }
    if (!wcscmp(argv[1], L"old") || !wcscmp(argv[1], L"end"))
    {
        MsiSetInternalUI(INSTALLUILEVEL_NONE, nullptr);
        MsiEnableLogW(INSTALLLOGMODE_INFO, wcscmp(argv[1], L"old") ? L"end.log" : L"old.log", 0);
        MSIHANDLE session = 0;
        wchar_t package[MAX_PATH];
        GetFullPathNameW(L"package.msi", MAX_PATH, package, nullptr);
        if (MsiOpenPackageExW(package, MSIOPENPACKAGEFLAGS_IGNOREMACHINESTATE, &session)) return 11;
        const UINT result = reinterpret_cast<Action>(GetProcAddress(actions, wcscmp(argv[1], L"old") ? "CleanupDimeDllBak" : "ConfirmAndRemoveNsisInstall"))(session);
        MsiCloseHandle(session);
        MsiEnableLogW(0, nullptr, 0);
        return int(result);
    }
    if (!wcscmp(argv[1], L"start") || !wcscmp(argv[1], L"undo"))
    {
        MsiSetInternalUI(INSTALLUILEVEL_NONE, nullptr);
        MSIHANDLE session = 0;
        wchar_t package[MAX_PATH];
        GetFullPathNameW(L"package.msi", MAX_PATH, package, nullptr);
        if (MsiOpenPackageExW(package, MSIOPENPACKAGEFLAGS_IGNOREMACHINESTATE, &session)) return 11;
        wchar_t list[600] = L"2.0|";
        wcscat_s(list, argv[2]);
        MsiSetPropertyW(session, L"CustomActionData", list);
        const UINT result = reinterpret_cast<Action>(GetProcAddress(actions, wcscmp(argv[1], L"start") ? "RollbackMoveLockedDimeDll" : "MoveLockedDimeDll"))(session);
        MsiCloseHandle(session);
        return int(result);
    }
    // The application uses this renamed DLL.
    if (!LoadLibraryExW(argv[2], nullptr, DONT_RESOLVE_DLL_REFERENCES)) return 13;
    auto action = reinterpret_cast<Action>(GetProcAddress(actions, wcscmp(argv[1], L"remove") ? "CleanupDimeDllBak" : "CleanupDimeDllBakUninstall"));
    return action ? int(action(0)) : 14;
}
'@
    $vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    Set-Content "$work\build.cmd" @"
@call "$vs\VC\Auxiliary\Build\vcvars64.bat" >nul
cl /nologo /utf-8 /DUNICODE /D_UNICODE /EHsc /LD /I "$include" actions.cpp /link user32.lib advapi32.lib shell32.lib ole32.lib msi.lib || exit /b 1
cl /nologo /utf-8 /EHsc driver.cpp || exit /b 1
"@
    Push-Location $work
    $build = & cmd /d /c "$work\build.cmd" 2>&1
    if ($LASTEXITCODE) { $build | Write-Output; throw 'The build failed.' }

    $failures = 0
    function Check($name, $passed, $detail) {
        "$(if ($passed) { 'PASS' } else { 'FAIL' }) $name $(if (!$passed) { $detail })"
        if (!$passed) { $script:failures++ }
    }
    New-Item -ItemType Directory "$work\files\amd64" | Out-Null
    Set-Content "$work\files\amd64\DIME.dll" 'test'
    $out = & .\driver.exe thread
    Check 'No thread runs after the DLL is unloaded' ($LASTEXITCODE -eq 0) ('exit 0x{0:X8} {1}' -f $LASTEXITCODE, $out)
    Check 'The action renames the DLL and keeps a copy' (@(Get-ChildItem "$work\files\amd64").Count -eq 2) ''

    $lines = @(Get-Content "$work\thread.log" -ErrorAction SilentlyContinue)
    Check 'The log of Windows Installer has the lines of the action' ($lines -like "DIME: ``[EarlyRenameForValidate``] renamed: $work\files\amd64\DIME.dll -> *") ($lines -join '|')

    New-Item -ItemType Directory "$work\cache\inner", "$work\target" | Out-Null
    Set-Content "$work\cache\inner\old.msi" 'old'
    Set-Content "$work\target\keep.txt" 'keep'
    New-Item -ItemType Junction "$work\cache\link" -Target "$work\target" | Out-Null
    & .\driver.exe folder "$work\cache"
    Check 'The folder and its link are gone' (!(Test-Path "$work\cache")) ''
    Check 'The target of the link keeps its files' (Test-Path "$work\target\keep.txt") ''

    foreach ($kind in 'remove', 'install') {
        $folder = "$work\$kind\DIME\amd64"
        New-Item -ItemType Directory $folder | Out-Null
        $used = "$folder\DIME.dll.2.0.1.0.00000000000000AA"
        Copy-Item "$env:SystemRoot\System32\version.dll" $used
        Set-Content "$folder\DIME.dll.2.0.0.0.00000000000000BB" 'free'
        if ($kind -eq 'install') { Set-Content "$folder\DIME.dll" 'live' }
        $root = "$work\$kind\DIME"
        foreach ($name in 'lime.db', 'Array.cin', 'TCSC.cin', 'TCFreq.cin') { Set-Content "$root\$name" 'live' }
        # The tables of 行列 have their own folder. This test uses one renamed table.
        New-Item -ItemType Directory "$root\Tables" | Out-Null
        if ($kind -eq 'install') { Set-Content "$root\Tables\Array.cin" 'live' }
        $usedTable = "$root\Tables\Array.cin.2.0.1.0.00000000000000CC"
        Set-Content $usedTable 'used'
        Set-Content "$root\Tables\Array.cin.2.0.0.0.00000000000000DD" 'free'
        $holder = [IO.File]::Open($usedTable, 'Open', 'Read', 'ReadWrite')
        # Windows writes some entries with a number. The new TCSC.cin replaces the old file at the restart.
        # Windows Installer keeps the new file in the same folder until then. An installation must not remove that entry.
        if ($kind -eq 'install') { foreach ($name in 'new.tmp', 'old.tmp') { Set-Content "$root\$name" 'new' } }
        $keep = "*2\??\$folder\other.dll", '', "*1\??\$root\TCSC.cin", '', "*1\??\$root\new.tmp", "!\??\$root\TCSC.cin", "\??\$root\old.tmp", "*1!\??\$root\TCFreq.cin"
        $entries = @("*1\??\$root\lime.db", '', "\??\$($root.ToUpper())\Array.cin", '') + $(if ($kind -eq 'install') { "\??\$root\Tables\Array.cin", '' }) + $keep
        New-Item $restartKey -Force | Out-Null
        New-ItemProperty $restartKey PendingFileRenameOperations -PropertyType MultiString -Value $entries | Out-Null
        Clear-Content "$work\pending.txt"
        $env:DIME_TEST_PROGRAMS = "$work\$kind"
        & .\driver.exe $kind $used
        $code = $LASTEXITCODE
        $holder.Dispose()
        $env:DIME_TEST_PROGRAMS = $null
        $pending = @(Get-Content "$work\pending.txt")
        $expected = if ($kind -eq 'remove') { @($used, $folder, $usedTable, "$root\Tables", $root) } else { @($used) }
        Check "${kind}: the action is successful" ($code -eq 0) "exit $code"
        Check "${kind}: a free file is deleted at once" (!(Test-Path "$folder\DIME.dll.2.0.0.0.00000000000000BB")) ''
        Check "${kind}: a free renamed table is deleted at once" (!(Test-Path "$root\Tables\Array.cin.2.0.0.0.00000000000000DD")) ''
        Check "${kind}: the deletions at restart are correct" (($pending -join '|') -eq ($expected -join '|')) ($pending -join '|')
        # A removal also removes the moves into the folder.
        $entries = if ($kind -eq 'remove') { $entries | Select-Object -SkipLast 4 } else { $keep }
        $found = (Get-ItemProperty $restartKey).PendingFileRenameOperations
        Check "${kind}: the entries for the next restart are correct" (($found -join '|') -eq ($entries -join '|')) ($found -join '|')
        if ($kind -eq 'install') { Check 'install: the live DLL and the live table stay' ((Test-Path "$folder\DIME.dll") -and (Test-Path "$root\Tables\Array.cin")) '' }
    }

    # An installation wrote its lime.db to first.tmp, because a program held lime.db. There was no restart since then.
    # free: the second installation can write lime.db. held: it must also wait for the restart. failed: it goes back.
    # removal: DIME is removed.
    $env:DIME_TEST_STATE = '1'
    foreach ($kind in 'free', 'held', 'failed', 'removal', 'repair') {
        $root = "$work\second $kind\DIME"
        New-Item -ItemType Directory "$root\amd64" | Out-Null
        foreach ($name in 'lime.db', 'first.tmp') { Set-Content "$root\$name" $name }
        $used = "$work\second $kind\version.dll"
        Copy-Item "$env:SystemRoot\System32\version.dll" $used
        $other = "*1\??\$work\other.tmp", "!\??\$work\lime.db"
        $first = "*1\??\$root\lime.db", '', "*1\??\$root\first.tmp", "!\??\$root\lime.db"
        $second = "*1\??\$root\lime.db", '', "\??\$root\second.tmp", "\??\$root\lime.db"
        New-Item $restartKey -Force | Out-Null
        New-ItemProperty $restartKey PendingFileRenameOperations -PropertyType MultiString -Value ($other + $first) | Out-Null
        $env:DIME_TEST_PROGRAMS = "$work\second $kind"
        $codes = @()
        & .\driver.exe start "$root\amd64\DIME.dll$(if ($kind -eq 'repair') { '|ALL' })"; $codes += $LASTEXITCODE
        if ($kind -eq 'held') {
            Set-Content "$root\second.tmp" 'second'
            Set-ItemProperty $restartKey PendingFileRenameOperations ($other + $first + $second) -Type MultiString
        }
        if ($kind -eq 'failed') { & .\driver.exe undo '' } else { & .\driver.exe $(if ($kind -eq 'removal') { 'remove' } else { 'install' }) $used }
        $codes += $LASTEXITCODE
        $env:DIME_TEST_PROGRAMS = $null
        $expected = $other + $(switch ($kind) { held { $first[0, 1] + $second } failed { $first } removal { $first[0, 1] } repair { $first } })
        $found = (Get-ItemProperty $restartKey).PendingFileRenameOperations
        Check "second ${kind}: the actions are successful" (!($codes -ne 0)) ($codes -join ' ')
        Check "second ${kind}: the entries for the next restart are correct" (($found -join '|') -eq ($expected -join '|')) ($found -join '|')
        Check "second ${kind}: the file of the first installation is correct" ((Test-Path "$root\first.tmp") -eq ($kind -in 'failed', 'repair')) ''
        if ($kind -eq 'held') { Check 'second held: the file of the second installation stays' (Test-Path "$root\second.tmp") '' }
        Check "second ${kind}: no state stays" (!(Test-Path "HKCU:\$testKey-state")) ''
    }
    $env:DIME_TEST_STATE = $null

    # A failed upgrade. The x86 folder has no DIME.dll, so its backup can be the only copy.
    $root = "$work\rollback\DIME"
    New-Item -ItemType Directory "$root\amd64", "$root\x86" | Out-Null
    Set-Content "$root\amd64\DIME.dll" 'live'
    $used = "$root\amd64\DIME.dll.2.0.1.0.00000000000000AA"
    $free = "$root\amd64\DIME.dll.2.0.0.0.00000000000000BB"
    $only = "$root\x86\DIME.dll.2.0.0.0.00000000000000EE"
    foreach ($file in $used, $free, $only) { Set-Content $file 'backup' }
    $holder = [IO.File]::Open($used, 'Open', 'Read', 'ReadWrite')
    Clear-Content "$work\pending.txt"
    $env:DIME_TEST_PROGRAMS = "$work\rollback"
    & .\driver.exe undo ''
    $code = $LASTEXITCODE
    $holder.Dispose()
    $env:DIME_TEST_PROGRAMS = $null
    $pending = @(Get-Content "$work\pending.txt")
    Check 'rollback: the action is successful' ($code -eq 0) "exit $code"
    Check 'rollback: a free backup is deleted at once' (!(Test-Path $free)) ''
    Check 'rollback: Windows deletes the backup in use at the next restart' (($pending -join '|') -eq $used) ($pending -join '|')
    Check 'rollback: the live DLL and the only copy stay' ((Test-Path "$root\amd64\DIME.dll") -and (Test-Path $only)) ''

    if (Test-Path $MakeNsis) {
        # The file "stop" ends the uninstaller early, as the old version does if it cannot delete DIME.dll.
        # The file "slow" makes it longer than the limit.
        Set-Content "$work\old.nsi" @"
Unicode true
Name "DIME test"
OutFile "old-setup.exe"
RequestExecutionLevel user
SilentInstall silent
SilentUnInstall silent
Section
  SetOutPath "`$INSTDIR"
  WriteUninstaller "`$INSTDIR\uninst.exe"
  WriteRegStr HKCU "$testKey-64" "UninstallString" "`$INSTDIR\uninst.exe"
SectionEnd
Section Uninstall
  IfFileExists "`$INSTDIR\stop" 0 +2
  Quit
  Sleep 1000
  IfFileExists "`$INSTDIR\slow" 0 +2
  Sleep 5000
  Delete "`$INSTDIR\*.exe"
  Delete "`$INSTDIR\*.cin"
  RMDir /r "`$INSTDIR"
  DeleteRegKey HKCU "$testKey-64"
  FileOpen `$0 "`$INSTDIR\..\finished" w
  FileClose `$0
SectionEnd
"@
        $build = & $MakeNsis /V2 "$work\old.nsi" 2>&1
        if ($LASTEXITCODE) { $build | Write-Output; throw 'NSIS did not build the test program.' }
        New-Item -ItemType Directory "$work\system" | Out-Null
        function Read-Log($name) { , @((Get-Content "$work\$name.log" -ErrorAction SilentlyContinue) -match 'DIME: the ') }
        # complete: the old uninstaller deletes all. stop: it ends early. slow: it still runs at the end of the installation.
        # late: it ends after the limit, before the end of the installation.
        # earlier: an earlier installer left the entry, here in the 32-bit view and in Program Files (x86). other: the entry belongs to a different folder.
        foreach ($kind in 'complete', 'stop', 'slow', 'late', 'earlier', 'other') {
            $programs = "$work\old $kind"
            $folder = "$programs\DIME"
            $dll = "$work\system\DIME.dll"
            Start-Process "$work\old-setup.exe" "/S /D=$folder" -Wait
            New-Item -ItemType Directory "$programs\menu\DIME" | Out-Null
            Set-Content "$programs\menu\DIME\Uninstall.lnk" 'old'
            if ($kind -in 'stop', 'slow') { Set-Content "$folder\$kind" '' }
            if ($kind -eq 'late') { Set-Content "$folder\slow" '' }
            Remove-Item "$work\old.log", "$work\end.log", $dll -ErrorAction SilentlyContinue
            Clear-Content "$work\pending.txt"
            $env:DIME_TEST_PROGRAMS = if ($kind -eq 'earlier') { "$work\none" } else { $programs }
            $env:DIME_TEST_X86 = if ($kind -eq 'earlier') { $programs } else { "$work\none" }
            $env:DIME_TEST_MENU = "$programs\menu"
            if ($kind -eq 'earlier') { Rename-Item $keys[64] (Split-Path $keys[32] -Leaf) }
            elseif ($kind -eq 'other') { Set-ItemProperty $keys[64] UninstallString "$work\other\uninst.exe" }
            else {
                & .\driver.exe old
                $code = $LASTEXITCODE
                $expected = @{ complete = ''; stop = 'did not finish'; slow = 'still runs'; late = 'still runs' }[$kind]
                $log = Read-Log old
                Check "old version, ${kind}: the first action is successful" ($code -eq 0) "exit $code"
                Check "old version, ${kind}: the first line in the MSI log is correct" ($(if ($expected) { $log.Count -eq 1 -and $log[0] -match $expected } else { !$log })) ($log -join '|')
                Check "old version, ${kind}: uninst.exe and its entry stay together until the end" (((Test-Path "$folder\uninst.exe") -eq ($kind -ne 'complete')) -and ((Test-Path $keys[64]) -eq ($kind -ne 'complete'))) ''
            }
            for ($i = 0; $kind -eq 'late' -and $i -lt 100 -and !(Test-Path "$programs\finished"); $i++) { Start-Sleep -Milliseconds 100 }
            if ($kind -eq 'late') { Start-Sleep 1 }

            # The installation copies its files. Then it runs the action at the end.
            New-Item -ItemType Directory -Force $folder | Out-Null
            Set-Content "$folder\new.cin" 'new'
            if ($kind -ne 'complete') { Set-Content $dll 'old' }
            & .\driver.exe end
            $code = $LASTEXITCODE
            $env:DIME_TEST_PROGRAMS = $env:DIME_TEST_X86 = $env:DIME_TEST_MENU = $null
            $log = Read-Log end
            $pending = @(Get-Content "$work\pending.txt")
            $left = $kind -in 'stop', 'slow', 'earlier'
            Check "old version, ${kind}: the last action is successful" ($code -eq 0) "exit $code"
            Check "old version, ${kind}: the entry is correct" ((@($keys.Values | Where-Object { Test-Path $_ }).Count -eq 1) -eq ($kind -eq 'other')) ''
            if ($kind -eq 'slow') {
                Check 'old version, slow: Windows deletes uninst.exe at the next restart' (($pending -join '|') -eq "$folder\uninst.exe") ($pending -join '|')
                Check 'old version, slow: the action does not stop the uninstaller' (!(Test-Path "$programs\finished")) ''
                for ($i = 0; $i -lt 100 -and !(Test-Path "$programs\finished"); $i++) { Start-Sleep -Milliseconds 100 }
                Check 'old version, slow: the uninstaller ends without a fault' (Test-Path "$programs\finished") ''
            } else {
                Check "old version, ${kind}: uninst.exe is gone" (!(Test-Path "$folder\uninst.exe")) ''
                Check "old version, ${kind}: nothing waits for a restart" (!$pending) ($pending -join '|')
                if ($kind -eq 'complete') { Start-Sleep 2 }
                Check "old version, ${kind}: a new file stays" (Test-Path "$folder\new.cin") ''
            }
            if ($kind -ne 'complete') {
                Check "old version, ${kind}: the old DLL and the shortcut are correct" (((Test-Path $dll) -ne $left) -and ((Test-Path "$programs\menu\DIME\Uninstall.lnk") -ne $left)) ''
            }
            $expected = if ($kind -eq 'slow') { 'in use', 'is removed' } elseif ($left) { @('is removed') } else { @() }
            Check "old version, ${kind}: the last lines in the MSI log are correct" ($log.Count -eq $expected.Count -and !(0..2 | Where-Object { $_ -lt $log.Count -and $log[$_] -notmatch $expected[$_] })) ($log -join '|')
            $keys.Values | Where-Object { Test-Path $_ } | Remove-Item -Recurse
        }
    } else { "SKIP the old version: $MakeNsis is missing" }
    $outside = [IO.File]::Exists("$work\outside.txt") ? [Text.Encoding]::Unicode.GetString([IO.File]::ReadAllBytes("$work\outside.txt")) : ''
    Check 'The actions open no file outside the test folder' (!$outside) $outside
    "Failures $failures"
}
finally {
    Set-Location $PSScriptRoot
    $env:DIME_TEST_PROGRAMS = $env:DIME_TEST_X86 = $env:DIME_TEST_MENU = $env:DIME_TEST_STATE = $null
    @($keys.Values) + $restartKey + "HKCU:\$testKey-state" | Where-Object { Test-Path $_ } | Remove-Item -Recurse -ErrorAction SilentlyContinue
    Remove-Item -Recurse -Force $work -ErrorAction SilentlyContinue
}
exit $failures
