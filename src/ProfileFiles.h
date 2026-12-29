// ProfileFiles.h
//
// Safe changes of the settings files and the tables of the user in %APPDATA%\DIME.
//
// A new version of a file goes into a temporary file first. The temporary file replaces the old file in one step, after a
// check. Thus a full disk, a stopped process, or an error leaves the old file as it was.

#pragma once
#include <windows.h>
#include <aclapi.h>
#include <io.h>
#include <stdio.h>
#include <string>
#include <vector>

namespace ProfileFiles
{
// The state of a file. Two changes in one second have different states.
struct Mark
{
    ULONGLONG written = 0, size = 0;
    bool exists = false;
    bool operator==(const Mark& other) const { return written == other.written && size == other.size && exists == other.exists; }
    bool operator!=(const Mark& other) const { return !(*this == other); }
};

inline Mark Look(LPCWSTR path)
{
    Mark mark;
    WIN32_FILE_ATTRIBUTE_DATA data = {};
    if (path && *path && GetFileAttributesExW(path, GetFileExInfoStandard, &data))
    {
        mark.exists = true;
        mark.written = ULONGLONG(data.ftLastWriteTime.dwHighDateTime) << 32 | data.ftLastWriteTime.dwLowDateTime;
        mark.size = ULONGLONG(data.nFileSizeHigh) << 32 | data.nFileSizeLow;
    }
    return mark;
}

// Only one program of the user changes these files at a time. A program that stops releases the lock.
// If the lock is not free for two seconds, the work continues without it, because each file still changes in one step.
class Lock
{
public:
    Lock() : _mutex(CreateMutexW(nullptr, FALSE, L"Local\\DIME-profile-files"))
    {
        const DWORD state = _mutex ? WaitForSingleObject(_mutex, 2000) : WAIT_FAILED;
        _owned = state == WAIT_OBJECT_0 || state == WAIT_ABANDONED;
    }
    bool Owned() const { return _owned; }
    ~Lock()
    {
        const DWORD error = GetLastError();
        if (_owned) ReleaseMutex(_mutex);
        if (_mutex) CloseHandle(_mutex);
        SetLastError(error);
    }
    Lock(const Lock&) = delete;
    Lock& operator=(const Lock&) = delete;
private:
    HANDLE _mutex;
    bool _owned = false;
};

// Give the temporary file the final name. A reader keeps the old content until it opens the file again.
// A program can have the old file open for a short time, so try again for one second.
inline bool Replace(const std::wstring& temporary, const std::wstring& path, bool onlyNew = false)
{
    if (onlyNew) return MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_WRITE_THROUGH) != FALSE;
    DWORD error = ERROR_SUCCESS;
    for (const ULONGLONG end = GetTickCount64() + 1000;;)
    {
        // Windows 10 can replace a file that another program reads. FILE_RENAME_FLAG_REPLACE_IF_EXISTS and
        // FILE_RENAME_FLAG_POSIX_SEMANTICS, with the class FileRenameInfoEx
        const HANDLE file = CreateFileW(temporary.c_str(), DELETE | SYNCHRONIZE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            nullptr, OPEN_EXISTING, 0, nullptr);
        if (file != INVALID_HANDLE_VALUE)
        {
            std::vector<BYTE> buffer(sizeof(FILE_RENAME_INFO) + (path.size() + 1) * sizeof(WCHAR));
            auto* info = reinterpret_cast<FILE_RENAME_INFO*>(buffer.data());
            *reinterpret_cast<DWORD*>(info) = 1 | 2;
            info->FileNameLength = DWORD(path.size() * sizeof(WCHAR));
            memcpy(info->FileName, path.c_str(), info->FileNameLength);
            const bool done = SetFileInformationByHandle(file, static_cast<FILE_INFO_BY_HANDLE_CLASS>(22), info, DWORD(buffer.size())) != FALSE;
            CloseHandle(file);
            if (done) return true;
        }
        if (MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
        error = GetLastError();
        if (GetTickCount64() >= end || (error != ERROR_ACCESS_DENIED && error != ERROR_SHARING_VIOLATION && error != ERROR_LOCK_VIOLATION)) break;
        Sleep(20);
    }
    SetLastError(error);
    return false;
}

// Write a new version of a file with the functions of <stdio.h>. The old file stays until Commit returns true.
class NewFile
{
public:
    NewFile(LPCWSTR path, LPCWSTR mode) : _path(path), _temporary(_path + L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp")
    {
        if (_wfopen_s(&_file, _temporary.c_str(), mode) != 0) _file = nullptr;
    }
    ~NewFile() { Discard(); }
    NewFile(const NewFile&) = delete;
    NewFile& operator=(const NewFile&) = delete;

    FILE* get() const { return _file; }

    // onlyNew: do not replace a file.
    bool Commit(bool onlyNew = false)
    {
        if (!_file) return false;
        bool good = fflush(_file) == 0 && !ferror(_file) && _commit(_fileno(_file)) == 0;
        const __int64 size = _filelengthi64(_fileno(_file));
        good = fclose(_file) == 0 && good;
        _file = nullptr;
        // Read the complete file again before it replaces the old one.
        good = good && size > 0 && Readable(ULONGLONG(size)) && NewTime() && Replace(_temporary, _path, onlyNew);
        const DWORD error = GetLastError();
        if (!good) DeleteFileW(_temporary.c_str());
        SetLastError(error);
        return good;
    }

private:
    void Discard()
    {
        if (!_file) return;
        fclose(_file);
        _file = nullptr;
        DeleteFileW(_temporary.c_str());
    }
    // The clock of Windows moves about each 16 ms. A second version of the same size in this time must have another Mark, so
    // its time is a little later than the time of the old file.
    bool NewTime() const
    {
        const Mark old = Look(_path.c_str()), next = Look(_temporary.c_str());
        if (!old.exists || next.written > old.written || old.written - next.written > 10000000) return true;
        const ULONGLONG time = old.written + 1;
        const FILETIME written = { DWORD(time), DWORD(time >> 32) };
        const HANDLE file = CreateFileW(_temporary.c_str(), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (file == INVALID_HANDLE_VALUE) return true;
        SetFileTime(file, nullptr, nullptr, &written);
        CloseHandle(file);
        return true;
    }
    bool Readable(ULONGLONG size) const
    {
        const HANDLE file = CreateFileW(_temporary.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (file == INVALID_HANDLE_VALUE) return false;
        BYTE buffer[4096];
        ULONGLONG found = 0;
        DWORD count = 0;
        BOOL good;
        while ((good = ReadFile(file, buffer, sizeof(buffer), &count, nullptr)) != FALSE && count) found += count;
        CloseHandle(file);
        return good && found == size;
    }

    std::wstring _path, _temporary;
    FILE* _file = nullptr;
};

// Write a text file in UTF-16LE with a byte order mark.
inline bool WriteText(LPCWSTR path, const WCHAR* text, size_t length)
{
    NewFile file(path, L"wbx");
    const WCHAR mark = 0xFEFF;
    return file.get() && fwrite(&mark, sizeof(mark), 1, file.get()) == 1 &&
        (!length || fwrite(text, sizeof(WCHAR), length, file.get()) == length) && file.Commit();
}

// Two kinds of programs run as the user, but cannot read the files of the user: a program in an AppContainer, such as a Store
// application, and a program with a restricted token, such as the sandbox of Acrobat Reader. They get the right to read this folder,
// because the settings and the tables are in it. The folder has no learned words.
// An earlier version gave this right to Everyone. This function takes exactly that entry away.
// The function changes nothing if the folder has the correct permissions.
inline bool ShareWithSandboxes(LPCWSTR folder)
{
    constexpr BYTE inherit = OBJECT_INHERIT_ACE | CONTAINER_INHERIT_ACE;
    BYTE everyone[SECURITY_MAX_SID_SIZE], readers[2][SECURITY_MAX_SID_SIZE];
    const auto known = [](WELL_KNOWN_SID_TYPE type, BYTE* sid) {
        DWORD size = SECURITY_MAX_SID_SIZE;
        return CreateWellKnownSid(type, nullptr, sid, &size) != FALSE;
    };
    if (!known(WinWorldSid, everyone) || !known(WinRestrictedCodeSid, readers[0])) return false;
    // Windows 7 does not know this group.
    const int count = known(WinBuiltinAnyPackageSid, readers[1]) ? 2 : 1;

    PACL old = nullptr, list = nullptr;
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (GetNamedSecurityInfoW(folder, SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, &old, nullptr, &descriptor) != ERROR_SUCCESS) return false;
    bool good = true, missing[2] = { true, count == 2 };
    std::vector<DWORD> remove;
    // Without a list, all users have all rights.
    for (DWORD i = 0; old && i < old->AceCount; ++i)
    {
        ACCESS_ALLOWED_ACE* entry = nullptr;
        if (!GetAce(old, i, reinterpret_cast<void**>(&entry)) || entry->Header.AceType != ACCESS_ALLOWED_ACE_TYPE) continue;
        const PSID sid = &entry->SidStart;
        // Windows keeps the entry of an earlier version in one part, or in one part for the folder and one for the new files.
        const BYTE flags = entry->Header.AceFlags;
        if (EqualSid(sid, everyone) && (((flags == inherit || !flags) && entry->Mask == FILE_GENERIC_READ) ||
                (flags == (inherit | INHERIT_ONLY_ACE) && (entry->Mask == GENERIC_READ || entry->Mask == FILE_GENERIC_READ)))) remove.push_back(i);
        for (int j = 0; j < count; ++j)
            if (EqualSid(sid, readers[j]) && (entry->Header.AceFlags & inherit) == inherit && !(entry->Header.AceFlags & INHERIT_ONLY_ACE) &&
                (entry->Mask & FILE_GENERIC_READ) == FILE_GENERIC_READ) missing[j] = false;
    }
    if (old && (!remove.empty() || missing[0] || missing[1]))
    {
        // descriptor is a private copy.
        for (auto i = remove.rbegin(); i != remove.rend(); ++i) good = DeleteAce(old, *i) && good;
        EXPLICIT_ACCESSW entries[2] = {};
        ULONG added = 0;
        for (int j = 0; j < count; ++j)
        {
            if (!missing[j]) continue;
            entries[added].grfAccessPermissions = FILE_GENERIC_READ;
            entries[added].grfAccessMode = GRANT_ACCESS;
            entries[added].grfInheritance = SUB_CONTAINERS_AND_OBJECTS_INHERIT;
            entries[added].Trustee.TrusteeForm = TRUSTEE_IS_SID;
            entries[added].Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
            entries[added++].Trustee.ptstrName = reinterpret_cast<LPWSTR>(readers[j]);
        }
        good = good && SetEntriesInAclW(added, entries, old, &list) == ERROR_SUCCESS;
        std::wstring name(folder);
        good = good && SetNamedSecurityInfoW(&name[0], SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, list, nullptr) == ERROR_SUCCESS;
    }
    if (list) LocalFree(list);
    LocalFree(descriptor);
    return good;
}
}
