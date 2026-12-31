// LimeDbRename.h
//
// Rename the personal smart-selection database from Phrase.db to lime.db.
// The database format and the contents do not change.
//
// These callers use this file:
//   - The installer custom action RenameUserDatabases. It runs as SYSTEM for
//     each user who is not signed in.
//   - DIMESettings.exe --rename-phrase-db. Active Setup starts it as the user
//     at the next sign-in.
//   - The DIME Settings window. It tries again when it opens.
//
// This file uses only Win32 functions, because the installer DLL includes it.

#pragma once
#include <windows.h>

namespace LimeDb
{
enum class Result
{
    Renamed,       // Phrase.db is now lime.db.
    NoLegacyFile,  // The folder has no Phrase.db.
    TargetExists,  // lime.db is already there. Both files stay as they are.
    Busy,          // A process has Phrase.db open. Try again later.
    Unsafe,        // A link or a reparse point leads out of the folder.
    Failed         // Another error occurred. The database keeps its name.
};

const int kPathChars = MAX_PATH * 2;
const wchar_t kLegacyName[] = L"Phrase.db";
const wchar_t kName[] = L"lime.db";

inline bool BuildPath(wchar_t* out, const wchar_t* folder, const wchar_t* name, const wchar_t* suffix)
{
    if (lstrlenW(folder) + 1 + lstrlenW(name) + lstrlenW(suffix) >= kPathChars) return false;
    lstrcpyW(out, folder);
    lstrcatW(out, L"\\");
    lstrcatW(out, name);
    lstrcatW(out, suffix);
    return true;
}

inline bool Exists(const wchar_t* path)
{
    return GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES;
}

// Open one file to rename or delete it.
// The share mode is zero. Thus the call fails while another handle is open,
// and no other handle can open until this handle closes.
// The call does not follow a reparse point at the last path element.
// With verify, the path must be the normalized \\?\ path of the file. The call
// fails if a link in a parent folder moves the file to another location.
inline HANDLE OpenExclusive(const wchar_t* path, bool verify, DWORD& error)
{
    error = ERROR_SUCCESS;
    HANDLE file = CreateFileW(path, DELETE | FILE_READ_ATTRIBUTES | SYNCHRONIZE, 0, nullptr,
                              OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (file == INVALID_HANDLE_VALUE)
    {
        error = GetLastError();
        return file;
    }
    BY_HANDLE_FILE_INFORMATION info = {};
    bool safe = GetFileInformationByHandle(file, &info) &&
        !(info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT));
    if (safe && verify)
    {
        wchar_t actual[kPathChars] = {};
        const DWORD length = GetFinalPathNameByHandleW(file, actual, kPathChars,
                                                       FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
        safe = length > 0 && length < DWORD(kPathChars) &&
            CompareStringOrdinal(actual, -1, path, -1, TRUE) == CSTR_EQUAL;
    }
    if (!safe)
    {
        CloseHandle(file);
        error = ERROR_STOPPED_ON_SYMLINK;
        return INVALID_HANDLE_VALUE;
    }
    return file;
}

// Give the open file a new name in the same folder. The call never replaces a file.
//
// The function calls NtSetInformationFile. With a null root directory and a
// name that has no path, Windows renames the file in its own folder and does
// not resolve a path again. The Win32 function SetFileInformationByHandle is
// not applicable: it resolves the name against the current directory of the
// process.
// On failure the function returns false and sets exists when the name is in use.
inline bool RenameHandle(HANDLE file, const wchar_t* name, bool* exists = nullptr)
{
    struct RenameInformation      // FILE_RENAME_INFORMATION
    {
        BOOLEAN ReplaceIfExists;
        HANDLE RootDirectory;
        ULONG FileNameLength;     // in bytes
        WCHAR FileName[32];
    };
    struct IoStatus               // IO_STATUS_BLOCK
    {
        union { LONG Status; PVOID Pointer; };
        ULONG_PTR Information;
    };
    typedef LONG (NTAPI *SetInformationFile)(HANDLE, IoStatus*, void*, ULONG, int);
    const int kFileRenameInformation = 10;
    const LONG kNameCollision = LONG(0xC0000035);   // STATUS_OBJECT_NAME_COLLISION

    if (exists) *exists = false;
    const int length = lstrlenW(name);
    if (length <= 0 || length >= 32) return false;
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    SetInformationFile set = ntdll
        ? reinterpret_cast<SetInformationFile>(GetProcAddress(ntdll, "NtSetInformationFile")) : nullptr;
    if (!set) return false;

    RenameInformation info;
    ZeroMemory(&info, sizeof(info));
    info.FileNameLength = ULONG(length * sizeof(WCHAR));
    for (int i = 0; i < length; ++i) info.FileName[i] = name[i];
    IoStatus io;
    ZeroMemory(&io, sizeof(io));
    const LONG status = set(file, &io, &info,
                            ULONG(FIELD_OFFSET(RenameInformation, FileName) + info.FileNameLength),
                            kFileRenameInformation);
    if (exists) *exists = status == kNameCollision;
    return status >= 0;
}

inline bool DeleteHandle(HANDLE file)
{
    FILE_DISPOSITION_INFO info = {};
    info.DeleteFile = TRUE;
    return SetFileInformationByHandle(file, FileDispositionInfo, &info, sizeof(info)) != FALSE;
}

// Delete one file of the folder. Return true if the file is gone.
inline bool Remove(const wchar_t* folder, const wchar_t* name, const wchar_t* suffix, bool verify)
{
    wchar_t path[kPathChars];
    if (!BuildPath(path, folder, name, suffix)) return false;
    if (!Exists(path)) return true;
    DWORD error = 0;
    HANDLE file = OpenExclusive(path, verify, error);
    if (file == INVALID_HANDLE_VALUE) return false;
    const bool deleted = DeleteHandle(file);
    CloseHandle(file);
    return deleted;
}

// Rename one file of the folder. The call fails if the new name exists.
inline bool Move(const wchar_t* folder, const wchar_t* from, const wchar_t* to, const wchar_t* suffix, bool verify)
{
    wchar_t path[kPathChars], name[32];
    if (!BuildPath(path, folder, from, suffix) || lstrlenW(to) + lstrlenW(suffix) >= 32) return false;
    lstrcpyW(name, to);
    lstrcatW(name, suffix);
    DWORD error = 0;
    HANDLE file = OpenExclusive(path, verify, error);
    if (file == INVALID_HANDLE_VALUE) return false;
    const bool moved = RenameHandle(file, name);
    CloseHandle(file);
    return moved;
}

// Take one file of the folder out of the way. Return true if its name is free.
// The function never deletes data: a file that is not empty gets a name such as
// lime.db-wal.old1. SQLite ignores that name.
inline bool SetAside(const wchar_t* folder, const wchar_t* name, const wchar_t* suffix, bool verify)
{
    wchar_t path[kPathChars], target[32];
    if (!BuildPath(path, folder, name, suffix) || lstrlenW(name) + lstrlenW(suffix) + 6 >= 32) return false;
    if (!Exists(path)) return true;
    DWORD error = 0;
    HANDLE file = OpenExclusive(path, verify, error);
    if (file == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size = {};
    bool done = false, exists = true;
    if (GetFileSizeEx(file, &size))
    {
        if (!size.QuadPart) done = DeleteHandle(file);
        else for (int number = 1; !done && exists && number < 100; ++number)
        {
            wchar_t digits[] = { wchar_t(L'0' + number / 10), wchar_t(L'0' + number % 10), 0 };
            lstrcpyW(target, name);
            lstrcatW(target, suffix);
            lstrcatW(target, L".old");
            lstrcatW(target, number < 10 ? digits + 1 : digits);
            done = RenameHandle(file, target, &exists);
        }
    }
    CloseHandle(file);
    return done;
}

// The files with data that SQLite keeps next to a database.
const wchar_t* const kLogs[] = { L"-journal", L"-wal" };

// Undo the first half of a rename that stopped, for example at a power failure.
// Then Phrase.db still has its name and its log has the name of lime.db already.
// SQLite must have both before it opens Phrase.db. Without the log, the last
// selections are missing, or the database is damaged.
// Call the function before each open of Phrase.db. It does nothing while
// another process has Phrase.db open.
inline void UndoStoppedRename(const wchar_t* folder)
{
    wchar_t database[kPathChars], from[kPathChars], to[kPathChars];
    bool stopped = false;
    for (const wchar_t* log : kLogs)
        if (BuildPath(from, folder, kName, log) && BuildPath(to, folder, kLegacyName, log))
            stopped = stopped || (Exists(from) && !Exists(to));
    if (!stopped || !BuildPath(database, folder, kName, L"") || Exists(database) ||
        !BuildPath(database, folder, kLegacyName, L"")) return;
    DWORD error = 0;
    HANDLE file = OpenExclusive(database, false, error);
    if (file == INVALID_HANDLE_VALUE) return;
    for (const wchar_t* log : kLogs) Move(folder, kName, kLegacyName, log, false);   // Move never replaces a file.
    CloseHandle(file);
}

// Rename Phrase.db in the folder to lime.db.
//
// folder: the DIME data folder, for example C:\Users\name\AppData\Local\DIME.
// verify: set it when the caller has more rights than the owner of the folder.
//         The folder must then be a normalized \\?\ path.
// attempts: how many times to try when another process has the file open.
//
// The function holds Phrase.db open with no sharing during the work. SQLite
// opens a database without FILE_SHARE_DELETE. Thus the function gets the
// handle only when no connection is open, and no connection can open before
// the function closes the handle.
//
// The files that SQLite keeps next to the database get the new name first:
//   -journal  holds the rollback data of a transaction that did not complete.
//   -wal      holds committed transactions in write-ahead mode.
//   -shm      is an index of the -wal file. SQLite makes it again.
// The database gets its new name last. If that step fails, the function gives
// the other files their old names again.
inline Result RenameInFolder(const wchar_t* folder, bool verify = false, int attempts = 10)
{
    wchar_t oldPath[kPathChars], newPath[kPathChars];
    if (!BuildPath(oldPath, folder, kLegacyName, L"") || !BuildPath(newPath, folder, kName, L""))
        return Result::Failed;
    if (!Exists(oldPath)) return Result::NoLegacyFile;
    if (Exists(newPath)) return Result::TargetExists;

    // An antivirus scan can hold the file for a short time. With the default
    // number of attempts, the function tries for two seconds.
    HANDLE database = INVALID_HANDLE_VALUE;
    DWORD error = ERROR_SUCCESS;
    for (int attempt = 0; attempt < attempts; ++attempt)
    {
        if (attempt) Sleep(200);
        database = OpenExclusive(oldPath, verify, error);
        if (database != INVALID_HANDLE_VALUE) break;
        if (error != ERROR_SHARING_VIOLATION && error != ERROR_LOCK_VIOLATION) break;
    }
    if (database == INVALID_HANDLE_VALUE)
    {
        if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) return Result::NoLegacyFile;
        if (error == ERROR_SHARING_VIOLATION || error == ERROR_LOCK_VIOLATION) return Result::Busy;
        if (error == ERROR_STOPPED_ON_SYMLINK) return Result::Unsafe;
        return Result::Failed;
    }

    // The -shm file is only an index. Failure to delete it is not an error.
    Remove(folder, kLegacyName, L"-shm", verify);
    Remove(folder, kName, L"-shm", verify);

    bool moved[ARRAYSIZE(kLogs)] = {};
    bool ok = true;
    for (int i = 0; ok && i < int(ARRAYSIZE(kLogs)); ++i)
    {
        wchar_t from[kPathChars], to[kPathChars];
        ok = BuildPath(from, folder, kLegacyName, kLogs[i]) && BuildPath(to, folder, kName, kLogs[i]);
        if (!ok) break;
        // If only the new name exists, an interrupted rename moved the file
        // before. It still belongs to this database. Keep it.
        if (!Exists(from)) continue;
        // If both names exist, a program used Phrase.db after an interrupted
        // rename. The file with the old name then belongs to the database.
        // The other file can hold selections. Keep it with another name.
        ok = SetAside(folder, kName, kLogs[i], verify) && Move(folder, kLegacyName, kName, kLogs[i], verify);
        moved[i] = ok;
    }

    bool exists = false;
    if (ok) ok = RenameHandle(database, kName, &exists);
    if (!ok)
    {
        for (int i = 0; i < int(ARRAYSIZE(kLogs)); ++i)
            if (moved[i]) Move(folder, kName, kLegacyName, kLogs[i], verify);
    }
    CloseHandle(database);
    if (ok) return Result::Renamed;
    return exists ? Result::TargetExists : Result::Failed;
}

inline Result RenameCurrentUserDatabase(int attempts = 10)
{
    wchar_t folder[kPathChars] = {};
    const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", folder, ARRAYSIZE(folder));
    const wchar_t suffix[] = L"\\DIME";
    if (!length || length > ARRAYSIZE(folder) - ARRAYSIZE(suffix)) return Result::Failed;
    lstrcatW(folder, suffix);
    return RenameInFolder(folder, false, attempts);
}

inline const wchar_t* Describe(Result result)
{
    switch (result)
    {
    case Result::Renamed:      return L"renamed";
    case Result::NoLegacyFile: return L"no Phrase.db";
    case Result::TargetExists: return L"lime.db exists, no change";
    case Result::Busy:         return L"in use, no change";
    case Result::Unsafe:       return L"link or reparse point, no change";
    default:                   return L"failed, no change";
    }
}
}
