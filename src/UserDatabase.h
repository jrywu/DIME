// UserDatabase.h
//
// The place of the personal database and the move from the earlier place.
//
//   New place:     %APPDATA%\DIME\Database\lime.db
//   Safety backups %APPDATA%\DIME\Database\Safety
//   Earlier place: %LOCALAPPDATA%\DIME\lime.db
//
// Microsoft Store applications run in an AppContainer. They cannot read
// %LOCALAPPDATA%\DIME. The folder Database gives them the right to read and no
// other right. The folder Safety gives them no right.
//
// DIME.dll and DIMESettings.exe use this file.

#pragma once
#include <windows.h>
#include <sddl.h>
#include <shlobj.h>
#include <string>
#include <vector>
#include "LimeDbRename.h"

namespace UserDb
{
// The Active Setup key of DIME. The installer writes it.
const wchar_t kActiveSetupKey[] =
    L"SOFTWARE\\Microsoft\\Active Setup\\Installed Components\\{27D9D0E4-F1E7-48DB-87C4-3592BFF2F08C}";

// The process runs in an AppContainer. It does not change during the process.
inline bool Sandboxed()
{
    static const bool sandboxed = [] {
        HANDLE token = nullptr;
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
        DWORD flag = 0, bytes = 0;
        const bool result = GetTokenInformation(token, TokenIsAppContainer, &flag, sizeof(flag), &bytes) && flag != 0;
        CloseHandle(token);
        return result;
    }();
    return sandboxed;
}

inline std::wstring Variable(const wchar_t* name)
{
    wchar_t path[MAX_PATH];
    const DWORD length = GetEnvironmentVariableW(name, path, MAX_PATH);
    return length && length < MAX_PATH ? std::wstring(path) : std::wstring();
}

// %APPDATA%\DIME. In an AppContainer the shell gives the folder of the user,
// as it does for the settings files.
inline std::wstring RoamingFolder()
{
    std::wstring root;
    if (Sandboxed())
    {
        wchar_t path[MAX_PATH] = {};
        if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, path))) root = path;
    }
    else root = Variable(L"APPDATA");
    return root.empty() ? root : root + L"\\DIME";
}

inline std::wstring LocalFolder()
{
    const std::wstring root = Variable(L"LOCALAPPDATA");
    return root.empty() ? root : root + L"\\DIME";
}

inline std::wstring Folder()
{
    const std::wstring roaming = RoamingFolder();
    return roaming.empty() ? roaming : roaming + L"\\Database";
}

inline std::wstring SafetyFolder()
{
    const std::wstring folder = Folder();
    return folder.empty() ? folder : folder + L"\\Safety";
}

inline bool Exists(const std::wstring& path)
{
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

// The SID of the user of the process, as text.
inline std::wstring UserSid()
{
    std::wstring result;
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return result;
    DWORD size = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &size);
    std::vector<BYTE> buffer(size);
    LPWSTR text = nullptr;
    if (size && GetTokenInformation(token, TokenUser, buffer.data(), size, &size) &&
        ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(buffer.data())->User.Sid, &text))
    {
        result = text;
        LocalFree(text);
    }
    CloseHandle(token);
    return result;
}

// Make the folder and give it its own access list. The list does not inherit
// from the parent, because %APPDATA%\DIME gives Everyone the right to read.
// The user, SYSTEM and administrators have full control. With packages, the
// applications of the Store (ALL APPLICATION PACKAGES) can read.
inline bool ProtectFolder(const std::wstring& folder, bool packages)
{
    const std::wstring user = UserSid();
    if (user.empty()) return false;
    std::wstring sddl = L"D:P(A;OICI;FA;;;" + user + L")(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)";
    if (packages) sddl += L"(A;OICI;FR;;;AC)";
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl.c_str(), SDDL_REVISION_1, &descriptor, nullptr))
        return false;
    SECURITY_ATTRIBUTES attributes = { sizeof(attributes), descriptor, FALSE };
    bool ok = CreateDirectoryW(folder.c_str(), &attributes) != FALSE;
    if (!ok && GetLastError() == ERROR_ALREADY_EXISTS)
        ok = SetFileSecurityW(folder.c_str(), DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
                              descriptor) != FALSE;
    LocalFree(descriptor);
    return ok;
}

// Make %APPDATA%\DIME\Database and its folder Safety with their access lists.
// Call this function before DIME creates or writes a file there.
inline bool PrepareFolders()
{
    if (Sandboxed()) return false;
    const std::wstring roaming = RoamingFolder();
    if (roaming.empty()) return false;
    CreateDirectoryW(roaming.c_str(), nullptr);
    return ProtectFolder(Folder(), true) && ProtectFolder(SafetyFolder(), false);
}

// The personal database that DIME uses now.
struct Location
{
    std::wstring path;      // Empty if the user folders are not available.
    bool legacy = false;    // The file is Phrase.db. It waits for its new name.
    bool creatable = false; // No database exists. DIME can create one here.
};

inline Location Current()
{
    Location result;
    const std::wstring folder = Folder();
    if (folder.empty()) return result;
    result.path = folder + L"\\lime.db";
    if (Sandboxed() || Exists(result.path)) return result;
    // Before the move, DIME uses the database at its earlier place.
    const std::wstring local = LocalFolder();
    if (!local.empty())
    {
        if (Exists(local + L"\\lime.db")) { result.path = local + L"\\lime.db"; return result; }
        if (Exists(local + L"\\Phrase.db")) { result.path = local + L"\\Phrase.db"; result.legacy = true; return result; }
    }
    result.creatable = true;
    return result;
}

// An application that started before the installation can still hold the
// earlier DIME.dll. That DLL knows only the earlier place. After a sign-in no
// such application runs. Windows records in HKCU that Active Setup ran for the
// installed version.
inline bool SignedInSinceInstall()
{
    auto version = [](HKEY root) {
        wchar_t text[64] = {};
        DWORD size = sizeof(text);
        return RegGetValueW(root, kActiveSetupKey, L"Version", RRF_RT_REG_SZ, nullptr, text, &size) == ERROR_SUCCESS
            ? std::wstring(text) : std::wstring();
    };
    const std::wstring installed = version(HKEY_LOCAL_MACHINE);
    // A computer without the installer has no key.
    return installed.empty() || installed == version(HKEY_CURRENT_USER);
}

enum class Result
{
    Moved,     // The file is at the new place. The earlier copy is gone.
    Nothing,   // The earlier place has no database.
    Kept,      // Both places have different files. Both stay.
    Busy,      // A process uses the database. Try again later.
    Failed     // Another error. The earlier file stays.
};

// Let SQLite roll back an incomplete transaction and move the content of a
// write-ahead log into the database.
inline void Settle(const std::wstring& file)
{
    typedef int (__stdcall *Open)(const char*, void**, int, const char*);
    typedef int (__stdcall *Exec)(void*, const char*, int (__stdcall*)(void*, int, char**, char**), void*, char**);
    typedef int (__stdcall *Close)(void*);
    const int kReadWrite = 2;
    char path[MAX_PATH * 4];
    if (!WideCharToMultiByte(CP_UTF8, 0, file.c_str(), -1, path, sizeof(path), nullptr, nullptr)) return;
    HMODULE module = LoadLibraryExW(L"winsqlite3.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!module) return;
    const auto open = reinterpret_cast<Open>(GetProcAddress(module, "sqlite3_open_v2"));
    const auto exec = reinterpret_cast<Exec>(GetProcAddress(module, "sqlite3_exec"));
    const auto close = reinterpret_cast<Close>(GetProcAddress(module, "sqlite3_close"));
    if (open && exec && close)
    {
        void* database = nullptr;
        if (open(path, &database, kReadWrite, nullptr) == 0)
            exec(database, "PRAGMA journal_mode=DELETE; SELECT count(*) FROM sqlite_master", nullptr, nullptr, nullptr);
        close(database);
    }
    FreeLibrary(module);
}

// Compare the content of two open files from their start.
inline bool SameContent(HANDLE first, HANDLE second)
{
    LARGE_INTEGER a = {}, b = {}, zero = {};
    if (!GetFileSizeEx(first, &a) || !GetFileSizeEx(second, &b) || a.QuadPart != b.QuadPart ||
        !SetFilePointerEx(first, zero, nullptr, FILE_BEGIN) || !SetFilePointerEx(second, zero, nullptr, FILE_BEGIN))
        return false;
    std::vector<BYTE> x(1 << 16), y(1 << 16);
    for (LONGLONG left = a.QuadPart; left > 0;)
    {
        const DWORD part = DWORD(left < LONGLONG(x.size()) ? left : LONGLONG(x.size()));
        DWORD readX = 0, readY = 0;
        if (!ReadFile(first, x.data(), part, &readX, nullptr) || !ReadFile(second, y.data(), part, &readY, nullptr) ||
            readX != part || readY != part || memcmp(x.data(), y.data(), part) != 0)
            return false;
        left -= part;
    }
    return true;
}

inline bool HasContent(const std::wstring& file)
{
    WIN32_FILE_ATTRIBUTE_DATA data = {};
    return GetFileAttributesExW(file.c_str(), GetFileExInfoStandard, &data) && (data.nFileSizeLow || data.nFileSizeHigh);
}

// Move one file. The function holds the source with no sharing, so no process
// can change it during the work. It deletes the source only after the target
// has the same bytes. An interrupted move leaves the source. A later call
// completes it.
inline Result MoveVerified(const std::wstring& from, const std::wstring& to)
{
    const HANDLE source = CreateFileW(from.c_str(), GENERIC_READ | DELETE, 0, nullptr, OPEN_EXISTING,
                                      FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (source == INVALID_HANDLE_VALUE)
    {
        const DWORD error = GetLastError();
        if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) return Result::Nothing;
        return error == ERROR_SHARING_VIOLATION ? Result::Busy : Result::Failed;
    }
    Result result = Result::Failed;
    // SQLite must finish the work of these files first.
    if (HasContent(from + L"-journal") || HasContent(from + L"-wal")) result = Result::Busy;
    else if (!Exists(to))
    {
        const std::wstring temporary = to + L".move-" + std::to_wstring(GetCurrentProcessId());
        const HANDLE copy = CreateFileW(temporary.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                        FILE_ATTRIBUTE_NORMAL, nullptr);
        if (copy != INVALID_HANDLE_VALUE)
        {
            std::vector<BYTE> buffer(1 << 16);
            DWORD read = 0, written = 0;
            bool ok = true;
            while (ok && (ok = ReadFile(source, buffer.data(), DWORD(buffer.size()), &read, nullptr) != FALSE) && read)
                ok = WriteFile(copy, buffer.data(), read, &written, nullptr) && written == read;
            ok = ok && FlushFileBuffers(copy) && SameContent(source, copy);
            CloseHandle(copy);
            // The call never replaces a file.
            if (!ok || !MoveFileExW(temporary.c_str(), to.c_str(), MOVEFILE_WRITE_THROUGH))
                DeleteFileW(temporary.c_str());
        }
    }
    if (result != Result::Busy && Exists(to))
    {
        const HANDLE target = CreateFileW(to.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                          OPEN_EXISTING, 0, nullptr);
        if (target == INVALID_HANDLE_VALUE)
            result = GetLastError() == ERROR_SHARING_VIOLATION ? Result::Busy : Result::Failed;
        else
        {
            if (!SameContent(source, target)) result = Result::Kept;
            else if (LimeDb::DeleteHandle(source)) result = Result::Moved;
            CloseHandle(target);
        }
    }
    CloseHandle(source);
    return result;
}

// Move the database and the safety backups of the current user.
inline Result MoveToRoaming()
{
    const std::wstring local = LocalFolder(), folder = Folder();
    if (Sandboxed() || local.empty() || folder.empty()) return Result::Failed;
    const std::wstring from = local + L"\\lime.db";
    std::vector<std::wstring> backups;
    WIN32_FIND_DATAW found = {};
    const HANDLE search = FindFirstFileW((local + L"\\BeforeRestore-*.limedb").c_str(), &found);
    if (search != INVALID_HANDLE_VALUE)
    {
        do backups.push_back(found.cFileName); while (FindNextFileW(search, &found));
        FindClose(search);
    }
    if (!Exists(from) && backups.empty()) return Result::Nothing;
    if (!PrepareFolders()) return Result::Failed;

    Result result = Result::Nothing;
    if (Exists(from))
    {
        // The temporary file of an interrupted move contains words of the user.
        const HANDLE stale = FindFirstFileW((folder + L"\\lime.db.move-*").c_str(), &found);
        if (stale != INVALID_HANDLE_VALUE)
        {
            // The call fails for the file that another move writes now.
            do DeleteFileW((folder + L"\\" + found.cFileName).c_str()); while (FindNextFileW(stale, &found));
            FindClose(stale);
        }
        Settle(from);
        result = MoveVerified(from, folder + L"\\lime.db");
        if (result == Result::Moved) DeleteFileW((from + L"-shm").c_str());
    }
    for (const std::wstring& name : backups)
    {
        const Result one = MoveVerified(local + L"\\" + name, SafetyFolder() + L"\\" + name);
        if (result == Result::Nothing || one == Result::Busy || one == Result::Failed) result = one;
    }
    return result;
}
}
