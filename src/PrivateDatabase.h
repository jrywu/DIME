#pragma once
#include <windows.h>
#include <Aclapi.h>
#include <sddl.h>
#include <mutex>
#include <string>
#include <vector>
#pragma comment(lib, "advapi32.lib")

namespace LimePrivate
{
inline std::wstring appData()
{
    DWORD size = GetEnvironmentVariableW(L"APPDATA", nullptr, 0);
    if (!size) return {};
    std::wstring path(size, L'\0');
    const DWORD written = GetEnvironmentVariableW(L"APPDATA", &path[0], size);
    if (!written || written >= size) return {};
    path.resize(written);
    return path;
}

inline std::wstring folder()
{
    const std::wstring root = appData();
    return root.empty() ? root : root + L"\\DIME\\Private";
}

inline std::wstring database()
{
    const std::wstring path = folder();
    return path.empty() ? path : path + L"\\lime.db";
}

// 按鍵執行緒不等候個人詞庫。背景工作和設定程式最多等候 LongestWait 毫秒。
static constexpr DWORD LongestWait = 15000;
static constexpr ULONGLONG RetryPause = 5000; // 整理失敗後，按鍵執行緒隔這段時間才再整理。

enum class State
{
    Ready,
    Busy,  // 其他執行緒或程序正在整理資料夾。沒有等到。
    Failed // 資料夾或資料庫無法設定權限。
};

// 目前的執行緒最多等候的時間。
inline DWORD& waitLimit()
{
#ifdef DIMESettings
    thread_local DWORD limit = LongestWait;
#else
    thread_local DWORD limit = 0;
#endif
    return limit;
}

// 背景工作在這個物件存在時可以等候。
class MayWait
{
public:
    MayWait() : before(waitLimit()) { waitLimit() = LongestWait; }
    MayWait(const MayWait&) = delete;
    MayWait& operator=(const MayWait&) = delete;
    ~MayWait() { waitLimit() = before; }

private:
    const DWORD before;
};

class Guard
{
public:
    explicit Guard(DWORD longest)
    {
        HANDLE token = nullptr;
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return;
        DWORD size = 0;
        GetTokenInformation(token, TokenUser, nullptr, 0, &size);
        std::vector<BYTE> data(size);
        if (size && GetTokenInformation(token, TokenUser, data.data(), size, &size))
        {
            const auto user = reinterpret_cast<TOKEN_USER*>(data.data());
            LPWSTR text = nullptr;
            if (ConvertSidToStringSidW(user->User.Sid, &text))
            {
                const std::wstring name = std::wstring(L"Local\\DIME.PrivateDatabase.") + text;
                LocalFree(text);
                handle = CreateMutexW(nullptr, FALSE, name.c_str());
                if (handle)
                {
                    const DWORD result = WaitForSingleObject(handle, longest);
                    held = result == WAIT_OBJECT_0 || result == WAIT_ABANDONED;
                    timedOut = result == WAIT_TIMEOUT;
                }
            }
        }
        CloseHandle(token);
    }
    Guard(const Guard&) = delete;
    Guard& operator=(const Guard&) = delete;
    ~Guard()
    {
        if (held) ReleaseMutex(handle);
        if (handle) CloseHandle(handle);
    }
    explicit operator bool() const { return held; }
    bool busy() const { return timedOut; }

private:
    HANDLE handle = nullptr;
    bool held = false;
    bool timedOut = false;
};

inline bool userSid(std::vector<BYTE>& storage, PSID& sid)
{
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
    DWORD size = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &size);
    storage.resize(size);
    const bool ok = size && GetTokenInformation(token, TokenUser, storage.data(), size, &size);
    CloseHandle(token);
    if (!ok) return false;
    sid = reinterpret_cast<TOKEN_USER*>(storage.data())->User.Sid;
    return IsValidSid(sid) != FALSE;
}

inline bool applyUserAcl(const std::wstring& path, bool directory)
{
    std::vector<BYTE> storage;
    PSID sid = nullptr;
    if (!userSid(storage, sid)) return false;
    EXPLICIT_ACCESSW access = {};
    access.grfAccessPermissions = FILE_ALL_ACCESS;
    access.grfAccessMode = SET_ACCESS;
    access.grfInheritance = directory ? SUB_CONTAINERS_AND_OBJECTS_INHERIT : NO_INHERITANCE;
    access.Trustee.TrusteeForm = TRUSTEE_IS_SID;
    access.Trustee.TrusteeType = TRUSTEE_IS_USER;
    access.Trustee.ptstrName = static_cast<LPWSTR>(sid);
    PACL acl = nullptr;
    if (SetEntriesInAclW(1, &access, nullptr, &acl) != ERROR_SUCCESS) return false;
    const DWORD result = SetNamedSecurityInfoW(const_cast<LPWSTR>(path.c_str()), SE_FILE_OBJECT,
        DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION, nullptr, nullptr, acl, nullptr);
    LocalFree(acl);
    return result == ERROR_SUCCESS;
}

inline bool verifyUserAcl(const std::wstring& path)
{
    std::vector<BYTE> storage;
    PSID sid = nullptr;
    if (!userSid(storage, sid)) return false;
    PACL acl = nullptr;
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (GetNamedSecurityInfoW(const_cast<LPWSTR>(path.c_str()), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION,
        nullptr, nullptr, &acl, nullptr, &descriptor) != ERROR_SUCCESS) return false;
    SECURITY_DESCRIPTOR_CONTROL control = 0;
    DWORD revision = 0;
    bool ok = GetSecurityDescriptorControl(descriptor, &control, &revision) &&
        (control & SE_DACL_PROTECTED) != 0 && acl && acl->AceCount > 0;
    bool userAllowed = false;
    for (DWORD i = 0; ok && i < acl->AceCount; ++i)
    {
        void* raw = nullptr;
        if (!GetAce(acl, i, &raw)) { ok = false; break; }
        const auto header = static_cast<ACE_HEADER*>(raw);
        if (header->AceType != ACCESS_ALLOWED_ACE_TYPE) { ok = false; break; }
        const auto ace = static_cast<ACCESS_ALLOWED_ACE*>(raw);
        PSID trustee = &ace->SidStart;
        if (!EqualSid(trustee, sid) || (ace->Mask & FILE_ALL_ACCESS) != FILE_ALL_ACCESS)
        { ok = false; break; }
        userAllowed = true;
    }
    if (descriptor) LocalFree(descriptor);
    return ok && userAllowed;
}

inline bool secure(const std::wstring& path, bool directory)
{
    return applyUserAcl(path, directory) && verifyUserAcl(path);
}

// 資料庫和 SQLite 的附屬檔案。
inline const wchar_t* const (&databaseFiles())[4]
{
    static const wchar_t* const names[] = { L"lime.db", L"lime.db-wal", L"lime.db-shm", L"lime.db-journal" };
    return names;
}

// 個人資料夾第一層的資料庫檔案必須設定權限。其他項目失敗時略過。不進入重新分析點。
inline bool secureChildren(const std::wstring& folder, bool top = true)
{
    WIN32_FIND_DATAW item = {};
    const HANDLE search = FindFirstFileW((folder + L"\\*").c_str(), &item);
    if (search == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_FILE_NOT_FOUND;
    bool ok = true;
    do
    {
        if (wcscmp(item.cFileName, L".") == 0 || wcscmp(item.cFileName, L"..") == 0) continue;
        bool needed = false;
        for (const auto name : databaseFiles()) needed = needed || (top && _wcsicmp(item.cFileName, name) == 0);
        const std::wstring path = folder + L"\\" + item.cFileName;
        const bool directory = (item.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        if (item.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)
        {
            if (needed) { ok = false; break; }
            continue;
        }
        if (needed && directory) { ok = false; break; }
        if (!secure(path, directory))
        {
            // SQLite 可能剛刪除附屬檔案。
            if (needed && (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES ||
                GetLastError() != ERROR_FILE_NOT_FOUND)) { ok = false; break; }
            continue;
        }
        if (directory) secureChildren(path, false);
    } while (FindNextFileW(search, &item));
    const DWORD error = GetLastError();
    FindClose(search);
    return ok && error == ERROR_NO_MORE_FILES;
}

// 檔案或資料夾的身分。刪除後重新建立的項目有不同的身分。
struct Identity
{
    DWORD volume = 0, high = 0, low = 0;
    bool operator==(const Identity& other) const
    {
        return volume == other.volume && high == other.high && low == other.low;
    }
};

enum class Found
{
    Missing,
    Plain, // 預期的檔案或資料夾。
    Other  // 重新分析點、類型不符，或無法讀取。
};

inline Found identify(const std::wstring& path, bool directory, Identity& identity)
{
    const HANDLE file = CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (file == INVALID_HANDLE_VALUE)
    {
        const DWORD error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND ? Found::Missing : Found::Other;
    }
    BY_HANDLE_FILE_INFORMATION information = {};
    const BOOL read = GetFileInformationByHandle(file, &information);
    CloseHandle(file);
    if (!read || (information.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
        ((information.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) != directory) return Found::Other;
    identity = { information.dwVolumeSerialNumber, information.nFileIndexHigh, information.nFileIndexLow };
    return Found::Plain;
}

// 這個程序最後一次整理的結果。
struct Secured
{
    std::wstring folder; // 整理成功的資料夾。
    Identity directory, database;
    bool hasDatabase = false;
    std::wstring failed; // 整理失敗的資料夾。
    ULONGLONG retry = 0;
};

struct Cache
{
    std::mutex guard; // 保護 secured。持有時不讀寫檔案。
    Secured secured;
    static Cache& get() { static Cache cache; return cache; }
    Secured read()
    {
        std::lock_guard<std::mutex> lock(guard);
        return secured;
    }
    void write(const Secured& value)
    {
        std::lock_guard<std::mutex> lock(guard);
        secured = value;
    }
};

inline State fail(Secured known, const std::wstring& path)
{
    known.folder.clear();
    known.failed = path;
    known.retry = GetTickCount64() + RetryPause;
    Cache::get().write(known);
    return State::Failed;
}

// 資料夾整理成功後，只確認資料夾和資料庫仍是同一個項目，不再掃描或寫入權限。
inline State prepare()
{
    const std::wstring root = appData();
    const std::wstring parent = root.empty() ? root : root + L"\\DIME";
    const std::wstring path = folder();
    if (parent.empty() || path.empty()) return State::Failed;
    const std::wstring file = database();
    Secured known = Cache::get().read();
    Identity directory, current;
    if (known.folder == path && identify(path, true, directory) == Found::Plain && directory == known.directory)
    {
        for (const auto name : databaseFiles())
        {
            const DWORD attributes = GetFileAttributesW((path + L"\\" + name).c_str());
            if (attributes != INVALID_FILE_ATTRIBUTES &&
                (attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) return fail(known, path);
        }
        const Found found = identify(file, false, current);
        if (found == Found::Other) return fail(known, path);
        if (found == Found::Missing || (known.hasDatabase && current == known.database)) return State::Ready;
        // 整理資料夾以後才建立或換過的資料庫。
        if (!secure(file, false)) return fail(known, path);
        known.database = current;
        known.hasDatabase = true;
        Cache::get().write(known);
        return State::Ready;
    }
    if (!waitLimit() && known.failed == path && GetTickCount64() < known.retry) return State::Failed;
    Guard guard(waitLimit());
    if (guard.busy()) return State::Busy;
    if (!guard) return State::Failed;
    if (!CreateDirectoryW(parent.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) return fail(known, path);
    if (!CreateDirectoryW(path.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) return fail(known, path);
    Secured done;
    done.folder = path;
    if (identify(path, true, done.directory) != Found::Plain || !secure(path, true) || !secureChildren(path))
        return fail(known, path);
    const Found found = identify(file, false, done.database);
    if (found == Found::Other) return fail(known, path);
    done.hasDatabase = found == Found::Plain;
    Cache::get().write(done);
    return State::Ready;
}

// 目前的執行緒最後一次的結果。
inline State& lastState()
{
    thread_local State state = State::Ready;
    return state;
}

// 最後一次沒有成功，是因為其他執行緒或程序正在整理資料夾。
inline bool busy() { return lastState() == State::Busy; }

inline bool ensureFolder()
{
    lastState() = prepare();
    return lastState() == State::Ready;
}

// 資料庫還不存在時也成功。
inline bool ensureDatabase()
{
    return ensureFolder();
}
}
