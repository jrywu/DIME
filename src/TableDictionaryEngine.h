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
#include <unordered_map>
#include <vector>

namespace Smart { class Model; }
namespace LimeStore { struct DayiTwoKeyTable; }
class CDIME;
class CTableDatabase;

// 隨附的碼表由 lime.db 提供對應。無法使用 lime.db 時，改讀 file 指定的 .cin 檔案，結果相同。
struct SuppliedTable
{
    enum class Filter { None, Big5, FourCodes, Phonetic }; // FourCodes 是行列的四碼模式。Phonetic 使用注音字集。
    std::shared_ptr<CTableDatabase> database;
    std::wstring table, file;
    IME_MODE mode = IME_MODE::IME_MODE_NONE;
    Filter filter = Filter::None;
    int charset = 2;
    // 自建輸入法選用的詞庫碼表，沒有 .cin 檔案。其餘欄位來自 CTableDatabase::Choose。
    bool own = false;
    std::wstring header, mark, code;
    UINT longest = 0, longestBig5 = 0;
};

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
    bool HasHiddenWord(const CStringRange& code);
    VOID CollectWord(_In_ CStringRange *pKeyCode, _Inout_ CDIMEArray<CStringRange> *pWordStrings);
    VOID CollectWord(_In_ CStringRange *pKeyCode, _Inout_ CDIMEArray<CCandidateListItem> *pItemList);

    // commonFirst 只影響 lime.db 的倉頡碼表：true 依常用程度排序，false 依字碼排序。
    VOID CollectWordForWildcard(_In_ CStringRange *psrgKeyCode, _Inout_ CDIMEArray<CCandidateListItem> *pItemList, _In_opt_ CTableDictionaryEngine* wordFreqTableDictionaryEngine = nullptr, bool commonFirst = false);

	VOID CollectWordFromConvertedString(_In_ CStringRange *pString, _Inout_ CDIMEArray<CCandidateListItem> *pItemList);
    VOID CollectWordFromConvertedStringForWildcard(_In_ CStringRange *pString, _Inout_ CDIMEArray<CCandidateListItem> *pItemList);
    void AppendDayiShortcuts(const CStringRange& code, CDIMEArray<CCandidateListItem>* items, UINT firstMain);
    // 沿用 lime.db 的大易碼表。build 為 true 時，缺少碼表或來源已更新就重新匯入。
    // 資料庫無法使用時回傳 false，查詢改為掃描檔案。
    bool PrepareDayiTable(bool build);
    // 使用自訂的 Dayi.cin 時，lime.db 沒有大易碼表就從 Windows 碼表建立。輸入仍然只使用 Dayi.cin。
    // 已有碼表時只讀取版本，不讀取 Windows 碼表。installed 是 Windows 提供的檔案，source 是個人目錄的副本。
    // 個人詞庫尚未就緒時傳回 false，呼叫端稍後再試。
    static bool BuildDayiTable(const WCHAR* installed, const WCHAR* source, LCID locale);
    // 關閉 lime.db，並釋放查詢過的對應。
    void ReleaseDayiTable()
    {
        _dayiModel.reset(); _personal.reset(); _installed.reset(); _dayiPages.clear(); _dayiText.clear();
        _supplied.reset(); _fallback.reset(); _fallbackFilter.reset(); _fallbackFile.reset(); _shares.reset();
    }
    // Big5 引擎使用主引擎的碼表，並篩選查詢結果。
    void ShareDayiTable(CTableDictionaryEngine& main);
#ifdef DIME_RUST_STORE
    // 匯入規則改變時增加這個編號，現有的碼表會重新匯入。
    static constexpr unsigned DayiRule = 2;
    // 從碼表檔案建立二碼對應，供無法使用 lime.db 的程序查詢。呼叫端負責釋放。
    LimeStore::DayiTwoKeyTable* BuildDayiTwoKeys();
#endif
    bool HasDayiTable() const { return (_dayiMain ? _dayiMain : this)->_dayiModel != nullptr; }
    // 內建的倉頡碼表沒有檔案。這個內容只有字根名稱和選字鍵，對應由 lime.db 提供。呼叫端負責釋放。
    static CFile* CreateCangjieFile();
    // 建立只有字根名稱和選字鍵的檔案，供使用隨附碼表的引擎讀取。lime.db 和 .cin 檔案都無法使用時回傳 nullptr。呼叫端負責釋放。
    static CFile* CreateSuppliedFile(const SuppliedTable& source);
    // 改由 lime.db 提供對應。使用 CreateSuppliedFile 的檔案，先呼叫 ParseConfig。
    void UseSuppliedTable(SuppliedTable source);
    const SuppliedTable* Supplied() const { return _supplied.get(); }
    // 每個注音讀音佔該字字頻的估計比例
    double ReadingShare(PCWSTR value, size_t length, PCWSTR key, size_t keyLength);
    // 開啟倉頡碼表。個人詞庫沒有碼表，或程序不能讀取個人詞庫時，讀取安裝資料夾的詞庫。
    // active 為 false 時只讀取現有的檔案，供反查使用。
    bool PrepareCangjieTable(bool active);
    // 碼表已有常用順序，不需要再依字頻排序。
    bool IsCangjieTable() const { return (_dayiMain ? _dayiMain : this)->_cangjie; }
    // 萬用字元的查詢結果也維持碼表的順序。
    bool KeepsTableOrder() const { return IsCangjieTable() || (_supplied && _supplied->own); }
	VOID ParseConfig(IME_MODE imeMode);
	VOID SetSearchSection(SEARCH_SECTION searchSection) { _searchSection =searchSection;}

	VOID SortListItemByFindKeyCode(_Inout_ CDIMEArray<CCandidateListItem> *pItemList);
	// 依 _WordFrequency 排列第 first 個以後的候選字，最常用的字在前。數值相同時不改變順序。
	VOID SortListItemByWordFrequency(_Inout_ CDIMEArray<CCandidateListItem> *pItemList, UINT first = 0);
	// 尋找 key 的資料列。CompareString 會將部分部首視為對應的漢字，因此再比對一次字元。沒有資料列或有多列時回傳 false。
	bool FindCharacter(const CStringRange& key, CStringRange& value);
	// 讀取字頻表的所有資料列。字完全相同才算同一個字。
	std::unordered_map<std::wstring, int> ReadFrequencies();
#ifdef DIME_RUST_STORE
	// 能讀取詞庫的字頻。
	static bool HasModelOrder();
	// 依詞庫的字頻排列第 first 個以後的候選字，最常用的字在前。無法讀取詞庫時不改變順序。
	static void SortListItemByModel(CDIMEArray<CCandidateListItem>* pItemList, UINT first);
#endif

	_T_RadicalMap* GetRadicalMap() { return _pRadicalMap;};
#ifdef DIME_UNIT_TESTING
    // Exposes the sorted-table index so a test can confirm that lookups use it.
    bool IsSortedForTest() const { return _sortedCIN != FALSE; }
    const _T_RadicalIndexMap* RadicalIndexMapForTest() const { return _pRadicalIndexMap; }
#endif
	DICTIONARY_TYPE GetDictionaryType() { return _dictionaryType;};

	PWCH GetSelkey() { return _pSelkey; };
	PWCH GetEndkey() { return _pEndkey; };
    // 碼表 %chardef 區段內最長的字碼長度。只有自建輸入法的碼表會計算，其他碼表回傳 0。
    UINT GetMaxCodeLength() const { return _maxCodeLength; }
    // 掃描 CIN 文字的 %chardef 區段，回傳最長的字碼長度。沒有 %chardef 區段時回傳 0。
    static UINT MaxCodeLength(_In_reads_opt_(count) const WCHAR* text, size_t count);

private:
    std::unique_ptr<SuppliedTable> _supplied;
    // 無法使用 lime.db 時才載入 .cin 檔案。候選字可能指向檔案的內容，所以保留到停用輸入法時。
    std::unique_ptr<CFile> _fallbackFile, _fallbackFilter;
    std::unique_ptr<CTableDictionaryEngine> _fallback;
    CTableDictionaryEngine* Fallback();
    std::unique_ptr<CReadingShares> _shares;
    // 隨附的碼表只有一個區段。
    bool SearchesText() const { return _supplied || _searchSection == SEARCH_SECTION::SEARCH_SECTION_TEXT; }
    bool _hasDayiShortcuts = false;
    bool _cangjie = false;                   // 使用 lime.db 的倉頡碼表。
    std::shared_ptr<Smart::Model> _personal; // 個人詞庫。升級加入倉頡碼表後，由安裝資料夾的詞庫改用這個詞庫。
    std::shared_ptr<Smart::Model> _installed; // 安裝資料夾的詞庫，包含倉頡碼表。DIME 不寫入這個檔案，所以不會鎖定。
    std::shared_ptr<Smart::Model> _dayiModel;
    std::wstring _dayiVersion;
    __time64_t _dayiModified = 0;
    bool _dayiFailed = false;       // 查詢失敗。下次啟用輸入法時重新檢查資料庫。
    std::wstring _dayiRejected;     // 不能匯入的來源版本。
    CTableDictionaryEngine* _dayiMain = nullptr;
    // 候選字只保存指標。每筆對應有固定位置，讓指標在重新匯入碼表前有效。
    // 一頁有 256 筆，查詢時才配置。放不進固定位置的文字存入 _dayiText。
    std::vector<std::unique_ptr<WCHAR[]>> _dayiPages;
    std::set<std::wstring> _dayiText;
    struct DayiRow { CStringRange code, word; };
    enum class DayiSearch { Exact, Shortcut, Pattern, Word };
    bool FindDayiRows(DayiSearch search, const CStringRange& text, std::vector<DayiRow>& rows, bool commonFirst = false);
    bool FindSuppliedRows(DayiSearch search, const CStringRange& text, std::vector<DayiRow>& rows);
    std::shared_ptr<Smart::Model> InstalledCangjie();
    void FindCangjieRows(DayiSearch search, const CStringRange& text, std::vector<DayiRow>& rows, bool commonFirst);
    DayiRow KeepDayiRow(int id, const WCHAR* code, size_t codeLength, const WCHAR* word, size_t wordLength);
    bool DayiCurrent() const;
    // 掃描檔案前呼叫。[Text] 可能已經從記憶體移除。
    void PrepareScan() { if (_hasDayiShortcuts && _searchSection == SEARCH_SECTION::SEARCH_SECTION_TEXT) _pDictionaryFile->FullText(); }
    template<class Visit> void ScanDayiShortcuts(Visit visit) const;
    template<class Visit> bool ScanDayiRows(const WCHAR* text, Visit visit) const;
    std::wstring DayiShortcutWords(const WCHAR* key);
    UINT _maxCodeLength = 0;

	CFile* _pDictionaryFile;
    LCID _locale;
	WCHAR _keywordDelimiter;
	CDIME *_pTextService;
	SEARCH_SECTION _searchSection;
	DICTIONARY_TYPE _dictionaryType;

	BOOL _sortedCIN;
	ProfileFiles::Mark _indexedVersion;

	_T_RadicalMap* _pRadicalMap;
	_T_RadicalIndexMap* _pRadicalIndexMap;

	WCHAR _pSelkey[MAX_CAND_SELKEY]=L"";
	WCHAR _pEndkey[MAX_CAND_SELKEY]=L"";

	VOID MergeSortByFindKeyCode(_Inout_ CDIMEArray<CCandidateListItem> *pItemList, int leftRange, int rightRange);

};
#endif