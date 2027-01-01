// DIMEInstallerCA.cpp
//
// Dual-mode source file:
//
//   DLL mode (default, no BUILDING_DOWNGRADE_CHECK defined):
//     MSI Custom Action DLL embedded in DIME-64bit.msi and DIME-32bit.msi.
//     No CRT dependency -- uses only kernel32, user32, advapi32, msi.lib.
//     Exports:
//       ConfirmAndRemoveNsisInstall   -- immediate, user session
//       ConfirmDowngrade              -- immediate, user session
//       MoveLockedDimeDll             -- deferred, SYSTEM
//       RollbackMoveLockedDimeDll     -- rollback, SYSTEM
//       CleanupDimeDllBak             -- commit, SYSTEM
//       CleanupDimeDllBakUninstall    -- commit, SYSTEM (removal only)
//       RenameUserDatabases           -- commit, SYSTEM (Phrase.db -> lime.db)
//       CleanupBurnARPEarly           -- immediate, UISequence (registry only)
//       CleanupBurnRegistration       -- commit, SYSTEM (registry + folder)
//
//   EXE mode (BUILDING_DOWNGRADE_CHECK defined):
//     Standalone Win32 EXE (DowngradeCheck.exe) embedded in DIME-Universal.exe
//     as an ExePackage that runs before any MSI package.
//     Handles the "old Burn bundle over new Burn bundle" downgrade case:
//     WixInternalUIBootstrapperApplication quits silently when it detects a
//     newer installed bundle -- this EXE runs first and shows the dialog.
//     argv[1] = bundle version being installed ([WixBundleVersion] from Burn).
//     Returns 0 (proceed) or 1 (cancel, mapped to State=cancel in Bundle.wxs).

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <string>
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "shell32.lib")

#include <msi.h>
#include <msiquery.h>
#pragma comment(lib, "msi.lib")
#pragma comment(lib, "version.lib")

#include "PackageCacheDecision.h"

// Shared with DIMESettings.exe --rename-phrase-db.
#include "..\..\..\src\LimeDbRename.h"

// FileDispositionInfoEx / POSIX_SEMANTICS -- defined since Win10 1709 (SDK 10.0.16299).
// Define manually so this file compiles against older SDKs without change.
#ifndef FileDispositionInfoEx
#define FileDispositionInfoEx ((FILE_INFO_BY_HANDLE_CLASS)21)
#endif
#ifndef FILE_DISPOSITION_FLAG_DELETE
#define FILE_DISPOSITION_FLAG_DELETE          0x00000001UL
#endif
#ifndef FILE_DISPOSITION_FLAG_POSIX_SEMANTICS
#define FILE_DISPOSITION_FLAG_POSIX_SEMANTICS 0x00000002UL
#endif
typedef struct { ULONG Flags; } FILE_DISPOSITION_INFO_EX_LOCAL;

// FileRenameInfoEx / POSIX rename -- Win10 1809+ (SDK 10.0.17763).
// SetFileInformationByHandle(FileRenameInfoEx) atomically replaces the target
// file's directory entry without requiring the target's openers to have granted
// FILE_SHARE_DELETE.  Existing openers keep their handle to the old inode.
#ifndef FileRenameInfoEx
#define FileRenameInfoEx ((FILE_INFO_BY_HANDLE_CLASS)22)
#endif
#ifndef FILE_RENAME_FLAG_REPLACE_IF_EXISTS
#define FILE_RENAME_FLAG_REPLACE_IF_EXISTS  0x00000001UL
#endif
#ifndef FILE_RENAME_FLAG_POSIX_SEMANTICS
#define FILE_RENAME_FLAG_POSIX_SEMANTICS    0x00000002UL
#endif
// Sized to hold a MAX_PATH target name.
struct FILE_RENAME_INFO_EX_LOCAL {
    DWORD  Flags;
    HANDLE RootDirectory;
    DWORD  FileNameLength;
    WCHAR  FileName[MAX_PATH + 1];
};

// ============================================================================
// Registry handoff key
//
// HKLM\SOFTWARE\DIME\InstallerState is a temporary scratch key used to
// pass bak paths from MoveLockedDimeDll (deferred) to CleanupDimeDllBak
// (commit) and RollbackMoveLockedDimeDll (rollback), which run in separate
// MSI engine invocations and cannot share in-memory state.
//
// Values:
//   nsis_bak_0 = "C:\Windows\System32\DIME.dll.1.2.3.4.ABCD1234ABCD1234"
//   nsis_bak_1 = "C:\Windows\SysWOW64\DIME.dll.1.2.3.4.ABCD1234ABCD1234"
//   wix_bak_0  = "C:\Program Files\DIME\amd64\DIME.dll.1.2.3.4.1234ABCD1234ABCD"
//   ...
// ============================================================================

static const wchar_t kStateKey[] = L"SOFTWARE\\DIME\\InstallerState";

static void WriteInstallerState(const wchar_t* valueName, const wchar_t* path)
{
    HKEY hk = nullptr;
    if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, kStateKey, 0, nullptr,
                        REG_OPTION_NON_VOLATILE, KEY_SET_VALUE,
                        nullptr, &hk, nullptr) == ERROR_SUCCESS)
    {
        RegSetValueExW(hk, valueName, 0, REG_SZ,
                       reinterpret_cast<const BYTE*>(path),
                       (lstrlenW(path) + 1) * sizeof(wchar_t));
        RegCloseKey(hk);
    }
}

// Writes an InstallerState entry encoding both the original path and the bak path
// as "src|bak".  RollbackMoveLockedDimeDll uses the src part to rename back;
// CleanupDimeDllBak uses the bak part for deletion.
static void WriteInstallerStateEntry(const wchar_t* valueName,
                                     const wchar_t* src, const wchar_t* bak)
{
    // MAX_PATH for src + 1 for '|' + (MAX_PATH + 64) for bak = MAX_PATH*2 + 65
    wchar_t combined[MAX_PATH * 2 + 68] = {};
    lstrcpynW(combined, src, MAX_PATH);
    lstrcatW(combined, L"|");
    int used = lstrlenW(combined);
    int room = MAX_PATH * 2 + 67 - used;
    if (room > 0) lstrcpynW(combined + used, bak, room + 1);
    WriteInstallerState(valueName, combined);
}

// Split an InstallerState "src|bak" value into components.
// Legacy single-path entries (no '|') copy the value into both buffers.
static void SplitStatePair(const wchar_t* data,
                           wchar_t* srcBuf, wchar_t* bakBuf, int cch)
{
    const wchar_t* pipe = wcschr(data, L'|');
    if (!pipe)
    {
        lstrcpynW(srcBuf, data, cch);
        lstrcpynW(bakBuf, data, cch);
    }
    else
    {
        int srcLen = (int)(pipe - data);
        lstrcpynW(srcBuf, data, srcLen < cch ? srcLen + 1 : cch);
        if (srcLen < cch) srcBuf[srcLen] = L'\0';
        lstrcpynW(bakBuf, pipe + 1, cch);
    }
}

// BakEntry.path must hold "src|bak" combined strings (up to MAX_PATH*2+68 chars).
struct BakEntry { wchar_t name[64]; wchar_t path[MAX_PATH * 2 + 68]; };

// Read all values from InstallerState. Returns count.
static int ReadAllInstallerState(BakEntry* entries, int maxEntries)
{
    HKEY hk = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kStateKey, 0, KEY_READ, &hk) != ERROR_SUCCESS)
        return 0;

    int n = 0;
    for (DWORD idx = 0; n < maxEntries; ++idx)
    {
        wchar_t name[64] = {};               DWORD cchName = 64;
        wchar_t path[MAX_PATH * 2 + 68] = {}; DWORD cbPath  = sizeof(path);
        DWORD type = 0;
        LONG r = RegEnumValueW(hk, idx, name, &cchName, nullptr, &type,
                               reinterpret_cast<BYTE*>(path), &cbPath);
        if (r == ERROR_NO_MORE_ITEMS) break;
        if (r != ERROR_SUCCESS || type != REG_SZ || !path[0]) continue;
        lstrcpynW(entries[n].name, name,              64);
        lstrcpynW(entries[n].path, path, MAX_PATH * 2 + 68);
        ++n;
    }
    RegCloseKey(hk);
    return n;
}

static void DeleteInstallerState()
{
    RegDeleteKeyW(HKEY_LOCAL_MACHINE, kStateKey);
}

static void DeleteInstallerStateValue(const wchar_t* valueName)
{
    HKEY hk = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kStateKey, 0, KEY_SET_VALUE, &hk) == ERROR_SUCCESS)
    {
        RegDeleteValueW(hk, valueName);
        RegCloseKey(hk);
    }
}

// ============================================================================
// Shared helpers
// ============================================================================

// Split pipe-delimited wide string in-place. Returns token count.
static int SplitPipe(wchar_t* s, wchar_t** tokens, int maxTokens)
{
    int n = 0;
    if (!s || !s[0] || maxTokens < 1) return 0;
    tokens[n++] = s;
    for (wchar_t* p = s; *p; ++p)
    {
        if (*p == L'|' && n < maxTokens) { *p = L'\0'; tokens[n++] = p + 1; }
    }
    return n;
}

// Build bak name: "...\DIME.dll" -> "...\DIME.dll.{ver}.{tick16hex}"
// cchBak must be at least MAX_PATH + 64.
static void BuildUniqueBakName(const wchar_t* dll, const wchar_t* ver,
                               wchar_t* bak, DWORD cchBak)
{
    lstrcpynW(bak, dll, (int)cchBak);

    int len = lstrlenW(bak);
    int need = len + 1 + lstrlenW(ver) + 1 + 16 + 1;
    if (need > (int)cchBak)
    {
        lstrcatW(bak, L".old");
        return;
    }

    // Append ".{ver}"
    bak[len++] = L'.';
    lstrcatW(bak, ver);
    len = lstrlenW(bak);

    // Append ".{GetTickCount64() as 16 uppercase hex chars}"
    bak[len++] = L'.';
    ULONGLONG tick = GetTickCount64();
    for (int i = 15; i >= 0; --i)
    {
        ULONGLONG nibble = tick & 0xF;
        bak[len + i] = (nibble < 10) ? (L'0' + (wchar_t)nibble)
                                      : (L'A' + (wchar_t)(nibble - 10));
        tick >>= 4;
    }
    bak[len + 16] = L'\0';
}

// Mark a file for deletion using the best available method, with fallbacks:
//   1. DeleteFileW                           -- immediate if no process holds it
//   2. FileDispositionInfoEx + POSIX         -- Win10 1709+: dir entry gone instantly
//   3. FileDispositionInfo delete-pending    -- older OS: auto-delete on last close
// A file that is still in use can stay. See CleanupDimeDllBakUninstall.
static void MarkFileForDeletion(const wchar_t* path)
{
    if (DeleteFileW(path)) return;

    HANDLE h = CreateFileW(path, DELETE,
                           FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE)
    {
        // Do NOT call MoveFileExW(MOVEFILE_DELAY_UNTIL_REBOOT) — that sets the
        // system reboot-pending flag and causes Burn to write Resume=3 back to
        // its ARP key.  The bak file (DIME.dll.{ver}.{tick}) is harmless on
        // disk; the next install's CleanupDimeDllBak glob-scan will delete it.
        return;
    }

    // Try POSIX unlink (Win10 1709+) -- removes dir entry immediately
    FILE_DISPOSITION_INFO_EX_LOCAL fdix = { FILE_DISPOSITION_FLAG_DELETE |
                                            FILE_DISPOSITION_FLAG_POSIX_SEMANTICS };
    bool done = !!SetFileInformationByHandle(h, FileDispositionInfoEx,
                                             &fdix, sizeof(fdix));
    if (!done)
    {
        // Fallback: traditional delete-pending
        FILE_DISPOSITION_INFO fdi = {};
        fdi.DeleteFile = TRUE;
        done = !!SetFileInformationByHandle(h, FileDispositionInfo,
                                            &fdi, sizeof(fdi));
    }
    CloseHandle(h);

    // If still !done, leave the bak file on disk.  Do NOT fall back to
    // MOVEFILE_DELAY_UNTIL_REBOOT — that sets the reboot-pending flag and
    // causes Burn to write Resume=3 to its ARP key.
    // The bak (DIME.dll.{ver}.{tick}) is harmless; next install cleans it.
}

// ============================================================================
// NSIS detection
// ============================================================================

static const wchar_t kNsisKey[] =
    L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\DIME";

static bool GetNsisUninstallString(wchar_t* out, DWORD cchOut)
{
    static const wchar_t kVal[] = L"UninstallString";

    DWORD cb = cchOut * sizeof(wchar_t);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, kNsisKey, kVal,
                     RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY,
                     nullptr, out, &cb) == ERROR_SUCCESS && out[0])
        return true;

    cb = cchOut * sizeof(wchar_t);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, kNsisKey, kVal,
                     RRF_RT_REG_SZ | RRF_SUBKEY_WOW6432KEY,
                     nullptr, out, &cb) == ERROR_SUCCESS && out[0])
        return true;

    return false;
}

// ============================================================================
// DLL entry point
// ============================================================================

#ifndef BUILDING_DOWNGRADE_CHECK

// The session of the present action. Each action that uses WriteLog sets it.
static MSIHANDLE logSession = 0;

// Write one line to the log of Windows Installer. The actions write no log file of their own.
// The text is a field of the record. Thus Windows Installer does not read [...] in it as a property.
static void WriteMsiLog(MSIHANDLE hInstall, const wchar_t* text)
{
    if (MSIHANDLE hRec = MsiCreateRecord(1))
    {
        MsiRecordSetStringW(hRec, 0, L"[1]");
        MsiRecordSetStringW(hRec, 1, text);
        MsiProcessMessage(hInstall, INSTALLMESSAGE_INFO, hRec);
        MsiCloseHandle(hRec);
    }
}

static void WriteLog(const wchar_t* line)
{
    wchar_t text[1100] = L"DIME: ";
    lstrcpynW(text + 6, line, ARRAYSIZE(text) - 6);
    WriteMsiLog(logSession, text);
}

BOOL APIENTRY DllMain(HMODULE, DWORD, LPVOID) { return TRUE; }

// ============================================================================
// SelfElevate  Execute="immediate"  (InstallUISequence, before AppSearch)
//
// Per-machine MSI launched via double-click or non-elevated cmd runs with a
// non-elevated client process.  Immediate CAs (including EarlyRenameForValidate)
// run in this non-elevated context and cannot rename image-mapped DLLs (err=5).
//
// This CA detects non-elevated context and re-launches msiexec elevated via
// ShellExecuteEx "runas", then aborts the current non-elevated session.
// The re-launched msiexec runs elevated from the start — all CAs run elevated.
//
// When already elevated (Burn, elevated cmd, /qn from elevated PS), this is a
// no-op and returns ERROR_SUCCESS immediately.
// ============================================================================
extern "C" __declspec(dllexport)
UINT __stdcall SelfElevate(MSIHANDLE hInstall)
{
    if (IsUserAnAdmin())
        return ERROR_SUCCESS;

    wchar_t msiPath[MAX_PATH] = {};
    DWORD cch = MAX_PATH;
    MsiGetPropertyW(hInstall, L"OriginalDatabase", msiPath, &cch);
    if (!msiPath[0])
        return ERROR_SUCCESS;  // can't determine path — proceed non-elevated

    wchar_t params[MAX_PATH + 64] = {};
    wsprintfW(params, L"/i \"%s\"", msiPath);

    SHELLEXECUTEINFOW sei = {};
    sei.cbSize       = sizeof(sei);
    sei.fMask        = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb       = L"runas";
    sei.lpFile       = L"msiexec.exe";
    sei.lpParameters = params;
    sei.nShow        = SW_SHOWNORMAL;

    if (!ShellExecuteExW(&sei))
        return ERROR_SUCCESS;  // UAC declined or ShellExecute failed — proceed

    // Best-effort: grant foreground focus to the elevated process.
    // On first install, Windows may still give focus to the shell after
    // the non-elevated session exits — known minor cosmetic limitation.
    AllowSetForegroundWindow(ASFW_ANY);
    if (sei.hProcess)
        CloseHandle(sei.hProcess);

    return ERROR_INSTALL_USEREXIT;
}

// Forward declarations of helpers defined later in this compile unit.
static void ScrubPendingFileRenameOperation(const wchar_t* targetPath);

// ============================================================================
// UnregisterDimeDll  Execute="deferred"  Impersonate="no" (SYSTEM)
//
// Replacement for WixQuietExec64 on the Unregister CAs.  Runs
// `regsvr32 /u /s <dll>` and sends INSTALLMESSAGE_PROGRESS heartbeats every
// second so the MSI progress dialog keeps receiving messages and Windows never
// flags the installer window as "not responding".
//
// WixQuietExec64 already waits INFINITE, but it sends no progress messages.
// During the ~2-minute TSF SendMessage broadcast that DllUnregisterServer()
// performs, the installer window appears frozen.  After ~2 minutes Windows
// shows a "not responding" Retry/Cancel dialog.  Sending heartbeats here
// prevents that detection entirely, letting regsvr32 finish however long it
// takes.
//
// CustomActionData: full quoted command line set by the preceding SetProperty,
//   e.g. "C:\Windows\system32\regsvr32.exe" /u /s "C:\Program Files\DIME\amd64\DIME.dll"
// Returns ERROR_SUCCESS always (best-effort, never aborts).
// ============================================================================
extern "C" __declspec(dllexport)
UINT __stdcall UnregisterDimeDll(MSIHANDLE hInstall)
{
    logSession = hInstall;
    wchar_t cmd[MAX_PATH * 2 + 64] = {};
    DWORD cch = ARRAYSIZE(cmd);
    if (MsiGetPropertyW(hInstall, L"CustomActionData", cmd, &cch) != ERROR_SUCCESS
        || !cmd[0])
    {
        WriteLog(L"[UnregisterDimeDll] no CustomActionData — skipping");
        return ERROR_SUCCESS;
    }

    wchar_t logBuf[MAX_PATH * 2 + 80] = {};
    lstrcpyW(logBuf, L"[UnregisterDimeDll] ");
    lstrcatW(logBuf, cmd);
    WriteLog(logBuf);

    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    if (!CreateProcessW(nullptr, cmd, nullptr, nullptr,
                        FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
    {
        WriteLog(L"[UnregisterDimeDll] CreateProcessW failed — skipping");
        return ERROR_SUCCESS;
    }
    CloseHandle(pi.hThread);

    // Wait with 1-second ticks.  Send an INSTALLMESSAGE_PROGRESS heartbeat
    // each tick so the MSI engine and UI thread keep receiving messages,
    // preventing the Windows "not responding" detection regardless of how long
    // the TSF broadcast inside DllUnregisterServer() takes.
    for (;;)
    {
        DWORD dw = WaitForSingleObject(pi.hProcess, 1000);
        if (dw != WAIT_TIMEOUT)
            break;
        // field[1]=2 (progress tick), field[2]=0 (add 0 ticks to meter)
        MSIHANDLE hRec = MsiCreateRecord(2);
        if (hRec)
        {
            MsiRecordSetInteger(hRec, 1, 2);
            MsiRecordSetInteger(hRec, 2, 0);
            MsiProcessMessage(hInstall, INSTALLMESSAGE_PROGRESS, hRec);
            MsiCloseHandle(hRec);
        }
    }

    CloseHandle(pi.hProcess);
    WriteLog(L"[UnregisterDimeDll] regsvr32 finished");
    return ERROR_SUCCESS;
}

// ============================================================================
// ConfirmAndRemoveNsisInstall  Execute="immediate"  Impersonate="yes" (user)
//
// Detects and silently migrates a legacy NSIS DIME installation:
//   For each of System32\DIME.dll and SysWOW64\DIME.dll that exists:
//     1. Rename to unique bak  (old inode; running processes keep their ref)
//     2. CopyFileW(bak -> dll) (fresh unlocked inode; NSIS can delete it)
//     3. WriteInstallerState("nsis_bak_N", bak)
//   Launch uninst.exe /S in place and wait up to 2 minutes. If the old registry
//   key is gone, delete uninst.exe. Otherwise write to the MSI log, and
//   RemoveOldUninstaller does the rest at the end of the installation.
//
// Returns ERROR_SUCCESS always -- never aborts install.
// ============================================================================
extern "C" __declspec(dllexport)
UINT __stdcall ConfirmAndRemoveNsisInstall(MSIHANDLE hInstall)
{
    wchar_t uninstPath[MAX_PATH] = {};
    if (!GetNsisUninstallString(uninstPath, MAX_PATH))
        return ERROR_SUCCESS;

    wchar_t ver[64] = {};
    DWORD cch = 64;
    MsiGetPropertyW(hInstall, L"ProductVersion", ver, &cch);
    if (!ver[0]) lstrcpyW(ver, L"0.0.0.0");

    wchar_t sys32[MAX_PATH] = {};
    wchar_t syswow[MAX_PATH] = {};
    GetSystemDirectoryW(sys32, MAX_PATH);
    GetSystemWow64DirectoryW(syswow, MAX_PATH);

    const wchar_t* dirs[2] = { sys32, syswow };
    int nsisIdx = 0;

    for (int i = 0; i < 2; ++i)
    {
        if (!dirs[i][0]) continue;

        wchar_t dll[MAX_PATH + 16] = {};
        lstrcpynW(dll, dirs[i], MAX_PATH);
        lstrcatW(dll, L"\\DIME.dll");
        if (GetFileAttributesW(dll) == INVALID_FILE_ATTRIBUTES) continue;

        wchar_t bak[MAX_PATH + 64] = {};
        BuildUniqueBakName(dll, ver, bak, MAX_PATH + 64);

        // Scrub any stale PendingFileRenameOperations entry for this path so
        // it does not contribute to MsiSystemRebootPending=1 at InstallInitialize
        // and does not cascade into reboot-path handling for .cin and other files.
        ScrubPendingFileRenameOperation(dll);
        if (!MoveFileExW(dll, bak, 0)) continue;

        // Create fresh unlocked inode at the original path for NSIS to delete
        CopyFileW(bak, dll, FALSE);

        // Record src+bak pair for RollbackMoveLockedDimeDll and CleanupDimeDllBak.
        wchar_t valName[16] = L"nsis_bak_";
        valName[9]  = L'0' + (wchar_t)nsisIdx++;
        valName[10] = L'\0';
        WriteInstallerStateEntry(valName, dll, bak);
    }

    // Launch NSIS uninstaller silently. Without "_?=", it starts a copy of itself and exits at once.
    // The copy then deletes the new files of this install. "_?=" must be the last parameter, without quotes.
    wchar_t dir[MAX_PATH] = {};
    lstrcpynW(dir, uninstPath, MAX_PATH);
    if (wchar_t* slash = wcsrchr(dir, L'\\')) *slash = L'\0';
    wchar_t cmdLine[2 * MAX_PATH + 16] = {};
    lstrcatW(cmdLine, L"\"");
    lstrcatW(cmdLine, uninstPath);
    lstrcatW(cmdLine, L"\" /S _?=");
    lstrcatW(cmdLine, dir);

    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    if (CreateProcessW(nullptr, cmdLine, nullptr, nullptr,
                       FALSE, 0, nullptr, nullptr, &si, &pi))
    {
        // The uninstaller cannot delete its own file. It deletes the registry key as its last step.
        // If it stopped early, keep its entry and this file for now: the user needs them if this installation fails.
        wchar_t key[MAX_PATH] = {};
        if (WaitForSingleObject(pi.hProcess, 120000) != WAIT_OBJECT_0)
            WriteMsiLog(hInstall, L"DIME: the old uninstaller still runs after 2 minutes. The installation continues. The old uninstaller can still delete files of this version.");
        else if (GetNsisUninstallString(key, MAX_PATH))
            WriteMsiLog(hInstall, L"DIME: the old uninstaller did not finish. This installation removes its entry at the end.");
        else
            DeleteFileW(uninstPath);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
    }

    return ERROR_SUCCESS;
}

// (forward declarations moved to just after DllMain above)

// ============================================================================
// ScrubPendingFileRenameOperation
//
// Removes any entry in HKLM\SYSTEM\CurrentControlSet\Control\Session Manager
// PendingFileRenameOperations that deletes `targetPath`.
//
// PendingFileRenameOperations is REG_MULTI_SZ. Each rename is two consecutive
// strings: source (\??\<path>) and destination (empty = delete, \??\... = rename).
// If a previous failed install left a delete-pending entry for our DLL, it
// would delete the freshly installed DLL on the next reboot.  Scrubbing here
// prevents that.
//
// New Windows versions write a number before the path, for example "*1\??\C:\...".
// If a later entry moves a new file to our path, the deletion of the old file stays.
// An entry that moves `targetPath` stays also. Windows Installer writes the new lime.db to a TBM*.tmp file in the
// same folder if a program holds the old one. Without the move, the restart deletes lime.db and nothing replaces it.
// ============================================================================
static const wchar_t* PendingPath(const wchar_t* entry)
{
    if (*entry == L'*')
    {
        ++entry;
        while (*entry >= L'0' && *entry <= L'9') ++entry;
    }
    return *entry == L'!' ? entry + 1 : entry;  // "!" lets the move replace a file.
}

// Calls drop(source, destination) for each entry, and removes the entries for which the result is true.
template <class Drop>
static void FilterPendingOperations(Drop drop)
{
    static const wchar_t kKey[] =
        L"SYSTEM\\CurrentControlSet\\Control\\Session Manager";
    static const wchar_t kVal[] = L"PendingFileRenameOperations";

    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kKey, 0, KEY_QUERY_VALUE | KEY_SET_VALUE,
                      &hKey) != ERROR_SUCCESS)
        return;

    DWORD type = 0, cbData = 0;
    if (RegQueryValueExW(hKey, kVal, nullptr, &type, nullptr, &cbData) != ERROR_SUCCESS
        || type != REG_MULTI_SZ || cbData < 4)
    {
        RegCloseKey(hKey);
        return;
    }

    DWORD nWchars = cbData / sizeof(wchar_t);
    wchar_t* buf = new wchar_t[nWchars + 2]{};
    if (RegQueryValueExW(hKey, kVal, nullptr, &type,
                         reinterpret_cast<BYTE*>(buf), &cbData) != ERROR_SUCCESS)
    {
        delete[] buf;
        RegCloseKey(hKey);
        return;
    }

    // Walk pairs (src, dst) and copy the pairs that stay to out[]
    const wchar_t* end = buf + nWchars;
    wchar_t* out = new wchar_t[nWchars + 2]{};
    DWORD outLen = 0;
    bool changed = false;

    const wchar_t* p = buf;
    while (p < end && *p)
    {
        const wchar_t* src = p;
        int srcLen = lstrlenW(src);
        p += srcLen + 1;

        const wchar_t* dst = (p < end) ? p : L"";
        int dstLen = lstrlenW(dst);
        if (p < end) p += dstLen + 1;

        if (drop(src, dst))
        {
            changed = true;
            continue;  // drop this pair
        }

        // Keep this pair
        lstrcpyW(out + outLen, src); outLen += srcLen + 1;
        lstrcpyW(out + outLen, dst); outLen += dstLen + 1;
    }
    out[outLen++] = L'\0';  // final terminator

    if (changed)
    {
        RegSetValueExW(hKey, kVal, 0, REG_MULTI_SZ,
                       reinterpret_cast<const BYTE*>(out),
                       outLen * sizeof(wchar_t));
    }

    delete[] buf;
    delete[] out;
    RegCloseKey(hKey);
}

static void ScrubPendingFileRenameOperation(const wchar_t* targetPath)
{
    // Build the \??\ prefix form of the target path
    wchar_t ntPath[MAX_PATH + 8] = L"\\??\\";
    lstrcatW(ntPath, targetPath);
    const auto isTarget = [&](const wchar_t* entry) {
        return CompareStringOrdinal(PendingPath(entry), -1, ntPath, -1, TRUE) == CSTR_EQUAL;
    };
    bool moved = false;
    FilterPendingOperations([&](const wchar_t*, const wchar_t* dst) { moved = moved || isTarget(dst); return false; });
    if (moved) return;
    // An empty destination is a deletion.
    FilterPendingOperations([&](const wchar_t* src, const wchar_t* dst) { return !*dst && isTarget(src); });
}

// ============================================================================
// Moves of an earlier installation
//
// The user can install a second time, or remove DIME, without a restart. Then an entry of the first installation still
// moves its TBM*.tmp to lime.db at the restart. It would replace the newer file, or bring the file back after a removal.
// MoveLockedDimeDll saves these entries before Windows Installer copies files. After a successful installation,
// CleanupDimeDllBak removes the saved entries and their TBM*.tmp files. The entries of this installation stay.
// If the installation fails, all entries stay, and the restart completes the first installation.
// ============================================================================
static const wchar_t kOldMoves[] = L"old_moves";

// "\??\C:\Program Files\DIME\", or an empty string.
static std::wstring DimeFolderEntry()
{
    wchar_t pf[MAX_PATH] = {};
    GetEnvironmentVariableW(L"ProgramFiles", pf, MAX_PATH);
    return pf[0] ? std::wstring(L"\\??\\") + pf + L"\\DIME\\" : std::wstring();
}

static bool StartsWith(const wchar_t* text, const std::wstring& start)
{
    return !start.empty() && lstrlenW(text) > static_cast<int>(start.size()) &&
        CompareStringOrdinal(text, static_cast<int>(start.size()), start.c_str(), static_cast<int>(start.size()), TRUE) == CSTR_EQUAL;
}

static void SaveOldMoves()
{
    const std::wstring folder = DimeFolderEntry();
    std::wstring moves;
    FilterPendingOperations([&](const wchar_t* src, const wchar_t* dst) {
        if (StartsWith(PendingPath(dst), folder)) moves.append(PendingPath(src)).push_back(L'\0');
        return false;
    });
    DeleteInstallerStateValue(kOldMoves);
    HKEY hk = nullptr;
    if (moves.empty() || RegCreateKeyExW(HKEY_LOCAL_MACHINE, kStateKey, 0, nullptr, REG_OPTION_NON_VOLATILE,
                                         KEY_SET_VALUE, nullptr, &hk, nullptr) != ERROR_SUCCESS) return;
    // c_str() gives the final terminator.
    RegSetValueExW(hk, kOldMoves, 0, REG_MULTI_SZ, reinterpret_cast<const BYTE*>(moves.c_str()),
                   static_cast<DWORD>((moves.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(hk);
}

// A removal writes no move. So all moves into the folder are from an earlier installation.
static void RemoveOldMoves(bool removal)
{
    std::wstring moves;
    HKEY hk = nullptr;
    if (!removal && RegOpenKeyExW(HKEY_LOCAL_MACHINE, kStateKey, 0, KEY_READ, &hk) == ERROR_SUCCESS)
    {
        DWORD type = 0, size = 0;
        if (RegQueryValueExW(hk, kOldMoves, nullptr, &type, nullptr, &size) == ERROR_SUCCESS && type == REG_MULTI_SZ)
        {
            moves.resize(size / sizeof(wchar_t));
            if (RegQueryValueExW(hk, kOldMoves, nullptr, &type, reinterpret_cast<BYTE*>(&moves[0]), &size) != ERROR_SUCCESS) moves.clear();
        }
        RegCloseKey(hk);
    }
    if (!removal && moves.empty()) return;

    const std::wstring folder = DimeFolderEntry();
    std::wstring files;
    FilterPendingOperations([&](const wchar_t* src, const wchar_t* dst) {
        if (!StartsWith(PendingPath(dst), folder)) return false;
        const wchar_t* path = PendingPath(src);
        bool old = removal;
        for (const wchar_t* p = moves.c_str(); !old && *p; p += lstrlenW(p) + 1)
            old = CompareStringOrdinal(p, -1, path, -1, TRUE) == CSTR_EQUAL;
        if (old && StartsWith(path, folder)) files.append(path + 4).push_back(L'\0');  // without "\??\"
        return old;
    });
    for (const wchar_t* p = files.c_str(); *p; p += lstrlenW(p) + 1)
    {
        WriteLog(L"[RemoveOldMoves] removed the move of an earlier installation:");
        WriteLog(p);
        DeleteFileW(p);
    }
}

// Scrub PFRO for the live files in dir that match pattern.
static void ScrubFilesInDir(const wchar_t* dir, const wchar_t* pattern)
{
    wchar_t path[MAX_PATH + 280] = {};
    lstrcpynW(path, dir, MAX_PATH);
    lstrcatW(path, L"\\");
    const int start = lstrlenW(path);
    lstrcatW(path, pattern);
    WIN32_FIND_DATAW fd = {};
    HANDLE hFind = FindFirstFileW(path, &fd);
    if (hFind == INVALID_HANDLE_VALUE) return;
    do
    {
        // Skip bak files: a live .cin file has no dot-suffix after ".cin".
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || wcsstr(fd.cFileName, L".cin.")) continue;
        lstrcpynW(path + start, fd.cFileName, MAX_PATH);
        if (lstrlenW(path) < MAX_PATH) ScrubPendingFileRenameOperation(path);
    }
    while (FindNextFileW(hFind, &fd));
    FindClose(hFind);
}

// ============================================================================
// CopyAndPosixReplace
//
// Fallback for MoveFileExW when the file is open without FILE_SHARE_DELETE:
//   1. CopyFileW(src -> tmpPath)          -- read src via FILE_SHARE_READ (granted)
//   2. Open tmpPath with DELETE access    -- we created it; no other openers
//   3. SetFileInformationByHandle(FileRenameInfoEx, POSIX|REPLACE, target=src)
//      -- atomically replaces src's directory entry with tmpPath's inode.
//         Existing openers of src keep their handle to the old inode (now
//         nameless); src at its original path is a fresh unlocked copy.
//
// Win10 1809+ only.  Returns false on older systems (SetFileInformationByHandle
// returns ERROR_INVALID_PARAMETER when FileRenameInfoEx is unsupported).
// On success tmpPath no longer exists (it was renamed to src).
// On failure tmpPath is deleted before returning.
//
// No InstallerState entry is required: src already holds the original content
// as a fresh inode; MSI's own per-file rollback restores it on failure.
// ============================================================================
static bool CopyAndPosixReplace(const wchar_t* src, const wchar_t* tmpPath)
{
    if (!CopyFileW(src, tmpPath, FALSE))
        return false;

    HANDLE hTmp = CreateFileW(tmpPath, DELETE,
                              FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, 0, nullptr);
    if (hTmp == INVALID_HANDLE_VALUE)
    {
        DeleteFileW(tmpPath);
        return false;
    }

    int targetLen = lstrlenW(src);
    if (targetLen == 0 || targetLen > MAX_PATH)
    {
        CloseHandle(hTmp);
        DeleteFileW(tmpPath);
        return false;
    }

    FILE_RENAME_INFO_EX_LOCAL fri = {};
    fri.Flags          = FILE_RENAME_FLAG_REPLACE_IF_EXISTS | FILE_RENAME_FLAG_POSIX_SEMANTICS;
    fri.RootDirectory  = nullptr;
    fri.FileNameLength = (DWORD)(targetLen * sizeof(WCHAR));
    lstrcpynW(fri.FileName, src, MAX_PATH + 1);

    bool ok = !!SetFileInformationByHandle(hTmp, FileRenameInfoEx, &fri, sizeof(fri));
    CloseHandle(hTmp);
    if (!ok)
        DeleteFileW(tmpPath);  // rename failed; tmpPath still on disk — clean up
    return ok;
}

// ============================================================================
// MoveLockedDimeDll  Execute="deferred"  Impersonate="no" (SYSTEM)
//
// Renames each DLL listed in CustomActionData to a unique bak name and
// records the bak path in InstallerState.  Does NOT mark baks delete-pending
// -- that is CleanupDimeDllBak's responsibility (commit phase only), so that
// RollbackMoveLockedDimeDll can safely rename them back if install fails.
//
// Also scrubs PendingFileRenameOperations for each DLL path so that a
// delete-pending entry left by a previous failed install does not delete the
// freshly installed DLL on the next reboot.
//
// After a successful rename, copies the bak back to the original dll path
// (fresh unlocked inode, same bytes).  This lets RemoveExistingProducts (in
// the upgrade/downgrade case) unregister and delete the DLL cleanly without
// requesting a reboot.  Running processes keep their reference to the bak
// inode and are unaffected.  CleanupDimeDllBak (commit) marks the bak for
// deletion after the install succeeds.
//
// CustomActionData: "{ProductVersion}|{dll1}|{dll2}|..."
// Returns ERROR_SUCCESS always (best-effort, never aborts).
// ============================================================================
extern "C" __declspec(dllexport)
UINT __stdcall MoveLockedDimeDll(MSIHANDLE hInstall)
{
    logSession = hInstall;
    wchar_t data[4096] = {};
    DWORD cch = 4096;
    if (MsiGetPropertyW(hInstall, L"CustomActionData", data, &cch) != ERROR_SUCCESS
        || !data[0])
    {
        WriteLog(L"[MoveLockedDimeDll] no CustomActionData — skipping");
        return ERROR_SUCCESS;
    }

    wchar_t* tokens[17] = {};
    int n = SplitPipe(data, tokens, 17);
    if (n < 2)
    {
        WriteLog(L"[MoveLockedDimeDll] too few tokens — skipping");
        return ERROR_SUCCESS;
    }

    wchar_t logBuf[512] = {};
    wsprintfW(logBuf, L"[MoveLockedDimeDll] ver=%s paths=%d", tokens[0], n - 1);
    WriteLog(logBuf);

    const wchar_t* ver = tokens[0];
    int wixIdx = 0;
    int cinIdx = 0;

    // A repair adds the value of REINSTALL after the paths. It is not a path.
    bool repair = false;
    for (int i = 1; i < n; ++i)
    {
        if (!tokens[i][0] || wcschr(tokens[i], L'\\')) continue;
        tokens[i] = nullptr;
        repair = true;
    }
    // A repair uses the same package, so a move of the earlier installation stays. A repair can leave
    // lime.db as it is (msiexec /fu), and then only that move supplies the new file.
    if (repair) DeleteInstallerStateValue(kOldMoves);
    else SaveOldMoves();

    // Promote "early_bak_N" InstallerState entries written by EarlyRenameForValidate
    // (immediate CA, Before="InstallValidate") to "wix_bak_K" so that
    // RollbackMoveLockedDimeDll and CleanupDimeDllBak see them.
    // Mark the corresponding token as nullptr so the DLL loop skips it.
    {
        BakEntry stateEntries[16] = {};
        int stateCount = ReadAllInstallerState(stateEntries, 16);
        for (int si = 0; si < stateCount; ++si)
        {
            if (wcsncmp(stateEntries[si].name, L"early_bak_", 10) != 0) continue;
            wchar_t eDll[MAX_PATH] = {}, eBak[MAX_PATH] = {};
            SplitStatePair(stateEntries[si].path, eDll, eBak, MAX_PATH);
            if (!eDll[0] || !eBak[0]) continue;
            for (int ti = 1; ti < n; ++ti)
            {
                if (!tokens[ti] || !tokens[ti][0]) continue;
                if (lstrcmpiW(tokens[ti], eDll) != 0) continue;
                wchar_t newName[16] = L"wix_bak_";
                newName[8] = L'0' + (wchar_t)wixIdx++;
                newName[9] = L'\0';
                WriteInstallerStateEntry(newName, eDll, eBak);
                DeleteInstallerStateValue(stateEntries[si].name);
                wsprintfW(logBuf, L"[MoveLockedDimeDll] promoted %s -> %s: %s",
                          stateEntries[si].name, newName, eDll);
                WriteLog(logBuf);
                tokens[ti] = nullptr;
                break;
            }
        }
    }

    for (int i = 1; i < n; ++i)
    {
        const wchar_t* dll = tokens[i];
        if (!dll || !dll[0]) continue;

        if (GetFileAttributesW(dll) == INVALID_FILE_ATTRIBUTES)
        {
            wsprintfW(logBuf, L"[MoveLockedDimeDll] not found (ok): %s", dll);
            WriteLog(logBuf);
            continue;
        }

        wchar_t bak[MAX_PATH + 64] = {};
        BuildUniqueBakName(dll, ver, bak, MAX_PATH + 64);

        // Scrub any stale PendingFileRenameOperations entry for this path
        // left by a previous failed install, before we do anything else.
        ScrubPendingFileRenameOperation(dll);

        if (MoveFileExW(dll, bak, 0))
        {
            wsprintfW(logBuf, L"[MoveLockedDimeDll] renamed: %s -> %s", dll, bak);
            WriteLog(logBuf);
            wchar_t valName[16] = L"wix_bak_";
            valName[8] = L'0' + (wchar_t)wixIdx++;
            valName[9] = L'\0';
            WriteInstallerStateEntry(valName, dll, bak);

            // Copy bak back to the original dll path (fresh unlocked inode,
            // same bytes). Running processes keep their open handle to the
            // bak inode and are unaffected. RemoveExistingProducts can now
            // unregister and delete the dll at its normal path without
            // locking, so no reboot is needed. CleanupDimeDllBak (commit)
            // will mark the bak for deletion after install succeeds.
            if (CopyFileW(bak, dll, FALSE))
            {
                wsprintfW(logBuf, L"[MoveLockedDimeDll] copy-back OK: %s", dll);
            }
            else
            {
                wsprintfW(logBuf, L"[MoveLockedDimeDll] copy-back FAILED err=%u: %s",
                          GetLastError(), dll);
            }
            WriteLog(logBuf);
        }
        else
        {
            DWORD err = GetLastError();
            wsprintfW(logBuf, L"[MoveLockedDimeDll] MoveFileExW FAILED err=%u: %s", err, dll);
            WriteLog(logBuf);
            // Fallback: POSIX copy-replace (Win10 1809+).
            // When the opener withholds FILE_SHARE_DELETE, MoveFileExW returns
            // ERROR_SHARING_VIOLATION.  CopyAndPosixReplace copies the file to bak
            // then uses SetFileInformationByHandle(FileRenameInfoEx, POSIX|REPLACE)
            // to atomically replace the original directory entry with the fresh inode.
            // After success, dll at its original path is unlocked; InstallFiles can
            // overwrite it without PendingFileRenameOperations or a reboot.
            // No InstallerState entry is written: original content is at dll path;
            // MSI's own per-file rollback restores it if the install fails.
            if (err == ERROR_SHARING_VIOLATION)
            {
                if (CopyAndPosixReplace(dll, bak))
                {
                    wsprintfW(logBuf, L"[MoveLockedDimeDll] POSIX fallback OK: %s", dll);
                    WriteLog(logBuf);
                }
                else
                {
                    wsprintfW(logBuf,
                        L"[MoveLockedDimeDll] POSIX fallback failed (old OS or err): %s", dll);
                    WriteLog(logBuf);
                    // Old Windows: cannot replace a file held open without
                    // FILE_SHARE_DELETE.  InstallFiles will queue PFRO → 3010.
                }
            }
        }
    }

    // Extend the same scrub + rename + copy-back pattern to all .cin files in
    // INSTALLDIR and in its folder Tables.  INSTALLDIR is derived from the first
    // DLL token by stripping two path components (arch subdir + filename).
    if (n >= 2 && tokens[1] && tokens[1][0])
    {
        wchar_t installDir[MAX_PATH] = {};
        lstrcpynW(installDir, tokens[1], MAX_PATH);
        // Strip filename (DIME.dll)
        wchar_t* p = installDir + lstrlenW(installDir);
        while (p > installDir && *p != L'\\') --p;
        if (*p == L'\\') *p = L'\0';
        // Strip arch subdirectory (amd64 / arm64 / x86)
        p = installDir + lstrlenW(installDir);
        while (p > installDir && *p != L'\\') --p;
        if (*p == L'\\') *p = L'\0';

        const int rootLength = lstrlenW(installDir);
        const wchar_t* const cinDirs[] = { L"", L"\\Tables" };
        for (int di = 0; rootLength && di < 2; ++di)
        {
            lstrcpynW(installDir + rootLength, cinDirs[di], MAX_PATH - rootLength);
            wchar_t cinPattern[MAX_PATH + 8] = {};
            lstrcpynW(cinPattern, installDir, MAX_PATH);
            lstrcatW(cinPattern, L"\\*.cin");

            WIN32_FIND_DATAW fd = {};
            HANDLE hFind = FindFirstFileW(cinPattern, &fd);
            if (hFind != INVALID_HANDLE_VALUE)
            {
                do
                {
                    if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;

                    wchar_t cinPath[MAX_PATH] = {};
                    lstrcpynW(cinPath, installDir, MAX_PATH);
                    lstrcatW(cinPath, L"\\");
                    lstrcatW(cinPath, fd.cFileName);

                    wchar_t cinBak[MAX_PATH + 64] = {};
                    BuildUniqueBakName(cinPath, ver, cinBak, MAX_PATH + 64);

                    ScrubPendingFileRenameOperation(cinPath);

                    if (MoveFileExW(cinPath, cinBak, 0))
                    {
                        wsprintfW(logBuf, L"[MoveLockedDimeDll] cin renamed: %s -> %s",
                                  cinPath, cinBak);
                        WriteLog(logBuf);

                        wchar_t valName[16] = L"cin_bak_";
                        valName[8] = L'0' + (wchar_t)cinIdx++;
                        valName[9] = L'\0';
                        WriteInstallerStateEntry(valName, cinPath, cinBak);

                        // Copy-back: fresh unlocked inode at original path.
                        // RemoveExistingProducts can now delete/overwrite the .cin
                        // without hitting a sharing violation or triggering reboot-pending.
                        if (CopyFileW(cinBak, cinPath, FALSE))
                            wsprintfW(logBuf, L"[MoveLockedDimeDll] cin copy-back OK: %s", cinPath);
                        else
                            wsprintfW(logBuf, L"[MoveLockedDimeDll] cin copy-back FAILED err=%u: %s",
                                      GetLastError(), cinPath);
                        WriteLog(logBuf);
                    }
                    else
                    {
                        DWORD err = GetLastError();
                        wsprintfW(logBuf, L"[MoveLockedDimeDll] cin MoveFileExW FAILED err=%u: %s",
                                  err, cinPath);
                        WriteLog(logBuf);
                        // Fallback: POSIX copy-replace (Win10 1809+).
                        // Same mechanism as for DLL: copy cinPath → cinBak then
                        // POSIX-rename cinBak → cinPath, bypassing FILE_SHARE_DELETE
                        // requirement on the target.  No InstallerState entry needed.
                        if (err == ERROR_SHARING_VIOLATION)
                        {
                            if (CopyAndPosixReplace(cinPath, cinBak))
                            {
                                wsprintfW(logBuf,
                                    L"[MoveLockedDimeDll] cin POSIX fallback OK: %s", cinPath);
                                WriteLog(logBuf);
                            }
                            else
                            {
                                wsprintfW(logBuf,
                                    L"[MoveLockedDimeDll] cin POSIX fallback failed (old OS or err): %s",
                                    cinPath);
                                WriteLog(logBuf);
                                // Old Windows: InstallFiles will queue PFRO → 3010.
                            }
                        }
                    }
                }
                while (FindNextFileW(hFind, &fd));
                FindClose(hFind);
            }
        }
    }

    return ERROR_SUCCESS;
}

// 升級時保留原有的 TSF 設定。只更新舊版注音名稱，不建立遺失的登錄機碼。
extern "C" __declspec(dllexport)
UINT __stdcall RenamePhoneticProfile(MSIHANDLE hInstall)
{
    logSession = hInstall;
    static const wchar_t path[] =
        L"SOFTWARE\\Microsoft\\CTF\\TIP\\{1DE68A87-FF3B-46A0-8F80-46730B2491B1}"
        L"\\LanguageProfile\\0x00000404\\{26892981-14E3-447B-AF2C-9067CD4A4A8A}";
    static const wchar_t oldName[] = L"DIME傳統注音";
    static const wchar_t newName[] = L"DIME注音";
    const REGSAM views[] = { KEY_WOW64_64KEY, KEY_WOW64_32KEY };
    for (REGSAM view : views)
    {
        HKEY key = nullptr;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, path, 0, KEY_QUERY_VALUE | KEY_SET_VALUE | view, &key) != ERROR_SUCCESS)
            continue;

        wchar_t name[ARRAYSIZE(oldName)] = {};
        DWORD size = sizeof(name);
        if (RegGetValueW(key, nullptr, L"Description", RRF_RT_REG_SZ, nullptr, name, &size) == ERROR_SUCCESS &&
            size == sizeof(oldName) && CompareStringOrdinal(name, -1, oldName, -1, FALSE) == CSTR_EQUAL)
        {
            if (RegSetValueExW(key, L"Description", 0, REG_SZ,
                reinterpret_cast<const BYTE*>(newName), sizeof(newName)) != ERROR_SUCCESS)
                WriteLog(L"[RenamePhoneticProfile] Cannot update Description");
        }
        RegCloseKey(key);
    }
    return ERROR_SUCCESS;
}

// An upgrade does not register the DLL again. So this action adds the 倉頡 profile, which an earlier DIME does not have.
// The profile gets the icon file of the 注音 profile and a name in the same language. The function changes no existing
// profile, and it adds nothing if the 注音 profile is missing. The input list and the order of a user are in HKCU.
extern "C" __declspec(dllexport)
UINT __stdcall AddCangjieProfile(MSIHANDLE hInstall)
{
    logSession = hInstall;
    static const wchar_t folder[] =
        L"SOFTWARE\\Microsoft\\CTF\\TIP\\{1DE68A87-FF3B-46A0-8F80-46730B2491B1}\\LanguageProfile\\0x00000404";
    static const wchar_t phonetic[] = L"{26892981-14E3-447B-AF2C-9067CD4A4A8A}";
    static const wchar_t cangjie[] = L"{6C2D1C12-2A5E-46D5-98EE-12C217A827C7}";
    static const wchar_t englishName[] = L"Cangjie (DIME)";
    static const wchar_t chineseName[] = L"DIME\u5009\u9821";
    // The number of the icon in src/resource.h, IDI_CANGJIE. A negative value is a resource number.
    const DWORD icon = static_cast<DWORD>(-26), enable = 1;
    const REGSAM views[] = { KEY_WOW64_64KEY, KEY_WOW64_32KEY };
    for (REGSAM view : views)
    {
        HKEY parent = nullptr, key = nullptr;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, folder, 0, KEY_QUERY_VALUE | KEY_CREATE_SUB_KEY | view, &parent) != ERROR_SUCCESS)
            continue;

        wchar_t name[64] = {}, file[MAX_PATH] = {};
        DWORD nameSize = sizeof(name), fileSize = sizeof(file), state = 0;
        if (RegGetValueW(parent, phonetic, L"Description", RRF_RT_REG_SZ, nullptr, name, &nameSize) == ERROR_SUCCESS &&
            RegGetValueW(parent, phonetic, L"IconFile", RRF_RT_REG_SZ, nullptr, file, &fileSize) == ERROR_SUCCESS &&
            RegCreateKeyExW(parent, cangjie, 0, nullptr, 0, KEY_SET_VALUE | view, nullptr, &key, &state) == ERROR_SUCCESS)
        {
            if (state == REG_CREATED_NEW_KEY)
            {
                const wchar_t* text = CompareStringOrdinal(name, -1, L"Phonetic (DIME)", -1, FALSE) == CSTR_EQUAL ? englishName : chineseName;
                if (RegSetValueExW(key, L"Description", 0, REG_SZ, reinterpret_cast<const BYTE*>(text), (lstrlenW(text) + 1) * sizeof(wchar_t)) != ERROR_SUCCESS ||
                    RegSetValueExW(key, L"IconFile", 0, REG_SZ, reinterpret_cast<const BYTE*>(file), (lstrlenW(file) + 1) * sizeof(wchar_t)) != ERROR_SUCCESS ||
                    RegSetValueExW(key, L"IconIndex", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&icon), sizeof(icon)) != ERROR_SUCCESS ||
                    RegSetValueExW(key, L"Enable", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&enable), sizeof(enable)) != ERROR_SUCCESS)
                    WriteLog(L"[AddCangjieProfile] Cannot write a value");
            }
            RegCloseKey(key);
        }
        RegCloseKey(parent);
    }
    return ERROR_SUCCESS;
}

// ============================================================================
// RenameUserDatabases  Execute="commit"  Impersonate="no" (SYSTEM)
//
// Renames %LOCALAPPDATA%\DIME\Phrase.db to lime.db for the user profiles on
// this PC.  The database format and the contents do not change.  The CA never
// replaces an existing lime.db.
//
// Signed-in users:
//   Their applications can still hold the old DIME.dll, which knows only
//   Phrase.db.  The CA leaves the file of a signed-in user alone.  Active Setup
//   runs "DIMESettings.exe --rename-phrase-db" for that user at the next
//   sign-in.  Until then the new DIME.dll uses Phrase.db in place.
//
// Signed-out users:
//   No process of the user runs, so the CA renames the file now.
//
// The CA runs as SYSTEM in folders that the users control:
//   - The profile path comes from HKLM ProfileList.  Only administrators can
//     change that key.
//   - LimeDb::RenameInFolder compares the final path of each file handle with
//     the expected path below the profile.  A junction or a symbolic link in
//     the profile makes the paths different.  The CA then leaves that profile
//     alone.
//   - Each rename uses the open handle and a name without a path.
//
// This is a commit action.  It runs only after the installation succeeds, so a
// rollback has nothing to undo.  If Windows Installer does not run commit
// actions, Active Setup still does the rename at each sign-in.
//
// Returns ERROR_SUCCESS always (best-effort, never aborts).
// ============================================================================
extern "C" __declspec(dllexport)
UINT __stdcall RenameUserDatabases(MSIHANDLE hInstall)
{
    logSession = hInstall;
    static const wchar_t kProfiles[] =
        L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList";

    HKEY list = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kProfiles, 0,
                      KEY_READ | KEY_WOW64_64KEY, &list) != ERROR_SUCCESS)
    {
        WriteLog(L"[RenameUserDatabases] cannot open ProfileList");
        return ERROR_SUCCESS;
    }

    for (DWORD index = 0; ; ++index)
    {
        wchar_t sid[128] = {};
        DWORD cchSid = ARRAYSIZE(sid);
        LONG r = RegEnumKeyExW(list, index, sid, &cchSid, nullptr, nullptr, nullptr, nullptr);
        if (r == ERROR_NO_MORE_ITEMS) break;
        if (r != ERROR_SUCCESS) continue;

        // Local and domain accounts start with S-1-5-21-.  Microsoft Entra
        // accounts start with S-1-12-1-.  Service accounts have no DIME data.
        // A key with a suffix such as ".bak" is not a live profile.
        if (wcsncmp(sid, L"S-1-5-21-", 9) != 0 && wcsncmp(sid, L"S-1-12-1-", 9) != 0) continue;
        if (wcschr(sid, L'.')) continue;

        wchar_t logBuf[256] = {};

        // The registry hive of a signed-in user is loaded below HKEY_USERS.
        // Only "not found" proves that the user is signed out.
        HKEY hive = nullptr;
        r = RegOpenKeyExW(HKEY_USERS, sid, 0, KEY_QUERY_VALUE, &hive);
        if (r == ERROR_SUCCESS) RegCloseKey(hive);
        if (r != ERROR_FILE_NOT_FOUND)
        {
            wsprintfW(logBuf, L"[RenameUserDatabases] %s: signed in, waits for the next sign-in", sid);
            WriteLog(logBuf);
            continue;
        }

        wchar_t raw[MAX_PATH] = {}, profile[MAX_PATH] = {};
        DWORD cb = sizeof(raw);
        if (RegGetValueW(list, sid, L"ProfileImagePath",
                         RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ | RRF_NOEXPAND,
                         nullptr, raw, &cb) != ERROR_SUCCESS)
            continue;
        const DWORD expanded = ExpandEnvironmentStringsW(raw, profile, MAX_PATH);
        if (!expanded || expanded > MAX_PATH) continue;

        // Get the normalized path of the profile folder.  The expected path
        // of the database is this path plus fixed names.
        HANDLE dir = CreateFileW(profile, FILE_READ_ATTRIBUTES,
                                 FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                 nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
        if (dir == INVALID_HANDLE_VALUE) continue;
        wchar_t folder[LimeDb::kPathChars] = {};
        const DWORD length = GetFinalPathNameByHandleW(dir, folder, LimeDb::kPathChars,
                                                       FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
        CloseHandle(dir);
        if (!length || length + 32 >= DWORD(LimeDb::kPathChars)) continue;
        lstrcatW(folder, L"\\AppData\\Local\\DIME");

        const LimeDb::Result result = LimeDb::RenameInFolder(folder, true);
        if (result != LimeDb::Result::NoLegacyFile)
        {
            wsprintfW(logBuf, L"[RenameUserDatabases] %s: %s", sid, LimeDb::Describe(result));
            WriteLog(logBuf);
        }
    }

    RegCloseKey(list);
    return ERROR_SUCCESS;
}

// ============================================================================
// RollbackMoveLockedDimeDll  Execute="rollback"  Impersonate="no" (SYSTEM)
//
// Reads bak paths from InstallerState and renames each back to DIME.dll.
// Safe because CleanupDimeDllBak (commit) has not run yet -- baks are still
// plain files and can be renamed normally.
// Deletes InstallerState key when done.
// ============================================================================
static void CleanupBaksInDir(const wchar_t* dir);
static bool DeleteFilesAtRestart(const wchar_t* dir, const wchar_t* pattern, const wchar_t* part);

extern "C" __declspec(dllexport)
UINT __stdcall RollbackMoveLockedDimeDll(MSIHANDLE hInstall)
{
    logSession = hInstall;
    BakEntry entries[16] = {};
    int n = ReadAllInstallerState(entries, 16);

    for (int i = 0; i < n; ++i)
    {
        // Each InstallerState entry is "src|bak" (written by WriteInstallerStateEntry).
        // Use src as the rename target so any file type (.dll, .cin, ...) is
        // restored to its exact original path without hardcoding filenames.
        wchar_t srcPath[MAX_PATH] = {};
        wchar_t bakPath[MAX_PATH] = {};
        SplitStatePair(entries[i].path, srcPath, bakPath, MAX_PATH);

        if (!srcPath[0] || !bakPath[0]) continue;
        if (GetFileAttributesW(bakPath) == INVALID_FILE_ATTRIBUTES) continue;
        MoveFileExW(bakPath, srcPath, MOVEFILE_REPLACE_EXISTING);
    }

    DeleteInstallerState();

    // A restore cannot cover every backup. The nested removal of an upgrade
    // replaces the recorded names. Remove the backups that are left.
    wchar_t pf[MAX_PATH] = {};
    if (GetEnvironmentVariableW(L"ProgramFiles", pf, MAX_PATH))
    {
        const wchar_t* subDirs[] = { L"amd64", L"arm64", L"x86" };
        for (int i = 0; i < 3; ++i)
        {
            wchar_t dir[MAX_PATH + 32] = {}, live[MAX_PATH + 48] = {};
            wsprintfW(dir, L"%s\\DIME\\%s", pf, subDirs[i]);
            wsprintfW(live, L"%s\\DIME.dll", dir);
            // Without a DIME.dll, a backup can be the only copy. Keep it.
            if (GetFileAttributesW(live) == INVALID_FILE_ATTRIBUTES) continue;
            CleanupBaksInDir(dir);
            DeleteFilesAtRestart(dir, L"DIME.dll.*", L".dll.");
        }
    }
    return ERROR_SUCCESS;
}

// ============================================================================
// EarlyRenameForValidate  Execute="immediate" (server-side, elevated)
//
// Scheduled Before="InstallValidate" in InstallExecuteSequence.
//
// Problem: InstallValidate's built-in file-in-use detection blocks for ~60 s
// when a sandboxed process (e.g. msedgewebview2) holds a handle to DIME.dll.
// This 60-second silence triggers Burn's "Installer 不再有回應" (package not
// responding) dialog.
//
// Fix: rename each DIME.dll to a unique bak name and copy it back at the
// original path (fresh unlocked inode).  InstallValidate then finds nothing
// locked, completing in milliseconds.  Subsequent Unregister CAs still run
// regsvr32 /u against the fresh (unlocked) dll path.
//
// Rnamed bak paths are recorded in HKLM\SOFTWARE\DIME\InstallerState as
// "early_bak_N" entries.  MoveLockedDimeDll (deferred, runs later) detects
// them, promotes each to "wix_bak_K", and skips re-renaming.
// RollbackMoveLockedDimeDll and CleanupDimeDllBak handle all InstallerState
// entries regardless of key prefix.
//
// Returns ERROR_SUCCESS always (never aborts).
// ============================================================================
extern "C" __declspec(dllexport)
UINT __stdcall EarlyRenameForValidate(MSIHANDLE hInstall)
{
    logSession = hInstall;
    wchar_t remove[64] = {};
    DWORD cch = 64;
    MsiGetPropertyW(hInstall, L"REMOVE", remove, &cch);

    wchar_t upgradingCode[MAX_PATH] = {};
    cch = MAX_PATH;
    MsiGetPropertyW(hInstall, L"UPGRADINGPRODUCTCODE", upgradingCode, &cch);

    wchar_t wixUpgradeDetected[MAX_PATH] = {};
    cch = MAX_PATH;
    MsiGetPropertyW(hInstall, L"WIX_UPGRADE_DETECTED", wixUpgradeDetected, &cch);

    wchar_t reinstall[MAX_PATH] = {};
    cch = MAX_PATH;
    const UINT reinstallResult = MsiGetPropertyW(hInstall, L"REINSTALL", reinstall, &cch);
    // A long feature list does not fit, but it still means a repair.
    const bool repair = reinstall[0] || reinstallResult == ERROR_MORE_DATA;

    // Run when:
    //   REINSTALL set                        → repair
    //   REMOVE set, no UPGRADINGPRODUCTCODE  → clean uninstall
    //   WIX_UPGRADE_DETECTED set             → upgrade/downgrade (new product install)
    // Skip when:
    //   UPGRADINGPRODUCTCODE set             → old product removal leg (new product handles it)
    //   No REMOVE, WIX_UPGRADE_DETECTED or REINSTALL → fresh install
    if (upgradingCode[0])
    {
        WriteLog(L"[EarlyRenameForValidate] UPGRADINGPRODUCTCODE set — skipping");
        return ERROR_SUCCESS;
    }
    if (!remove[0] && !wixUpgradeDetected[0] && !repair)
    {
        WriteLog(L"[EarlyRenameForValidate] fresh install — skipping");
        return ERROR_SUCCESS;
    }

    // Best-effort cleanup of orphaned early_bak_N entries from a previous
    // failed install.  EarlyRenameForValidate runs before InstallInitialize
    // (outside the MSI transaction), so its renames survive rollback.
    // Try to move bak back to original — succeeds only if the bak is no longer
    // locked (process exited).  If still locked, leave it alone.
    {
        BakEntry leftover[16] = {};
        int nLeft = ReadAllInstallerState(leftover, 16);
        for (int li = 0; li < nLeft; ++li)
        {
            if (wcsncmp(leftover[li].name, L"early_bak_", 10) != 0) continue;
            wchar_t eSrc[MAX_PATH] = {}, eBak[MAX_PATH] = {};
            SplitStatePair(leftover[li].path, eSrc, eBak, MAX_PATH);
            if (!eBak[0] || GetFileAttributesW(eBak) == INVALID_FILE_ATTRIBUTES)
            {
                // Bak already gone (process exited, file cleaned up elsewhere)
                DeleteInstallerStateValue(leftover[li].name);
                continue;
            }
            if (MoveFileExW(eBak, eSrc, MOVEFILE_REPLACE_EXISTING))
            {
                // Bak restored — remove entry
                DeleteInstallerStateValue(leftover[li].name);
                WriteLog(L"[EarlyRenameForValidate] cleaned orphan early_bak");
            }
            // else: bak still locked by a process — leave it for next time
        }
    }

    // SetMoveLockedDimeDllUninstall (immediate SetProperty, Before="EarlyRenameForValidate")
    // populates this property.  Format: "{ProductVersion}|{dll1}|{dll2}|..."
    wchar_t data[4096] = {};
    cch = 4096;
    if (MsiGetPropertyW(hInstall, L"MoveLockedDimeDllUninstall", data, &cch) != ERROR_SUCCESS
        || !data[0])
    {
        WriteLog(L"[EarlyRenameForValidate] MoveLockedDimeDllUninstall property empty — skipping");
        return ERROR_SUCCESS;
    }

    wchar_t* tokens[17] = {};
    int n = SplitPipe(data, tokens, 17);
    if (n < 2)
    {
        WriteLog(L"[EarlyRenameForValidate] too few tokens — skipping");
        return ERROR_SUCCESS;
    }

    const wchar_t* ver = tokens[0];
    wchar_t logBuf[512] = {};
    wsprintfW(logBuf, L"[EarlyRenameForValidate] REMOVE=%s ver=%s dlls=%d",
              remove, ver, n - 1);
    WriteLog(logBuf);

    int earlyIdx = 0;
    for (int i = 1; i < n; ++i)
    {
        const wchar_t* dll = tokens[i];
        if (!dll || !dll[0]) continue;

        if (GetFileAttributesW(dll) == INVALID_FILE_ATTRIBUTES)
        {
            wsprintfW(logBuf, L"[EarlyRenameForValidate] not found (ok): %s", dll);
            WriteLog(logBuf);
            continue;
        }

        wchar_t bak[MAX_PATH + 64] = {};
        BuildUniqueBakName(dll, ver, bak, MAX_PATH + 64);

        ScrubPendingFileRenameOperation(dll);

        if (MoveFileExW(dll, bak, 0))
        {
            // Fresh unlocked inode at original path so:
            //   InstallValidate → no lock found → fast
            //   Unregister CAs → regsvr32 /u still succeeds on the fresh dll
            CopyFileW(bak, dll, FALSE);

            wchar_t valName[16] = L"early_bak_";
            valName[10] = L'0' + (wchar_t)earlyIdx++;
            valName[11] = L'\0';
            WriteInstallerStateEntry(valName, dll, bak);

            wsprintfW(logBuf, L"[EarlyRenameForValidate] renamed: %s -> %s", dll, bak);
            WriteLog(logBuf);
        }
        else
        {
            DWORD err = GetLastError();
            wsprintfW(logBuf, L"[EarlyRenameForValidate] MoveFileExW err=%u: %s", err, dll);
            WriteLog(logBuf);
            if (err == ERROR_SHARING_VIOLATION)
            {
                // POSIX copy-replace: atomically replaces the dir entry with a
                // fresh inode (Win10 1809+).  No InstallerState entry needed
                // because the fresh inode at the original path is unlocked.
                if (CopyAndPosixReplace(dll, bak))
                {
                    wsprintfW(logBuf, L"[EarlyRenameForValidate] POSIX fallback OK: %s", dll);
                    WriteLog(logBuf);
                }
                else
                {
                    wsprintfW(logBuf, L"[EarlyRenameForValidate] POSIX fallback failed: %s", dll);
                    WriteLog(logBuf);
                }
            }
        }
    }

    // Scrub stale PFRO entries for .cin files and .dll bak files.
    // These can be left by earlier failed install cycles and cause
    // InstallInitialize to set MsiSystemRebootPending=1 even after the DLL
    // rename+copy-back above gives us fresh unlocked inodes.
    // EarlyRenameForValidate runs Before="InstallValidate" i.e. before
    // InstallInitialize, so scrubbing here prevents the reboot-pending flag
    // from being set in the first place.
    if (n >= 2 && tokens[1] && tokens[1][0])
    {
        // Derive installDir: strip filename (DIME.dll) and arch subdir
        wchar_t installDir[MAX_PATH] = {};
        lstrcpynW(installDir, tokens[1], MAX_PATH);
        wchar_t* p = installDir + lstrlenW(installDir);
        while (p > installDir && *p != L'\\') --p;
        if (*p == L'\\') *p = L'\0';
        p = installDir + lstrlenW(installDir);
        while (p > installDir && *p != L'\\') --p;
        if (*p == L'\\') *p = L'\0';

        if (installDir[0])
        {
            // Scrub PFRO for all *.cin files in installDir and in its folder Tables
            ScrubFilesInDir(installDir, L"*.cin");
            wchar_t tablesDir[MAX_PATH + 8] = {};
            lstrcpynW(tablesDir, installDir, MAX_PATH);
            lstrcatW(tablesDir, L"\\Tables");
            ScrubFilesInDir(tablesDir, L"*.cin");
            WIN32_FIND_DATAW fd = {};
            HANDLE hFind = INVALID_HANDLE_VALUE;

            // Scrub PFRO for DLL bak files in each arch subdir
            const wchar_t* archDirs[] = { L"amd64", L"arm64", L"x86" };
            for (int ai = 0; ai < 3; ++ai)
            {
                wchar_t bakPattern[MAX_PATH + 16] = {};
                lstrcpynW(bakPattern, installDir, MAX_PATH);
                lstrcatW(bakPattern, L"\\");
                lstrcatW(bakPattern, archDirs[ai]);
                lstrcatW(bakPattern, L"\\DIME.dll.*");
                hFind = FindFirstFileW(bakPattern, &fd);
                if (hFind == INVALID_HANDLE_VALUE) continue;
                do {
                    if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
                    if (lstrcmpiW(fd.cFileName, L"DIME.dll") == 0) continue;
                    wchar_t bakPath[MAX_PATH] = {};
                    lstrcpynW(bakPath, installDir, MAX_PATH);
                    lstrcatW(bakPath, L"\\");
                    lstrcatW(bakPath, archDirs[ai]);
                    lstrcatW(bakPath, L"\\");
                    lstrcatW(bakPath, fd.cFileName);
                    ScrubPendingFileRenameOperation(bakPath);
                } while (FindNextFileW(hFind, &fd));
                FindClose(hFind);
            }

            wsprintfW(logBuf, L"[EarlyRenameForValidate] PFRO scrub done for %s", installDir);
            WriteLog(logBuf);
        }
    }

    // Do not start a thread here. Windows Installer unloads this DLL when the action returns.

    wsprintfW(logBuf, L"[EarlyRenameForValidate] done, early baks written: %d", earlyIdx);
    WriteLog(logBuf);
    return ERROR_SUCCESS;
}

// ============================================================================
// CleanupDimeDllBak  Execute="commit"  Impersonate="no" (SYSTEM)
//
// Marks each bak in InstallerState for deletion with these steps:
//   1. DeleteFileW                    -- immediate if no process holds it
//   2. FileDispositionInfoEx+POSIX    -- Win10 1709+: dir entry gone instantly
//   3. FileDispositionInfo pending    -- older OS: auto-delete on last close
// A file that is still in use can stay. See CleanupDimeDllBakUninstall.
//
// Also glob-scans known DLL directories for orphan baks from prior
// interrupted install cycles, then deletes InstallerState key.
// It starts with RemoveOldUninstaller.
// ============================================================================

static void CleanupBaksInDir(const wchar_t* dir)
{
    if (!dir || !dir[0]) return;

    wchar_t pattern[MAX_PATH + 16] = {};
    lstrcpynW(pattern, dir, MAX_PATH);
    lstrcatW(pattern, L"\\DIME.dll.*");

    WIN32_FIND_DATAW fd = {};
    HANDLE hFind = FindFirstFileW(pattern, &fd);
    if (hFind == INVALID_HANDLE_VALUE) return;

    do
    {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        if (lstrcmpiW(fd.cFileName, L"DIME.dll") == 0)
        {
            wchar_t logBuf[MAX_PATH + 64] = {};
            wsprintfW(logBuf, L"[CleanupBaksInDir] skipping live DLL: %s\\%s", dir, fd.cFileName);
            WriteLog(logBuf);
            continue;
        }
        wchar_t full[MAX_PATH + 260] = {};
        lstrcpynW(full, dir, MAX_PATH);
        lstrcatW(full, L"\\");
        lstrcatW(full, fd.cFileName);
        WriteLog(full);  // log what we're about to delete
        MarkFileForDeletion(full);
    }
    while (FindNextFileW(hFind, &fd));

    FindClose(hFind);
}

// Glob-scan `dir` for orphan .cin bak files (pattern "*.cin.*") left by
// prior interrupted install cycles and mark them for deletion.
// WARNING: Win32 FindFirstFile trailing-dot quirk — "*.cin.*" also matches
// plain "Array.cin" (same as "DIME.dll.*" matches "DIME.dll").  We must
// explicitly skip any filename that ends exactly with ".cin" (no suffix).
static void CleanupCinBaksInDir(const wchar_t* dir)
{
    if (!dir || !dir[0]) return;

    wchar_t pattern[MAX_PATH + 16] = {};
    lstrcpynW(pattern, dir, MAX_PATH);
    lstrcatW(pattern, L"\\*.cin.*");

    WIN32_FIND_DATAW fd = {};
    HANDLE hFind = FindFirstFileW(pattern, &fd);
    if (hFind == INVALID_HANDLE_VALUE) return;

    do
    {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;

        // Skip live .cin files — only delete bak files that have a suffix
        // after ".cin" (e.g. "Array.cin.1.3.0.0.ABCD1234ABCD1234").
        // wcsstr finds ".cin." anywhere in the name; if absent the file ends
        // exactly with ".cin" and is a live input-method table, not a bak.
        if (!wcsstr(fd.cFileName, L".cin.")) continue;

        wchar_t full[MAX_PATH + 260] = {};
        lstrcpynW(full, dir, MAX_PATH);
        lstrcatW(full, L"\\");
        lstrcatW(full, fd.cFileName);
        WriteLog(full);
        MarkFileForDeletion(full);
    }
    while (FindNextFileW(hFind, &fd));

    FindClose(hFind);
}

// ============================================================================
// CleanupBurnRegistration  Execute="commit"  Impersonate="no" (SYSTEM)
//
// When the user uninstalls DIME via the MSI's ARP entry (bypassing the Burn
// bundle), Burn's own registration entry is left behind in the registry and
// Package Cache.  This CA locates that entry by searching for a key whose
// "BundleUpgradeCode" value contains the known bundle UpgradeCode GUID,
// deletes it, and removes the corresponding Package Cache folder.
//
// Key facts learned from registry inspection:
//   - Burn registers under SOFTWARE\WOW6432Node\...\Uninstall (32-bit view),
//     even on a 64-bit OS, because the Burn engine is a 32-bit process.
//   - BundleUpgradeCode is stored as "{{GUID}}" (double-braces, list format).
//     We use wcsstr() to find the bare GUID within the value.
//   - WiX v6 does not support a fixed Bundle Id/ProductCode — the GUID is
//     always content-hashed per build.  So we enumerate and match by
//     BundleUpgradeCode, deleting ALL matching keys (handles stale entries
//     left by prior builds/upgrades).
//
// Runs only on full removal (REMOVE="ALL"), skipped during major-upgrade
// product-removal (UPGRADINGPRODUCTCODE).
// ============================================================================
// Recursively delete a directory and all its contents. For a link, delete only the link.
static void DeleteDirectoryRecursive(const wchar_t* path)
{
    wchar_t search[MAX_PATH + 4] = {};
    lstrcpynW(search, path, MAX_PATH);
    lstrcatW(search, L"\\*");

    WIN32_FIND_DATAW fd = {};
    HANDLE hFind = FindFirstFileW(search, &fd);
    if (hFind == INVALID_HANDLE_VALUE) return;

    do
    {
        if (lstrcmpW(fd.cFileName, L".") == 0 || lstrcmpW(fd.cFileName, L"..") == 0)
            continue;

        wchar_t child[MAX_PATH + 2] = {};
        lstrcpynW(child, path, MAX_PATH);
        lstrcatW(child, L"\\");
        lstrcatW(child, fd.cFileName);

        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
        {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) DeleteDirectoryRecursive(child);
            RemoveDirectoryW(child);
        }
        else
        {
            SetFileAttributesW(child, FILE_ATTRIBUTE_NORMAL);
            DeleteFileW(child);
        }
    } while (FindNextFileW(hFind, &fd));

    FindClose(hFind);
    RemoveDirectoryW(path);
}

// Shared implementation: enumerate 32-bit Uninstall hive and delete all DIME
// Burn ARP entries matched by fingerprint (BundleVersion present +
// Publisher == "Jeremy Wu" + DisplayName contains "DIME").
// When deleteFolder is true, also removes the Package Cache folder for each
// matched entry.  Called by both exported CA entry points below.
// hInstall: MSI session handle; used to read BURN_BUNDLE_ID so the current
// bundle's own ARP key is skipped (only orphans from prior builds are deleted).
static void CleanupBurnARPImpl(MSIHANDLE hInstall, bool deleteFolder)
{
    // Read the current bundle GUID so we can skip its ARP key.
    // Bundle.wxs passes [WixBundleProviderKey] as the BURN_BUNDLE_ID property.
    wchar_t burnBundleId[64] = {};
    if (hInstall)
    {
        DWORD cch = ARRAYSIZE(burnBundleId);
        MsiGetPropertyW(hInstall, L"BURN_BUNDLE_ID", burnBundleId, &cch);
        if (burnBundleId[0])
        {
            wchar_t msg[128] = {};
            wsprintfW(msg, L"current bundle GUID (will skip): %s", burnBundleId);
            WriteLog(msg);
        }
    }

    static const wchar_t kUninstallBase[] =
        L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall";

    HKEY hUninstall = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kUninstallBase, 0,
                      KEY_READ | KEY_WRITE | KEY_WOW64_32KEY, &hUninstall) != ERROR_SUCCESS)
    {
        WriteLog(L"ERROR: failed to open Uninstall hive");
        return;
    }

    bool anyDeleted = false;
    for (DWORD idx = 0; ; )
    {
        wchar_t subName[64] = {};
        DWORD cchSub = 64;
        LONG r = RegEnumKeyExW(hUninstall, idx, subName, &cchSub,
                               nullptr, nullptr, nullptr, nullptr);
        if (r == ERROR_NO_MORE_ITEMS) break;
        if (r != ERROR_SUCCESS) { ++idx; continue; }

        HKEY hSub = nullptr;
        if (RegOpenKeyExW(hUninstall, subName, 0,
                          KEY_READ | KEY_WOW64_32KEY, &hSub) != ERROR_SUCCESS)
            { ++idx; continue; }

        // Must have BundleVersion — Burn-specific value absent from MSI entries.
        wchar_t bundleVer[64] = {};
        DWORD cb = sizeof(bundleVer);
        bool isBurn = (RegGetValueW(hSub, nullptr, L"BundleVersion",
                                    RRF_RT_REG_SZ, nullptr, bundleVer, &cb) == ERROR_SUCCESS
                       && bundleVer[0]);

        // Publisher must be "Jeremy Wu".
        wchar_t publisher[128] = {};
        cb = sizeof(publisher);
        bool rightPublisher = isBurn &&
            (RegGetValueW(hSub, nullptr, L"Publisher",
                          RRF_RT_REG_SZ, nullptr, publisher, &cb) == ERROR_SUCCESS)
            && (_wcsicmp(publisher, L"Jeremy Wu") == 0);

        // DisplayName must contain "DIME".
        wchar_t dispName[256] = {};
        cb = sizeof(dispName);
        bool rightName = rightPublisher &&
            (RegGetValueW(hSub, nullptr, L"DisplayName",
                          RRF_RT_REG_SZ, nullptr, dispName, &cb) == ERROR_SUCCESS)
            && (wcsstr(dispName, L"DIME") != nullptr);

        if (!rightName)
        {
            RegCloseKey(hSub);
            ++idx;
            continue;
        }

        // Skip the currently-running bundle so Burn can manage its own
        // registration.  Only orphans from prior builds are removed.
        if (burnBundleId[0] && _wcsicmp(subName, burnBundleId) == 0)
        {
            WriteLog(L"skipping current bundle ARP key:");
            WriteLog(subName);
            RegCloseKey(hSub);
            ++idx;
            continue;
        }

        // Matched — read BundleCachePath before deleting the key.
        wchar_t cachePath[MAX_PATH] = {};
        cb = sizeof(cachePath);
        RegGetValueW(hSub, nullptr, L"BundleCachePath",
                     RRF_RT_REG_SZ, nullptr, cachePath, &cb);
        if (cachePath[0])
        {
            wchar_t* lastSlash = wcsrchr(cachePath, L'\\');
            if (lastSlash) *lastSlash = L'\0';
        }

        RegCloseKey(hSub);

        // Delete ARP registry tree (key + \variables subkey).
        WriteLog(L"deleting ARP tree:");
        WriteLog(subName);
        LONG rd = RegDeleteTreeW(hUninstall, subName);
        if (rd == ERROR_SUCCESS)
        {
            WriteLog(L"ARP tree deleted OK");
            anyDeleted = true;
            // Do NOT increment idx — deleting shifts all subsequent indices.
        }
        else
        {
            WriteLog(L"ERROR: RegDeleteTreeW failed");
            ++idx;
        }

        // Commit phase only (SYSTEM context has write access to HKLM\SOFTWARE\Classes).
        // After deleting the orphan bundle's ARP entry, also remove its Dependents
        // subkey from every package provider under HKLM\SOFTWARE\Classes\Installer\Dependencies.
        // Without this, the orphan bundle GUID lingers as a phantom dependent that blocks
        // subsequent Burn uninstalls: Burn sees the phantom and refuses to uninstall the MSI.
        if (deleteFolder)
        {
            HKEY hDeps = nullptr;
            if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
                              L"SOFTWARE\\Classes\\Installer\\Dependencies",
                              0, KEY_READ | KEY_WRITE, &hDeps) == ERROR_SUCCESS)
            {
                wchar_t provName[256] = {};
                DWORD   cchProv       = 256;
                for (DWORD pidx = 0; ; )
                {
                    cchProv = 256;
                    LONG rp = RegEnumKeyExW(hDeps, pidx, provName, &cchProv,
                                            nullptr, nullptr, nullptr, nullptr);
                    if (rp == ERROR_NO_MORE_ITEMS) break;
                    if (rp != ERROR_SUCCESS) { ++pidx; continue; }

                    // Try to delete Dependents\{orphanBundleGuid} under this provider.
                    wchar_t deptsPath[320] = {};
                    lstrcpynW(deptsPath, provName, 256);
                    lstrcatW(deptsPath, L"\\Dependents");
                    HKEY hDepts = nullptr;
                    if (RegOpenKeyExW(hDeps, deptsPath, 0,
                                      KEY_READ | KEY_WRITE, &hDepts) == ERROR_SUCCESS)
                    {
                        if (RegDeleteKeyW(hDepts, subName) == ERROR_SUCCESS)
                        {
                            WriteLog(L"removed orphan dependent from provider:");
                            WriteLog(provName);
                        }
                        RegCloseKey(hDepts);
                    }
                    ++pidx;
                }
                RegCloseKey(hDeps);
            }
        }

        // UISequence call (deleteFolder=false): save the cache path to the side-channel
        // key so the commit-phase call can delete the Package Cache folder even though
        // this call already deleted the ARP registry key.
        if (!deleteFolder && cachePath[0])
        {
            HKEY hSave = nullptr;
            if (RegCreateKeyExW(HKEY_LOCAL_MACHINE,
                                L"SOFTWARE\\DIME\\BurnCacheCleanup",
                                0, nullptr, REG_OPTION_NON_VOLATILE, KEY_SET_VALUE,
                                nullptr, &hSave, nullptr) == ERROR_SUCCESS)
            {
                RegSetValueExW(hSave, L"CachePath", 0, REG_SZ,
                               reinterpret_cast<const BYTE*>(cachePath),
                               (lstrlenW(cachePath) + 1) * sizeof(wchar_t));
                RegCloseKey(hSave);
            }
        }

        // Commit phase (deleteFolder=true): delete the folder now.
        if (deleteFolder && cachePath[0])
        {
            WriteLog(L"deleting Package Cache folder:");
            WriteLog(cachePath);
            DeleteDirectoryRecursive(cachePath);
            WriteLog(L"Package Cache folder deleted");
        }
    }

    // --- Reverse scan: remove stale orphan Dependents from this MSI's provider key ---
    // Problem: when a bundle is reinstalled/upgraded, the old bundle's GUID remains
    // registered as a Dependent under the DIME package provider.  Burn will refuse
    // to uninstall the MSI if it sees any external Dependent GUID besides its own,
    // resulting in error 2803.  We cannot rely on the ARP check because at commit
    // time the old bundle's ARP entry is still present (the old Burn session hasn't
    // ended yet).  Instead, we use the current bundle GUID saved by CleanupBurnARPEarly
    // (UISequence, before commit) in the side-channel key.  Any Dependent GUID that
    // is not the current bundle GUID is stale and is removed unconditionally.
    //
    // The provider key name is exactly the MSI ProductCode, passed in via
    // CustomActionData (commit CAs cannot read arbitrary session properties —
    // only CustomActionData is reliably available in that context).  We target that
    // single key directly — no prefix-guessing needed (prefix patterns change with
    // every version build and become stale).
    if (deleteFolder)
    {
        // Read the current bundle GUID from the side-channel key written by
        // CleanupBurnARPEarly (UISequence path, where BURN_BUNDLE_ID is accessible).
        wchar_t currentBundleId[64] = {};
        {
            DWORD cbId = sizeof(currentBundleId);
            RegGetValueW(HKEY_LOCAL_MACHINE,
                         L"SOFTWARE\\DIME\\BurnCacheCleanup", L"CurrentBundleId",
                         RRF_RT_REG_SZ, nullptr, currentBundleId, &cbId);
        }
        // Also check burnBundleId (readable in commit context on some MSI versions).
        // When neither is known (MSI-direct install, no live Burn session), there is
        // no current bundle to protect — remove all Dependents (they are all orphans).
        bool haveCurrentId = currentBundleId[0] || burnBundleId[0];

        // Read this MSI's ProductCode from CustomActionData — commit CAs cannot read
        // arbitrary session properties via MsiGetPropertyW; only CustomActionData
        // is reliably available.  The setter CA SetCleanupBurnRegistrationData
        // (an immediate CA in InstallExecuteSequence) passes [ProductCode] here.
        wchar_t productCode[64] = {};
        {
            DWORD cch = ARRAYSIZE(productCode);
            wchar_t data[512] = {};
            DWORD cchData = ARRAYSIZE(data);
            MsiGetPropertyW(hInstall, L"CustomActionData", data, &cchData);
            if (wchar_t* separator = wcschr(data, L'|')) *separator = L'\0';
            lstrcpynW(productCode, data, cch);
        }

        {
            wchar_t dbg[256] = {};
            wsprintfW(dbg, L"DepsKeyScan: productCode=%s currentBundleId=%s haveCurrentId=%d",
                      productCode[0] ? productCode : L"(empty)",
                      currentBundleId[0] ? currentBundleId : L"(empty)",
                      (int)haveCurrentId);
            WriteLog(dbg);
        }

        if (productCode[0])
        {
            // Build path: SOFTWARE\Classes\Installer\Dependencies\{ProductCode}\Dependents
            wchar_t deptsFullPath[320] = {};
            lstrcpynW(deptsFullPath,
                      L"SOFTWARE\\Classes\\Installer\\Dependencies\\",
                      ARRAYSIZE(deptsFullPath));
            lstrcatW(deptsFullPath, productCode);
            lstrcatW(deptsFullPath, L"\\Dependents");

            HKEY hDepts = nullptr;
            LONG openErr = RegOpenKeyExW(HKEY_LOCAL_MACHINE, deptsFullPath, 0,
                                         KEY_READ | KEY_WRITE, &hDepts);
            if (openErr != ERROR_SUCCESS)
            {
                wchar_t dbg[320] = {};
                wsprintfW(dbg, L"DepsKeyScan: RegOpenKeyEx failed err=%ld path=%s",
                          openErr, deptsFullPath);
                WriteLog(dbg);
            }
            else
            {
                for (DWORD didx = 0; ; )
                {
                    wchar_t depGuid[64] = {};
                    DWORD cchDep = 64;
                    if (RegEnumKeyExW(hDepts, didx, depGuid, &cchDep,
                                      nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
                        break;

                    // Keep the current bundle's own registration.
                    // When haveCurrentId is false (MSI-direct install, no live bundle),
                    // treat every entry as an orphan — there is nothing to protect.
                    bool isCurrent = haveCurrentId &&
                        ((currentBundleId[0] && _wcsicmp(depGuid, currentBundleId) == 0) ||
                         (burnBundleId[0]    && _wcsicmp(depGuid, burnBundleId)    == 0));
                    if (isCurrent) { ++didx; continue; }

                    // This GUID is not the current bundle — it's a stale orphan.
                    // Remove it regardless of ARP presence: at commit time the old
                    // bundle's ARP entry still exists (old Burn session not yet ended),
                    // so an ARP check would incorrectly skip still-live-looking orphans.
                    if (RegDeleteKeyW(hDepts, depGuid) == ERROR_SUCCESS)
                    {
                        wchar_t logMsg[320] = {};
                        wsprintfW(logMsg,
                            L"removed stale orphan dependent %s from provider %s",
                            depGuid, productCode);
                        WriteLog(logMsg);
                        // Do NOT increment didx — deletion shifts enumeration index.
                    }
                    else
                    {
                        ++didx;
                    }
                }
                RegCloseKey(hDepts);
            }
        }
    }

    // Always save the current bundle GUID for the commit CA's reverse scan.
    // This runs unconditionally (not just when a matching ARP entry was found)
    // so the commit CA knows which GUID is live even on fresh installs with no
    // orphan ARP entries to delete.  Written to HKLM only in UISequence context
    // (deleteFolder=false) where BURN_BUNDLE_ID is accessible via MsiGetPropertyW.
    if (!deleteFolder && burnBundleId[0])
    {
        HKEY hSave = nullptr;
        if (RegCreateKeyExW(HKEY_LOCAL_MACHINE,
                            L"SOFTWARE\\DIME\\BurnCacheCleanup",
                            0, nullptr, REG_OPTION_NON_VOLATILE, KEY_SET_VALUE,
                            nullptr, &hSave, nullptr) == ERROR_SUCCESS)
        {
            RegSetValueExW(hSave, L"CurrentBundleId", 0, REG_SZ,
                           reinterpret_cast<const BYTE*>(burnBundleId),
                           (lstrlenW(burnBundleId) + 1) * sizeof(wchar_t));
            RegCloseKey(hSave);
        }
    }

    RegCloseKey(hUninstall);

    if (!anyDeleted)
        WriteLog(L"no matching entries found (already clean)");
}
//
// Fires unconditionally at the very start of every MSI invocation — even if
// the user immediately cancels the maintenance dialog — because InstallUISequence
// always runs.  Deletes registry only (not Package Cache folder) because Burn
// may still have the folder open while the MSI is running.
// ============================================================================
extern "C" __declspec(dllexport)
UINT __stdcall CleanupBurnARPEarly(MSIHANDLE hInstall)
{
    logSession = hInstall;
    WriteLog(L"[CleanupBurnARPEarly] CA started");
    CleanupBurnARPImpl(hInstall, false /* registry only */);
    WriteLog(L"[CleanupBurnARPEarly] CA complete");
    return ERROR_SUCCESS;
}

// ============================================================================
// Package cache leftovers (#269)
//
// Burn caches each MSI and registers dependency keys. The bundle has no
// UpgradeCode, so a newer bundle never removes the items of an older one, and
// Burn does not run at all for a removal through the MSI entry.
// PackageCacheDecision.h decides which items are DIME leftovers. This code reads
// the items and deletes the selected ones. It does not follow links or junctions.
// ============================================================================
static const wchar_t kDependencies[] = L"SOFTWARE\\Classes\\Installer\\Dependencies";
static const wchar_t* const kDimeUpgradeCodes[] = {
    L"{6F8A4D2E-1B3C-5E7F-9A0B-2D4F6C8E0A1B}",   // DIME-64bit.msi
    L"{7A9B1C3D-2E4F-6A8B-0C1E-3F5A7B9C1D3F}",   // DIME-32bit.msi
};
static const int kMaxCacheItems = 1024;

static bool IsPlainDirectory(const wchar_t* path)
{
    const DWORD attributes = GetFileAttributesW(path);
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) &&
           !(attributes & FILE_ATTRIBUTE_REPARSE_POINT);
}

static bool IsPlainFile(const wchar_t* path)
{
    const DWORD attributes = GetFileAttributesW(path);
    return attributes != INVALID_FILE_ATTRIBUTES &&
           !(attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT));
}

static bool ReadMsiProperty(MSIHANDLE database, const wchar_t* name, wchar_t* value, DWORD cch)
{
    wchar_t query[128] = {};
    wsprintfW(query, L"SELECT `Value` FROM `Property` WHERE `Property`='%s'", name);
    MSIHANDLE view = 0, record = 0;
    bool ok = MsiDatabaseOpenViewW(database, query, &view) == ERROR_SUCCESS &&
              MsiViewExecute(view, 0) == ERROR_SUCCESS &&
              MsiViewFetch(view, &record) == ERROR_SUCCESS &&
              MsiRecordGetStringW(record, 1, value, &cch) == ERROR_SUCCESS;
    if (record) MsiCloseHandle(record);
    if (view) MsiCloseHandle(view);
    return ok;
}

// The MSI file itself proves the owner: a DIME UpgradeCode, the DIME manufacturer and its ProductCode.
static bool IsDimeMsi(const wchar_t* path, const wchar_t* productCode)
{
    MSIHANDLE database = 0;
    if (MsiOpenDatabaseW(path, MSIDBOPEN_READONLY, &database) != ERROR_SUCCESS) return false;
    wchar_t upgrade[64] = {}, maker[64] = {}, code[64] = {};
    bool ok = ReadMsiProperty(database, L"UpgradeCode", upgrade, 64) &&
              ReadMsiProperty(database, L"Manufacturer", maker, 64) &&
              ReadMsiProperty(database, L"ProductCode", code, 64) &&
              (DimeCache::Same(upgrade, kDimeUpgradeCodes[0]) || DimeCache::Same(upgrade, kDimeUpgradeCodes[1])) &&
              DimeCache::Same(maker, L"Jeremy Wu") && DimeCache::Same(code, productCode);
    MsiCloseHandle(database);
    return ok;
}

// The version resource of a bundle EXE holds the manufacturer and the name of the bundle.
static bool IsDimeBundleExe(const wchar_t* path)
{
    DWORD ignored = 0;
    const DWORD size = GetFileVersionInfoSizeW(path, &ignored);
    if (!size) return false;
    BYTE* data = new BYTE[size];
    bool ok = false;
    struct Language { WORD language, codepage; };
    Language* languages = nullptr;
    UINT length = 0;
    if (GetFileVersionInfoW(path, 0, size, data) &&
        VerQueryValueW(data, L"\\VarFileInfo\\Translation", reinterpret_cast<void**>(&languages), &length) &&
        length >= sizeof(Language))
    {
        wchar_t query[64] = {};
        wchar_t *company = nullptr, *product = nullptr;
        wsprintfW(query, L"\\StringFileInfo\\%04x%04x\\CompanyName", languages->language, languages->codepage);
        const bool hasCompany = VerQueryValueW(data, query, reinterpret_cast<void**>(&company), &length) && length;
        wsprintfW(query, L"\\StringFileInfo\\%04x%04x\\ProductName", languages->language, languages->codepage);
        const bool hasProduct = VerQueryValueW(data, query, reinterpret_cast<void**>(&product), &length) && length;
        ok = hasCompany && hasProduct && DimeCache::Same(company, L"Jeremy Wu") && wcsncmp(product, L"DIME", 4) == 0;
    }
    delete[] data;
    return ok;
}

static void ReadInstalledState(DimeCache::Item& item)
{
    if (MsiQueryProductStateW(item.id) == INSTALLSTATE_UNKNOWN) return;
    item.installed = true;
    DWORD cch = ARRAYSIZE(item.installedVersion);
    // Keep the item when the installed version cannot be read.
    if (MsiGetProductInfoW(item.id, INSTALLPROPERTY_VERSIONSTRING, item.installedVersion, &cch) != ERROR_SUCCESS)
        lstrcpynW(item.installedVersion, item.version, ARRAYSIZE(item.installedVersion));
}

static int ReadCacheFolders(const wchar_t* root, DimeCache::Item* items, int count)
{
    wchar_t pattern[MAX_PATH + 8] = {};
    wsprintfW(pattern, L"%s\\*", root);
    WIN32_FIND_DATAW fd = {};
    HANDLE find = FindFirstFileW(pattern, &fd);
    if (find == INVALID_HANDLE_VALUE) return count;
    do
    {
        DimeCache::Item& item = items[count];
        item = {};
        if (count >= kMaxCacheItems || !(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
            (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
            !DimeCache::ParseName(fd.cFileName, true, item))
            continue;
        wchar_t file[MAX_PATH * 2] = {};
        if (item.kind == DimeCache::PackageFolder)
        {
            const wchar_t* msiNames[] = { L"DIME-64bit.msi", L"DIME-32bit.msi" };
            for (const wchar_t* msi : msiNames)
            {
                wsprintfW(file, L"%s\\%s\\%s", root, item.name, msi);
                if (IsPlainFile(file) && IsDimeMsi(file, item.id)) item.fileIsDime = true;
            }
            if (item.fileIsDime) ReadInstalledState(item);
        }
        else
        {
            wsprintfW(file, L"%s\\%s\\DIME-Universal.exe", root, item.name);
            item.fileIsDime = IsPlainFile(file) && IsDimeBundleExe(file);
        }
        if (item.fileIsDime) ++count;
    }
    while (FindNextFileW(find, &fd));
    FindClose(find);
    return count;
}

static int ReadDependencyKeys(HKEY root, DimeCache::Item* items, int count)
{
    for (DWORD index = 0; count < kMaxCacheItems; ++index)
    {
        wchar_t name[256] = {};
        DWORD cch = ARRAYSIZE(name);
        const LONG result = RegEnumKeyExW(root, index, name, &cch, nullptr, nullptr, nullptr, nullptr);
        if (result == ERROR_NO_MORE_ITEMS) break;
        DimeCache::Item& item = items[count];
        item = {};
        if (result != ERROR_SUCCESS || !DimeCache::ParseName(name, false, item)) continue;
        DWORD bytes = sizeof(item.displayName);
        if (RegGetValueW(root, name, L"DisplayName", RRF_RT_REG_SZ, nullptr, item.displayName, &bytes) != ERROR_SUCCESS ||
            wcsncmp(item.displayName, L"DIME", 4) != 0)  // keys of other programs are not read further
            continue;
        bytes = sizeof(item.defaultValue);
        RegGetValueW(root, name, nullptr, RRF_RT_REG_SZ, nullptr, item.defaultValue, &bytes);
        if (item.kind == DimeCache::BundleKey)
        {
            bytes = sizeof(item.version);
            RegGetValueW(root, name, L"Version", RRF_RT_REG_SZ, nullptr, item.version, &bytes);
        }
        else
            ReadInstalledState(item);
        ++count;
    }
    return count;
}

static bool HasDependent(HKEY root, const wchar_t* package, const wchar_t* bundle)
{
    wchar_t path[256] = {};
    wsprintfW(path, L"%s\\Dependents\\%s", package, bundle);
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, path, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) return false;
    RegCloseKey(key);
    return true;
}

static void CleanupDimePackageCache(const DimeCache::Session& session)
{
    wchar_t cache[MAX_PATH] = {};
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_COMMON_APPDATA, nullptr, SHGFP_TYPE_CURRENT, cache))) return;
    lstrcatW(cache, L"\\Package Cache");

    HKEY root = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kDependencies, 0, KEY_READ | KEY_WRITE, &root) != ERROR_SUCCESS)
        root = nullptr;

    DimeCache::Item* items = new DimeCache::Item[kMaxCacheItems + 1];
    int count = IsPlainDirectory(cache) ? ReadCacheFolders(cache, items, 0) : 0;
    const int folders = count;
    if (root) count = ReadDependencyKeys(root, items, count);

    for (int b = folders; b < count; ++b)
    {
        if (items[b].kind != DimeCache::BundleKey) continue;
        for (int p = folders; p < count; ++p)
            if (items[p].kind == DimeCache::PackageKey &&
                DimeCache::IsDimeProduct(items[p].id, items, count, session) &&
                HasDependent(root, items[p].name, items[b].id))
                items[b].usedByDimePackage = true;
    }

    DimeCache::Decide(items, count, session);

    for (int i = 0; i < count; ++i)
    {
        const DimeCache::Item& item = items[i];
        if (!item.remove) continue;
        if (i < folders)
        {
            wchar_t folder[MAX_PATH * 2] = {};
            wsprintfW(folder, L"%s\\%s", cache, item.name);
            if (!IsPlainDirectory(folder)) continue;
            // Delete only the files of Burn. RemoveDirectory keeps a folder that holds other files.
            const wchar_t* files[] = { L"DIME-64bit.msi", L"DIME-32bit.msi", L"DIME-Universal.exe" };
            for (const wchar_t* name : files)
            {
                wchar_t file[MAX_PATH * 2 + 32] = {};
                wsprintfW(file, L"%s\\%s", folder, name);
                if (!IsPlainFile(file)) continue;
                SetFileAttributesW(file, FILE_ATTRIBUTE_NORMAL);
                DeleteFileW(file);
            }
            WriteLog(RemoveDirectoryW(folder) ? L"[PackageCache] removed folder:" : L"[PackageCache] folder stays:");
            WriteLog(folder);
        }
        else
        {
            WriteLog(RegDeleteTreeW(root, item.name) == ERROR_SUCCESS
                          ? L"[PackageCache] removed key:" : L"[PackageCache] key stays:");
            WriteLog(item.name);
            if (item.kind != DimeCache::BundleKey) continue;
            // Remove the link from each DIME package that stays. Burn keeps a package that has dependents.
            for (int p = folders; p < count; ++p)
            {
                if (items[p].kind != DimeCache::PackageKey || items[p].remove ||
                    !DimeCache::IsDimeProduct(items[p].id, items, count, session)) continue;
                wchar_t path[256] = {};
                wsprintfW(path, L"%s\\Dependents\\%s", items[p].name, item.id);
                RegDeleteKeyW(root, path);
            }
        }
    }

    delete[] items;
    if (root) RegCloseKey(root);
}

// ============================================================================
// CleanupBurnRegistration  Execute="commit"  Impersonate="no" (SYSTEM)
//
// Fires after a successful install commit.  Deletes both the registry tree
// and the Package Cache folder for every matched DIME Burn entry.
// Burn re-registers its ARP at Apply-end (after commit), so Burn's current-run
// entry will be re-created with SystemComponent=1 (hidden from Programs &
// Features) — that is expected and harmless.  Orphans from any prior builds
// are permanently gone.
// ============================================================================
extern "C" __declspec(dllexport)
UINT __stdcall CleanupBurnRegistration(MSIHANDLE hInstall)
{
    logSession = hInstall;
    WriteLog(L"[CleanupBurnRegistration] CA started");

    // CustomActionData: "{ProductCode}|{ProductVersion}|{BURN_BUNDLE_ID}|{REMOVE}|{WIX_UPGRADE_DETECTED}"
    // Run this first: the ARP cleanup below removes dependents that prove the owner of a bundle.
    {
        wchar_t data[512] = {};
        DWORD cch = ARRAYSIZE(data);
        wchar_t* fields[5] = {};
        if (MsiGetPropertyW(hInstall, L"CustomActionData", data, &cch) == ERROR_SUCCESS)
        {
            wchar_t* next = data;
            for (int i = 0; i < 5 && next; ++i)
            {
                fields[i] = next;
                next = wcschr(next, L'|');
                if (next) *next++ = L'\0';
            }
        }
        if (fields[4] && fields[0][0] && fields[1][0])
        {
            const DimeCache::Session session = { fields[0], fields[1], fields[4], fields[2],
                                                 DimeCache::Same(fields[3], L"ALL") };
            CleanupDimePackageCache(session);
        }
    }

    CleanupBurnARPImpl(hInstall, true /* registry + folder */);

    // CleanupBurnARPEarly (UISequence) may have already deleted the ARP key,
    // leaving no entry for CleanupBurnARPImpl(true) to match and no folder to
    // delete.  Read the Package Cache path saved to the side-channel key and
    // delete the folder from here.
    {
        static const wchar_t kBurnCache[] = L"SOFTWARE\\DIME\\BurnCacheCleanup";
        wchar_t savedCache[MAX_PATH] = {};
        DWORD cb = sizeof(savedCache);
        if (RegGetValueW(HKEY_LOCAL_MACHINE, kBurnCache, L"CachePath",
                         RRF_RT_REG_SZ, nullptr, savedCache, &cb) == ERROR_SUCCESS
            && savedCache[0])
        {
            WriteLog(L"[CleanupBurnRegistration] deleting Package Cache via side-channel:");
            WriteLog(savedCache);
            DeleteDirectoryRecursive(savedCache);
            WriteLog(L"[CleanupBurnRegistration] Package Cache deleted");
        }
        RegDeleteKeyW(HKEY_LOCAL_MACHINE, kBurnCache);
    }

    // Delete the now-empty SOFTWARE\DIME parent key — but only when this is an
    // uninstall.  On uninstall, the MSI engine removes InstalledVersion in the
    // execute phase (before commit CAs run), so the value is absent by now.
    // On install, InstalledVersion is still present here.
    // We distinguish the two by peeking at InstalledVersion rather than reading
    // REMOVE: commit CAs cannot read arbitrary session properties via
    // MsiGetPropertyW — only CustomActionData is reliably available.
    {
        wchar_t ver[64] = {};
        DWORD cb = sizeof(ver);
        bool isUninstall = (RegGetValueW(HKEY_LOCAL_MACHINE,
                                         L"SOFTWARE\\DIME", L"InstalledVersion",
                                         RRF_RT_REG_SZ, nullptr, ver, &cb) != ERROR_SUCCESS
                            || !ver[0]);
        if (isUninstall)
            RegDeleteKeyW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\DIME");
    }

    WriteLog(L"[CleanupBurnRegistration] CA complete");
    return ERROR_SUCCESS;
}

// ============================================================================
// ConfirmDowngrade  Execute="immediate"  Impersonate="yes" (user)
//
// Fires whenever WIX_UPGRADE_DETECTED is set, which WiX v6 MajorUpgrade sets
// for ALL version replacements -- both upgrades and downgrades (AllowDowngrades="yes"
// means no separate WIX_DOWNGRADE_DETECTED row is generated).
//
// Compares ProductVersion (this installer) against the installed version to
// determine direction, then shows an appropriate bilingual Yes/No messagebox.
//
// UILevel <= 2 (quiet/silent): allow upgrades silently; block downgrades.
// UILevel >= 3 (any interactive UI): always ask.
//
// Returns ERROR_SUCCESS           => MSI engine proceeds.
// Returns ERROR_INSTALL_USEREXIT  => MSI cancels cleanly (exit code 1602).
// ============================================================================

// Parse "major.minor.build.rev" into a comparable ULONGLONG (16 bits per field).
static ULONGLONG ParseVersionStr(const wchar_t* s)
{
    ULONGLONG p[4] = {};
    int f = 0;
    for (; *s && f < 4; ++s)
    {
        if      (*s == L'.')                   ++f;
        else if (*s >= L'0' && *s <= L'9') p[f] = p[f] * 10 + (*s - L'0');
    }
    return (p[0] << 48) | (p[1] << 32) | (p[2] << 16) | p[3];
}

extern "C" __declspec(dllexport)
UINT __stdcall ConfirmDowngrade(MSIHANDLE hInstall)
{
    logSession = hInstall;
    wchar_t uiLevelStr[8] = {};
    DWORD cch = 8;
    MsiGetPropertyW(hInstall, L"UILevel", uiLevelStr, &cch);
    DWORD uiLevel = (uiLevelStr[0] >= L'2' && uiLevelStr[0] <= L'9')
                    ? (DWORD)(uiLevelStr[0] - L'0') : 5;

    wchar_t logBuf[256] = {};
    wsprintfW(logBuf, L"[ConfirmDowngrade] CA started UILevel=%u", uiLevel);
    WriteLog(logBuf);

    // WIX_UPGRADE_DETECTED holds the ProductCode of the installed product
    // being replaced (set for both upgrades and downgrades by WiX v6).
    wchar_t upgradePC[64] = {};
    cch = 64;
    MsiGetPropertyW(hInstall, L"WIX_UPGRADE_DETECTED", upgradePC, &cch);
    wsprintfW(logBuf, L"[ConfirmDowngrade] WIX_UPGRADE_DETECTED=%s", upgradePC[0] ? upgradePC : L"(empty)");
    WriteLog(logBuf);

    // No existing product detected — fresh install, proceed silently.
    if (!upgradePC[0])
    {
        WriteLog(L"[ConfirmDowngrade] fresh install — returning SUCCESS");
        return ERROR_SUCCESS;
    }

    // This installer's version (the one being installed now).
    wchar_t installingVer[64] = L"?";
    cch = 64;
    MsiGetPropertyW(hInstall, L"ProductVersion", installingVer, &cch);

    // Look up the installed version via the ProductCode.
    wchar_t installedVer[64] = L"?";
    DWORD cbV = 64;
    MsiGetProductInfoW(upgradePC, INSTALLPROPERTY_VERSIONSTRING, installedVer, &cbV);

    bool isDowngrade = ParseVersionStr(installingVer) < ParseVersionStr(installedVer);

    wsprintfW(logBuf, L"[ConfirmDowngrade] installed=%s installing=%s isDowngrade=%d",
              installedVer, installingVer, (int)isDowngrade);
    WriteLog(logBuf);

    // Upgrades need no confirmation — allow silently.
    if (!isDowngrade)
    {
        WriteLog(L"[ConfirmDowngrade] upgrade — returning SUCCESS");
        return ERROR_SUCCESS;
    }

    // Downgrade: force file overwrite regardless of version.
    // REINSTALLMODE=amus is a public (all-caps) property that transfers from the
    // client UISequence to the elevated server execute sequence.  CostFinalize
    // uses it to overwrite higher-versioned on-disk files with the older ones
    // being installed, which is the root cause of the "DLLs missing" bug.
    MsiSetPropertyW(hInstall, L"REINSTALLMODE", L"amus");
    WriteLog(L"[ConfirmDowngrade] set REINSTALLMODE=amus for downgrade");

    // Silent downgrade: block, unless DIME_DOWNGRADE_APPROVED is set.
    // DIME_DOWNGRADE_APPROVED=1 on the command line lets automated tests exercise
    // the approved-downgrade path without showing a dialog.
    if (uiLevel <= 2)
    {
        wchar_t approved[8] = {};
        DWORD cchA = 8;
        MsiGetPropertyW(hInstall, L"DIME_DOWNGRADE_APPROVED", approved, &cchA);
        if (approved[0])
        {
            WriteLog(L"[ConfirmDowngrade] silent downgrade — DIME_DOWNGRADE_APPROVED set, proceeding");
            return ERROR_SUCCESS;
        }
        WriteLog(L"[ConfirmDowngrade] silent downgrade — blocking");
        return ERROR_INSTALL_USEREXIT;
    }

    // Interactive downgrade: ask user.
    wchar_t msg[512] = {};
    wsprintfW(msg,
        L"目前已安裝 DIME %s\n"
        L"此安裝程式版本為 DIME %s（較舊）\n\n"
        L"降版將移除目前版本並安裝舊版。\n"
        L"確定要繼續降版？",
        installedVer, installingVer);

    WriteLog(L"[ConfirmDowngrade] showing messagebox");
    int result = MessageBoxW(
        nullptr, msg, L"DIME 輸入法 — 確認降版",
        MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2 | MB_TOPMOST | MB_SETFOREGROUND);

    WriteLog(result == IDYES ? L"[ConfirmDowngrade] user YES"
                              : L"[ConfirmDowngrade] user NO — cancelling");
    return (result == IDYES) ? ERROR_SUCCESS : ERROR_INSTALL_USEREXIT;
}

// Delete a file of the old version. If a process uses it, Windows deletes it at the next restart.
// Return false if the file is still there. MoveFileExW does not change the exit code: see CleanupDimeDllBakUninstall.
static bool RemoveOldFile(const wchar_t* path)
{
    if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) return true;
    MarkFileForDeletion(path);
    if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) return true;
    MoveFileExW(path, nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
    return false;
}

// ============================================================================
// RemoveOldUninstaller
//
// The old 1.2 uninstaller can stop before it deletes its registry key. It uses
// the same folder as this version, so a later start deletes the files of this
// version. This function removes uninst.exe, the registry key in both views,
// the shortcut, and the old DLL files in the system folders.
//
// It runs in the commit phase. If the installation fails, the old version
// still has its entry in the list of programs. It also repairs a PC on which
// an earlier installer left the entry. A key with a different command stays.
// ============================================================================
static void RemoveOldUninstaller(MSIHANDLE hInstall)
{
    const wchar_t* variables[] = { L"ProgramFiles", L"ProgramFiles(x86)" };
    bool removed = false;
    for (int i = 0; i < 2; ++i)
    {
        wchar_t file[MAX_PATH + 32] = {};
        const DWORD length = GetEnvironmentVariableW(variables[i], file, MAX_PATH);
        if (!length || length >= MAX_PATH) continue;
        lstrcatW(file, L"\\DIME\\uninst.exe");

        // This version has no uninst.exe. An old uninstaller that ended late deletes its key but not its file.
        if (!RemoveOldFile(file))
            WriteMsiLog(hInstall, L"DIME: the file uninst.exe of the old version is in use. Windows deletes it at the next restart.");

        const DWORD views[][2] = { { RRF_SUBKEY_WOW6464KEY, KEY_WOW64_64KEY }, { RRF_SUBKEY_WOW6432KEY, KEY_WOW64_32KEY } };
        for (int v = 0; v < 2; ++v)
        {
            wchar_t command[MAX_PATH + 32] = {};
            DWORD size = sizeof(command);
            if (RegGetValueW(HKEY_LOCAL_MACHINE, kNsisKey, L"UninstallString", RRF_RT_REG_SZ | views[v][0],
                             nullptr, command, &size) != ERROR_SUCCESS || lstrcmpiW(command, file)) continue;
            if (RegDeleteKeyExW(HKEY_LOCAL_MACHINE, kNsisKey, views[v][1], 0) == ERROR_SUCCESS)
                removed = true;
            else
                WriteMsiLog(hInstall, L"DIME: the entry of the old version stays in the list of programs, because its registry key cannot be deleted.");
        }
    }
    if (!removed) return;
    WriteMsiLog(hInstall, L"DIME: the entry of the old version is removed from the list of programs.");

    wchar_t path[MAX_PATH + 32] = {};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_COMMON_PROGRAMS, nullptr, SHGFP_TYPE_CURRENT, path)))
    {
        lstrcatW(path, L"\\DIME\\Uninstall.lnk");
        DeleteFileW(path);
    }
    // This version has no DLL in these folders.
    if (GetSystemDirectoryW(path, MAX_PATH))
    {
        lstrcatW(path, L"\\DIME.dll");
        RemoveOldFile(path);
    }
    if (GetSystemWow64DirectoryW(path, MAX_PATH))
    {
        lstrcatW(path, L"\\DIME.dll");
        RemoveOldFile(path);
    }
}

static void CleanupBaks(MSIHANDLE hInstall, bool removal)
{
    RemoveOldUninstaller(hInstall);
    RemoveOldMoves(removal);  // Before DeleteInstallerState.

    // Process recorded bak paths.  Each entry is "src|bak"; delete only the bak.
    BakEntry entries[16] = {};
    int n = ReadAllInstallerState(entries, 16);
    for (int i = 0; i < n; ++i)
    {
        if (!entries[i].path[0]) continue;
        wchar_t srcPath[MAX_PATH] = {};
        wchar_t bakPath[MAX_PATH] = {};
        SplitStatePair(entries[i].path, srcPath, bakPath, MAX_PATH);
        if (bakPath[0]) MarkFileForDeletion(bakPath);
    }
    DeleteInstallerState();

    // Glob-scan legacy NSIS locations (System32, SysWOW64)
    wchar_t sys32[MAX_PATH] = {};
    wchar_t syswow[MAX_PATH] = {};
    GetSystemDirectoryW(sys32, MAX_PATH);
    GetSystemWow64DirectoryW(syswow, MAX_PATH);
    CleanupBaksInDir(sys32);
    CleanupBaksInDir(syswow);
    // A removal gives its delete orders in CleanupDimeDllBakUninstall.
    if (!removal)
    {
        DeleteFilesAtRestart(sys32, L"DIME.dll.*", L".dll.");
        DeleteFilesAtRestart(syswow, L"DIME.dll.*", L".dll.");
    }

    // Glob-scan WiX ProgramFiles locations
    // %ProgramFiles% resolves correctly on both x64 process (C:\Program Files)
    // and x86 process on x86 OS (C:\Program Files).
    // DIME-32bit.msi has a Launch Condition blocking 64-bit OS, so x86 DLL
    // CleanupDimeDllBak never runs on a 64-bit OS where %ProgramFiles% would
    // be the (x86) folder.
    wchar_t pf[MAX_PATH] = {};
    GetEnvironmentVariableW(L"ProgramFiles", pf, MAX_PATH);
    if (pf[0])
    {
        const wchar_t* subDirs[] = { L"amd64", L"arm64", L"x86" };
        for (int i = 0; i < 3; ++i)
        {
            wchar_t dir[MAX_PATH + 32] = {};
            lstrcpynW(dir, pf, MAX_PATH);
            lstrcatW(dir, L"\\DIME\\");
            lstrcatW(dir, subDirs[i]);
            CleanupBaksInDir(dir);
            if (!removal) DeleteFilesAtRestart(dir, L"DIME.dll.*", L".dll.");
            // Remove the subdir if now empty (MSI can't do it because the bak
            // file was still present when RemoveFiles ran).
            RemoveDirectoryW(dir);
        }
        // Remove orphan .cin baks from prior interrupted install cycles,
        // then remove the DIME parent dir if now empty.
        wchar_t dimeDir[MAX_PATH + 8] = {};
        lstrcpynW(dimeDir, pf, MAX_PATH);
        lstrcatW(dimeDir, L"\\DIME");
        CleanupCinBaksInDir(dimeDir);
        wchar_t tablesDir[MAX_PATH + 16] = {};
        lstrcpynW(tablesDir, dimeDir, MAX_PATH);
        lstrcatW(tablesDir, L"\\Tables");
        CleanupCinBaksInDir(tablesDir);

        // Scrub PendingFileRenameOperations for every live file in the DIME dir.
        // When a .cin is locked without FILE_SHARE_DELETE during an upgrade,
        // MoveLockedDimeDll cannot rename it, so RemoveExistingProducts falls back to
        // MoveFileExW(MOVEFILE_DELAY_UNTIL_REBOOT) — MSI then exits 3010, which is
        // unavoidable (the exit code is decided before commit CAs run).  Scrubbing
        // here ensures the newly-installed .cin files are NOT deleted on the next
        // reboot, preventing a silent post-reboot corruption of the installation.
        // An earlier removal can also leave such an entry: an application can hold lime.db.
        // In a removal the entries stay, because Windows must delete these files.
        if (!removal)
        {
            ScrubFilesInDir(dimeDir, L"*");
            ScrubFilesInDir(tablesDir, L"*");
        }

        RemoveDirectoryW(tablesDir);
        RemoveDirectoryW(dimeDir);
    }
}

extern "C" __declspec(dllexport)
UINT __stdcall CleanupDimeDllBak(MSIHANDLE hInstall)
{
    logSession = hInstall;
    CleanupBaks(hInstall, false);
    return ERROR_SUCCESS;
}

// ============================================================================
// CleanupDimeDllBakUninstall  Execute="commit"  Impersonate="no" (SYSTEM)
//
// Runs CleanupBaks. An application can still use a bak, and then Windows
// cannot delete it. After a removal, no later install deletes it. So Windows
// deletes the remaining baks and the empty folders at the next restart.
//
// CleanupBaks and the rollback action also order the DLL baks. Only the removal
// orders the folders and the CIN baks. Each bak has a unique name, so a later
// install does not use it, and the order cannot delete a live or a new file
// (#238). Windows does not delete a folder that has files.
// MoveFileExW does not change the exit code of the removal: MSI calculates
// the restart state before the commit actions. WiX Burn reads
// PendingFileRenameOperations only when it starts.
// ============================================================================
static bool DeleteFilesAtRestart(const wchar_t* dir, const wchar_t* pattern, const wchar_t* part)
{
    wchar_t path[MAX_PATH + 280] = {};
    lstrcpynW(path, dir, MAX_PATH);
    lstrcatW(path, L"\\");
    const int start = lstrlenW(path);
    lstrcatW(path, pattern);
    WIN32_FIND_DATAW fd = {};
    HANDLE hFind = FindFirstFileW(path, &fd);
    if (hFind == INVALID_HANDLE_VALUE) return false;
    bool found = false;
    do
    {
        // The pattern also finds the live file, which has no suffix.
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !wcsstr(fd.cFileName, part)) continue;
        lstrcpynW(path + start, fd.cFileName, MAX_PATH);
        if (!MoveFileExW(path, nullptr, MOVEFILE_DELAY_UNTIL_REBOOT)) continue;
        found = true;
        WriteLog(L"[DeleteFilesAtRestart] Windows deletes this file at the next restart:");
        WriteLog(path);
    }
    while (FindNextFileW(hFind, &fd));
    FindClose(hFind);
    return found;
}

extern "C" __declspec(dllexport)
UINT __stdcall CleanupDimeDllBakUninstall(MSIHANDLE hInstall)
{
    logSession = hInstall;
    CleanupBaks(hInstall, true);

    wchar_t root[MAX_PATH + 8] = {};
    if (!GetEnvironmentVariableW(L"ProgramFiles", root, MAX_PATH)) return ERROR_SUCCESS;
    lstrcatW(root, L"\\DIME");
    bool found = false;
    const wchar_t* subDirs[] = { L"amd64", L"arm64", L"x86" };
    for (int i = 0; i < 3; ++i)
    {
        wchar_t dir[MAX_PATH + 32] = {};
        lstrcpynW(dir, root, MAX_PATH);
        lstrcatW(dir, L"\\");
        lstrcatW(dir, subDirs[i]);
        if (!DeleteFilesAtRestart(dir, L"DIME.dll.*", L".dll.")) continue;
        MoveFileExW(dir, nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
        found = true;
    }
    wchar_t tables[MAX_PATH + 16] = {};
    lstrcpynW(tables, root, MAX_PATH);
    lstrcatW(tables, L"\\Tables");
    if (DeleteFilesAtRestart(tables, L"*.cin.*", L".cin."))
    {
        MoveFileExW(tables, nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
        found = true;
    }
    if (DeleteFilesAtRestart(root, L"*.cin.*", L".cin.")) found = true;
    // Windows does this in the order of the calls. The parent folder is the last one.
    if (found) MoveFileExW(root, nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
    return ERROR_SUCCESS;
}

#endif // !BUILDING_DOWNGRADE_CHECK

// ============================================================================
// DowngradeCheck EXE entry point
// Compiled by DowngradeCheck.vcxproj with BUILDING_DOWNGRADE_CHECK defined.
//
// Finds the highest installed DIME version by enumerating both MSI UpgradeCodes
// via MsiEnumRelatedProductsW. Compares against the version being installed
// (argv[1] from Burn InstallCommand="[WixBundleVersion]").
// Shows a bilingual Yes/No dialog on downgrade. Returns 0 (proceed) or 1 (cancel).
// ============================================================================
#ifdef BUILDING_DOWNGRADE_CHECK
#pragma comment(lib, "user32.lib")

// Parse "major.minor.build.rev" into a comparable ULONGLONG (16 bits per field).
static ULONGLONG ParseVersion(const wchar_t* s)
{
    ULONGLONG p[4] = {};
    int f = 0;
    for (; *s && f < 4; ++s)
    {
        if      (*s == L'.')                   ++f;
        else if (*s >= L'0' && *s <= L'9') p[f] = p[f] * 10 + (*s - L'0');
    }
    return (p[0] << 48) | (p[1] << 32) | (p[2] << 16) | p[3];
}

// Enumerate both DIME MSI UpgradeCodes; return the highest installed version.
// Built as Win32 (x86), but KEY_WOW64_64KEY is passed to MsiEnumRelatedProductsW
// implicitly via the MSI API -- it always reads from the correct registry view.
static bool GetInstalledDimeVersion(wchar_t* out, DWORD cchOut)
{
    // x64 MSI UpgradeCode (DIME-64bit.msi) and x86 MSI UpgradeCode (DIME-32bit.msi)
    static const wchar_t* kUpgradeCodes[] = {
        L"{6F8A4D2E-1B3C-5E7F-9A0B-2D4F6C8E0A1B}",
        L"{7A9B1C3D-2E4F-6A8B-0C1E-3F5A7B9C1D3F}",
    };
    ULONGLONG best = 0;
    out[0] = L'\0';
    for (int u = 0; u < 2; ++u)
    {
        for (DWORD idx = 0; ; ++idx)
        {
            wchar_t pc[64] = {};
            UINT r = MsiEnumRelatedProductsW(kUpgradeCodes[u], 0, idx, pc);
            if (r == ERROR_NO_MORE_ITEMS) break;
            if (r != ERROR_SUCCESS)       continue;
            wchar_t ver[64] = {};
            DWORD cch = 64;
            if (MsiGetProductInfoW(pc, INSTALLPROPERTY_VERSIONSTRING, ver, &cch)
                    == ERROR_SUCCESS && ver[0])
            {
                ULONGLONG v = ParseVersion(ver);
                if (v > best) { best = v; lstrcpynW(out, ver, (int)cchOut); }
            }
        }
    }
    return best > 0;
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR lpCmdLine, int)
{
    // Strip any leading whitespace/quotes from Burn's substitution.
    const wchar_t* installingVerStr = lpCmdLine;
    while (*installingVerStr == L' ' || *installingVerStr == L'"') ++installingVerStr;
    if (!installingVerStr[0]) return 0;  // no version arg -> proceed

    wchar_t installedVerStr[64] = {};
    if (!GetInstalledDimeVersion(installedVerStr, 64)) return 0;  // nothing installed -> proceed

    if (ParseVersion(installedVerStr) <= ParseVersion(installingVerStr)) return 0;  // upgrade/same -> proceed

    // Downgrade detected -- ask user.
    wchar_t msg[1024];
    wsprintfW(msg,
        L"\u76ee\u524d\u5df2\u5b89\u88dd DIME %s\n"
        L"\u5b89\u88dd\u7a0b\u5f0f\u7248\u672c\u70ba DIME %s\uff08\u8f03\u820a\uff09\n\n"
        L"\u964d\u7248\u5b89\u88dd\u5c07\u5148\u79fb\u9664\u5df2\u5b89\u88dd\u7684\u65b0\u7248\uff0c\n"
        L"\u518d\u5b89\u88dd\u820a\u7248\u3002\u662f\u5426\u78ba\u5b9a\u8981\u964d\u7248\uff1f\n\n"
        L"\x2015\x2015\x2015\x2015\x2015\x2015\x2015\x2015\x2015\x2015\x2015\x2015\x2015\x2015\n"
        L"Installed version : DIME %s\n"
        L"This installer    : DIME %s (older)\n\n"
        L"Downgrade will remove the newer version,\n"
        L"then install this older version.\n"
        L"Proceed with downgrade?",
        installedVerStr, installingVerStr,
        installedVerStr, installingVerStr);

    int r = MessageBoxW(
        nullptr, msg,
        L"DIME \u8f38\u5165\u6cd5 \x2014 \u78ba\u8a8d\u964d\u7248 / Downgrade Confirmation",
        MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2 | MB_TOPMOST | MB_SETFOREGROUND);

    return (r == IDYES) ? 0 : 1;  // 1 mapped to State="cancel" in Bundle.wxs
}

#endif // BUILDING_DOWNGRADE_CHECK