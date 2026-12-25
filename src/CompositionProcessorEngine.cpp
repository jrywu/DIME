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
//#define DEBUG_PRINT
#include "DIME.h"
#include "CompositionProcessorEngine.h"
#include "PhoneticPunctuation.h"
#include "PhoneticSymbols.h"
#include "Globals.h"
#include "Compartment.h"
#include "LanguageBar.h"

#define MAX_READINGSTRING 64

//////////////////////////////////////////////////////////////////////
//
// CompositionProcessorEngine implementation.
//
//////////////////////////////////////////////////////////////////////+---------------------------------------------------------------------------
//
// ctor
//
//----------------------------------------------------------------------------

CCompositionProcessorEngine::CCompositionProcessorEngine(_In_opt_ CDIME *pTextService)
{
	debugPrint(L"CCompositionProcessorEngine::CCompositionProcessorEngine() constructor");
	_pTextService = pTextService;
	if (_pTextService)
		_pTextService->AddRef();

	_imeMode = IME_MODE::IME_MODE_NONE;


	for (UINT i = 0; i < IM_SLOTS; i++)
	{
		_pTableDictionaryEngine[i] = nullptr;
		_pTableDictionaryFile[i] = nullptr;
		_pCustomTableDictionaryEngine[i] = nullptr;
		_pCustomTableDictionaryFile[i] = nullptr;
		_pBig5TableDictionaryEngine[i] = nullptr;
		_pBig5TableDictionaryFile[i] = nullptr;
	}

#ifndef DIMESettings
	//phoneticKeyboardLayout = PHONETIC_STANDARD_KEYBOARD_LAYOUT;
	phoneticSyllable = 0;

	_tfClientId = TF_CLIENTID_NULL;
	_pActiveCandidateListIndexRange = &_candidateListIndexRange;
	_hasWildcardIncludedInKeystrokeBuffer = FALSE;


	_candidateWndWidth = DEFAULT_CAND_ITEM_LENGTH + TRAILING_SPACE;  //default with =  3 charaters +  trailling space
	_candidateListPhraseModifier = 0;
	_candidatePageSize = 0;
#endif

	//Array
	_pArrayShortCodeTableDictionaryEngine = nullptr;
	_pArrayShortCodeDictionaryFile = nullptr;

	_pArraySpecialCodeTableDictionaryEngine = nullptr;
	_pArraySpecialCodeDictionaryFile = nullptr;

	_pArrayExtBTableDictionaryEngine = nullptr;
	_pArrayExtBDictionaryFile = nullptr;

	_pArrayExtCDTableDictionaryEngine = nullptr;
	_pArrayExtCDDictionaryFile = nullptr;

	_pArrayExtETableDictionaryEngine = nullptr;
	_pArrayExtEDictionaryFile = nullptr;

	_pArrayPhraseTableDictionaryEngine = nullptr;
	_pArrayPhraseDictionaryFile = nullptr;

	//Phrase
	_pPhraseTableDictionaryEngine = nullptr;
	_pPhraseDictionaryFile = nullptr;

	//TCSC
	_pTCSCTableDictionaryEngine = nullptr;
	_pTCSCTableDictionaryFile = nullptr;
	_pTCFreqTableDictionaryEngine = nullptr;
	_pTCFreqTableDictionaryFile = nullptr;

	_pEndkey = nullptr;




	_isKeystrokeSort = FALSE;

	_isWildCardWordFreqSort = TRUE;







}

//+---------------------------------------------------------------------------
//
// dtor
//
//----------------------------------------------------------------------------

CCompositionProcessorEngine::~CCompositionProcessorEngine()
{
	debugPrint(L"CCompositionProcessorEngine::~CCompositionProcessorEngine() destructor");
	if (_pTextService) 
		_pTextService->Release();
	ReleaseDictionaryFiles();
}

BOOL CCompositionProcessorEngine::ValidateCompositionKeyCharFull(WCHAR ch)
{
    WCHAR c = towupper(ch);
    debugPrint(L"CCompositionProcessorEngine::ValidateCompositionKeyCharFull() char = %c", c);
    if (c < 32 || c >= 32 + MAX_RADICAL)
        return FALSE;
    if ((c - 32) < 0 || (UINT)(c - 32) >= _KeystrokeComposition.Count())
        return FALSE;
    const _KEYSTROKE& ks = *_KeystrokeComposition.GetAt(c - 32);
    debugPrint(L"KeystrokeComposition entry: Index=%d, Printable=%c, CandIndex=%c, VirtualKey=0x%02X, Modifiers=0x%02X, Function=%d",
        ks.Index, ks.Printable, ks.CandIndex, ks.VirtualKey, ks.Modifiers, ks.Function);
    return ks.Function == KEYSTROKE_FUNCTION::FUNCTION_INPUT ? TRUE : FALSE;
}

#ifndef DIMESettings
//+---------------------------------------------------------------------------
//
// GetReadingString
// Retrieves string from Composition Processor Engine.
// param
//     [out] pReadingString - Specified returns pointer of CUnicodeString.
// returns
//     none
//
//----------------------------------------------------------------------------

void CCompositionProcessorEngine::GetReadingString(_Inout_ CStringRange *pReadingString, _Inout_opt_ BOOL *pIsWildcardIncluded, _In_opt_ CStringRange *pKeyCode)
{
	debugPrint(L"CCompositionProcessorEngine::GetReadingStrings() ");
	if (!IsDictionaryAvailable(Global::imeMode))
	{
		debugPrint(L"CCompositionProcessorEngine::GetReadingStrings() dictionary is not available.");
		return;
	}

	CStringRange* pKeyStrokeBuffer = nullptr;
	pKeyStrokeBuffer = (pKeyCode == nullptr) ? &_keystrokeBuffer : pKeyCode;
	*pReadingString = *pKeyStrokeBuffer;

	CStringRange oneKeystroke;

	_hasWildcardIncludedInKeystrokeBuffer = FALSE;

	if (pKeyStrokeBuffer->GetLength())
	{

		PWCHAR pwchRadical;
		pwchRadical = new (std::nothrow) WCHAR[MAX_READINGSTRING];
		if (pwchRadical == NULL) return; // should not happen
		*pwchRadical = L'\0';

		auto radicals = GetRadicalMap(Global::imeMode);
		if (radicals &&
			radicals->size() && !IsEscapeInput())
		{

			for (DWORD index = 0; index < pKeyStrokeBuffer->GetLength(); index++)
			{
				if (radicals &&
					radicals->size() && !IsEscapeInput()) // if radicalMap is valid (size()>0), then convert the keystroke buffer
				{
					_T_RadicalMap::iterator item =
						radicals->find(towupper(*(pKeyStrokeBuffer->Get() + index)));
					if (radicals &&
						item != radicals->end())
					{
						assert(wcslen(pwchRadical) + wcslen(item->second) < MAX_READINGSTRING - 1);
						StringCchCat(pwchRadical, MAX_READINGSTRING, item->second);
					}
					else
					{
						assert(wcslen(pwchRadical) + 1 < MAX_READINGSTRING - 1);
						StringCchCatN(pwchRadical, MAX_READINGSTRING, (pKeyStrokeBuffer->Get() + index), 1);
					}
				}

				oneKeystroke.Set(pKeyStrokeBuffer->Get() + index, 1);
				
				if (IsWildcardChar(*oneKeystroke.Get()))
					_hasWildcardIncludedInKeystrokeBuffer = TRUE;
				
			}
			pReadingString->Set(pwchRadical, wcslen(pwchRadical));
		}
		else if (pKeyStrokeBuffer->GetLength())
		{
			assert(wcslen(pwchRadical) + pKeyStrokeBuffer->GetLength() < MAX_READINGSTRING - 1);
			StringCchCatN(pwchRadical, MAX_READINGSTRING, (pKeyStrokeBuffer->Get()), pKeyStrokeBuffer->GetLength());
			pReadingString->Set(pwchRadical, wcslen(pwchRadical));
		}

	}
	if (pIsWildcardIncluded)
		*pIsWildcardIncluded = _hasWildcardIncludedInKeystrokeBuffer;
}

//+---------------------------------------------------------------------------
//
// GetCandidateList
//
//----------------------------------------------------------------------------

bool CCompositionProcessorEngine::IsPhoneticPunctuation(WCHAR key) const
{
    return Global::imeMode == IME_MODE::IME_MODE_PHONETIC && CConfig::GetPhoneticPunctuation() &&
        _punctuation && _punctuation->contains(key);
}

void CCompositionProcessorEngine::GetCandidateList(_Inout_ CDIMEArray<CCandidateListItem> *pCandidateList, BOOL isIncrementalWordSearch, BOOL isWildcardSearch, BOOL isArrayPhraseEnding)
{
	_emptyCode.clear();
	if (isArrayPhraseEnding && CConfig::FourCodeMode(Global::imeMode)) return;
	debugPrint(L"CCompositionProcessorEngine::GetCandidateList(), isIncrementalWordSearch = %d, isWildcardSearch = %d, isArrayPhraseEnding =%d ", isIncrementalWordSearch, isWildcardSearch, isArrayPhraseEnding);
	if (!IsDictionaryAvailable(Global::imeMode) || pCandidateList == nullptr || _keystrokeBuffer.Get() == nullptr)
	{
		return;
	}

	// Select between the Big5-filtered engine and the normal engine.
	bool needBig5 =
		(Global::imeMode == IME_MODE::IME_MODE_ARRAY &&
		 CConfig::GetArrayScope() == ARRAY_SCOPE::ARRAY30_BIG5) ||
		(Global::imeMode != IME_MODE::IME_MODE_ARRAY &&
		 Global::imeMode != IME_MODE::IME_MODE_PHONETIC && CConfig::GetBig5Filter());

	CTableDictionaryEngine* pMainEngine =
		(needBig5 && _pBig5TableDictionaryEngine[(UINT)Global::imeMode])
		? _pBig5TableDictionaryEngine[(UINT)Global::imeMode]
		: _pTableDictionaryEngine[(UINT)Global::imeMode];

	//Check if only *, ? in _keystrokebuffer
	UINT virtualKeyLen = (UINT)GetVirtualKeyLength();

	if (virtualKeyLen > 0)
	{
		if (virtualKeyLen == 1 && IsWildcardChar(*_keystrokeBuffer.Get()))
		{
			CCandidateListItem* pLI = nullptr;
			CStringRange readingString;
			GetReadingString(&readingString, FALSE);

			pLI = pCandidateList->Append();
			pLI->_FindKeyCode = _keystrokeBuffer;
			// Convert wildcard to full-width if in full-shape mode
			if (_pTextService && _pTextService->_GetFullShape())
			{
				PWCHAR pwch = new (std::nothrow) WCHAR[2];
				if (pwch)
				{
					pwch[0] = IsWildcardAllChar(*_keystrokeBuffer.Get())
						? L'＊'   // fullwidth asterisk U+FF0A
						: L'？';  // fullwidth question mark U+FF1F
					pwch[1] = L'\0';
					pLI->_ItemString.Set(pwch, 1);
				}
				else
					pLI->_ItemString = readingString;
			}
			else
				pLI->_ItemString = readingString;
			_hasWildcardIncludedInKeystrokeBuffer = FALSE;
			return;
		}

		//Check if all wildcard
		BOOL allWildCard = TRUE;
		for (UINT i = 0; i < virtualKeyLen; i++)
		{
			allWildCard = IsWildcardChar(*(_keystrokeBuffer.Get() + i));
			if (!allWildCard) break;
		}
		if (allWildCard)
		{
			_hasWildcardIncludedInKeystrokeBuffer = FALSE;
			return;
		}


	}

	_pActiveCandidateListIndexRange = &_candidateListIndexRange;  // Reset the active cand list range

	// 行列30依「以'鍵查詢自建詞庫」決定由哪個鍵查詢自建詞庫。行列40沒有 ' 查詞鍵，一律查詢自建詞庫。
	const BOOL searchCustomTable = Global::imeMode != IME_MODE::IME_MODE_ARRAY ||
		CConfig::GetArrayScope() == ARRAY_SCOPE::ARRAY40_BIG5 ||
		CConfig::GetArraySingleQuoteCustomPhrase() == isArrayPhraseEnding;

	// check keystroke buffer already has wildcard char which end user want wildcard search
	DWORD wildcardIndex = 0;
	BOOL isFindWildcard = FALSE;

	for (wildcardIndex = 0; wildcardIndex < _keystrokeBuffer.GetLength(); wildcardIndex++)
	{
		if (IsWildcardChar(*(_keystrokeBuffer.Get() + wildcardIndex)))
		{
			isFindWildcard = TRUE;
			break;
		}
	}
	

	if (isIncrementalWordSearch && IsArrayShortCode() && !isFindWildcard) //array short code mode
	{
		if (_pArrayShortCodeTableDictionaryEngine == nullptr)
		{
			pMainEngine->SetSearchSection(SEARCH_SECTION::SEARCH_SECTION_PRHASE_FROM_KEYSTROKE);
			pMainEngine->CollectWord(&_keystrokeBuffer, pCandidateList);
		}
		else
		{
			_pArrayShortCodeTableDictionaryEngine->CollectWord(&_keystrokeBuffer, pCandidateList);
		}
	}
	else if (isIncrementalWordSearch && 
		!(Global::imeMode == IME_MODE::IME_MODE_ARRAY && CConfig::GetArrayScope()!= ARRAY_SCOPE::ARRAY40_BIG5))
	{
		CStringRange wildcardSearch;
		DWORD_PTR keystrokeBufLen = _keystrokeBuffer.GetLength() + 3;


		PWCHAR pwch = new (std::nothrow) WCHAR[keystrokeBufLen];
		if (!pwch)  return;

		StringCchCopyN(pwch, keystrokeBufLen, _keystrokeBuffer.Get(), _keystrokeBuffer.GetLength());
		if (!isFindWildcard)
		{
			StringCchCat(pwch, keystrokeBufLen, L"*");
		}

		size_t len = 0;
		if (StringCchLength(pwch, STRSAFE_MAX_CCH, &len) == S_OK)
		{
			wildcardSearch.Set(pwch, len);
		}
		else
		{
			delete[] pwch;
			return;
		}
		BOOL customTablePriority = CConfig::getCustomTablePriority();
		//search custom table with priority
		if (_pCustomTableDictionaryEngine[(UINT)Global::imeMode] && customTablePriority)
			_pCustomTableDictionaryEngine[(UINT)Global::imeMode]->CollectWordForWildcard(&wildcardSearch, pCandidateList);
		pMainEngine->SetSearchSection(SEARCH_SECTION::SEARCH_SECTION_TEXT);
        const UINT firstMain = pCandidateList->Count();
		pMainEngine->CollectWordForWildcard(&wildcardSearch, pCandidateList, nullptr, isFindWildcard);
        if (!isFindWildcard && Global::imeMode == IME_MODE::IME_MODE_DAYI)
            pMainEngine->AppendDayiShortcuts(_keystrokeBuffer, pCandidateList, firstMain);
		//search custom table without priority
		if (_pCustomTableDictionaryEngine[(UINT)Global::imeMode] && !customTablePriority)
			_pCustomTableDictionaryEngine[(UINT)Global::imeMode]->CollectWordForWildcard(&wildcardSearch, pCandidateList);


		if (pCandidateList && 0 >= pCandidateList->Count())
		{
			delete[] pwch;
			return;
		}

		if (IsKeystrokeSort())
		{
			pMainEngine->SortListItemByFindKeyCode(pCandidateList);
		}

		const DWORD_PTR typedLength = _keystrokeBuffer.GetLength();
		for (UINT index = 0; index < pCandidateList->Count(); index++)
		{
			CCandidateListItem *pLI = pCandidateList->GetAt(index);
			if (!pLI)
				continue;

			// A wildcard can match zero characters. Only display the remaining keys.
			CStringRange& key = pLI->_FindKeyCode;
			if (key.GetLength() <= typedLength)
				key.Clear();
			else
				key.Set(key.Get() + typedLength, key.GetLength() - typedLength);
		}

		delete[] pwch;
	}
	else if (IsEscapeInput() && (Global::imeMode == IME_MODE::IME_MODE_DAYI || Global::imeMode == IME_MODE::IME_MODE_ARRAY))
	{
		if (pMainEngine->GetDictionaryType() == DICTIONARY_TYPE::TTS_DICTIONARY)
			pMainEngine->SetSearchSection(SEARCH_SECTION::SEARCH_SECTION_SYMBOL);
		pMainEngine->CollectWord(&_keystrokeBuffer, pCandidateList);
	}
	else if (IsEscapeInput() && Global::imeMode == IME_MODE::IME_MODE_PHONETIC)
	{
		// Phonetic custom phrase: strip '\' prefix, search custom phrase table with wildcard
		DWORD_PTR keyLen = _keystrokeBuffer.GetLength() - 1;
		PWCHAR pwchCustom = new (std::nothrow) WCHAR[keyLen + 2];
		if (pwchCustom)
		{
			StringCchCopyN(pwchCustom, keyLen + 2, _keystrokeBuffer.Get() + 1, keyLen);
			StringCchCat(pwchCustom, keyLen + 2, L"*");
			CStringRange customPhraseKey;
			customPhraseKey.Set(pwchCustom, keyLen + 1);

			if (_pCustomTableDictionaryEngine[(UINT)Global::imeMode])
				_pCustomTableDictionaryEngine[(UINT)Global::imeMode]->CollectWordForWildcard(
					&customPhraseKey, pCandidateList);

			delete[] pwchCustom;
		}
	}
	else if (isWildcardSearch)
	{

		//Prepare for sorting candidate list with TC frequency table
		// 內建的倉頡碼表已有常用順序。
		const bool sortByFrequency = _isWildCardWordFreqSort && !(pMainEngine && pMainEngine->IsCangjieTable());
#ifdef DIME_RUST_STORE
		// 優先使用使用者修改過的 TCFreq.cin。沒有這個檔案時，依詞庫的字頻排列。無法讀取詞庫時，使用隨附的 TCFreq.cin。
		const bool useFrequencyFile = sortByFrequency && (HasOwnFrequencyTable() || !CTableDictionaryEngine::HasModelOrder());
		if (useFrequencyFile) SetupTCFreqTable();
#else
		const bool useFrequencyFile = sortByFrequency;
		if (useFrequencyFile && _pTCFreqTableDictionaryEngine == nullptr) SetupTCFreqTable();
#endif
		CTableDictionaryEngine* const frequencies = useFrequencyFile ? _pTCFreqTableDictionaryEngine : nullptr;

		//Phonetic anytone
		BOOL phoneticAnyTone = FALSE;
		CStringRange noToneKeyStroke;
		if (Global::imeMode == IME_MODE::IME_MODE_PHONETIC && ((phoneticSyllable&vpToneMask) == vpAnyTone))
		{
			phoneticAnyTone = TRUE;
			noToneKeyStroke = buildKeyStrokesFromPhoneticSyllable(phoneticSyllable&(~vpToneMask));
		}

		// search custom table with priority
		BOOL customPhrasePriority = CConfig::getCustomTablePriority();
		if (_pCustomTableDictionaryEngine[(UINT)Global::imeMode] && customPhrasePriority)
		{
			if (phoneticAnyTone)
				_pCustomTableDictionaryEngine[(UINT)Global::imeMode]->CollectWordForWildcard(&noToneKeyStroke, pCandidateList);
			if (searchCustomTable)
				_pCustomTableDictionaryEngine[(UINT)Global::imeMode]->CollectWordForWildcard(&_keystrokeBuffer, pCandidateList);
		}

		//Search IM table
		const UINT firstMain = pCandidateList->Count();
		if (pMainEngine && phoneticAnyTone)
			pMainEngine->CollectWordForWildcard(&noToneKeyStroke, pCandidateList, frequencies);

		//Search Main table
		pMainEngine->SetSearchSection(SEARCH_SECTION::SEARCH_SECTION_TEXT);
		if (Global::imeMode != IME_MODE::IME_MODE_ARRAY || (Global::imeMode == IME_MODE::IME_MODE_ARRAY && !isArrayPhraseEnding))
			pMainEngine->CollectWordForWildcard(&_keystrokeBuffer, pCandidateList, frequencies, true);
		else if (Global::imeMode == IME_MODE::IME_MODE_ARRAY && CConfig::GetArrayScope() != ARRAY_SCOPE::ARRAY40_BIG5
				&& _pArrayPhraseTableDictionaryEngine && isArrayPhraseEnding)
			_pArrayPhraseTableDictionaryEngine->CollectWordForWildcard(&_keystrokeBuffer, pCandidateList);

		//Sort candidate list with TC frequency table
		// 優先列出的自建詞保持在前。
		if (pMainEngine &&
			frequencies && !isArrayPhraseEnding)
			pMainEngine->SortListItemByWordFrequency(pCandidateList, firstMain);
#ifdef DIME_RUST_STORE
		else if (sortByFrequency && !isArrayPhraseEnding)
			CTableDictionaryEngine::SortListItemByModel(pCandidateList, firstMain);
#endif
		


		//Search cutom table without priority
		if (_pCustomTableDictionaryEngine[(UINT)Global::imeMode] && !customPhrasePriority)
		{
			if (phoneticAnyTone)
				_pCustomTableDictionaryEngine[(UINT)Global::imeMode]->CollectWordForWildcard(&noToneKeyStroke, pCandidateList);
			else if (searchCustomTable)
				_pCustomTableDictionaryEngine[(UINT)Global::imeMode]->CollectWordForWildcard(&_keystrokeBuffer, pCandidateList);
		}

		// Cleanup noToneKeyStroke buffer after last use
		if (phoneticAnyTone && noToneKeyStroke.Get())
		{
			delete[] noToneKeyStroke.Get();
		}

		//Search Array unicode extensions
		if (Global::imeMode == IME_MODE::IME_MODE_ARRAY && !isArrayPhraseEnding
			&& CConfig::GetArrayScope() != ARRAY_SCOPE::ARRAY40_BIG5
			&& CConfig::GetArrayScope() != ARRAY_SCOPE::ARRAY30_UNICODE_EXT_A )
		{
			switch (CConfig::GetArrayScope())
			{

			case ARRAY_SCOPE::ARRAY30_UNICODE_EXT_AB:
				if (_pArrayExtBTableDictionaryEngine)	_pArrayExtBTableDictionaryEngine->CollectWordForWildcard(&_keystrokeBuffer, pCandidateList);
				break;
			case ARRAY_SCOPE::ARRAY30_UNICODE_EXT_ABCD:
				if (_pArrayExtBTableDictionaryEngine)	_pArrayExtBTableDictionaryEngine->CollectWordForWildcard(&_keystrokeBuffer, pCandidateList);
				if (_pArrayExtCDTableDictionaryEngine)	_pArrayExtCDTableDictionaryEngine->CollectWordForWildcard(&_keystrokeBuffer, pCandidateList);
				break;
			case ARRAY_SCOPE::ARRAY30_UNICODE_EXT_A_TO_J:
				if (_pArrayExtBTableDictionaryEngine)	_pArrayExtBTableDictionaryEngine->CollectWordForWildcard(&_keystrokeBuffer, pCandidateList);
				if (_pArrayExtCDTableDictionaryEngine)	_pArrayExtCDTableDictionaryEngine->CollectWordForWildcard(&_keystrokeBuffer, pCandidateList);
				if (_pArrayExtETableDictionaryEngine)	_pArrayExtETableDictionaryEngine->CollectWordForWildcard(&_keystrokeBuffer, pCandidateList);
				break;
			default:
				break;
			}

		}


	}
	else
	{
		
		// search custom table with priority
		BOOL customPhrasePriority = CConfig::getCustomTablePriority();
		if (_pCustomTableDictionaryEngine[(UINT)Global::imeMode] && customPhrasePriority && searchCustomTable)
			_pCustomTableDictionaryEngine[(UINT)Global::imeMode]->CollectWord(&_keystrokeBuffer, pCandidateList);

		pMainEngine->SetSearchSection(SEARCH_SECTION::SEARCH_SECTION_TEXT);

		if (pMainEngine &&
			(Global::imeMode != IME_MODE::IME_MODE_ARRAY || (Global::imeMode == IME_MODE::IME_MODE_ARRAY && !isArrayPhraseEnding)) )
			pMainEngine->CollectWord(&_keystrokeBuffer, pCandidateList);
		else if (Global::imeMode == IME_MODE::IME_MODE_ARRAY && CConfig::GetArrayScope() != ARRAY_SCOPE::ARRAY40_BIG5 &&
					_pArrayPhraseTableDictionaryEngine && isArrayPhraseEnding)  // Array Phrase 
			_pArrayPhraseTableDictionaryEngine->CollectWord(&_keystrokeBuffer, pCandidateList);

		// search custom table without priority
		debugPrint(L"CCompositionProcessorEngine::GetCandidateList(), CConfig::GetArraySingleQuoteCustomPhrase() = %d, isArrayPhraseEnding = %d ", 
			CConfig::GetArraySingleQuoteCustomPhrase(), isArrayPhraseEnding);
		if (_pCustomTableDictionaryEngine[(UINT)Global::imeMode] && !customPhrasePriority && searchCustomTable)
			_pCustomTableDictionaryEngine[(UINT)Global::imeMode]->CollectWord(&_keystrokeBuffer, pCandidateList);


        // 注音主碼表與自建碼表均未命中時，接著查詢標點碼表。
        if (!pCandidateList->Count() && HasPhoneticPunctuation())
        {
            const bool eten = CConfig::getPhoneticKeyboardLayout() ==
                PHONETIC_KEYBOARD_LAYOUT::PHONETIC_ETEN_KEYBOARD_LAYOUT;
            _punctuation->collect(*_keystrokeBuffer.Get(), eten, pCandidateList);
        }

		//Search Array unicode extensions
		if (Global::imeMode == IME_MODE::IME_MODE_ARRAY && !isArrayPhraseEnding
			&& CConfig::GetArrayScope() != ARRAY_SCOPE::ARRAY40_BIG5
			&& CConfig::GetArrayScope() != ARRAY_SCOPE::ARRAY30_UNICODE_EXT_A)
		{
			switch (CConfig::GetArrayScope())
			{

			case ARRAY_SCOPE::ARRAY30_UNICODE_EXT_AB:
				if (_pArrayExtBTableDictionaryEngine)	_pArrayExtBTableDictionaryEngine->CollectWord(&_keystrokeBuffer, pCandidateList);
				break;
			case ARRAY_SCOPE::ARRAY30_UNICODE_EXT_ABCD:
				if (_pArrayExtBTableDictionaryEngine)	_pArrayExtBTableDictionaryEngine->CollectWord(&_keystrokeBuffer, pCandidateList);
				if (_pArrayExtCDTableDictionaryEngine)	_pArrayExtCDTableDictionaryEngine->CollectWord(&_keystrokeBuffer, pCandidateList);
				break;
			case ARRAY_SCOPE::ARRAY30_UNICODE_EXT_A_TO_J:
				if (_pArrayExtBTableDictionaryEngine)	_pArrayExtBTableDictionaryEngine->CollectWord(&_keystrokeBuffer, pCandidateList);
				if (_pArrayExtCDTableDictionaryEngine)	_pArrayExtCDTableDictionaryEngine->CollectWord(&_keystrokeBuffer, pCandidateList);
				if (_pArrayExtETableDictionaryEngine)	_pArrayExtETableDictionaryEngine->CollectWord(&_keystrokeBuffer, pCandidateList);
				break;
			default:
				break;
			}
		}

	}


	if (!pCandidateList->Count() && !isWildcardSearch && !isArrayPhraseEnding && !IsEscapeInput() && !HasPhoneticPunctuation())
		_emptyCode.assign(_keystrokeBuffer.Get(), _keystrokeBuffer.GetLength());

	_candidateWndWidth = DEFAULT_CAND_ITEM_LENGTH + TRAILING_SPACE;
	for (UINT index = 0; index < pCandidateList->Count();)
	{
		CCandidateListItem *pLI = pCandidateList->GetAt(index);

		if (pLI)
		{
			UINT len = (UINT)pLI->_ItemString.GetLength();
			if (len > MAX_CAND_ITEM_LENGTH) len = MAX_CAND_ITEM_LENGTH;
			if (len > _candidateWndWidth - TRAILING_SPACE)
			{
				_candidateWndWidth = len + TRAILING_SPACE;
			}
			index++;
		}
	}

	if(!isIncrementalWordSearch)
		_hasWildcardIncludedInKeystrokeBuffer = FALSE; //remove has wildcard flag anyway
}

bool CCompositionProcessorEngine::CharsetHidesCode()
{
    CTableDictionaryEngine* const all = _pTableDictionaryEngine[(UINT)Global::imeMode];
    if (_emptyCode.empty() || !all) return false;
    CStringRange code;
    code.Set(_emptyCode.c_str(), _emptyCode.size());
    if (Global::imeMode == IME_MODE::IME_MODE_PHONETIC) return all->HasHiddenWord(code);

    std::vector<CTableDictionaryEngine*> engines{ all };
    if (Global::imeMode == IME_MODE::IME_MODE_ARRAY && CConfig::GetArrayScope() != ARRAY_SCOPE::ARRAY40_BIG5)
    {
        engines.push_back(_pArrayExtBTableDictionaryEngine);
        engines.push_back(_pArrayExtCDTableDictionaryEngine);
        engines.push_back(_pArrayExtETableDictionaryEngine);
    }
    for (auto* engine : engines)
    {
        if (!engine) continue;
        CDIMEArray<CCandidateListItem> items;
        engine->SetSearchSection(SEARCH_SECTION::SEARCH_SECTION_TEXT);
        engine->CollectWord(&code, &items);
        if (items.Count()) return true;
    }
    return false;
}

bool CCompositionProcessorEngine::HasExactDuplicates(const CDIMEArray<CCandidateListItem>& candidates, UINT pageSize)
{
    unsigned exact = 0;
    for (UINT i = 0; i < pageSize && i < candidates.Count(); ++i)
        if (!candidates.GetAt(i)->_FindKeyCode.GetLength() && ++exact == 2) return true;
    return false;
}

UINT CCompositionProcessorEngine::BestNextWord(const CDIMEArray<CCandidateListItem>& candidates, const std::vector<Smart::NextWord>& words, UINT pageSize, bool incremental)
{
    for (const auto& word : words)
        for (UINT i = 0; i < pageSize && i < candidates.Count(); ++i)
        {
            if (incremental && candidates.GetAt(i)->_FindKeyCode.GetLength()) continue;
            const auto& item = candidates.GetAt(i)->_ItemString;
            if (item.Get() && item.GetLength() == word.text.size() && !wmemcmp(item.Get(), word.text.c_str(), word.text.size()))
                return i;
        }
    return 0;
}

void CCompositionProcessorEngine::PreparePhraseList(const CDIMEArray<CCandidateListItem>& list)
{
    _pActiveCandidateListIndexRange = &_phraseCandidateListIndexRange;
    _candidateWndWidth = DEFAULT_CAND_ITEM_LENGTH + TRAILING_SPACE;
    for (UINT i = 0; i < list.Count(); ++i)
        _candidateWndWidth = max(_candidateWndWidth, static_cast<UINT>(list.GetAt(i)->_ItemString.GetLength()) + TRAILING_SPACE);
}

UINT CCompositionProcessorEngine::FirstPhraseMatch(const CDIMEArray<CCandidateListItem>& candidates, const CDIMEArray<CCandidateListItem>& phrases, UINT pageSize, bool incremental)
{
    for (UINT i = 0; i < pageSize && i < candidates.Count(); ++i)
    {
        if (incremental && candidates.GetAt(i)->_FindKeyCode.GetLength()) continue;
        const auto& item = candidates.GetAt(i)->_ItemString;
        const WCHAR* s = item.Get();
        const auto n = item.GetLength();
        if (!s || !((n == 1 && !IS_HIGH_SURROGATE(s[0]) && !IS_LOW_SURROGATE(s[0])) ||
            (n == 2 && IS_SURROGATE_PAIR(s[0], s[1])))) continue;
        for (UINT j = 0; j < phrases.Count(); ++j)
        {
            const auto& suffix = phrases.GetAt(j)->_ItemString;
            if (suffix.GetLength() == n && suffix.Get() && !wmemcmp(s, suffix.Get(), n))
                return i;
        }
    }
    return 0;
}

//+---------------------------------------------------------------------------
//
// GetCandidateStringInConverted
//
//----------------------------------------------------------------------------

void CCompositionProcessorEngine::GetCandidateStringInConverted(CStringRange &searchString, _In_ CDIMEArray<CCandidateListItem> *pCandidateList, bool lookupOnly)
{
	debugPrint(L"CCompositionProcessorEngine::GetCandidateStringInConverted() ");

	if (!IsDictionaryAvailable(Global::imeMode) || pCandidateList == nullptr)
	{
		return;
	}

	// Search phrase from SECTION_TEXT's converted string list
	CStringRange searchText;
	DWORD_PTR srgKeystrokeBufLen = searchString.GetLength() + 2;
	PWCHAR pwch = new (std::nothrow) WCHAR[srgKeystrokeBufLen];
	if (!pwch)
	{
		return;
	}

	StringCchCopyN(pwch, srgKeystrokeBufLen, searchString.Get(), searchString.GetLength());
    // 自訂聯想詞表以完整字元為索引。CollectWord 會逐字比對，不能加上萬用字元。
    if (!HasCustomPhrases() && !Global::hasPhraseSection && !Global::hasCINPhraseSection)
        StringCchCat(pwch, srgKeystrokeBufLen, L"*");

	// add wildcard char
	size_t len = 0;
	if (StringCchLength(pwch, STRSAFE_MAX_CCH, &len) != S_OK)
	{
		delete[] pwch;
		return;
	}
	searchText.Set(pwch, len);

	if (_pPhraseTableDictionaryEngine) // do phrase lookup if CIN file has phrase section
	{
		if (_pPhraseTableDictionaryEngine->GetDictionaryType() == DICTIONARY_TYPE::TTS_DICTIONARY)
		{
			_pPhraseTableDictionaryEngine->SetSearchSection(SEARCH_SECTION::SEARCH_SECTION_PHRASE);
		}
		_pPhraseTableDictionaryEngine->CollectWord(&searchText, pCandidateList);
	}
	if (lookupOnly)
	{
		delete[] pwch;
		return;
	}
	//else // no phrase section, do wildcard text search
	//	_pPhraseTableDictionaryEngine->CollectWordFromConvertedStringForWildcard(&searchText, pCandidateList);

	if (IsKeystrokeSort())
		_pTableDictionaryEngine[(UINT)Global::imeMode]->SortListItemByFindKeyCode(pCandidateList);

	PreparePhraseList(*pCandidateList);

	searchText.Clear();
	delete[] pwch;
}



//+---------------------------------------------------------------------------
//
// GetDayiAddressChar
//
//----------------------------------------------------------------------------

WCHAR CCompositionProcessorEngine::GetDayiAddressChar(WCHAR wch)
{
	for (int i = 0; i < ARRAYSIZE(Global::dayiAddressCharTable); i++)
	{
		if (Global::dayiAddressCharTable[i]._Code == wch)
		{
			if (CConfig::getDayiArticleMode())  //article mode: input full-shape symbols with address keys
				return Global::dayiArticleCharTable[i]._AddressChar;
			else
				return Global::dayiAddressCharTable[i]._AddressChar;
		}
	}
	return 0;
}


//+---------------------------------------------------------------------------
//
// checkArraySpeicalCode
//
//----------------------------------------------------------------------------
DWORD_PTR CCompositionProcessorEngine::CollectWordFromArraySpeicalCode(_Inout_opt_ const WCHAR **ppwchSpecialCodeResultString)
{
	if (!IsDictionaryAvailable(Global::imeMode))
	{
		return 0;
	}
	//if(ppwchSpecialCodeResultString)
	//	*ppwchSpecialCodeResultString = nullptr;

	if (Global::imeMode != IME_MODE::IME_MODE_ARRAY || _keystrokeBuffer.GetLength() != 2) return 0;

	CDIMEArray<CCandidateListItem> candidateList;

	if (_pArraySpecialCodeTableDictionaryEngine == nullptr)
	{
		_pTableDictionaryEngine[(UINT)Global::imeMode]->SetSearchSection(SEARCH_SECTION::SEARCH_SECTION_TEXT);
		_pTableDictionaryEngine[(UINT)Global::imeMode]->CollectWord(&_keystrokeBuffer, &candidateList);
	}
	else
	{
		_pArraySpecialCodeTableDictionaryEngine->CollectWord(&_keystrokeBuffer, &candidateList);
	}

	//issue #18 check if the special code corresponding to the same coverted text
	if (candidateList.Count() == 1 && ppwchSpecialCodeResultString && 
		   CompareString(_pTextService->GetLocale(), NULL, *ppwchSpecialCodeResultString, 1, candidateList.GetAt(0)->_ItemString.Get(), 1 ) == CSTR_EQUAL)
	{
		//*ppwchSpecialCodeResultString = candidateList.GetAt(0)->_ItemString.Get();
		return  candidateList.GetAt(0)->_ItemString.GetLength();
	}
	else
		return 0;



}
//+---------------------------------------------------------------------------
//
// checkArraySpeicalCode
//
//----------------------------------------------------------------------------
BOOL CCompositionProcessorEngine::GetArraySpeicalCodeFromConvertedText(_In_ CStringRange *inword, _Inout_opt_ CStringRange *csrReslt)
{
	if (!IsDictionaryAvailable(Global::imeMode))
	{
		csrReslt = inword;
		return FALSE;
	}

	if (Global::imeMode != IME_MODE::IME_MODE_ARRAY || _pArraySpecialCodeTableDictionaryEngine == nullptr || inword == nullptr) return FALSE;

	CDIMEArray<CCandidateListItem> candidateList;
	_pArraySpecialCodeTableDictionaryEngine->CollectWordFromConvertedString(inword, &candidateList);
	if (candidateList.Count() == 1)
	{

		PWCHAR pwch;
		pwch = new (std::nothrow) WCHAR[MAX_READINGSTRING];
		if (pwch == NULL)
		{
			csrReslt = inword;
			return FALSE;
		}
		*pwch = L'\0';
		_T_RadicalMap* pRadicalMap = GetRadicalMap(Global::imeMode);
		if (pRadicalMap && pRadicalMap->size() &&
			candidateList.GetAt(0)->_FindKeyCode.GetLength() )
		{
			for (UINT i = 0; i < candidateList.GetAt(0)->_FindKeyCode.GetLength(); i++)
			{ // query keyname from keymap
				_T_RadicalMap::iterator item =
					pRadicalMap->find(towupper(*(candidateList.GetAt(0)->_FindKeyCode.Get() + i)));
				if (item != pRadicalMap->end())
				{
					assert(wcslen(pwch) + wcslen(item->second) < MAX_READINGSTRING - 1);
					StringCchCat(pwch, MAX_READINGSTRING, item->second);
				}
			}
			csrReslt->Set(pwch, wcslen(pwch));
			return TRUE;
		}
		else
		{
			delete[] pwch;
			csrReslt = inword;

		}
	}
		

	return FALSE;


}

IME_MODE CCompositionProcessorEngine::GetImeModeFromGuidProfile(REFGUID guidLanguageProfile)
{
	debugPrint(L"CCompositionProcessorEngine::GetImeModeFromGuidProfile() \n");
	IME_MODE imeMode = IME_MODE::IME_MODE_NONE;
	if (guidLanguageProfile == Global::DIMEDayiGuidProfile)
	{
		debugPrint(L"CCompositionProcessorEngine::GetImeModeFromGuidProfile() : DAYI Mode");
		imeMode = IME_MODE::IME_MODE_DAYI;
	}
	else if (guidLanguageProfile == Global::DIMEArrayGuidProfile)
	{
		debugPrint(L"CCompositionProcessorEngine::GetImeModeFromGuidProfile() : Array Mode");
		imeMode = IME_MODE::IME_MODE_ARRAY;
	}
	else if (guidLanguageProfile == Global::DIMEPhoneticGuidProfile)
	{
		debugPrint(L"CCompositionProcessorEngine::GetImeModeFromGuidProfile() : Phonetic Mode");
		imeMode = IME_MODE::IME_MODE_PHONETIC;
	}
	else if (guidLanguageProfile == Global::DIMEGenericGuidProfile)
	{
		debugPrint(L"CCompositionProcessorEngine::GetImeModeFromGuidProfile() : Generic Mode");
		imeMode = IME_MODE::IME_MODE_GENERIC;
	}
	else if (guidLanguageProfile == Global::DIMECangjieGuidProfile)
	{
		debugPrint(L"CCompositionProcessorEngine::GetImeModeFromGuidProfile() : Cangjie Mode");
		imeMode = IME_MODE::IME_MODE_CANGJIE;
	}

	return imeMode;

}

HRESULT CCompositionProcessorEngine::GetReverseConversionResults(IME_MODE imeMode, _In_ LPCWSTR lpstrToConvert, _Inout_ CDIMEArray<CCandidateListItem> *pCandidateList)
{
	debugPrint(L"CCompositionProcessorEngine::GetReverseConversionResults() \n");


	if (_pTableDictionaryEngine[(UINT)imeMode] == nullptr)
		return S_FALSE;

	_pTableDictionaryEngine[(UINT)imeMode]->SetSearchSection(SEARCH_SECTION::SEARCH_SECTION_TEXT);
	CStringRange csrToCovert;
	_pTableDictionaryEngine[(UINT)imeMode]->CollectWordFromConvertedString(&csrToCovert.Set(lpstrToConvert, wcslen(lpstrToConvert)), pCandidateList);
	return S_OK;
}







CStringRange CCompositionProcessorEngine::buildKeyStrokesFromPhoneticSyllable(UINT syllable)
{
	CStringRange csr;
	PWCHAR buf = new (std::nothrow) WCHAR[5];
	if (buf)
	{
		WCHAR *b = buf;
		if (syllable & vpConsonantMask)
			*b++ = VPSymbolToStandardLayoutChar(syllable&vpConsonantMask);
		if (syllable & vpMiddleVowelMask)
			*b++ = VPSymbolToStandardLayoutChar(syllable&vpMiddleVowelMask);
		if (syllable & vpVowelMask)
			*b++ = VPSymbolToStandardLayoutChar(syllable&vpVowelMask);
		if (syllable & vpToneMask)
			*b++ = VPSymbolToStandardLayoutChar(syllable&vpToneMask);
		*b = 0;
		csr.Set(buf, wcslen(buf));
	}
	return csr;
}
#endif