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
#include "DIME.h"
#ifdef DIME_RUST_STORE
#include "SmartSelection.h"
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
    if (_hasDayiShortcuts && pKeyCode->GetLength() == 3 && _searchSection == SEARCH_SECTION::SEARCH_SECTION_TEXT)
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

VOID CTableDictionaryEngine::CollectWordForWildcard(_In_ CStringRange *pKeyCode, _Inout_ CDIMEArray<CCandidateListItem> *pItemList, _In_opt_ CTableDictionaryEngine* wordFreqTableDictionaryEngine)
{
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
					if (wordFreqTableDictionaryEngine)
					{
						if (pLI->_ItemString.GetLength() > 1)
							pLI->_WordFrequency = (int)pLI->_ItemString.GetLength();
						else
						{
							CDIMEArray<CCandidateListItem> candidateList;
							wordFreqTableDictionaryEngine->CollectWord(&pLI->_ItemString, &candidateList);
							pLI->_WordFrequency = (candidateList.Count() == 1)
								? _wtoi(candidateList.GetAt(0)->_ItemString.Get()) : 0;
						}
					}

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

#ifdef DIME_RUST_STORE
// LIME 的字碼使用小寫。
static std::wstring DayiCode(const WCHAR* key)
{
    std::wstring code(key, 3);
    for (auto& ch : code) if (ch >= L'A' && ch <= L'Z') ch += L'a' - L'A';
    return code;
}
#endif

bool CTableDictionaryEngine::PrepareDayiShortcuts()
{
#ifdef DIME_RUST_STORE
    if (!_hasDayiShortcuts) return false;
    if (_dayiModel) return true;
    try
    {
        // 沙箱不能讀取個人詞庫。Phrase.db 改名前不佔用檔案，也不加入碼表。
        if (Smart::inAppContainer()) return false;
        const std::wstring directory = Smart::directory(L"LOCALAPPDATA");
        bool legacy = false;
        if (directory.empty()) return false;
        Smart::profileDatabase(directory, legacy);
        if (legacy) return false;

        const WCHAR* text = _pDictionaryFile->LoadedText();
        if (!text) return false;
        // 版本包含產生規則和來源內容。任一項改變時重新產生。
        const size_t size = _pDictionaryFile->GetFileSize() / sizeof(WCHAR);
        unsigned long long hash = 14695981039346656037ull;
        for (size_t i = 0; i < size; ++i) hash = (hash ^ text[i]) * 1099511628211ull;
        WCHAR version[64];
        if (FAILED(StringCchPrintfW(version, ARRAYSIZE(version), L"dime-shortcut-1-%zu-%016llx", size, hash))) return false;

        auto model = std::make_shared<Smart::Model>();
        if (!*model) return false;
        if (!model->dayiReady(version))
        {
            Smart::Pairs rows;
            ScanDayiShortcuts([&](const WCHAR* key, WCHAR value) {
                // 查詢先把字碼轉成大寫。含小寫字母的字碼無法查到。
                for (int i = 0; i < 3; ++i) if (key[i] != static_cast<WCHAR>(towupper(key[i]))) return;
                if (CMemoryFile::IsOriginalBig5Han(value, true)) rows.emplace_back(DayiCode(key), std::wstring(1, value));
            });
            const WCHAR* path = _pDictionaryFile->GetFileName();
            const WCHAR* name = path ? wcsrchr(path, L'\\') : nullptr;
            // 其他程序正在寫入時，下次啟用輸入法再試。
            if (!model->storeDayi(version, name ? name + 1 : L"", rows)) return false;
        }
        _dayiVersion = version;
        _dayiModel = std::move(model);
        return true;
    }
    catch (...) {}
#endif
    return false;
}

void CTableDictionaryEngine::ShareDayiShortcuts(const CTableDictionaryEngine& main)
{
    _dayiModel = main._dayiModel;
    _dayiVersion = main._dayiVersion;
}

std::wstring CTableDictionaryEngine::DayiShortcutWords(const WCHAR* key)
{
    std::wstring words;
#ifdef DIME_RUST_STORE
    if (_dayiModel && _dayiModel->dayiWords(_dayiVersion, DayiCode(key), words)) return words;
#endif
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
    _dayiModel.reset();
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

VOID CTableDictionaryEngine::SortListItemByWordFrequency(_Inout_ CDIMEArray<CCandidateListItem> *pItemList)
{
	if (pItemList->Count())
		MergeSortByWordFrequency(pItemList, 0, pItemList->Count() - 1);
}

//+---------------------------------------------------------------------------
// MergeSortByWordFrequency
//
//    Mergesort the array of element in CCandidateListItem::_WordFrequency
//
//----------------------------------------------------------------------------

VOID CTableDictionaryEngine::MergeSortByWordFrequency(_Inout_ CDIMEArray<CCandidateListItem> *pItemList, int leftRange, int rightRange)
{
	assert(leftRange >= 0);
	assert(rightRange >= 0);

	int candidateCount = (rightRange - leftRange + 1);

	if (candidateCount > 2)
	{
		int mid = leftRange + (candidateCount / 2);

		MergeSortByWordFrequency(pItemList, leftRange, mid);
		MergeSortByWordFrequency(pItemList, mid, rightRange);

		CDIMEArray<CCandidateListItem> ListItemTemp;

		int leftRangeTemp = 0;
		int midTemp = 0;
		for (leftRangeTemp = leftRange, midTemp = mid; leftRangeTemp != mid || midTemp != rightRange;)
		{
			int psrgLeftTemp = 0;
			int psrgMidTemp = 0;

			psrgLeftTemp = pItemList->GetAt(leftRangeTemp)->_WordFrequency;
			psrgMidTemp = pItemList->GetAt(midTemp)->_WordFrequency;

			psrgLeftTemp = (psrgLeftTemp < 0) ? 0 : psrgLeftTemp;
			psrgMidTemp = (psrgMidTemp < 0) ? 0 : psrgMidTemp;

			CCandidateListItem* pLI = nullptr;
			pLI = ListItemTemp.Append();
			if (pLI)
			{
				if (leftRangeTemp == mid)
				{
					*pLI = *pItemList->GetAt(midTemp++);
				}
				else if (midTemp == rightRange || psrgLeftTemp > psrgMidTemp)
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
		int psrgLeft = 0;
		int psrgLeftNext = 0;

		psrgLeft = pItemList->GetAt(leftRange)->_WordFrequency;
		psrgLeftNext = pItemList->GetAt(leftRange + 1)->_WordFrequency;

		psrgLeft = (psrgLeft < 0) ? 0 : psrgLeft;
		psrgLeftNext = (psrgLeftNext < 0) ? 0 : psrgLeftNext;

		
		if (psrgLeft < psrgLeftNext) 
		{
			CCandidateListItem ListItem;
			ListItem = *pItemList->GetAt(leftRange);
			*pItemList->GetAt(leftRange) = *pItemList->GetAt(leftRange + 1);
			*pItemList->GetAt(leftRange + 1) = ListItem;
		}
	}
}

