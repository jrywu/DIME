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
#ifndef TABLEDICTIONARYENGLINE_H
#define TABLEDICTIONARYENGLINE_H
#pragma once

#include "File.h"
#include "Define.h"
#include "BaseStructure.h"
#include <memory>
#include <set>
#include <string>

namespace Smart { class Model; }
class CDIME;
class CTableDictionaryEngine
{
public:
	CTableDictionaryEngine(LCID locale, _In_ CFile *pDictionaryFile, _In_ DICTIONARY_TYPE dictionaryType);
	virtual ~CTableDictionaryEngine()
	{
		if (_pRadicalMap)
		{
			delete _pRadicalMap;
			_pRadicalMap = nullptr;
		}
		if (_pRadicalIndexMap)
		{
			delete _pRadicalIndexMap;
			_pRadicalIndexMap = nullptr;
		}
	}
    // Collect word from phrase string.
    // param
    //     [in] psrgKeyCode - Specified key code pointer
    //     [out] pasrgWordString - Specified returns pointer of word as CStringRange.
    // returns
    //     none.
    VOID CollectWord(_In_ CStringRange *pKeyCode, _Inout_ CDIMEArray<CStringRange> *pWordStrings);
    VOID CollectWord(_In_ CStringRange *pKeyCode, _Inout_ CDIMEArray<CCandidateListItem> *pItemList);

    VOID CollectWordForWildcard(_In_ CStringRange *psrgKeyCode, _Inout_ CDIMEArray<CCandidateListItem> *pItemList, _In_opt_ CTableDictionaryEngine* wordFreqTableDictionaryEngine = nullptr);

	VOID CollectWordFromConvertedString(_In_ CStringRange *pString, _Inout_ CDIMEArray<CCandidateListItem> *pItemList);
    VOID CollectWordFromConvertedStringForWildcard(_In_ CStringRange *pString, _Inout_ CDIMEArray<CCandidateListItem> *pItemList);
    void AppendDayiShortcuts(const CStringRange& code, CDIMEArray<CCandidateListItem>* items, UINT firstMain);
    // 在 lime.db 產生或沿用大易三碼簡碼。資料庫無法使用時回傳 false，查詢改為掃描碼表。
    bool PrepareDayiShortcuts();
    // Big5 碼表包含相同的常用字，沿用主碼表的資料庫連線。
    void ShareDayiShortcuts(const CTableDictionaryEngine& main);
	VOID ParseConfig(IME_MODE imeMode);
	VOID SetSearchSection(SEARCH_SECTION searchSection) { _searchSection =searchSection;}

	VOID SortListItemByFindKeyCode(_Inout_ CDIMEArray<CCandidateListItem> *pItemList);
	VOID SortListItemByWordFrequency(_Inout_ CDIMEArray<CCandidateListItem> *pItemList);

	_T_RadicalMap* GetRadicalMap() { return _pRadicalMap;};
#ifdef DIME_UNIT_TESTING
    // Exposes the sorted-table index so a test can confirm that lookups use it.
    bool IsSortedForTest() const { return _sortedCIN != FALSE; }
    const _T_RadicalIndexMap* RadicalIndexMapForTest() const { return _pRadicalIndexMap; }
#endif
	DICTIONARY_TYPE GetDictionaryType() { return _dictionaryType;};

	PWCH GetSelkey() { return _pSelkey; };
	PWCH GetEndkey() { return _pEndkey; };
    // 碼表 %chardef 區段內最長的字碼長度。只有自建輸入法的 CIN 碼表會計算，其他碼表回傳 0。
    UINT GetMaxCodeLength() const { return _maxCodeLength; }
    // 掃描 CIN 文字的 %chardef 區段，回傳最長的字碼長度。沒有 %chardef 區段時回傳 0。
    static UINT MaxCodeLength(_In_reads_opt_(count) const WCHAR* text, size_t count);

private:
    bool _hasDayiShortcuts = false;
    std::shared_ptr<Smart::Model> _dayiModel;
    std::wstring _dayiVersion;
    // 候選字只保存指標。這裡保存查過的簡碼文字，讓指標在重新載入碼表前有效。
    std::set<std::wstring> _dayiText;
    template<class Visit> void ScanDayiShortcuts(Visit visit) const;
    std::wstring DayiShortcutWords(const WCHAR* key);
    UINT _maxCodeLength = 0;

	CFile* _pDictionaryFile;
    LCID _locale;
	WCHAR _keywordDelimiter;
	CDIME *_pTextService;
	SEARCH_SECTION _searchSection;
	DICTIONARY_TYPE _dictionaryType;

	BOOL _sortedCIN;

	_T_RadicalMap* _pRadicalMap;
	_T_RadicalIndexMap* _pRadicalIndexMap;

	WCHAR _pSelkey[MAX_CAND_SELKEY]=L"";
	WCHAR _pEndkey[MAX_CAND_SELKEY]=L"";

	VOID MergeSortByFindKeyCode(_Inout_ CDIMEArray<CCandidateListItem> *pItemList, int leftRange, int rightRange);
	VOID MergeSortByWordFrequency(_Inout_ CDIMEArray<CCandidateListItem> *pItemList, int leftRange, int rightRange);

};
#endif