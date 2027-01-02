#pragma once
// Save a file without damage to the old one: write a new file in the same folder,
// and replace the old file only after every write and the close succeeded.
#include <windows.h>
#include <string>

namespace SafeFile
{
    // Shown when a save or an export fails.
    constexpr const wchar_t* FailureMessage =
        L"儲存失敗，原本的檔案沒有變更。\n請確認磁碟還有空間，而且這個檔案可以寫入，然後再試一次。";
    // Shown when the TXT file is saved but the CIN table is not.
    constexpr const wchar_t* TableFailureMessage =
        L"文字檔已儲存，但是詞庫沒有更新，DIME 仍使用原本的詞庫。\n請確認磁碟還有空間，而且詞庫檔案可以寫入，然後再儲存一次。";

    // write(newPath) must create the new file and return true only if all of it is on the disk.
    template <class Write>
    bool Replace(const wchar_t* path, Write write)
    {
        const std::wstring suffix = std::to_wstring(GetCurrentProcessId());
        const std::wstring fresh = path + (L".new" + suffix), old = path + (L".old" + suffix);
        if (!write(fresh.c_str()))
        {
            const DWORD error = GetLastError();
            DeleteFileW(fresh.c_str());
            SetLastError(error);
            return false;
        }
        // ReplaceFileW keeps the permissions and the attributes of the old file.
        if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES && GetLastError() == ERROR_FILE_NOT_FOUND)
        {
            if (MoveFileExW(fresh.c_str(), path, MOVEFILE_WRITE_THROUGH)) return true;
        }
        else if (ReplaceFileW(path, fresh.c_str(), old.c_str(), 0, nullptr, nullptr))
        {
            DeleteFileW(old.c_str());
            return true;
        }
        const DWORD error = GetLastError();
        // Only in this case the old file has the backup name.
        if (error == ERROR_UNABLE_TO_MOVE_REPLACEMENT_2) MoveFileExW(old.c_str(), path, MOVEFILE_WRITE_THROUGH);
        DeleteFileW(fresh.c_str());
        SetLastError(error);
        return false;
    }

    // Some file systems do not support a flush. Each other error means that the data is not safe.
    inline bool Flush(HANDLE file)
    {
        return FlushFileBuffers(file) || GetLastError() == ERROR_INVALID_FUNCTION || GetLastError() == ERROR_NOT_SUPPORTED;
    }

    // Save text as UTF-16LE with one byte order mark.
    inline bool WriteUtf16(const wchar_t* path, const wchar_t* text, size_t length)
    {
        if (length >= MAXDWORD / sizeof(wchar_t)) { SetLastError(ERROR_FILE_TOO_LARGE); return false; }
        return Replace(path, [&](const wchar_t* fresh) {
            HANDLE file = CreateFileW(fresh, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (file == INVALID_HANDLE_VALUE) return false;
            const auto writeAll = [&](const void* data, DWORD bytes) {
                DWORD written = 0;
                if (!WriteFile(file, data, bytes, &written, nullptr)) return false;
                if (written == bytes) return true;
                SetLastError(ERROR_WRITE_FAULT);
                return false;
            };
            const wchar_t bom = 0xFEFF;
            bool good = ((length && text[0] == bom) || writeAll(&bom, sizeof(bom))) &&
                writeAll(text, static_cast<DWORD>(length * sizeof(wchar_t))) && Flush(file);
            const DWORD error = GetLastError();
            if (!CloseHandle(file)) return false;
            SetLastError(error);
            return good;
        });
    }

    // Copy a file over another one, for an export.
    inline bool Copy(const wchar_t* from, const wchar_t* to)
    {
        return Replace(to, [&](const wchar_t* fresh) {
            if (!CopyFileW(from, fresh, FALSE)) return false;
            HANDLE file = CreateFileW(fresh, GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
            if (file == INVALID_HANDLE_VALUE) return false;
            const bool good = Flush(file);
            const DWORD error = GetLastError();
            if (!CloseHandle(file)) return false;
            SetLastError(error);
            return good;
        });
    }
}
