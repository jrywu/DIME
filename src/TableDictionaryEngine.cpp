/* DIME IME for Windows 7/8/10/11

BSD 3-Clause License

Copyright (c) 2022, Jeremy Wu
All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice, this
   list of conditions and the following disclaimer.

2. Redistributions in binary form must reproduce the above copyright notice,
   this list of conditions and the following disclaimer in the documentation
   and/or other materials provided with the distribution.

3. Neither the name of the copyright holder nor the names of its
   contributors may be used to endorse or promote products derived from
   this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
*/


#include "Private.h"
#include "TableDictionaryEngine.h"
#include "DictionarySearch.h"
#include <algorithm>
#include <deque>
#include <limits>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include "DIME.h"
#include "TableDatabase.h"
#ifdef DIME_RUST_STORE
#include "SmartSelection.h"
#include "rust/include/lime_files.h"
#endif


CTableDictionaryEngine::CTableDictionaryEngine(LCID locale, _In_ CFile *pDictionaryFile, _In_ DICTIONARY_TYPE dictionaryType )
{
	_locale = locale;
    _pDictionaryFile = pDictionaryFile;
	_searchSection = SEARCH_SECTION::SEARCH_SECTION_TEXT;
	_dictionaryType = dictionaryType;

	_pRadicalMap = new _T_RadicalMap();

	// initialize _pRadicalIndexMap if the dictionary is in cin format
	_pRadicalIndexMap = (dictionaryType == DICTIONARY_TYPE::CIN_DICTIONARY) ? new _T_RadicalIndexMap() : nullptr;

	_sortedCIN = FALSE;

	if(dictionaryType == DICTIONARY_TYPE::TTS_DICTIONARY || dictionaryType == DICTIONARY_TYPE::INI_DICTIONARY)
		_keywordDelimiter = '=';
	else if (dictionaryType == DICTIONARY_TYPE::CIN_DICTIONARY)
		_keywordDelimiter = '\t';
	else if (dictionaryType == DICTIONARY_TYPE::LIME_DICTIONARY)
		_keywordDelimiter = '|';
}


//+---------------------------------------------------------------------------
//
// CollectWord
//
//----------------------------------------------------------------------------

VOID CTableDictionaryEngine::CollectWord(_In_ CStringRange *pKeyCode, _Inout_ CDIMEArray<CStringRange> *pWordStrings)
{
    if ((_supplied || _hasDayiShortcuts || IsCangjieTable()) && SearchesText())
    {
        CDIMEArray<CCandidateListItem> candidates;
        CollectWord(pKeyCode, &candidates);
        for (UINT i = 0; i < candidates.Count(); ++i)
            if (auto* word = pWordStrings->Append()) *word = candidates.GetAt(i)->_ItemString;
        return;
    }
    CDictionaryResult* pdret = nullptr;
	CDictionarySearch dshSearch(_locale, _pDictionaryFile, pKeyCode, _keywordDelimiter);

	if(_dictionaryType == DICTIONARY_TYPE::TTS_DICTIONARY)
		dshSearch.SetSearchSection(_searchSection);

    while (dshSearch.FindPhrase(&pdret))
    {
        for (UINT index = 0; index < pdret->_FindPhraseList.Count(); index++)
        {
            CStringRange* pPhrase = nullptr;
            pPhrase = pWordStrings->Append();
            if (pPhrase)
            {
                *pPhrase = *pdret->_FindPhraseList.GetAt(index);
            }
        }

        delete pdret;
        pdret = nullptr;
    }
}

VOID CTableDictionaryEngine::CollectWord(_In_ CStringRange *pKeyCode, _Inout_ CDIMEArray<CCandidateListItem> *pItemList)
{
    const UINT firstMain = pItemList->Count();
    std::vector<DayiRow> rows;
    if (SearchesText() && FindDayiRows(DayiSearch::Exact, *pKeyCode, rows))
    {
        for (const auto& row : rows)
            if (auto* item = pItemList->Append()) { item->_ItemString = row.word; item->_FindKeyCode = row.code; }
        AppendDayiShortcuts(*pKeyCode, pItemList, firstMain);
        return;
    }
    if (auto* table = Fallback()) return table->CollectWord(pKeyCode, pItemList);
    PrepareScan();
    CDictionaryResult* pdret = nullptr;
    CDictionarySearch dshSearch(_locale, _pDictionaryFile, pKeyCode, _keywordDelimiter);

	if(_dictionaryType == DICTIONARY_TYPE::TTS_DICTIONARY)
		dshSearch.SetSearchSection(_searchSection);

	if (_sortedCIN)
	{
		WCHAR initial = towupper(*pKeyCode->Get());
		_T_RadicalIndexMap::iterator it = _pRadicalIndexMap->find(initial);
		if (it != _pRadicalIndexMap->end())
		{
			dshSearch.setSearchOffset(it->second);
		}
	}

    while (dshSearch.FindPhrase(&pdret))
    {
		if (_sortedCIN && pdret->_FindPhraseList.Count()) dshSearch.setSortedSearchResultFound(TRUE);

        for (UINT iIndex = 0; iIndex < pdret->_FindPhraseList.Count(); iIndex++)
        {
            CCandidateListItem* pLI = nullptr;
            pLI = pItemList->Append();
            if (pLI)
            {
                pLI->_ItemString.Set(*pdret->_FindPhraseList.GetAt(iIndex));
                pLI->_FindKeyCode.Set(pdret->_FindKeyCode.Get(), pdret->_FindKeyCode.GetLength());
            }
        }

        delete pdret;
        pdret = nullptr;
    }
    AppendDayiShortcuts(*pKeyCode, pItemList, firstMain);
}

//+---------------------------------------------------------------------------
//
// CollectWordForWildcard
//
//----------------------------------------------------------------------------

namespace
{
// CDictionarySearch 每找到一列就檢查一次檔案時間。讀取整個檔案時，只在開始時檢查。source 保留內容。
class LoadedTable final : public CFile
{
public:
	explicit LoadedTable(CFile& source)
	{
		_pReadBuffer = source.GetReadBufferPointer();
		_fileSize = source.GetFileSize();
	}
	~LoadedTable() { _pReadBuffer = nullptr; }
	_Ret_maybenull_
	const WCHAR* GetReadBufferPointer(_Inout_opt_ BOOL* fileReloaded = nullptr) override
	{
		if (fileReloaded) *fileReloaded = FALSE;
		return _pReadBuffer;
	}
};
}

// 每次查詢只讀取一次字頻表。逐字搜尋檔案時，每個候選字都要掃描整個檔案。
std::unordered_map<std::wstring, int> CTableDictionaryEngine::ReadFrequencies()
{
	std::unordered_map<std::wstring, int> frequencies;
	PrepareScan();
	CStringRange all;
	all.Set(L"*", 1);
	if (!_pDictionaryFile) return frequencies;
	LoadedTable table(*_pDictionaryFile);
	if (!table.LoadedText()) return frequencies;
	CDictionarySearch search(_locale, &table, &all, _keywordDelimiter);
	if (_dictionaryType == DICTIONARY_TYPE::TTS_DICTIONARY) search.SetSearchSection(_searchSection);
	CDictionaryResult* result = nullptr;
	while (search.FindPhraseForWildcard(&result))
	{
		const std::unique_ptr<CDictionaryResult> row(result);
		result = nullptr;
		const std::wstring word(row->_FindKeyCode.Get(), row->_FindKeyCode.GetLength());
		for (UINT i = 0; i < row->_FindPhraseList.Count(); ++i)
		{
			// 有多列的字沒有字頻，和 FindCharacter 的規則相同。
			const auto added = frequencies.emplace(word, _wtoi(row->_FindPhraseList.GetAt(i)->Get()));
			if (!added.second) added.first->second = 0;
		}
	}
	return frequencies;
}

static void SetWordFrequency(CCandidateListItem* item, bool sorted, const std::unordered_map<std::wstring, int>& frequencies)
{
	if (!sorted) return;
	// lime-core 使用相同的規則：詞語的分數是 1，沒有字頻的字是 0。
	const CStringRange& word = item->_ItemString;
	const DWORD_PTR length = word.GetLength();
	if (length > 2 || (length == 2 && !IS_SURROGATE_PAIR(word.Get()[0], word.Get()[1]))) item->_WordFrequency = 1;
	else
	{
		const auto found = length ? frequencies.find(std::wstring(word.Get(), length)) : frequencies.end();
		item->_WordFrequency = found == frequencies.end() ? 0 : found->second;
	}
}

bool CTableDictionaryEngine::FindCharacter(const CStringRange& key, CStringRange& value)
{
	CStringRange code = key;
	CDIMEArray<CCandidateListItem> items;
	CollectWord(&code, &items);
	UINT found = 0;
	for (UINT i = 0; i < items.Count(); ++i)
	{
		const CCandidateListItem& item = *items.GetAt(i);
		if (item._FindKeyCode.GetLength() != key.GetLength() || wmemcmp(item._FindKeyCode.Get(), key.Get(), key.GetLength()) != 0) continue;
		value = item._ItemString;
		++found;
	}
	return found == 1;
}

VOID CTableDictionaryEngine::CollectWordForWildcard(_In_ CStringRange *pKeyCode, _Inout_ CDIMEArray<CCandidateListItem> *pItemList, _In_opt_ CTableDictionaryEngine* wordFreqTableDictionaryEngine, bool commonFirst)
{
    if (IsCangjieTable()) wordFreqTableDictionaryEngine = nullptr;
    std::vector<DayiRow> rows;
    if (SearchesText() && FindDayiRows(DayiSearch::Pattern, *pKeyCode, rows, commonFirst))
    {
        // 和下方掃描檔案的規則相同，只有字元完全相同才算重複。
        const auto frequencies = wordFreqTableDictionaryEngine ? wordFreqTableDictionaryEngine->ReadFrequencies() : std::unordered_map<std::wstring, int>();
        std::unordered_set<std::wstring> seen;
        auto add = [&](const CStringRange& word) {
            return seen.insert(word.GetLength() ? std::wstring(word.Get(), word.GetLength()) : std::wstring()).second;
        };
        for (UINT i = 0; i < pItemList->Count(); ++i) add(pItemList->GetAt(i)->_ItemString);
        for (const auto& row : rows)
        {
            if (!add(row.word)) continue;
            auto* item = pItemList->Append();
            if (!item) return;
            item->_ItemString = row.word;
            item->_FindKeyCode = row.code;
            SetWordFrequency(item, wordFreqTableDictionaryEngine != nullptr, frequencies);
        }
        return;
    }
    if (auto* table = Fallback()) return table->CollectWordForWildcard(pKeyCode, pItemList, wordFreqTableDictionaryEngine);
    const auto frequencies = wordFreqTableDictionaryEngine ? wordFreqTableDictionaryEngine->ReadFrequencies() : std::unordered_map<std::wstring, int>();
    PrepareScan();
    CDictionaryResult* pdret = nullptr;
    CDictionarySearch dshSearch(_locale, _pDictionaryFile, pKeyCode, _keywordDelimiter);
	
	BOOL dupped = FALSE;

	
	if(_dictionaryType == DICTIONARY_TYPE::TTS_DICTIONARY)
		dshSearch.SetSearchSection(_searchSection);

    while (dshSearch.FindPhraseForWildcard(&pdret))
    {
		dupped = FALSE;
        for (UINT iIndex = 0; iIndex < pdret->_FindPhraseList.Count(); iIndex++)
        {
			//check if the itemText is dupped.
			for (UINT i = 0; i < pItemList->Count(); i++)
			{
				// Compare the exact characters. CompareString treats some distinct characters,
				// such as U+9F9C and U+F907, as equal.
				const auto& item = pItemList->GetAt(i)->_ItemString;
				const auto* found = pdret->_FindPhraseList.GetAt(iIndex);
				if (item.GetLength() == found->GetLength() && wmemcmp(item.Get(), found->Get(), item.GetLength()) == 0)
				{
					dupped = TRUE;
					break;
				}
			}


			if (!dupped)
			{
				CCandidateListItem* pLI = nullptr;
				pLI = pItemList->Append();
				if (pLI)
				{
					pLI->_ItemString.Set(*pdret->_FindPhraseList.GetAt(iIndex));
					pLI->_FindKeyCode.Set(pdret->_FindKeyCode.Get(), pdret->_FindKeyCode.GetLength());
					SetWordFrequency(pLI, wordFreqTableDictionaryEngine != nullptr, frequencies);

				}
			}
        }

        delete pdret;
        pdret = nullptr;
    }
}

//+---------------------------------------------------------------------------
//
// CollectWordFromConvertedStringForWildcard
//
//----------------------------------------------------------------------------

VOID CTableDictionaryEngine::CollectWordFromConvertedStringForWildcard(_In_ CStringRange *pString, _Inout_ CDIMEArray<CCandidateListItem> *pItemList)
{
    // 目前沒有呼叫端。這個查詢仍然掃描檔案。
    if (auto* table = Fallback()) return table->CollectWordFromConvertedStringForWildcard(pString, pItemList);
    PrepareScan();
    CDictionaryResult* pdret = nullptr;
	CDictionarySearch dshSearch(_locale, _pDictionaryFile, pString, _keywordDelimiter);

	if(_dictionaryType == DICTIONARY_TYPE::TTS_DICTIONARY)
		dshSearch.SetSearchSection(_searchSection);

    while (dshSearch.FindConvertedStringForWildcard(&pdret)) // TAIL ALL CHAR MATCH
    {
        for (UINT index = 0; index < pdret->_FindPhraseList.Count(); index++)
        {
            CCandidateListItem* pLI = nullptr;
            pLI = pItemList->Append();
            if (pLI)
            {
                pLI->_ItemString.Set(*pdret->_FindPhraseList.GetAt(index));
                pLI->_FindKeyCode.Set(pdret->_FindKeyCode.Get(), pdret->_FindKeyCode.GetLength());
            }
        }

        delete pdret;
        pdret = nullptr;
    }
}

//+---------------------------------------------------------------------------
//
// CollectWordFromConvertedString
//
//----------------------------------------------------------------------------

VOID CTableDictionaryEngine::CollectWordFromConvertedString(_In_ CStringRange *pString, _Inout_ CDIMEArray<CCandidateListItem> *pItemList)
{
    std::vector<DayiRow> rows;
    if (SearchesText() && FindDayiRows(DayiSearch::Word, *pString, rows))
    {
        for (const auto& row : rows)
            if (auto* item = pItemList->Append()) { item->_ItemString = row.word; item->_FindKeyCode = row.code; }
        return;
    }
    if (auto* table = Fallback()) return table->CollectWordFromConvertedString(pString, pItemList);
    PrepareScan();
    CDictionaryResult* pdret = nullptr;
    CDictionarySearch dshSearch(_locale, _pDictionaryFile, pString, _keywordDelimiter);
	
	if(_dictionaryType == DICTIONARY_TYPE::TTS_DICTIONARY)
		dshSearch.SetSearchSection(_searchSection);

    while (dshSearch.FindConvertedString(&pdret)) // TAIL ALL CHAR MATCH
    {
        for (UINT index = 0; index < pdret->_FindPhraseList.Count(); index++)
        {
            CCandidateListItem* pLI = nullptr;
            pLI = pItemList->Append();
            if (pLI)
            {
                pLI->_ItemString.Set(*pdret->_FindPhraseList.GetAt(index));
                pLI->_FindKeyCode.Set(pdret->_FindKeyCode.Get(), pdret->_FindKeyCode.GetLength());
            }
        }

        delete pdret;
        pdret = nullptr;
    }
	
}

// 依碼表順序列出每個三碼簡碼。
template<class Visit>
void CTableDictionaryEngine::ScanDayiShortcuts(Visit visit) const
{
    const WCHAR* cursor = _pDictionaryFile->LoadedText();
    if (!cursor) return;
    const WCHAR* end = cursor + _pDictionaryFile->GetFileSize() / sizeof(WCHAR);
    bool inText = false;
    while (cursor < end)
    {
        const WCHAR* line = cursor;
        while (cursor < end && *cursor != L'\n') ++cursor;
        size_t length = cursor - line;
        if (cursor < end) ++cursor;
        if (length && line[length - 1] == L'\r') --length;
        if (length && line[0] == L'[')
        {
            if (inText) break;
            inText = length == 6 && _wcsnicmp(line, L"[Text]", 6) == 0;
            continue;
        }
        // Windows TTS 的四碼單字格式為 "ABCD"="字"。只取常用字的第一、二、四碼。
        if (!inText || length != 10 || line[0] != L'"' || wmemcmp(line + 5, L"\"=\"", 3) != 0 ||
            line[9] != L'"')
            continue;
        const WCHAR key[] = { line[1], line[2], line[4] };
        visit(key, line[8]);
    }
}

// 碼表使用 ASCII 字碼。LIME 的字碼使用小寫，Windows TTS 碼表使用大寫。
static bool DayiCode(const WCHAR* text, size_t length, std::wstring& code)
{
    code.assign(text ? text : L"", text ? length : 0);
    for (auto& ch : code)
    {
        if (ch == 0 || ch > 0x7E) return false;
        if (ch >= L'A' && ch <= L'Z') ch += L'a' - L'A';
    }
    return true;
}

#ifdef DIME_RUST_STORE
namespace
{
    // 匯入時逐行解析已載入的內容，不在每一行檢查檔案是否更新。
    class LoadedFile final : public CFile
    {
    public:
        LoadedFile(const WCHAR* text, DWORD_PTR size) { _pReadBuffer = text; _fileSize = size; }
        ~LoadedFile() { _pReadBuffer = nullptr; }
        const WCHAR* GetReadBufferPointer(_Inout_opt_ BOOL* fileReloaded = nullptr) override
        {
            if (fileReloaded) *fileReloaded = FALSE;
            return _pReadBuffer;
        }
    };
}

// 依來源順序列出 [Text] 的每一筆對應。遇到 lime.db 不能保存的字碼時回傳 false。
template<class Visit>
bool CTableDictionaryEngine::ScanDayiRows(const WCHAR* text, Visit visit) const
{
    LoadedFile loaded(text, _pDictionaryFile->GetFileSize());
    CStringRange all;
    CDictionarySearch search(_locale, &loaded, &all.Set(L"*", 1), _keywordDelimiter);
    std::wstring code;
    for (CDictionaryResult* found = nullptr; search.FindPhraseForWildcard(&found);)
    {
        std::unique_ptr<CDictionaryResult> result(found);
        const auto& key = result->_FindKeyCode;
        if (result->_FindPhraseList.Count() != 1 || !key.GetLength() ||
            !DayiCode(key.Get(), key.GetLength(), code)) return false;
        // 資料庫不保存大小寫。含小寫字母或萬用字元的字碼繼續使用檔案。
        for (DWORD_PTR i = 0; i < key.GetLength(); ++i)
            if (key.Get()[i] != static_cast<WCHAR>(towupper(key.Get()[i])) || wcschr(L"*?", key.Get()[i])) return false;
        const auto& word = *result->_FindPhraseList.GetAt(0);
        if (!word.GetLength() || wmemchr(word.Get(), 0, word.GetLength())) return false;
        visit(code, word);
    }
    return true;
}

LimeStore::DayiTwoKeyTable* CTableDictionaryEngine::BuildDayiTwoKeys()
{
    const WCHAR* text = _pDictionaryFile->FullText();
    if (!text) return nullptr;
    // FullText 的內容在 ReleaseMappings 之前有效。字碼另外保存成小寫。
    std::deque<std::wstring> codes;
    std::vector<LimeStore::Pair> rows;
    LimeStore::DayiTwoKeyTable* table = nullptr;
    if (ScanDayiRows(text, [&](const std::wstring& code, const CStringRange& word) {
        codes.push_back(code);
        rows.push_back({{codes.back().data(), codes.back().size()}, {word.Get(), word.GetLength()}});
    }) && !rows.empty()) table = LimeStore::lime_dayi2_table(rows.data(), rows.size());
    _pDictionaryFile->ReleaseMappings();
    return table;
}
#endif

bool CTableDictionaryEngine::DayiCurrent() const
{
    // 刪除檔案後繼續使用資料庫。檔案內容改變後，lime.db 的碼表就不是目前的版本。
    if (!_dayiModel || _pDictionaryFile->Modified() != _dayiModified) return false;
    struct _stat64 status;
    return _wstat64(_pDictionaryFile->GetFileName(), &status) != 0 || status.st_mtime == _dayiModified;
}

bool CTableDictionaryEngine::PrepareDayiTable(bool build)
{
#ifdef DIME_RUST_STORE
    if (!_hasDayiShortcuts || _dayiMain) return false;
    if (!_dayiFailed && DayiCurrent())
    {
        _pDictionaryFile->ReleaseMappings();
        return true;
    }
    _dayiModel.reset();
    _dayiFailed = false;
    try
    {
        // 沙箱不能讀取個人詞庫。Phrase.db 改名前不佔用檔案，也不加入碼表。
        if (Smart::inAppContainer()) return false;
        const std::wstring directory = Smart::directory(L"LOCALAPPDATA");
        bool legacy = false;
        if (directory.empty()) return false;
        const std::wstring path = Smart::profileDatabase(directory, legacy);
        if (legacy || (!build && GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES)) return false;

        const WCHAR* text = _pDictionaryFile->FullText();
        if (!text) return false;
        // 版本包含匯入規則和來源內容。任一項改變時重新匯入。
        const size_t size = _pDictionaryFile->GetFileSize() / sizeof(WCHAR);
        unsigned long long hash = 14695981039346656037ull;
        for (size_t i = 0; i < size; ++i) hash = (hash ^ text[i]) * 1099511628211ull;
        WCHAR version[64];
        if (FAILED(StringCchPrintfW(version, ARRAYSIZE(version), L"dime-dayi-%u-%zu-%016llx", DayiRule, size, hash))) return false;
        if (_dayiRejected == version) return false;

        // 反查只讀取現有的碼表。
        auto model = build ? std::make_shared<Smart::Model>() : std::make_shared<Smart::Model>(path, std::wstring(), true);
        if (!*model) return false;
        const int state = model->dayiState(version);
        if (state < 0 || (state == 0 && !build)) return false;
        if (state == 0)
        {
            // 使用原有的解析器列出每一筆對應，匯入結果和掃描檔案相同。
            Smart::Pairs rows;
            std::unordered_set<std::wstring> known;
            std::wstring code;
            if (!ScanDayiRows(text, [&](const std::wstring& key, const CStringRange& word) {
                rows.emplace_back(key, std::wstring(word.Get(), word.GetLength()));
                known.insert(key + L'\t' + rows.back().second);
            }))
            {
                _dayiRejected = version;
                return false;
            }
            const size_t native = rows.size();
            ScanDayiShortcuts([&](const WCHAR* key, WCHAR value) {
                // 和原有對應相同的簡碼不影響候選清單。
                if (CMemoryFile::IsOriginalBig5Han(value, true) && DayiCode(key, 3, code) &&
                    known.insert(code + L'\t' + value).second)
                    rows.emplace_back(code, std::wstring(1, value));
            });

            // LIME 使用 im 的 imkeys 和 imkeynames 顯示字根。
            Smart::Pairs fields;
            const WCHAR* name = _pDictionaryFile->GetFileName();
            const WCHAR* leaf = name ? wcsrchr(name, L'\\') : nullptr;
            fields.emplace_back(L"source", leaf ? leaf + 1 : L"");
            fields.emplace_back(L"name", L"大易");
            std::wstring keys, names;
            for (const auto& radical : *_pRadicalMap)
            {
                if (radical.first == L'=' || !radical.second) continue;
                keys += static_cast<WCHAR>(towlower(radical.first));
                names += (names.empty() ? L"" : L"|") + std::wstring(radical.second);
            }
            if (!keys.empty())
            {
                fields.emplace_back(L"imkeys", keys);
                fields.emplace_back(L"imkeynames", names);
            }
            // 其他程序正在寫入時，下次啟用輸入法再試。
            if (!rows.size() || !model->storeDayi(version, fields, rows, native)) return false;
        }
        if (_dayiVersion != version)
        {
            _dayiPages.clear();
            _dayiText.clear();
        }
        _dayiVersion = version;
        _dayiModified = _pDictionaryFile->Modified();
        _dayiModel = std::move(model);
        _pDictionaryFile->ReleaseMappings();
        return true;
    }
    catch (...) {}
#else
    UNREFERENCED_PARAMETER(build);
#endif
    return false;
}

void CTableDictionaryEngine::BuildDayiTable(const WCHAR* installed, const WCHAR* source, LCID locale)
{
#ifdef DIME_RUST_STORE
    try
    {
        if (Smart::inAppContainer()) return;
        const std::wstring directory = Smart::directory(L"LOCALAPPDATA");
        bool legacy = false;
        if (directory.empty()) return;
        const std::wstring path = Smart::profileDatabase(directory, legacy);
        if (legacy) return;
        if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES)
        {
            Smart::Model model(path, std::wstring(), true);
            if (!model || model.dayiRule(DayiRule) != 0) return;
        }
        CopyFileW(installed, source, TRUE); // 已有副本時不覆寫。
        CTableTextFile file;
        if (!file.CreateFile(source, GENERIC_READ, OPEN_EXISTING, FILE_SHARE_READ)) return;
        CTableDictionaryEngine engine(locale, &file, DICTIONARY_TYPE::TTS_DICTIONARY);
        engine.ParseConfig(IME_MODE::IME_MODE_DAYI);
        engine.PrepareDayiTable(true);
    }
    catch (...) {} // 建立失敗不影響 Dayi.cin。下次啟用輸入法再試。
#else
    UNREFERENCED_PARAMETER(installed); UNREFERENCED_PARAMETER(source); UNREFERENCED_PARAMETER(locale);
#endif
}

CFile* CTableDictionaryEngine::CreateCangjieFile()
{
#ifdef DIME_RUST_STORE
    static const WCHAR text[] =
        L"%selkey\t1234567890\n%keyname begin\n"
        L"a\t日\nb\t月\nc\t金\nd\t木\ne\t水\nf\t火\ng\t土\nh\t竹\ni\t戈\nj\t十\nk\t大\nl\t中\nm\t一\n"
        L"n\t弓\no\t人\np\t心\nq\t手\nr\t口\ns\t尸\nt\t廿\nu\t山\nv\t女\nw\t田\nx\t難\ny\t卜\nz\t重\n"
        L"%keyname end\n%chardef begin\n%chardef end\n";
    return new (std::nothrow) LoadedFile(text, sizeof(text) - sizeof(WCHAR));
#else
    return nullptr;
#endif
}

bool CTableDictionaryEngine::PrepareCangjieTable(bool active)
{
#ifdef DIME_RUST_STORE
    _cangjie = true;
    if (_dayiFailed)
    {
        _dayiModel.reset();
        _personal.reset();
        _dayiFailed = false;
    }
    if (_dayiModel && _dayiModel == _personal) return true;
    try
    {
        if (!_personal && !Smart::inAppContainer())
        {
            const std::wstring directory = Smart::directory(L"LOCALAPPDATA");
            bool legacy = false;
            const std::wstring path = directory.empty() ? directory : Smart::profileDatabase(directory, legacy);
            // Phrase.db 改名前不佔用檔案。反查不建立個人詞庫。
            if (!path.empty() && !legacy)
            {
                if (active) _personal = std::make_shared<Smart::Model>();
                else if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES)
                    _personal = std::make_shared<Smart::Model>(path, std::wstring(), true);
            }
            if (_personal && !*_personal) _personal.reset();
        }
        if (_personal && _personal->cjReady())
        {
            _dayiModel = _personal;
            return true;
        }
        if (_dayiModel) return true;
        _dayiModel = InstalledCangjie();
        return _dayiModel != nullptr;
    }
    catch (...) {}
#else
    UNREFERENCED_PARAMETER(active);
#endif
    return false;
}

std::shared_ptr<Smart::Model> CTableDictionaryEngine::InstalledCangjie()
{
#ifdef DIME_RUST_STORE
    if (_installed && *_installed) return _installed;
    _installed.reset();
    const std::wstring seed = Smart::installedDatabase();
    if (seed.empty()) return nullptr;
    auto model = std::make_shared<Smart::Model>(seed, std::wstring(), true);
    if (*model && model->cjReady()) _installed = std::move(model);
#endif
    return _installed;
}

void CTableDictionaryEngine::ShareDayiTable(CTableDictionaryEngine& main)
{
    _dayiMain = &main;
    _hasDayiShortcuts = main._hasDayiShortcuts;
}

CTableDictionaryEngine::DayiRow CTableDictionaryEngine::KeepDayiRow(int id, const WCHAR* code, size_t codeLength,
    const WCHAR* word, size_t wordLength)
{
    // 倉頡和行列字碼最多五碼。還原資料或升級可以改變碼表，所以不覆寫內容不同的固定位置。
    constexpr size_t pageRows = 256, maxPages = 4096;
    const bool replaceable = _cangjie || _supplied;
    const size_t codeSize = replaceable ? 5 : 4, rowSize = codeSize + 2;
    // 隨附的碼表使用小寫字碼，和 .cin 檔案相同。
    const auto cased = [&](WCHAR ch) { return _supplied ? ch : static_cast<WCHAR>(towupper(ch)); };
    DayiRow row;
    const size_t page = size_t(id) / pageRows;
    const auto differs = [&] {
        if (page >= _dayiPages.size() || !_dayiPages[page]) return false;
        const WCHAR* slot = _dayiPages[page].get() + size_t(id) % pageRows * rowSize;
        if (!*slot) return false;
        for (size_t i = 0; i < codeSize; ++i)
            if (slot[i] != (i < codeLength ? cased(code[i]) : 0)) return true;
        for (size_t i = 0; i < rowSize - codeSize; ++i)
            if (slot[codeSize + i] != (i < wordLength ? word[i] : 0)) return true;
        return false;
    };
    if (codeLength <= codeSize && wordLength <= rowSize - codeSize && (!replaceable || (page < maxPages && !differs())))
    {
        if (page >= _dayiPages.size()) _dayiPages.resize(page + 1);
        if (!_dayiPages[page]) _dayiPages[page] = std::make_unique<WCHAR[]>(pageRows * rowSize);
        WCHAR* slot = _dayiPages[page].get() + size_t(id) % pageRows * rowSize;
        for (size_t i = 0; i < codeLength; ++i) slot[i] = cased(code[i]);
        wmemcpy(slot + codeSize, word, wordLength);
        row.code.Set(slot, codeLength);
        row.word.Set(slot + codeSize, wordLength);
        return row;
    }
    std::wstring text(code, codeLength);
    for (auto& ch : text) ch = cased(ch);
    text.append(word, wordLength);
    const std::wstring& kept = *_dayiText.insert(std::move(text)).first;
    row.code.Set(kept.c_str(), codeLength);
    row.word.Set(kept.c_str() + codeLength, wordLength);
    return row;
}

// 查詢 lime.db。無法使用資料庫時回傳 false，呼叫端改為掃描檔案。
bool CTableDictionaryEngine::FindDayiRows(DayiSearch search, const CStringRange& text, std::vector<DayiRow>& rows, bool commonFirst)
{
    if (_supplied) return FindSuppliedRows(search, text, rows);
#ifdef DIME_RUST_STORE
    if (_dayiMain)
    {
        if (!_dayiMain->FindDayiRows(search, text, rows, commonFirst)) return false;
        rows.erase(std::remove_if(rows.begin(), rows.end(), [](const DayiRow& row) {
            return !CMemoryFile::KeepsValue(row.word.Get(), row.word.GetLength()); }), rows.end());
        return true;
    }
    // 內建的倉頡碼表沒有可以掃描的檔案。查詢失敗時沒有候選字。
    if (_cangjie) { FindCangjieRows(search, text, rows, commonFirst); return true; }
    if (!_dayiModel) return false;
    try
    {
        std::wstring key;
        if (search == DayiSearch::Word) key.assign(text.Get() ? text.Get() : L"", text.Get() ? text.GetLength() : 0);
        else if (!DayiCode(text.Get(), text.GetLength(), key)) return false;
        if (!DayiCurrent()) return false;
        auto find = [&](Smart::Model::Dayi kind, const std::wstring& value, auto keep) {
            rows.clear();
            const bool found = _dayiModel->dayiRows(_dayiVersion, kind, value, [&](int id, LimeStore::Text code, LimeStore::Text word) {
                if (keep(word)) rows.push_back(KeepDayiRow(id, code.data, code.size, word.data, word.size));
            });
            if (!found) { rows.clear(); _dayiFailed = true; }
            return found;
        };
        if (!find(static_cast<Smart::Model::Dayi>(search), key, [](LimeStore::Text) { return true; })) return false;
        // Windows 將少數相容漢字視為相同的字，例如 U+F9BA 和「了」。找不到字時使用相同的比較方式。
        if (search == DayiSearch::Word && rows.empty() && !key.empty())
        {
            CStringRange wanted, value;
            wanted.Set(key.c_str(), key.size());
            return find(Smart::Model::Dayi::Pattern, L"*", [&](LimeStore::Text word) {
                value.Set(word.data, word.size);
                return CStringRange::Compare(_locale, &value, &wanted) == CSTR_EQUAL &&
                    CStringRange::WildcardCompare(_locale, &wanted, &value);
            });
        }
        return true;
    }
    catch (...) { rows.clear(); }
#else
    UNREFERENCED_PARAMETER(search); UNREFERENCED_PARAMETER(text); UNREFERENCED_PARAMETER(rows); UNREFERENCED_PARAMETER(commonFirst);
#endif
    return false;
}

namespace
{
    class SuppliedFile final : public CFile
    {
    public:
        explicit SuppliedFile(const std::wstring& text)
        {
            auto* buffer = new WCHAR[text.size() + 1];
            wmemcpy(buffer, text.c_str(), text.size() + 1);
            _pReadBuffer = buffer;
            _fileSize = text.size() * sizeof(WCHAR);
        }
        const WCHAR* GetReadBufferPointer(_Inout_opt_ BOOL* fileReloaded = nullptr) override
        {
            if (fileReloaded) *fileReloaded = FALSE;
            return _pReadBuffer;
        }
    };
}

CFile* CTableDictionaryEngine::CreateSuppliedFile(const SuppliedTable& source)
{
    try
    {
        std::wstring text;
        if (!source.database || !source.database->Header(source.table.c_str(), text))
        {
            // 對應在 %chardef 之後。前面是字根名稱和選字鍵。
            CFile file;
            if (!file.CreateFile(source.file.c_str(), GENERIC_READ, OPEN_EXISTING, FILE_SHARE_READ)) return nullptr;
            const WCHAR* content = file.GetReadBufferPointer();
            if (!content) return nullptr;
            text.assign(content, file.GetFileSize() / sizeof(WCHAR));
            const size_t end = text.find(L"%chardef");
            if (end == std::wstring::npos) return nullptr;
            text.erase(end);
            // 沒有對應時不使用索引。
            const size_t sorted = text.find(L"%sorted");
            if (sorted != std::wstring::npos) text.erase(sorted, text.find(L'\n', sorted) - sorted);
            text += L"%chardef begin\n%chardef end\n";
        }
        return new SuppliedFile(text);
    }
    catch (...) { return nullptr; }
}

void CTableDictionaryEngine::UseSuppliedTable(SuppliedTable source)
{
    _supplied = std::make_unique<SuppliedTable>(std::move(source));
}

CTableDictionaryEngine* CTableDictionaryEngine::Fallback()
{
    if (!_supplied || _fallback) return _fallback.get();
    try
    {
        const bool phonetic = _supplied->filter == SuppliedTable::Filter::Phonetic;
        std::unique_ptr<CFile> file(phonetic ? new CPhoneticFile(_supplied->charset) : new CFile()), filter;
        if (!file->CreateFile(_supplied->file.c_str(), GENERIC_READ, OPEN_EXISTING, FILE_SHARE_READ)) return nullptr;
        if (_supplied->filter == SuppliedTable::Filter::Big5 || _supplied->filter == SuppliedTable::Filter::FourCodes)
            filter = std::make_unique<CMemoryFile>(file.get(), _supplied->filter == SuppliedTable::Filter::FourCodes);
        auto engine = std::make_unique<CTableDictionaryEngine>(_locale, filter ? filter.get() : file.get(), _dictionaryType);
        engine->ParseConfig(_supplied->mode);
        _fallbackFile = std::move(file);
        _fallbackFilter = std::move(filter);
        _fallback = std::move(engine);
    }
    catch (...) {}
    return _fallback.get();
}

bool CTableDictionaryEngine::FindSuppliedRows(DayiSearch search, const CStringRange& text, std::vector<DayiRow>& rows)
{
    try
    {
        std::wstring key;
        rows.clear();
        if (search == DayiSearch::Word) key.assign(text.Get() ? text.Get() : L"", text.Get() ? text.GetLength() : 0);
        else if (!DayiCode(text.Get(), text.GetLength(), key)) return true;
        const auto keeps = [&](const CTableDatabase::Row& row) {
            switch (_supplied->filter)
            {
            case SuppliedTable::Filter::None: return true;
            case SuppliedTable::Filter::Phonetic:
                // 反查列出一個字的全部讀音。
                if (search == DayiSearch::Word && _supplied->charset == CPhoneticFile::FirstReadings)
                    return CPhoneticFile::Keeps(*row.word, 0) || CPhoneticFile::KeepsRow(row.code, row.codeLength, *row.word, CPhoneticFile::FirstReadings);
                return CPhoneticFile::KeepsRow(row.code, row.codeLength, *row.word, _supplied->charset);
            default: return CMemoryFile::KeepsRow(row.code, row.codeLength, row.word, row.wordLength,
                _supplied->filter == SuppliedTable::Filter::FourCodes);
            }
        };
        const auto find = [&](CTableDatabase::Search kind, const std::wstring& value) {
            return _supplied->database && _supplied->database->Rows(_supplied->table.c_str(), kind, value, [&] { rows.clear(); },
                [&](const CTableDatabase::Row& row) {
                    if (keeps(row)) rows.push_back(KeepDayiRow(row.id, row.code, row.codeLength, row.word, row.wordLength));
                });
        };
        const auto kind = search == DayiSearch::Word ? CTableDatabase::Search::Word :
            search == DayiSearch::Pattern ? CTableDatabase::Search::Pattern : CTableDatabase::Search::Exact;
        if (!find(kind, key)) return false;
        // 碼表沒有相容漢字，例如 U+F9BA 時，使用一般的漢字「了」查詢。和掃描檔案時相同，只使用 Windows 視為相同的字。
        WCHAR same = 0;
        if (search == DayiSearch::Word && rows.empty() && key.size() == 1 && key[0] >= 0xF900 && key[0] <= 0xFAFF &&
            FoldStringW(MAP_FOLDCZONE, key.c_str(), 1, &same, 1) == 1 && same != key[0] &&
            CompareStringW(_locale, 0, key.c_str(), 1, &same, 1) == CSTR_EQUAL) return find(kind, std::wstring(1, same));
        return true;
    }
    catch (...) { rows.clear(); }
    return false;
}

// 內建的注音碼表有這個字碼，但字集查詢範圍排除全部候選字。無法讀取 lime.db 時傳回 false。
bool CTableDictionaryEngine::HasHiddenWord(const CStringRange& code)
{
    if (!_supplied || _supplied->filter != SuppliedTable::Filter::Phonetic || _supplied->charset == 2) return false;
    std::vector<DayiRow> rows;
    const int charset = _supplied->charset;
    _supplied->charset = 2;
    const bool found = FindSuppliedRows(DayiSearch::Exact, code, rows);
    _supplied->charset = charset;
    return found && !rows.empty();
}

double CTableDictionaryEngine::ReadingShare(PCWSTR value, size_t length, PCWSTR key, size_t keyLength)
{
    if (!_supplied) return _pDictionaryFile->ReadingShare(value, length, key, keyLength);
    try
    {
        if (!_shares)
        {
            auto shares = std::make_unique<CReadingShares>();
            if (_supplied->database && _supplied->database->Rows(_supplied->table.c_str(), CTableDatabase::Search::Pattern, L"*",
                [&] { shares->Clear(); }, [&](const CTableDatabase::Row& row) {
                    if (CPhoneticFile::KeepsRow(row.code, row.codeLength, *row.word, _supplied->charset))
                        shares->Add(std::wstring(row.code, row.codeLength), row.word, row.wordLength);
                }))
            {
                shares->Finish();
                _shares = std::move(shares);
            }
        }
        if (_shares) return _shares->Share(value, length, key, keyLength);
    }
    catch (...) {}
    return Fallback() ? _fallbackFile->ReadingShare(value, length, key, keyLength) : 1;
}

std::vector<double> CTableDictionaryEngine::CangjieScores(const std::wstring& code, const CDIMEArray<CCandidateListItem>& candidates)
{
    std::vector<double> scores;
#ifdef DIME_RUST_STORE
    if (!_cangjie || !_dayiModel || code.find_first_of(L"*?") != std::wstring::npos) return scores;
    try
    {
        std::vector<std::wstring> listed;
        if (!Smart::retryRead(*_dayiModel, [&] { return _dayiModel->cjListedOnly(code, listed); }))
        {
            const auto installed = InstalledCangjie();
            if (!installed || !installed->cjListedOnly(code, listed)) return scores;
        }
        if (listed.empty()) return scores;
        for (UINT i = 0; i < candidates.Count(); ++i)
        {
            const auto& word = candidates.GetAt(i)->_ItemString;
            const bool only = std::find(listed.begin(), listed.end(), std::wstring(word.Get(), word.GetLength())) != listed.end();
            scores.push_back(only ? -std::numeric_limits<double>::infinity() : 0);
        }
    }
    catch (...) { scores.clear(); }
#else
    UNREFERENCED_PARAMETER(code); UNREFERENCED_PARAMETER(candidates);
#endif
    return scores;
}

void CTableDictionaryEngine::FindCangjieRows(DayiSearch search, const CStringRange& text, std::vector<DayiRow>& rows, bool commonFirst)
{
#ifdef DIME_RUST_STORE
    using LimeStore::CangjieSearch;
    rows.clear();
    if (!_dayiModel || search == DayiSearch::Shortcut) return;
    try
    {
        std::wstring key;
        if (search == DayiSearch::Word) key.assign(text.Get() ? text.Get() : L"", text.Get() ? text.GetLength() : 0);
        else if (!DayiCode(text.Get(), text.GetLength(), key)) return;
        // 候選字依碼表原有的順序排列。詞庫保留 LIME 的選字次數，但 DIME 不用它排序。
        const auto kind = search == DayiSearch::Word ? CangjieSearch::Word :
            search == DayiSearch::Pattern ? (commonFirst ? CangjieSearch::Pattern : CangjieSearch::Codes) : CangjieSearch::Exact;
        const auto read = [&](Smart::Model& model) {
            rows.clear();
            return model.cjRows(kind, key, [&](int id, LimeStore::Text code, LimeStore::Text word) {
                rows.push_back(KeepDayiRow(id, code.data, code.size, word.data, word.size));
            });
        };
        // 選字後，DIME 在背景寫入學習紀錄，此時其他讀取必須等待。等待太久時，改讀安裝資料夾的碼表，才不會遺失字碼。
        if (Smart::retryRead(*_dayiModel, [&] { return read(*_dayiModel); })) return;
        _dayiFailed = true;
        const auto installed = InstalledCangjie();
        if (installed && installed != _dayiModel && read(*installed)) return;
    }
    catch (...) {}
    rows.clear();
#else
    UNREFERENCED_PARAMETER(search); UNREFERENCED_PARAMETER(text); UNREFERENCED_PARAMETER(rows); UNREFERENCED_PARAMETER(commonFirst);
#endif
}

std::wstring CTableDictionaryEngine::DayiShortcutWords(const WCHAR* key)
{
    std::wstring words;
    CStringRange code;
    std::vector<DayiRow> rows;
    if (FindDayiRows(DayiSearch::Shortcut, code.Set(key, 3), rows))
    {
        for (const auto& row : rows) words.append(row.word.Get(), row.word.GetLength());
        return words;
    }
    PrepareScan();
    ScanDayiShortcuts([&](const WCHAR* found, WCHAR value) {
        if (wmemcmp(found, key, 3) == 0 && CMemoryFile::IsOriginalBig5Han(value, true)) words += value;
    });
    return words;
}

// 掃描 CIN 文字的 %chardef 區段，回傳最長的字碼長度。滿碼自動上字用這個長度判斷滿碼。
UINT CTableDictionaryEngine::MaxCodeLength(_In_reads_opt_(count) const WCHAR* text, size_t count)
{
    UINT maxCodeLength = 0;
    const WCHAR* cursor = text;
    if (!cursor) return 0;
    const WCHAR* end = cursor + count;
    bool inChardef = false;
    while (cursor < end)
    {
        const WCHAR* line = cursor;
        while (cursor < end && *cursor != L'\n') ++cursor;
        size_t length = cursor - line;
        if (cursor < end) ++cursor;
        if (length && line[length - 1] == L'\r') --length;
        if (length >= 8 && _wcsnicmp(line, L"%chardef", 8) == 0)
        {
            size_t i = 8;
            while (i < length && (line[i] == L' ' || line[i] == L'\t')) ++i;
            inChardef = length - i >= 5 && _wcsnicmp(line + i, L"begin", 5) == 0;
            continue;
        }
        if (!inChardef || !length) continue;

        UINT codeLength = 0;
        if (line[0] == L'"')
        {
            // 轉換後的自建碼表以引號包住字碼，引號和反斜線前面有跳脫字元。
            for (size_t i = 1; i < length && line[i] != L'"'; ++i, ++codeLength)
                if (line[i] == L'\\' && i + 1 < length) ++i;
        }
        else
        {
            while (codeLength < length && line[codeLength] != L' ' && line[codeLength] != L'\t') ++codeLength;
        }
        if (codeLength > maxCodeLength) maxCodeLength = codeLength;
    }
    return maxCodeLength;
}

void CTableDictionaryEngine::AppendDayiShortcuts(const CStringRange& code,
    CDIMEArray<CCandidateListItem>* items, UINT firstMain)
{
    if (!_hasDayiShortcuts || code.GetLength() != 3 || _searchSection != SEARCH_SECTION::SEARCH_SECTION_TEXT)
        return;
    WCHAR key[3];
    for (int i = 0; i < 3; ++i) key[i] = towupper(code.Get()[i]);
    const std::wstring words = DayiShortcutWords(key);
    if (words.empty()) return;

    for (const WCHAR value : words)
    {
        UINT i = 0;
        for (; i < items->Count(); ++i)
        {
            const auto& text = items->GetAt(i)->_ItemString;
            if (text.GetLength() == 1 && *text.Get() == value) break;
        }
        if (i < items->Count())
        {
            if (i < firstMain || items->GetAt(i)->_FindKeyCode.GetLength() <= 3) continue;
            items->RemoveAt(i);
        }
        auto* item = items->Append();
        if (!item) return;
        const std::wstring& stored = *_dayiText.insert(std::wstring(key, 3) + value).first;
        item->_ItemString.Set(stored.c_str() + 3, 1);
        item->_FindKeyCode.Set(stored.c_str(), 3);
    }

    // 同步組字時，原有三碼字和簡碼排在四碼提示之前。保留自建詞庫的優先順序。
    if (items->Count() > firstMain)
    {
        auto* first = items->GetAt(firstMain);
        std::stable_partition(first, first + (items->Count() - firstMain),
            [](const CCandidateListItem& item) { return item._FindKeyCode.GetLength() == 3; });
    }
}

VOID CTableDictionaryEngine::ParseConfig(IME_MODE imeMode)
{
	if ( _dictionaryType != DICTIONARY_TYPE::INI_DICTIONARY && _pRadicalMap->size())
	{
		for(_T_RadicalMap::iterator item = _pRadicalMap->begin(); item != _pRadicalMap->end(); ++item)
		{
			delete [] item->second;
		}
		_pRadicalMap->clear();
	}
	CDictionarySearch dshSearch(_locale, _pDictionaryFile, NULL, _keywordDelimiter);
	if (dshSearch.ParseConfig(imeMode, _pRadicalMap, _pRadicalIndexMap, _pSelkey, _pEndkey) 
		&& _dictionaryType == DICTIONARY_TYPE::CIN_DICTIONARY && _pRadicalIndexMap && _pRadicalIndexMap->size())
	{
		_sortedCIN = TRUE;
	}
    _dayiText.clear();
    _dayiPages.clear();
    _dayiVersion.clear();
    _dayiModel.reset();
    _personal.reset();
    _installed.reset();
    _cangjie = false;
    _dayiMain = nullptr;
    _hasDayiShortcuts = imeMode == IME_MODE::IME_MODE_DAYI && _dictionaryType == DICTIONARY_TYPE::TTS_DICTIONARY;
    _maxCodeLength = 0;
    if (imeMode == IME_MODE::IME_MODE_GENERIC && _dictionaryType == DICTIONARY_TYPE::CIN_DICTIONARY)
    {
        // 先取得緩衝區，檔案大小才是這個緩衝區的大小。
        const WCHAR* text = _pDictionaryFile->GetReadBufferPointer();
        _maxCodeLength = MaxCodeLength(text, _pDictionaryFile->GetFileSize() / sizeof(WCHAR));
    }
	

}

//+---------------------------------------------------------------------------
// SortListItemByFindKeyCode
//----------------------------------------------------------------------------

VOID CTableDictionaryEngine::SortListItemByFindKeyCode(_Inout_ CDIMEArray<CCandidateListItem> *pItemList)
{
	if(pItemList->Count())
		MergeSortByFindKeyCode(pItemList, 0, pItemList->Count() - 1);
}

//+---------------------------------------------------------------------------
// MergeSortByFindKeyCode
//
//    Mergesort the array of element in CCandidateListItem::_FindKeyCode
//
//----------------------------------------------------------------------------

VOID CTableDictionaryEngine::MergeSortByFindKeyCode(_Inout_ CDIMEArray<CCandidateListItem> *pItemList, int leftRange, int rightRange)
{
	assert(leftRange >= 0);
    assert(rightRange >= 0);

    int candidateCount = (rightRange - leftRange + 1);

    if (candidateCount > 2)
    {
        int mid = leftRange + (candidateCount / 2);

        MergeSortByFindKeyCode(pItemList, leftRange, mid);
        MergeSortByFindKeyCode(pItemList, mid, rightRange);

        CDIMEArray<CCandidateListItem> ListItemTemp;

        int leftRangeTemp = 0;
        int midTemp = 0;
        for (leftRangeTemp = leftRange, midTemp = mid; leftRangeTemp != mid || midTemp != rightRange;)
        {
            CStringRange* psrgLeftTemp = nullptr;
            CStringRange* psrgMidTemp = nullptr;

            psrgLeftTemp = &pItemList->GetAt(leftRangeTemp)->_FindKeyCode;
            psrgMidTemp = &pItemList->GetAt(midTemp)->_FindKeyCode;

            CCandidateListItem* pLI = nullptr;
            pLI = ListItemTemp.Append();
            if (pLI)
            {
                if (leftRangeTemp == mid)
                {
                    *pLI = *pItemList->GetAt(midTemp++);
                }
                else if (midTemp == rightRange || CStringRange::Compare(_locale, psrgLeftTemp, psrgMidTemp) != CSTR_GREATER_THAN)
                {
                    *pLI = *pItemList->GetAt(leftRangeTemp++);
                }
                else
                {
                    *pLI = *pItemList->GetAt(midTemp++);
                }
            }
        }

        leftRangeTemp = leftRange;
        for (UINT count = 0; count < ListItemTemp.Count(); count++)
        {
            *pItemList->GetAt(leftRangeTemp++) = *ListItemTemp.GetAt(count);
        }
    }
    else if (candidateCount == 2)
    {
        CStringRange *psrgLeft = nullptr;
        CStringRange *psrgLeftNext = nullptr;

        psrgLeft = &pItemList->GetAt(leftRange )->_FindKeyCode;
        psrgLeftNext = &pItemList->GetAt(leftRange+1)->_FindKeyCode;

        if (CStringRange::Compare(_locale, psrgLeft, psrgLeftNext) == CSTR_GREATER_THAN)
        {
            CCandidateListItem ListItem;
            ListItem = *pItemList->GetAt(leftRange);
            *pItemList->GetAt(leftRange ) = *pItemList->GetAt(leftRange+1);
            *pItemList->GetAt(leftRange+1) = ListItem;
        }
    }
}

//+---------------------------------------------------------------------------
// SortListItemByWordFrequency
//----------------------------------------------------------------------------

VOID CTableDictionaryEngine::SortListItemByWordFrequency(_Inout_ CDIMEArray<CCandidateListItem> *pItemList, UINT first)
{
	try
	{
		std::vector<CCandidateListItem> sorted;
		for (UINT i = first; i < pItemList->Count(); ++i) sorted.push_back(*pItemList->GetAt(i));
		std::stable_sort(sorted.begin(), sorted.end(), [](const CCandidateListItem& a, const CCandidateListItem& b) {
			return (std::max)(a._WordFrequency, 0) > (std::max)(b._WordFrequency, 0);
		});
		for (size_t i = 0; i < sorted.size(); ++i) *pItemList->GetAt(first + static_cast<UINT>(i)) = sorted[i];
	}
	catch (...) {} // 記憶體不足時保留原來的順序。
}

#ifdef DIME_RUST_STORE
namespace
{
// 每個程序在第一次使用萬用字元時計算字頻，之後沿用。計算完成後，安裝資料夾的 lime.db 不會保持開啟。
std::shared_ptr<const LimeScores> CharacterScores()
{
	static constexpr ULONGLONG RetryTime = 60000; // 單位是毫秒。
	struct Store
	{
		std::mutex guard;
		std::wstring path;
		std::shared_ptr<const LimeScores> scores;
		ULONGLONG retry = 0;
	};
	static Store store;
	const std::wstring path = Smart::installedDatabase();
	std::lock_guard<std::mutex> lock(store.guard);
	if (path != store.path)
	{
		store.path = path;
		store.scores.reset();
		store.retry = 0;
	}
	if (!store.scores && !path.empty() && GetTickCount64() >= store.retry)
	{
		if (Smart::readable(path))
		{
			if (auto* scores = static_cast<LimeScores*>(Smart::Model(path, std::wstring(), true).openScores()))
				store.scores.reset(scores, [](LimeScores* old) { lime_scores_close(old); });
		}
		if (!store.scores) store.retry = GetTickCount64() + RetryTime;
	}
	return store.scores;
}
}

bool CTableDictionaryEngine::HasModelOrder()
{
	try { return CharacterScores() != nullptr; }
	catch (...) { return false; }
}

void CTableDictionaryEngine::SortListItemByModel(CDIMEArray<CCandidateListItem>* pItemList, UINT first)
{
	try
	{
		if (pItemList->Count() < first + 2) return;
		const auto scores = CharacterScores();
		if (!scores) return;
		const size_t count = pItemList->Count() - first;
		std::string text;
		std::vector<LimeUtf8> words(count);
		for (size_t i = 0; i < count; ++i)
		{
			const auto& word = pItemList->GetAt(first + i)->_ItemString;
			const int length = static_cast<int>(word.GetLength());
			const size_t start = text.size();
			text.resize(start + 3 * static_cast<size_t>(length));
			const int size = length ? WideCharToMultiByte(CP_UTF8, 0, word.Get(), length, &text[start], 3 * length, nullptr, nullptr) : 0;
			text.resize(start + size);
			words[i].size = size;
		}
		size_t start = 0;
		for (auto& word : words)
		{
			word.data = text.data() + start;
			start += word.size;
		}
		std::vector<size_t> order(count);
		if (lime_scores_order(scores.get(), words.data(), count, order.data()).code != LIME_OK) return;
		std::vector<CCandidateListItem> sorted;
		sorted.reserve(count);
		for (const size_t place : order) sorted.push_back(*pItemList->GetAt(first + place));
		for (size_t i = 0; i < count; ++i) *pItemList->GetAt(first + i) = sorted[i];
	}
	catch (...) {} // 記憶體不足時保留原來的順序。
}
#endif
