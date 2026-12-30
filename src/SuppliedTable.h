#pragma once

#include <windows.h>
#include <wincrypt.h>
#include <shlwapi.h>
#include <string>
#include "DIMESettings/SuppliedTables.h"

enum class SuppliedTableSource
{
    None,
    Profile,
    Installed
};

inline SuppliedTableSource SelectSuppliedTableSource(bool profileExists, bool profileIsSupplied, bool installedExists)
{
    if (profileExists && !profileIsSupplied) return SuppliedTableSource::Profile;
    if (installedExists) return SuppliedTableSource::Installed;
    if (profileExists) return SuppliedTableSource::Profile;
    return SuppliedTableSource::None;
}

inline bool IsSuppliedTableHash(LPCWSTR value)
{
    for (const auto* supplied : SUPPLIED_TABLES)
        if (wcscmp(value, supplied) == 0) return true;
    return false;
}

inline bool IsSuppliedTableContent(const std::string& content)
{
    HCRYPTPROV provider = 0;
    HCRYPTHASH hash = 0;
    BYTE value[32] = {};
    DWORD length = sizeof(value);
    bool good = false;
    if (CryptAcquireContextW(&provider, nullptr, nullptr, PROV_RSA_AES, CRYPT_VERIFYCONTEXT) &&
        CryptCreateHash(provider, CALG_SHA_256, 0, 0, &hash) &&
        content.size() <= MAXDWORD &&
        CryptHashData(hash, reinterpret_cast<const BYTE*>(content.data()), static_cast<DWORD>(content.size()), 0) &&
        CryptGetHashParam(hash, HP_HASHVAL, value, &length, 0) && length == sizeof(value))
    {
        const wchar_t digits[] = L"0123456789abcdef";
        wchar_t text[65] = {};
        for (size_t i = 0; i < sizeof(value); ++i)
        {
            text[i * 2] = digits[value[i] >> 4];
            text[i * 2 + 1] = digits[value[i] & 0x0f];
        }
        good = IsSuppliedTableHash(text);
    }
    if (hash) CryptDestroyHash(hash);
    if (provider) CryptReleaseContext(provider, 0);
    return good;
}

inline bool IsSuppliedTableFile(LPCWSTR path)
{
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size = {};
    if (!GetFileSizeEx(file, &size) || size.QuadPart < 0 || size.QuadPart > 100 * 1024 * 1024)
    {
        CloseHandle(file);
        return false;
    }
    std::string content(static_cast<size_t>(size.QuadPart), '\0');
    size_t offset = 0;
    while (offset < content.size())
    {
        DWORD read = 0;
        const DWORD request = static_cast<DWORD>((content.size() - offset) > MAXDWORD ? MAXDWORD : content.size() - offset);
        if (!ReadFile(file, &content[offset], request, &read, nullptr) || read == 0)
        {
            CloseHandle(file);
            return false;
        }
        offset += read;
    }
    CloseHandle(file);
    return IsSuppliedTableContent(content);
}


class SuppliedFileCheck
{
public:
    bool Check(LPCWSTR path, bool (*validate)(LPCWSTR))
    {
        WIN32_FILE_ATTRIBUTE_DATA data = {};
        if (!GetFileAttributesExW(path, GetFileExInfoStandard, &data) ||
            (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
        {
            _path.clear();
            return false;
        }

        if (_path == path && _data.nFileSizeHigh == data.nFileSizeHigh &&
            _data.nFileSizeLow == data.nFileSizeLow &&
            CompareFileTime(&_data.ftCreationTime, &data.ftCreationTime) == 0 &&
            CompareFileTime(&_data.ftLastWriteTime, &data.ftLastWriteTime) == 0)
            return _result;

        _path = path;
        _data = data;
        _result = validate(path);
        return _result;
    }

private:
    std::wstring _path;
    WIN32_FILE_ATTRIBUTE_DATA _data = {};
    bool _result = false;
};

inline SuppliedTableSource SelectConversionTableSource(LPCWSTR profile, LPCWSTR installed)
{
    const bool profileExists = PathFileExistsW(profile) != FALSE;
    const bool installedExists = PathFileExistsW(installed) != FALSE;
    static thread_local SuppliedFileCheck profileCheck;
    return SelectSuppliedTableSource(profileExists,
        profileExists && installedExists && profileCheck.Check(profile, IsSuppliedTableFile), installedExists);
}

enum class PhraseTableSource
{
    None,
    User,
    Program,
    Windows
};

inline PhraseTableSource SelectPhraseTableSource(bool userExists, bool programIsUsable, bool windowsIsUsable)
{
    if (userExists) return PhraseTableSource::User;
    if (programIsUsable) return PhraseTableSource::Program;
    if (windowsIsUsable) return PhraseTableSource::Windows;
    return PhraseTableSource::None;
}

inline bool IsUsablePhraseTable(LPCWSTR path)
{
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size = {};
    if (!GetFileSizeEx(file, &size) || size.QuadPart < 6 || size.QuadPart > 100 * 1024 * 1024 ||
        (size.QuadPart & 1) != 0)
    {
        CloseHandle(file);
        return false;
    }
    std::wstring text(static_cast<size_t>(size.QuadPart / sizeof(WCHAR)), L'\0');
    DWORD read = 0;
    const bool readOk = ReadFile(file, &text[0], static_cast<DWORD>(size.QuadPart), &read, nullptr) && read == size.QuadPart;
    CloseHandle(file);
    if (!readOk || text[0] != 0xfeff) return false;
    bool inCodeSection = false;
    bool hasEntry = false;
    for (size_t start = 1; start < text.size();)
    {
        const size_t next = text.find(L'\n', start);
        size_t end = next == std::wstring::npos ? text.size() : next;
        if (end > start && text[end - 1] == L'\r') --end;

        if (text.compare(start, end - start, L"%chardef begin") == 0) inCodeSection = true;
        else if (inCodeSection && text.compare(start, end - start, L"%chardef end") == 0)
            return hasEntry;
        else if (inCodeSection && end > start && text[start] != L'#' && text[start] != L'%')
        {
            const size_t tab = text.find(L'\t', start);
            if (tab != std::wstring::npos && tab > start && tab + 1 < end) hasEntry = true;
        }
        if (next == std::wstring::npos) break;
        start = next + 1;
    }
    return false;
}

inline PhraseTableSource SelectPhraseTableSource(LPCWSTR user, LPCWSTR program, bool windowsIsUsable)
{
    const bool userExists = PathFileExistsW(user) != FALSE;
    static thread_local SuppliedFileCheck programCheck;
    return SelectPhraseTableSource(userExists,
        !userExists && programCheck.Check(program, IsUsablePhraseTable), windowsIsUsable);
}
