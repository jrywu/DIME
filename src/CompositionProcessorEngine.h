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

#ifndef COMPOSITINPROCESSORENGINE_H
#define COMPOSITINPROCESSORENGINE_H

#pragma once

#include "sal.h"
#include "TableDictionaryEngine.h"
#include "KeyHandlerEditSession.h"
#include "BaseStructure.h"
#include "File.h"
#include "PhoneticPunctuation.h"
#include "NextWords.h"
#ifdef DIME_RUST_SESSION
#include "DayiTwoCode.h"
#endif
#include "define.h"

#ifdef DIME_UNIT_TESTING
namespace DIMEUnitTests { class TableDictionaryEngineTest; class CangjieTableTest; }
namespace DIMEIntegratedTests { class TSFCoreLogicIntegrationTest; class DayiTwoCodeTest; }
#endif

// 將安裝的碼表複製到使用者資料夾。舊副本不是 DIME 隨附的碼表時，先另存，避免遺失使用者自行修改的檔案。
// 無法另存或沒有寫入權限時，保留使用者的檔案並傳回 false。
bool CopySuppliedTable(LPCWSTR installed, LPCWSTR copy);

class CCompositionProcessorEngine
{
#ifdef DIME_UNIT_TESTING
    friend class DIMEUnitTests::TableDictionaryEngineTest;
    friend class DIMEUnitTests::CangjieTableTest;
    friend class DIMEIntegratedTests::TSFCoreLogicIntegrationTest;
    friend class DIMEIntegratedTests::DayiTwoCodeTest;
#endif
public:
    CCompositionProcessorEngine(_In_opt_ CDIME *pTextService);
    ~CCompositionProcessorEngine(void);

    // Always-available minimal setup API for DIMESettings
    void SetupConfiguration(IME_MODE imeMode);
    void SetupKeystroke(IME_MODE imeMode);
    BOOL SetupDictionaryFile(IME_MODE imeMode, LCID locale=MAKELCID(MAKELANGID(LANG_CHINESE, SUBLANG_CHINESE_TRADITIONAL), SORT_DEFAULT));

    void ReleaseDictionaryFiles();

    // 這個字在選用的碼表中第一個符合 pattern 的字碼。
    std::wstring FindChosenTableCode(const std::wstring& pattern, const CStringRange& word);
    // 自建輸入法正在使用的詞庫碼表的代號，例如 cj5。使用 Generic.cin 時是空字串。
    std::wstring ChosenTableCode() const
    {
        const auto* engine = _pTableDictionaryEngine[(UINT)IME_MODE::IME_MODE_GENERIC];
        return engine && engine->Supplied() ? engine->Supplied()->code : std::wstring();
    }
    // 選用的詞庫碼表的最長字碼。使用 Generic.cin 時是 0。
    UINT ChosenTableCodeLength(bool big5) const
    {
        const auto* engine = _pTableDictionaryEngine[(UINT)IME_MODE::IME_MODE_GENERIC];
        const auto* table = engine ? engine->Supplied() : nullptr;
        return !table ? 0 : big5 ? table->longestBig5 : table->longest;
    }


    // Dictionary engine
    BOOL IsDictionaryAvailable(IME_MODE imeMode) {
        return (_pTableDictionaryEngine[(UINT)imeMode] &&
            _pTableDictionaryEngine[(UINT)imeMode]->GetRadicalMap() && !_pTableDictionaryEngine[(UINT)imeMode]->GetRadicalMap()->empty() ? TRUE : FALSE);
    }

    void GetVKeyFromPrintable(WCHAR printable, UINT* vKey, UINT* modifier);

    //_KEYSTROKE _keystrokeTable[MAX_RADICAL];
    void SetImeMode(IME_MODE imeMode) { _imeMode = imeMode; }
    IME_MODE GetImeMode() { return _imeMode; }

    _T_RadicalMap* GetRadicalMap(IME_MODE imeMode) {
        if (imeMode == IME_MODE::IME_MODE_PHONETIC && _punctuation && !_punctuation->radicals.empty())
            return &_punctuation->radicals;
        if (_pTableDictionaryEngine[(UINT)imeMode])
            return _pTableDictionaryEngine[(UINT)imeMode]->GetRadicalMap();
        else return nullptr;
    }

    // Full validation uses internal keystroke composition logic so the
    // settings UI and runtime IME behave identically.
    BOOL ValidateCompositionKeyCharFull(WCHAR ch);

  

#ifndef DIMESettings
	BOOL IsVirtualKeyNeed(UINT uCode, _In_reads_(1) WCHAR *pwch, BOOL fComposing, CANDIDATE_MODE candidateMode, BOOL hasCandidateWithWildcard, UINT candiCount, INT candiSelection, _Inout_opt_ _KEYSTROKE_STATE *pKeyState, bool inlinePreview = false, bool gridExpanded = false);

    BOOL AddVirtualKey(WCHAR wch);
    bool IsPhoneticPunctuation(WCHAR key) const;
    bool OpensSymbolList() const
    {
        return HasPhoneticPunctuation() && *_keystrokeBuffer.Get() == L'`';
    }
    // 最後一次查詢的字碼有候選字，但是全部不在字集查詢範圍內。
    // 只在顯示錯誤訊息時查詢，一般按鍵不需要等待。
    bool CharsetHidesCode();
    bool HasPhoneticPunctuation() const
    {
        return _keystrokeBuffer.GetLength() == 1 && _keystrokeBuffer.Get() &&
            IsPhoneticPunctuation(*_keystrokeBuffer.Get());
    }
    void RemoveVirtualKey(DWORD_PTR dwIndex);
    void PurgeVirtualKey();

    DWORD_PTR GetVirtualKeyLength() { return _keystrokeBuffer.GetLength(); }
    WCHAR GetVirtualKey(DWORD_PTR dwIndex);
    double PhoneticReadingShare(const CCandidateListItem& item) const
    {
        auto table = _pTableDictionaryEngine[(UINT)Global::imeMode];
        return table ? table->ReadingShare(item._ItemString.Get(),item._ItemString.GetLength(),
            item._FindKeyCode.Get(),item._FindKeyCode.GetLength()) : 1;
    }

	void GetReadingString(_Inout_ CStringRange *pReadingString, _Inout_opt_ BOOL *pIsWildcardIncluded, _In_opt_ CStringRange *pKeyCode = nullptr);
    void GetCandidateList(_Inout_ CDIMEArray<CCandidateListItem> *pCandidateList, BOOL isIncrementalWordSearch, BOOL isWildcardSearch, BOOL isArrayPhraseEnding = FALSE);
    void GetCandidateStringInConverted(CStringRange &searchString, _In_ CDIMEArray<CCandidateListItem> *pCandidateList, bool lookupOnly = false);
    static bool HasExactDuplicates(const CDIMEArray<CCandidateListItem>& candidates, UINT pageSize);
    // 將候選字清單的選字鍵和寬度改為聯想字的設定。
    void PreparePhraseList(const CDIMEArray<CCandidateListItem>& list);
    // 第一頁中，在 words 裡排名最前面的候選字。沒有時是 0。候選字的順序不變。
    static UINT BestNextWord(const CDIMEArray<CCandidateListItem>& candidates, const std::vector<Smart::NextWord>& words, UINT pageSize, bool incremental = false);
    static UINT FirstPhraseMatch(const CDIMEArray<CCandidateListItem>& candidates, const CDIMEArray<CCandidateListItem>& phrases, UINT pageSize, bool incremental = false);

	//reverse converion
	HRESULT GetReverseConversionResults(IME_MODE imeMode, _In_ LPCWSTR lpstrToConvert, _Inout_ CDIMEArray<CCandidateListItem> *pCandidateList);

	//Han covert
	BOOL GetSCFromTC(CStringRange* stringToConvert, CStringRange* convertedString);
	BOOL GetTCFromSC(CStringRange* stringToConvert, CStringRange* convertedString);

    // Preserved key handler
    void OnPreservedKey(REFGUID rguid, _Out_ BOOL *pIsEaten, _In_ ITfThreadMgr *pThreadMgr, TfClientId tfClientId);

    // Escape input mode (symbol input for Dayi/Array, custom phrase for Phonetic)
    BOOL IsEscapeInputChar(WCHAR wch);
	BOOL IsEscapeInput();
	BOOL IsEscapeInputLeading();

	//Phonetic composingkey
	BOOL isEndComposingKey(WCHAR wch);
    // 自建輸入法的滿碼判斷。滿碼長度取自目前使用的碼表。
    bool IsFullCode();


	//Dayi Address characters direct input
	BOOL IsDayiAddressChar(WCHAR wch);
	WCHAR GetDayiAddressChar(WCHAR wch);

	//Array short code and special code
	BOOL IsArrayShortCode();
	DWORD_PTR CollectWordFromArraySpeicalCode(_Inout_opt_ const WCHAR **ppwchSpecialCodeResultString);
	BOOL GetArraySpeicalCodeFromConvertedText(_In_ CStringRange *inword, _Inout_opt_ CStringRange *csrResult);
	
    BOOL IsDoubleSingleByte(WCHAR wch);
    //BOOL IsWildcard() { return _isWildcard; }
    //BOOL IsDisableWildcardAtFirst() { return _isDisableWildcardAtFirst; }
    BOOL IsWildcardChar(WCHAR wch) { return ((IsWildcardOneChar(wch) || IsWildcardAllChar(wch)) ? TRUE : FALSE); }
    BOOL IsWildcardOneChar(WCHAR wch) { return (wch==L'?' ? TRUE : FALSE); }
    BOOL IsWildcardAllChar(WCHAR wch) { return (wch==L'*' ? TRUE : FALSE); }
    BOOL IsKeystrokeSort() { return _isKeystrokeSort; }

  

#ifdef DIME_RUST_SESSION
    // 大易二碼模式的碼表和選字鍵。全碼模式不使用。
    CDayiTwoCode& TwoCode() { return _twoCode; }
#endif
    inline CCandidateRange *GetCandidateListIndexRange() { return _pActiveCandidateListIndexRange; }
    inline UINT GetCandidateListPhraseModifier() { return _candidateListPhraseModifier; }
    bool HasCustomPhrases() const
    {
        return _pPhraseTableDictionaryEngine && _pPhraseTableDictionaryEngine->GetDictionaryType() == DICTIONARY_TYPE::CIN_DICTIONARY;
    }
    inline UINT GetCandidateWindowWidth() { return _candidateWndWidth; }
	inline UINT GetCandidatePageSize() { return _candidatePageSize; }


    void SetupPreserved(_In_ ITfThreadMgr *pThreadMgr, TfClientId tfClientId);
	void SetupCandidateListRange(IME_MODE imeMode);

	BOOL SetupHanCovertTable();
	BOOL SetupTCFreqTable();
#ifdef DIME_RUST_STORE
	// 有使用者的檔案無法讀取時，傳回要顯示的訊息，否則傳回空字串。每個檔案在恢復讀取以前只傳回一次。
	static std::wstring TakeTableNotice();
	bool HasOwnFrequencyTable();
	bool HasOwnConversionTable();
#endif


	static IME_MODE GetImeModeFromGuidProfile(REFGUID guidLanguageProfile);
	void SetImeMode(REFGUID guidLanguageProfile) { _imeMode = GetImeModeFromGuidProfile(guidLanguageProfile);}
	
#endif // DIMESettings
private:

    bool _dayiTableChecked = false; // 使用 Dayi.cin 時，每次啟用只檢查一次 lime.db 的大易碼表。
    PhoneticPunctuation* _punctuation = nullptr;
    __int64 _phoneModified = -1;
    bool _useImportedPhone = false;
    CFile* _pTableDictionaryFile[IM_SLOTS];
    CFile* _pCustomTableDictionaryFile[IM_SLOTS];
    CFile* _pPhraseDictionaryFile;
    CFile* _pArrayShortCodeDictionaryFile;
    CFile* _pArrayPhraseDictionaryFile;
    CFile* _pArrayExtBDictionaryFile;
    CFile* _pArrayExtCDDictionaryFile;
    CFile* _pArrayExtEDictionaryFile;
    CFile* _pArraySpecialCodeDictionaryFile;
    CFile* _pTCSCTableDictionaryFile;
    CFile* _pTCFreqTableDictionaryFile;

    CFile* _pBig5TableDictionaryFile[IM_SLOTS];


    IME_MODE _imeMode;

    CTableDictionaryEngine* _pTableDictionaryEngine[IM_SLOTS];
    CTableDictionaryEngine* _pCustomTableDictionaryEngine[IM_SLOTS];
    CTableDictionaryEngine* _pPhraseTableDictionaryEngine;
    CTableDictionaryEngine* _pArrayShortCodeTableDictionaryEngine;
    CTableDictionaryEngine* _pArrayPhraseTableDictionaryEngine;
    CTableDictionaryEngine* _pArrayExtBTableDictionaryEngine;
    CTableDictionaryEngine* _pArrayExtCDTableDictionaryEngine;
    CTableDictionaryEngine* _pArrayExtETableDictionaryEngine;
    CTableDictionaryEngine* _pArraySpecialCodeTableDictionaryEngine;
    CTableDictionaryEngine* _pTCSCTableDictionaryEngine;
    CTableDictionaryEngine* _pTCFreqTableDictionaryEngine;

    CTableDictionaryEngine* _pBig5TableDictionaryEngine[IM_SLOTS];

    // 開啟一個隨附的碼表。使用者在個人資料夾中有自己的檔案時，只使用該檔案。回傳 false 表示沒有可用的碼表。
    // 重新載入使用者改過的檔案時，updated 設為 true。
    // 無法讀取使用者的檔案時，改用隨附的碼表，並記下要顯示的訊息。
    bool SetupTable(CFile*& file, CTableDictionaryEngine*& engine, LPCWSTR table, LPCWSTR name, IME_MODE imeMode, LCID locale, bool* updated = nullptr);
    CTableDictionaryEngine* CreateSuppliedEngine(CFile*& file, SuppliedTable source, LCID locale);
    // 準備自建輸入法選用的詞庫碼表。回傳 false 表示使用者沒有選用，或目前無法使用，此時載入使用者的 Generic.cin。
    // 無法使用選用的碼表時，記下要顯示的訊息。
    bool SetupGenericTable(bool ownFile, LCID locale);
    std::shared_ptr<CTableDatabase> _tables;
    void SetupBig5Engine(IME_MODE imeMode, LCID locale);

    BOOL _isKeystrokeSort;
    BOOL _isWildCardWordFreqSort;

    CDIMEArray<_KEYSTROKE> _KeystrokeComposition;
    WCHAR* _pEndkey;

    CDIME* _pTextService;
 

    //static const int OUT_OF_FILE_INDEX = -1;

#ifndef DIMESettings


    BOOL IsVirtualKeyKeystrokeComposition(UINT uCode, PWCH pwch, _Inout_opt_ _KEYSTROKE_STATE *pKeyState, KEYSTROKE_FUNCTION function);
    //BOOL IsVirtualKeyKeystrokeCandidate(UINT uCode, _In_ _KEYSTROKE_STATE *pKeyState, CANDIDATE_MODE candidateMode, _Out_ BOOL *pfRetCode, _In_ CDIMEArray<_KEYSTROKE> *pKeystrokeMetric);
    BOOL IsKeystrokeRange(UINT uCode, PWCH pwch, _Inout_opt_ _KEYSTROKE_STATE *pKeyState, CANDIDATE_MODE candidateMode);

	
    class XPreservedKey;
    void SetPreservedKey(const CLSID clsid, TF_PRESERVEDKEY & tfPreservedKey, _In_z_ LPCWSTR pwszDescription, _Out_ XPreservedKey *pXPreservedKey);
    BOOL InitPreservedKey(_In_ XPreservedKey *pXPreservedKey, _In_ ITfThreadMgr *pThreadMgr, TfClientId tfClientId);
    BOOL CheckShiftKeyOnly(_In_ CDIMEArray<TF_PRESERVEDKEY> *pTSFPreservedKeyTable);
  

    
	//void sortListItemByFindWordFreq(_Inout_ CDIMEArray<CCandidateListItem> *pCandidateList);

    CStringRange _keystrokeBuffer;

	

    BOOL _hasWildcardIncludedInKeystrokeBuffer;
    std::wstring _emptyCode; // 最後一次查詢沒有候選字的字碼。

    TfClientId  _tfClientId;

    

    // Preserved key data
    class XPreservedKey
    {
    public:
        XPreservedKey();
        ~XPreservedKey();
        BOOL UninitPreservedKey(_In_ ITfThreadMgr *pThreadMgr);

    public:
        CDIMEArray<TF_PRESERVEDKEY> TSFPreservedKeyTable;
        GUID Guid;
        LPCWSTR Description;
    };

    XPreservedKey _PreservedKey_IMEMode;
    XPreservedKey _PreservedKey_DoubleSingleByte;
	XPreservedKey _PreservedKey_Config;
	XPreservedKey _PreservedKey_HanConvert;
 

	CCandidateRange* _pActiveCandidateListIndexRange;
	CCandidateRange _candidateListIndexRange;
#ifdef DIME_RUST_SESSION
    CDayiTwoCode _twoCode;
#endif
	CCandidateRange _phraseCandidateListIndexRange;
    UINT _candidateListPhraseModifier;
    UINT _candidateWndWidth; 
	UINT _candidatePageSize;

	
	private:  //phonetic composition
	//PHONETIC_KEYBOARD_LAYOUT phoneticKeyboardLayout;
	UINT phoneticSyllable;
	UINT addPhoneticKey(WCHAR* pwch);
	UINT removeLastPhoneticSymbol();
	
	CStringRange buildKeyStrokesFromPhoneticSyllable(UINT syllable);
	WCHAR VPSymbolToStandardLayoutChar(UINT syllable);

#endif
};

#endif

