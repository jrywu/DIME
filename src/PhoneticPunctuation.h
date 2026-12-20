#pragma once
#include <windows.h>
#include "File.h"
#include "TableDictionaryEngine.h"

// 只轉換 UTF-8 編碼。字根與候選字由共用的 CIN 引擎讀取。
class PhoneticPunctuation final : public CFile
{
public:
    explicit PhoneticPunctuation(const std::wstring& file, LCID locale)
        : dictionary(locale, this, DICTIONARY_TYPE::CIN_DICTIONARY)
    {
        HANDLE h = ::CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) return;
        const DWORD size = ::GetFileSize(h, nullptr);
        DWORD bytes = 0;
        std::string data;
        try { if (size && size <= 256 * 1024) data.resize(size); }
        catch (...) { CloseHandle(h); return; }
        const bool ok = !data.empty() && ReadFile(h, &data[0], size, &bytes, nullptr) && bytes == size;
        CloseHandle(h);
        if (!ok) return;
        int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, data.data(), int(size), nullptr, 0);
        if (!length) return;
        auto text = new (std::nothrow) WCHAR[length + 1]();
        if (!text) return;
        _pReadBuffer = text;
        if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, data.data(), int(size), text, length)) return;
        if (text[0] == 0xfeff)
        {
            memmove(text, text + 1, sizeof(WCHAR) * length);
            --length;
        }
        _fileSize = length * sizeof(WCHAR);
        dictionary.ParseConfig(IME_MODE::IME_MODE_PHONETIC);
    }

    ~PhoneticPunctuation() override
    {
        for (auto& entry : *dictionary.GetRadicalMap()) delete[] entry.second;
    }

    const WCHAR* GetReadBufferPointer(BOOL* changed = nullptr) override
    {
        if (changed) *changed = FALSE;
        return _pReadBuffer;
    }

    void merge(const _T_RadicalMap& main)
    {
        // 保留主碼表的字根。兩份原始碼表各自管理字串的生命週期。
        radicals = main;
        extra.clear();
        for (const auto& entry : *dictionary.GetRadicalMap())
            if (radicals.insert(entry).second) extra.insert(entry);
    }

    bool contains(WCHAR key) const { return extra.count(key) != 0; }

    void collect(WCHAR key, bool eten, CDIMEArray<CCandidateListItem>* list)
    {
        if (!list || !contains(key) || list->Count()) return;
        // 倚天鍵盤先查附加 e 的輸入碼，再查兩種鍵盤共用的輸入碼。
        WCHAR code[] = {key, L'e', 0};
        CStringRange range;
        if (eten) dictionary.CollectWord(&range.Set(code, 2), list);
        if (!list->Count()) dictionary.CollectWord(&range.Set(code, 1), list);
        for (UINT i = 0; i < list->Count(); ++i)
            list->GetAt(i)->_FindKeyCode.Clear();
    }

    _T_RadicalMap radicals;
private:
    _T_RadicalMap extra;
    CTableDictionaryEngine dictionary;
};
