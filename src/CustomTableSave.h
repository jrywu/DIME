#pragma once
#include "ProfileFiles.h"
#include <ktmw32.h>
#include <shlwapi.h>
#include <strsafe.h>
#include <stddef.h>
#pragma comment(lib, "ktmw32.lib")
#pragma comment(lib, "shlwapi.lib")

namespace CustomTableSave
{
// A missing file is a known state only in an accessible directory.
struct Member
{
    bool exists = false;
    BY_HANDLE_FILE_INFORMATION info{};
    FILE_BASIC_INFO times{};

    bool Read(LPCWSTR path)
    {
        *this = {};
        HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_FILE_NOT_FOUND;
        exists = true;
        const bool ok = GetFileInformationByHandle(h, &info) &&
            GetFileInformationByHandleEx(h, FileBasicInfo, &times, sizeof(times));
        CloseHandle(h);
        return ok;
    }

    bool operator==(const Member& other) const
    {
        return exists == other.exists && info.dwVolumeSerialNumber == other.info.dwVolumeSerialNumber &&
            info.nFileIndexHigh == other.info.nFileIndexHigh && info.nFileIndexLow == other.info.nFileIndexLow &&
            info.nFileSizeHigh == other.info.nFileSizeHigh && info.nFileSizeLow == other.info.nFileSizeLow &&
            times.LastWriteTime.QuadPart == other.times.LastWriteTime.QuadPart &&
            times.ChangeTime.QuadPart == other.times.ChangeTime.QuadPart;
    }
};

struct Pair
{
    Member txt, cin;
    bool valid = false;
    bool Read(LPCWSTR text, LPCWSTR table)
    {
        valid = txt.Read(text) && cin.Read(table) && (txt.exists || !cin.exists);
        return valid;
    }
    bool Matches(LPCWSTR text, LPCWSTR table) const
    {
        Pair current;
        return valid && current.Read(text, table) && current.txt == txt && current.cin == cin;
    }
};

// Use the same token boundaries for validation and the runtime table.
struct CustomRow
{
    const WCHAR *key, *keyEnd, *value, *end;
    bool Parse(const WCHAR* line, size_t length, bool relaxed)
    {
        key = line;
        end = line + length;
        while (key < end && iswspace(*key)) ++key;
        while (end > key && iswspace(end[-1])) --end;
        if (key == end) return true;
        keyEnd = key;
        while (keyEnd < end && !iswspace(*keyEnd)) ++keyEnd;
        value = keyEnd;
        while (value < end && iswspace(*value)) ++value;
        if (value == end) return false;
        if (!relaxed) {
            for (auto p = value; p < end; ++p)
                if (iswspace(*p)) return false;
        }
        return true;
    }
};

inline void AppendField(std::wstring& output, LPCWSTR start, LPCWSTR end)
{
    output += L'"';
    for (; start < end; ++start) {
        if (*start == L'"' || *start == L'\\') output += L'\\';
        output += *start;
    }
    output += L'"';
}

// Some file systems do not support a flush. Each other error means that the data is not safe.
inline bool Flush(HANDLE file)
{
    return FlushFileBuffers(file) || GetLastError() == ERROR_INVALID_FUNCTION || GetLastError() == ERROR_NOT_SUPPORTED;
}

// Without a transaction, path is a temporary file.
inline bool WriteDictionaryFile(HANDLE transaction, LPCWSTR path, LPCWSTR text, size_t length)
{
    if (length >= MAXDWORD / sizeof(WCHAR)) { SetLastError(ERROR_FILE_TOO_LARGE); return false; }
    HANDLE file = transaction ? CreateFileTransactedW(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_DELETE,
        nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr, transaction, nullptr, nullptr) :
        CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    const WCHAR bom = 0xFEFF;
    const DWORD size = DWORD(length * sizeof(WCHAR));
    DWORD written = 0;
    const auto write = [&](const void* data, DWORD bytes) {
        if (!WriteFile(file, data, bytes, &written, nullptr)) return false;
        if (written == bytes) return true;
        SetLastError(ERROR_WRITE_FAULT);
        return false;
    };
    if (write(&bom, sizeof(bom)) && write(text, size) && (transaction || Flush(file))) return CloseHandle(file) != FALSE;
    const DWORD error = GetLastError();
    CloseHandle(file);
    SetLastError(error);
    return false;
}

// A volume such as FAT32, or a redirected folder on a server, has no NTFS transactions.
inline bool TransactionsUnsupported(DWORD error, LPCWSTR path)
{
    switch (error)
    {
    case ERROR_TRANSACTIONS_UNSUPPORTED_REMOTE:
    case ERROR_TRANSACTIONAL_OPEN_NOT_ALLOWED:
    case ERROR_RM_NOT_ACTIVE:
    case ERROR_RM_METADATA_CORRUPT:
    case ERROR_NOT_SUPPORTED:
    case ERROR_CALL_NOT_IMPLEMENTED:
        return true;
    }
    // The error of another file system can have another number, but the volume tells if it has transactions.
    std::wstring folder(path);
    folder.erase(folder.find_last_of(L"\\/") == std::wstring::npos ? 0 : folder.find_last_of(L"\\/"));
    const HANDLE file = CreateFileW(folder.empty() ? L"." : folder.c_str(), FILE_READ_ATTRIBUTES,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD flags = 0;
    const bool known = GetVolumeInformationByHandleW(file, nullptr, 0, nullptr, nullptr, &flags, nullptr, 0) != FALSE;
    CloseHandle(file);
    return known && !(flags & FILE_SUPPORTS_TRANSACTIONS);
}

// The replacement of the pair without a transaction. The new files, copies of the old files, and a record are complete on the
// disk before the first original changes. The record has the size and the hash of the old and the new files. After an
// interruption, Recover completes the change, or it puts the old files back. The originals only change with a rename.
struct Content
{
    ULONGLONG exists = 0, size = 0, hash = 14695981039346656037ULL; // FNV-1a

    void Add(const void* data, size_t bytes)
    {
        exists = 1;
        size += bytes;
        for (size_t i = 0; i < bytes; ++i) hash = (hash ^ static_cast<const BYTE*>(data)[i]) * 1099511628211ULL;
    }
    // Return false if the state is not known.
    bool Read(const std::wstring& path)
    {
        *this = {};
        const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
        if (file == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_FILE_NOT_FOUND;
        std::vector<BYTE> buffer(1 << 16);
        DWORD count = 0;
        BOOL good;
        exists = 1;
        while ((good = ReadFile(file, buffer.data(), DWORD(buffer.size()), &count, nullptr)) != FALSE && count) Add(buffer.data(), count);
        const DWORD error = GetLastError();
        CloseHandle(file);
        SetLastError(error);
        return good != FALSE;
    }
    bool operator==(const Content& other) const { return exists == other.exists && size == other.size && hash == other.hash; }
};

struct Steps
{
    // 0 is the TXT, and 1 is the CIN.
    struct Record
    {
        char name[8];
        Content before[2], after[2];
        ULONGLONG check;

        ULONGLONG Check() const
        {
            Content content;
            content.Add(this, offsetof(Record, check));
            return content.hash;
        }
    };
    static constexpr char Name[9] = "DIMEPAIR";
    const std::wstring target[2], fresh[2], old[2], commit;

    Steps(LPCWSTR txt, LPCWSTR cin) : target{ txt, cin }, fresh{ target[0] + L".dime-new", target[1] + L".dime-new" },
        old{ target[0] + L".dime-old", target[1] + L".dime-old" }, commit(target[1] + L".dime-commit") {}

    bool Pending() const
    {
        for (const auto* path : { &commit, &fresh[0], &fresh[1], &old[0], &old[1] })
            if (GetFileAttributesW(path->c_str()) != INVALID_FILE_ATTRIBUTES) return true;
        return false;
    }
    // The record goes first. The other files have no meaning without it.
    bool Clean() const
    {
        if (!DeleteFileW(commit.c_str()) && GetLastError() != ERROR_FILE_NOT_FOUND) return false;
        for (const auto* path : { &fresh[0], &fresh[1], &old[0], &old[1] }) DeleteFileW(path->c_str());
        return true;
    }
    bool Fail() const
    {
        const DWORD error = GetLastError();
        Clean();
        SetLastError(error);
        return false;
    }

    bool ReadRecord(Record& record) const
    {
        const HANDLE file = CreateFileW(commit.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        if (file == INVALID_HANDLE_VALUE) return false;
        DWORD count = 0;
        const bool good = ReadFile(file, &record, sizeof(record), &count, nullptr) && count == sizeof(record);
        CloseHandle(file);
        return good && !memcmp(record.name, Name, sizeof(record.name)) && record.check == record.Check();
    }
    bool WriteRecord(Record& record) const
    {
        memcpy(record.name, Name, sizeof(record.name));
        record.check = record.Check();
        const HANDLE file = CreateFileW(commit.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) return false;
        DWORD count = 0;
        bool good = WriteFile(file, &record, sizeof(record), &count, nullptr) != FALSE;
        if (good && count != sizeof(record)) { SetLastError(ERROR_WRITE_FAULT); good = false; }
        good = good && Flush(file);
        const DWORD error = GetLastError();
        CloseHandle(file);
        SetLastError(error);
        return good;
    }

    // The state of each original. On FAT, a loss of power during a rename can also leave a missing file.
    bool Known(const Record& record, Content (&now)[2]) const
    {
        for (int i = 0; i < 2; ++i)
            if (!now[i].Read(target[i]) || (now[i].exists && !(now[i] == record.before[i]) && !(now[i] == record.after[i]))) return false;
        return true;
    }
    // Put the old files back.
    bool Undo(const Record& record) const
    {
        Content now[2], saved;
        if (!Known(record, now)) return false;
        for (int i = 0; i < 2; ++i)
        {
            if (now[i] == record.before[i]) continue;
            if (record.before[i].exists ? !saved.Read(old[i]) || !(saved == record.before[i]) || !ProfileFiles::Replace(old[i], target[i]) :
                !DeleteFileW(target[i].c_str())) return false;
        }
        return Clean();
    }

    // The caller has the lock. Return false if the pair needs another attempt, or if another program changed an original.
    // The originals and all temporary files then stay.
    bool Recover() const
    {
        if (!Pending()) return true;
        // A program in a sandbox can read the record, but it cannot change the files.
        const HANDLE file = CreateFileW(commit.c_str(), GENERIC_READ | DELETE, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        if (file == INVALID_HANDLE_VALUE && GetLastError() != ERROR_FILE_NOT_FOUND) return false;
        if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
        Record record;
        if (!ReadRecord(record)) return Clean();
        Content now[2], next[2];
        if (!Known(record, now)) return false;
        for (int i = 0; i < 2; ++i)
        {
            if (!next[i].Read(fresh[i])) return false;
            if (!(now[i] == record.after[i]) && !(next[i] == record.after[i])) return Undo(record);
        }
        for (int i = 0; i < 2; ++i)
            if (!(now[i] == record.after[i]) && !ProfileFiles::Replace(fresh[i], target[i])) return false;
        return Clean();
    }

    // A running DIME sees a new version only if its time or its size changes. The clock of FAT has steps of 2 seconds.
    static void NewTime(const std::wstring& path, const std::wstring& previous)
    {
        constexpr ULONGLONG step = 20000000;
        const auto before = ProfileFiles::Look(previous.c_str());
        for (const ULONGLONG more : { 1ULL, step })
        {
            const auto now = ProfileFiles::Look(path.c_str());
            if (!before.exists || now.written > before.written || before.written - now.written > step) return;
            const ULONGLONG time = before.written + more;
            const FILETIME written = { DWORD(time), DWORD(time >> 32) };
            const HANDLE file = CreateFileW(path.c_str(), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                nullptr, OPEN_EXISTING, 0, nullptr);
            if (file == INVALID_HANDLE_VALUE) return;
            SetFileTime(file, nullptr, nullptr, &written);
            CloseHandle(file);
        }
    }

    // The caller has the lock.
    bool Save(LPCWSTR text, size_t length, const std::wstring& table) const
    {
        if (!Clean()) return false;
        Record record{};
        const WCHAR bom = 0xFEFF;
        const struct { LPCWSTR text; size_t length; } parts[2] = { { text, length }, { table.data(), table.size() } };
        for (int i = 0; i < 2; ++i)
        {
            if (!record.before[i].Read(target[i])) return Fail();
            record.after[i].Add(&bom, sizeof(bom));
            record.after[i].Add(parts[i].text, parts[i].length * sizeof(WCHAR));
            Content written;
            if (!WriteDictionaryFile(nullptr, fresh[i].c_str(), parts[i].text, parts[i].length) || !written.Read(fresh[i])) return Fail();
            if (!(written == record.after[i])) { SetLastError(ERROR_WRITE_FAULT); return Fail(); }
            NewTime(fresh[i], target[i]);
            if (!record.before[i].exists) continue;
            Content copy;
            if (!CopyFileW(target[i].c_str(), old[i].c_str(), FALSE)) return Fail();
            SetFileAttributesW(old[i].c_str(), FILE_ATTRIBUTE_NORMAL);
            const HANDLE file = CreateFileW(old[i].c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
            if (file == INVALID_HANDLE_VALUE) return Fail();
            const bool good = Flush(file);
            const DWORD error = GetLastError();
            CloseHandle(file);
            SetLastError(error);
            if (!good || !copy.Read(old[i])) return Fail();
            if (!(copy == record.before[i])) { SetLastError(ERROR_WRITE_FAULT); return Fail(); }
        }
        if (!WriteRecord(record)) return Fail();
        for (int i = 0; i < 2; ++i)
            if (!ProfileFiles::Replace(fresh[i], target[i]))
            {
                const DWORD error = GetLastError();
                Undo(record);
                SetLastError(error);
                return false;
            }
        // Both files are new. A record that stays has no effect, because it describes this state.
        Clean();
        return true;
    }
};

// Complete or undo a save that was interrupted. Call it before the program reads one of the files.
inline bool RecoverPair(LPCWSTR txtPath, LPCWSTR cinPath)
{
    try
    {
        const Steps steps(txtPath, cinPath);
        if (!steps.Pending()) return true;
        const ProfileFiles::Lock lock;
        return lock.Owned() && steps.Recover();
    }
    catch (...) { return false; }
}
inline bool RecoverPair(LPCWSTR cinPath)
{
    WCHAR txt[MAX_PATH] = {};
    return SUCCEEDED(StringCchCopyW(txt, MAX_PATH, cinPath)) && PathRenameExtensionW(txt, L".txt") && RecoverPair(txt, cinPath);
}

inline bool Save(LPCWSTR txtPath, LPCWSTR cinPath, LPCWSTR text, size_t length,
    DWORD maxBytes, size_t* uncheckedComments = nullptr, bool legacyValidated = false, Pair* original = nullptr)
{
    if (uncheckedComments) *uncheckedComments = 0;
    if (!*txtPath || !*cinPath) { SetLastError(ERROR_BAD_PATHNAME); return false; }
    constexpr WCHAR footer[] = L"%chardef end\r\n";
    std::wstring table = L"%chardef begin\r\n";
    const auto end = text + length;
    for (auto p = text; p < end;) {
        const auto start = p;
        while (p < end && *p != L'\n') ++p;
        CustomRow row{};
        if (!row.Parse(start, p - start, legacyValidated || uncheckedComments != nullptr)) {
            if (!uncheckedComments) {
                SetLastError(ERROR_INVALID_DATA);
                return false;
            }
            // Keep lines without a value, such as %gen_inp, in unchecked imports.
            ++*uncheckedComments;
            table += L"# ";
            table.append(row.key, row.end);
            table += L"\r\n";
        } else if (row.key != row.end) {
            // Only spaces and tabs separate the two quoted fields in an unchecked import.
            auto separator = row.keyEnd;
            while (separator < row.value && (*separator == L' ' || *separator == L'\t')) ++separator;
            if (uncheckedComments && row.keyEnd - row.key > 2 && row.end - row.value > 2 &&
                row.keyEnd < row.value && separator == row.value &&
                *row.key == L'"' && row.keyEnd[-1] == L'"' &&
                *row.value == L'"' && row.end[-1] == L'"' &&
                !wmemchr(row.key + 1, L'"', row.keyEnd - row.key - 2) &&
                !wmemchr(row.value + 1, L'"', row.end - row.value - 2)) {
                ++row.key;
                --row.keyEnd;
                ++row.value;
                --row.end;
            }
            AppendField(table, row.key, row.keyEnd);
            table += L'\t';
            AppendField(table, row.value, row.end);
            table += L"\r\n";
        }
        // The terminator in the footer count accounts for the byte order mark.
        if (table.size() + _countof(footer) > maxBytes / sizeof(WCHAR)) {
            SetLastError(ERROR_FILE_TOO_LARGE);
            return false;
        }
        if (p < end) ++p;
    }
    table += footer;

    const ProfileFiles::Lock lock;
    if (!lock.Owned()) { SetLastError(ERROR_BUSY); return false; }
    const Steps steps(txtPath, cinPath);
    steps.Recover();
    if (original && !original->Matches(txtPath, cinPath)) {
        SetLastError(ERROR_REVISION_MISMATCH);
        return false;
    }
    HANDLE transaction = CreateTransaction(nullptr, nullptr, 0, 0, 0, 0, nullptr);
    // Without a transaction manager, no volume has transactions.
    bool saved = false, unsupported = transaction == INVALID_HANDLE_VALUE;
    DWORD error = GetLastError();
    if (!unsupported)
    {
        saved = WriteDictionaryFile(transaction, txtPath, text, length) &&
            WriteDictionaryFile(transaction, cinPath, table.data(), table.size()) &&
            CommitTransaction(transaction);
        error = GetLastError();
        if (!saved) RollbackTransaction(transaction);
        CloseHandle(transaction);
        unsupported = !saved && TransactionsUnsupported(error, txtPath);
        // This version is newer than each interrupted one.
        if (saved) steps.Clean();
    }
    if (unsupported)
    {
        saved = steps.Save(text, length, table);
        error = GetLastError();
    }
    if (saved && original) original->Read(txtPath, cinPath);
    SetLastError(error);
    return saved;
}

inline LPCWSTR FailureMessage()
{
    return L"無法一起儲存 TXT 和 CIN 檔案。請先將編輯內容匯出到其他檔案。\n"
        L"請確認設定資料夾所在的磁碟有足夠空間，而且兩個檔案都可以寫入，再重試。";
}
}
