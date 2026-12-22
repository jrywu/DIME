# Tests two custom actions of the installer without an installation.
#   EarlyRenameForValidate: no thread runs after Windows Installer unloads the DLL.
#   CleanupDimeDllBakUninstall: Windows deletes a DLL that is in use at the next restart.
#
# Use: pwsh -NoProfile -File scripts\test_installer_actions.ps1 -Msi <DIME-64bit.msi>
#   -Msi     A DIME package. The test reads a copy of it, because the first action needs an MSI session.
#   -Source  The source file of the custom actions. Use it to test another version.
#
# The test compiles the source file in a folder in %TEMP% and removes the folder.
# The test replaces the registry functions, the system and program folders, the log file, and the deletion at restart.
# It refuses each change of a file outside its folder, so it cannot change an installed DIME.
param(
    [Parameter(Mandatory)][string]$Msi,
    [string]$Source = (Join-Path $PSScriptRoot '..\installer\wix\DIMEInstallerCA\DIMEInstallerCA.cpp')
)
$ErrorActionPreference = 'Stop'
$env:NoDefaultCurrentDirectoryInExePath = $null
$include = (Resolve-Path (Join-Path $PSScriptRoot '..\installer\wix\DIMEInstallerCA')).Path
$Source = (Resolve-Path $Source).Path
$work = Join-Path $env:TEMP ('DimeActions-' + [guid]::NewGuid())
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
static DWORD WINAPI TestVariable(LPCWSTR, LPWSTR value, DWORD size) { return GetEnvironmentVariableW(L"DIME_TEST_PROGRAMS", value, size); }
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
    return !Inside(name) ? INVALID_HANDLE_VALUE : CreateFileW(name, access, share, security, how, flags, like);
}
static LSTATUS WINAPI NoOpen(HKEY, LPCWSTR, DWORD, REGSAM, PHKEY) { return ERROR_FILE_NOT_FOUND; }
static LSTATUS WINAPI NoKey(HKEY, LPCWSTR, DWORD, LPWSTR, DWORD, REGSAM, const LPSECURITY_ATTRIBUTES, PHKEY, LPDWORD) { return ERROR_ACCESS_DENIED; }
static LSTATUS WINAPI NoDelete(HKEY, LPCWSTR) { return ERROR_FILE_NOT_FOUND; }
static UINT WINAPI TestSystem(LPWSTR name, UINT) { lstrcpyW(name, L"system"); return 6; }
#define MoveFileExW TestMove
#define CreateFileW TestCreate
#define DeleteFileW(path) TestDelete(path) // DeleteFile is also the name of a structure member.
#define RemoveDirectoryW TestRemove
#define GetEnvironmentVariableW TestVariable
#define RegOpenKeyExW NoOpen
#define RegCreateKeyExW NoKey
#define RegDeleteKeyW NoDelete
#define GetSystemDirectoryW TestSystem
#define GetSystemWow64DirectoryW TestSystem
#include "$($Source -replace '\\', '/')"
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
    if (!wcscmp(argv[1], L"thread"))
    {
        MsiSetInternalUI(INSTALLUILEVEL_NONE, nullptr);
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

    foreach ($kind in 'remove', 'install') {
        $folder = "$work\$kind\DIME\amd64"
        New-Item -ItemType Directory $folder | Out-Null
        $used = "$folder\DIME.dll.2.0.1.0.00000000000000AA"
        Copy-Item "$env:SystemRoot\System32\version.dll" $used
        Set-Content "$folder\DIME.dll.2.0.0.0.00000000000000BB" 'free'
        if ($kind -eq 'install') { Set-Content "$folder\DIME.dll" 'live' }
        Clear-Content "$work\pending.txt"
        $env:DIME_TEST_PROGRAMS = "$work\$kind"
        & .\driver.exe $kind $used
        $code = $LASTEXITCODE
        $env:DIME_TEST_PROGRAMS = $null
        $pending = @(Get-Content "$work\pending.txt")
        $expected = if ($kind -eq 'remove') { @($used, $folder, "$work\$kind\DIME") } else { @() }
        Check "${kind}: the action is successful" ($code -eq 0) "exit $code"
        Check "${kind}: a free file is deleted at once" (!(Test-Path "$folder\DIME.dll.2.0.0.0.00000000000000BB")) ''
        Check "${kind}: the deletions at restart are correct" (($pending -join '|') -eq ($expected -join '|')) ($pending -join '|')
        if ($kind -eq 'install') { Check 'install: the live DLL stays' (Test-Path "$folder\DIME.dll") '' }
    }
    "Failures $failures"
}
finally {
    Set-Location $PSScriptRoot
    Remove-Item -Recurse -Force $work -ErrorAction SilentlyContinue
}
exit $failures
