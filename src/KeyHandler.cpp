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

#include "Private.h"
#include "Globals.h"
#include "EditSession.h"
#include "DIME.h"
#include "UIPresenter.h"
#include "CompositionProcessorEngine.h"
#include "BaseStructure.h"

//////////////////////////////////////////////////////////////////////
//
// CDIME class
//
//////////////////////////////////////////////////////////////////////+---------------------------------------------------------------------------
//
// _IsRangeCovered
//
// Returns TRUE if pRangeTest is entirely contained within pRangeCover.
//
//----------------------------------------------------------------------------

BOOL CDIME::_IsRangeCovered(TfEditCookie ec, _In_ ITfRange *pRangeTest, _In_ ITfRange *pRangeCover)
{
    LONG lResult = 0;;

    if (FAILED(pRangeCover->CompareStart(ec, pRangeTest, TF_ANCHOR_START, &lResult)) 
        || (lResult > 0))
    {
        return FALSE;
    }

    if (FAILED(pRangeCover->CompareEnd(ec, pRangeTest, TF_ANCHOR_END, &lResult)) 
        || (lResult < 0))
    {
        return FALSE;
    }

    return TRUE;
}

//+---------------------------------------------------------------------------
//
// _HandleComplete
//
//----------------------------------------------------------------------------

HRESULT CDIME::_HandleComplete(TfEditCookie ec, _In_ ITfContext *pContext)
{
	debugPrint(L"CDIME::_HandleComplete()");
    _DeleteCandidateList(FALSE, pContext);

    // 遊戲降级模式：沒有真正的 ITfComposition 可 end（_TerminateComposition 會是 no-op），
    // 改把降级組字旗標清回 FALSE 並隱藏自繪組字列，避免組字狀態卡住。
    if (_isGameMode)
    {
        _gameQueued = 0;
        _gameTarget = nullptr;
        _HideGameComposing();
        _isGameComposing = FALSE;
        return S_OK;
    }

    // just terminate the composition
    _TerminateComposition(ec, pContext);

    return S_OK;
}

//+---------------------------------------------------------------------------
//
// _HandleCancel
//
//----------------------------------------------------------------------------

HRESULT CDIME::_HandleCancel(TfEditCookie ec, _In_ ITfContext *pContext)
{
	debugPrint(L"CDIME::_HandleCancel()");

    _RemoveDummyCompositionForComposing(ec, _pComposition);

    _DeleteCandidateList(TRUE, pContext);

    // 遊戲降级模式：沒有真正的 composition 可 terminate（_TerminateComposition 內部
    // 已被 if (_pComposition) 包住，是 no-op），這裡確保降级組字旗標清乾淨並隱藏自繪組字列。
    if (_isGameMode)
    {
        _gameQueued = 0;
        _gameTarget = nullptr;
        _HideGameComposing();
        _isGameComposing = FALSE;
        return S_OK;
    }

    _TerminateComposition(ec, pContext);

    return S_OK;
}

//+---------------------------------------------------------------------------
//
// _HandleCompositionInput
//
// If the keystroke happens within a composition, eat the key and return S_OK.
//
//----------------------------------------------------------------------------

HRESULT CDIME::_HandleCompositionInput(TfEditCookie ec, _In_ ITfContext *pContext, WCHAR wch)
{
	debugPrint(L"CDIME::_HandleCompositionInput(), _candidateMode = %d, wch = %c (0x%x)", _candidateMode, wch, wch);
    ITfRange* pRangeComposition = nullptr;
    TF_SELECTION tfSelection;
    ULONG fetched = 0;
    BOOL isCovered = TRUE;

    CCompositionProcessorEngine* pCompositionProcessorEngine = nullptr;
    pCompositionProcessorEngine = _pCompositionProcessorEngine;


	if (_pUIPresenter 
		&& _candidateMode != CANDIDATE_MODE::CANDIDATE_INCREMENTAL &&_candidateMode != CANDIDATE_MODE::CANDIDATE_NONE )
    {
        _HandleCompositionFinalize(ec, pContext, TRUE);
    }

    // 遊戲降级模式分支：空 text store 上 _StartComposition／GetSelection／coverage 檢查都會失敗
    // （原本會 return S_FALSE 而看不到字根），這裡全部跳過，直接走 AddVirtualKey + worker。
    // 用獨立的提前 return，不會進到下方會 Release 未初始化 tfSelection.range 的 Exit 標籤。
    if (_isGameMode)
    {
        if (!_IsComposing())
        {
            // 沒有真正的 ITfComposition，改用旗標標記「已在降级模式下緩衝字根」。
            _isGameComposing = TRUE;
        }

        if (pCompositionProcessorEngine->AddVirtualKey(wch))
        {
            debugPrint(L"CDIME::_HandleCompositionInput() [GameMode] AddVirtualKey succeeded with wch=%c (0x%x)", wch, wch);
            _HandleCompositionInputWorker(pCompositionProcessorEngine, ec, pContext);
        }
        else
        {
            debugPrint(L"CDIME::_HandleCompositionInput() [GameMode] AddVirtualKey FAILED with wch=%c (0x%x)", wch, wch);
            if (Global::imeMode == IME_MODE::IME_MODE_PHONETIC)
                DoBeep(BEEP_TYPE::BEEP_WARNING);
            else
            {
                // 加入 virtual key 失敗（超過最大碼數等）。
                if (CConfig::GetClearOnBeep()) _HandleCancel(ec, pContext);
                DoBeep(BEEP_TYPE::BEEP_COMPOSITION_ERROR);
            }
        }
        return S_OK;
    }

    // Start the new (std::nothrow) compositon if there is no composition.
    if (!_IsComposing())
    {
        _StartComposition(pContext);
    }

    // first, test where a keystroke would go in the document if we did an insert
    if (pContext->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &tfSelection, &fetched) != S_OK || fetched != 1)
    {
        return S_FALSE;
    }

    // _StartComposition() 可能失敗（host 不允許 composition，或降级模式殘留旗標），
    // 此时 _pComposition 仍是 nullptr，直接解參考会当機 → 歸還 range 後讓按鍵直通。
    if (_pComposition == nullptr)
    {
        debugPrint(L"CDIME::_HandleCompositionInput() _pComposition = nullptr, key passthrough");
        if (tfSelection.range != nullptr)
        {
            tfSelection.range->Release();
        }
        return S_FALSE;
    }

    // is the insertion point covered by a composition?
    if (SUCCEEDED(_pComposition->GetRange(&pRangeComposition)))
    {
        isCovered = _IsRangeCovered(ec, tfSelection.range, pRangeComposition);

        pRangeComposition->Release();

        if (!isCovered)
        {
            goto Exit;
        }
    }

    // Add virtual key to composition processor engine
	if (pCompositionProcessorEngine->AddVirtualKey(wch))
	{
		debugPrint(L"CDIME::_HandleCompositionInput() AddVirtualKey succeeded with wch=%c (0x%x)", wch, wch);
		_HandleCompositionInputWorker(pCompositionProcessorEngine, ec, pContext);
	}
	else
	{
		debugPrint(L"CDIME::_HandleCompositionInput() AddVirtualKey FAILED with wch=%c (0x%x)", wch, wch);
		if (Global::imeMode == IME_MODE::IME_MODE_PHONETIC)
			DoBeep(BEEP_TYPE::BEEP_WARNING);
		else
		{
			// Add virtual key failed. exceed max codes or something. 
			if (CConfig::GetClearOnBeep()) _HandleCancel(ec, pContext);
			DoBeep(BEEP_TYPE::BEEP_COMPOSITION_ERROR);
		}
	}
	

    

Exit:
    tfSelection.range->Release();
    return S_OK;
}

//+---------------------------------------------------------------------------
//
// _HandleCompositionInputWorker
//
// If the keystroke happens within a composition, eat the key and return S_OK.
//
//----------------------------------------------------------------------------

HRESULT CDIME::_HandleCompositionInputWorker(_In_ CCompositionProcessorEngine *pCompositionProcessorEngine, TfEditCookie ec, _In_ ITfContext *pContext)
{
	debugPrint(L"CDIME::_HandleCompositionInputWorker()");
    HRESULT hr = S_OK;
    
	CStringRange readingString;
    BOOL isWildcardIncluded = TRUE;

    //
    // Get reading string from composition processor engine
    //
    pCompositionProcessorEngine->GetReadingString(&readingString, &isWildcardIncluded);

   
	hr = _AddComposingAndChar(ec, pContext, &readingString);
		
    if (FAILED(hr))
    {
        return hr;
    }
    //
    // Get candidate string from composition processor engine
    //
	if (CConfig::GetAutoCompose())  // auto composing mode: show candidates while composition updated imeediately.
	{
		CDIMEArray<CCandidateListItem> candidateList;
	    pCompositionProcessorEngine->GetCandidateList(&candidateList, TRUE, isWildcardIncluded);
		
		UINT nCount = candidateList.Count();

		if (nCount)
		{
			hr = _isGameMode ? _GameStartCandidateList(ec, pContext) : _CreateAndStartCandidate(pCompositionProcessorEngine, ec, pContext);
			if (SUCCEEDED(hr))
			{
				_pUIPresenter->_ClearCandidateList();
				_pUIPresenter->_SetCandidateText(&candidateList, _pCompositionProcessorEngine->GetCandidateListIndexRange(),
							TRUE, pCompositionProcessorEngine->GetCandidateWindowWidth());
				
                
				_candidateMode = CANDIDATE_MODE::CANDIDATE_INCREMENTAL;
			
				_isCandidateWithWildcard = FALSE;
			}
			    
		}
		else
		{
			
			if (_pUIPresenter)
			{

				_pUIPresenter->_ClearCandidateList();
				_pUIPresenter->Show(FALSE);  // hide the candidate window if now candidates in autocompose mode
			}
			else if (readingString.GetLength() && isWildcardIncluded)
			{

				hr = _isGameMode ? _GameStartCandidateList(ec, pContext) : _CreateAndStartCandidate(pCompositionProcessorEngine, ec, pContext);
				if (SUCCEEDED(hr))
				{
					_pUIPresenter->_ClearCandidateList();
					_candidateMode = CANDIDATE_MODE::CANDIDATE_INCREMENTAL;
					_isCandidateWithWildcard = FALSE;
				}
			}
		}

	}
    return hr;
}


//+---------------------------------------------------------------------------
//
// _HandleCompositionFinalize
//
//----------------------------------------------------------------------------

HRESULT CDIME::_HandleCompositionFinalize(TfEditCookie ec, _In_ ITfContext *pContext, BOOL isCandidateList)
{
	debugPrint(L"CDIME::_HandleCompositionFinalize()");
    HRESULT hr = S_OK;

    if (isCandidateList && _pUIPresenter)
    {
        // Finalize selected candidate string from UIPresenter
        DWORD_PTR candidateLen = 0;
        const WCHAR *pCandidateString = nullptr;

        candidateLen = _pUIPresenter->_GetSelectedCandidateString(&pCandidateString);

        CStringRange candidateString;
        candidateString.Set(pCandidateString, candidateLen);

        if (candidateLen)
        {
            // Finalize character
            hr = _AddCharAndFinalize(ec, pContext, &candidateString);
            if (FAILED(hr))
            {
                return hr;
            }
        }
		else
			_HandleCancel(ec, pContext);
    }
    else
    {
        // Finalize current text store strings
        if (_IsComposing())
        {
			_HandleCancel(ec, pContext);
        }
    }

    

    return S_OK;}

//+---------------------------------------------------------------------------
//
// _HandleCompositionConvert
//
//----------------------------------------------------------------------------

HRESULT CDIME::_HandleCompositionConvert(TfEditCookie ec, _In_ ITfContext *pContext, BOOL isWildcardSearch, BOOL isArrayPhraseEnding)
{
    debugPrint(L"CDIME::_HandleCompositionConvert() isWildcardSearch = %d, isArrayPhraseEnding =%d. ", isWildcardSearch, isArrayPhraseEnding);
    HRESULT hr = S_OK;

    CDIMEArray<CCandidateListItem> candidateList;

    //
    // Get candidate string from composition processor engine
    //
    CCompositionProcessorEngine* pCompositionProcessorEngine = nullptr;
    pCompositionProcessorEngine = _pCompositionProcessorEngine;
    pCompositionProcessorEngine->GetCandidateList(&candidateList, FALSE, isWildcardSearch, isArrayPhraseEnding);

    // If there is no candlidate listing the current reading string, we don't do anything. Just wait for
    // next char to be ready for the conversion with it.
    int nCount = candidateList.Count();
    if (nCount)
    {
		 if (SUCCEEDED(_isGameMode ? _GameStartCandidateList(ec, pContext) : _CreateAndStartCandidate(pCompositionProcessorEngine, ec, pContext)))
		 {
			_candidateMode = CANDIDATE_MODE::CANDIDATE_ORIGINAL;
			 _isCandidateWithWildcard = isWildcardSearch;
			 _pUIPresenter->_ClearCandidateList();
			 _pUIPresenter->_SetCandidateText(&candidateList, _pCompositionProcessorEngine->GetCandidateListIndexRange(),
							TRUE, pCompositionProcessorEngine->GetCandidateWindowWidth());
		 }
		
    }
	else
	{
		if (Global::imeMode == IME_MODE::IME_MODE_PHONETIC)
			DoBeep(BEEP_TYPE::BEEP_WARNING);
		else
		{
			// Add virtual key failed. exceed max codes or something. 
			if (CConfig::GetClearOnBeep()) _HandleCancel(ec, pContext);
			DoBeep(BEEP_TYPE::BEEP_COMPOSITION_ERROR);
		}
		
	}
	if(nCount==1 )  //finalized with the only candidate without showing cand.
	{
		_HandleCandidateFinalize(ec, pContext);
	}
	else if (Global::imeMode == IME_MODE::IME_MODE_DAYI && CConfig::GetDoBeepOnCandi())
	{
		DoBeep(BEEP_TYPE::BEEP_ON_CANDI);
	}
    return hr;
}

//+---------------------------------------------------------------------------
//
// _HandleCompositionBackspace
//
//----------------------------------------------------------------------------

HRESULT CDIME::_HandleCompositionBackspace(TfEditCookie ec, _In_ ITfContext *pContext)
{
    ITfRange* pRangeComposition = nullptr;
    TF_SELECTION tfSelection;
    ULONG fetched = 0;
    BOOL isCovered = TRUE;

    // Start the new (std::nothrow) compositon if there is no composition.
    if (!_IsComposing())
    {
        return S_OK;
    }

    // 遊戲降级模式分支：跳過 GetSelection／coverage 檢查（空 context 會失敗），
    // 保留其後的 RemoveVirtualKey 與 worker／cancel 邏輯。
    // 用獨立提前 return，不會進到會 Release 未初始化 tfSelection.range 的 Exit 標籤。
    if (_isGameMode)
    {
        CCompositionProcessorEngine* pCompositionProcessorEngineGame = _pCompositionProcessorEngine;
        DWORD_PTR vKeyLenGame = pCompositionProcessorEngineGame->GetVirtualKeyLength();
        if (vKeyLenGame)
        {
            BOOL symbolMode = pCompositionProcessorEngineGame->IsEscapeInput();
            pCompositionProcessorEngineGame->RemoveVirtualKey(vKeyLenGame - 1);

            if ((pCompositionProcessorEngineGame->GetVirtualKeyLength() && !symbolMode) &&
                !(Global::imeMode == IME_MODE::IME_MODE_PHONETIC && _candidateMode != CANDIDATE_MODE::CANDIDATE_NONE))
            {
                _HandleCompositionInputWorker(pCompositionProcessorEngineGame, ec, pContext);
            }
            else
            {
                _HandleCancel(ec, pContext);
            }
        }
        return S_OK;
    }

    // first, test where a keystroke would go in the document if we did an insert
    if (FAILED(pContext->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &tfSelection, &fetched)) || fetched != 1)
    {
        return S_FALSE;
    }

    // 上面的守衛用的是 _IsComposing()，降级模式（_isGameComposing）也會通過，
    // 但此時 _pComposition 為 nullptr → 直接解參考会当機。歸還 range 後讓按鍵直通。
    if (_pComposition == nullptr)
    {
        debugPrint(L"CDIME::_HandleCompositionBackspace() _pComposition = nullptr, key passthrough");
        if (tfSelection.range != nullptr)
        {
            tfSelection.range->Release();
        }
        return S_FALSE;
    }

    // is the insertion point covered by a composition?
    if (SUCCEEDED(_pComposition->GetRange(&pRangeComposition)))
    {
        isCovered = _IsRangeCovered(ec, tfSelection.range, pRangeComposition);

        pRangeComposition->Release();

        if (!isCovered)
        {
            goto Exit;
        }
    }

    //
    // Add virtual key to composition processor engine
    //
    CCompositionProcessorEngine* pCompositionProcessorEngine = nullptr;
    pCompositionProcessorEngine = _pCompositionProcessorEngine;

    DWORD_PTR vKeyLen = pCompositionProcessorEngine->GetVirtualKeyLength();

    if (vKeyLen)
    {
		BOOL symbolMode = pCompositionProcessorEngine->IsEscapeInput();
        pCompositionProcessorEngine->RemoveVirtualKey(vKeyLen - 1);

		if ((pCompositionProcessorEngine->GetVirtualKeyLength() && !symbolMode) &&
			!(Global::imeMode == IME_MODE::IME_MODE_PHONETIC && _candidateMode != CANDIDATE_MODE::CANDIDATE_NONE))
        {
            _HandleCompositionInputWorker(pCompositionProcessorEngine, ec, pContext);
        }
        else
        {
            _HandleCancel(ec, pContext);
        }
    }

Exit:
    tfSelection.range->Release();
    return S_OK;
}

//+---------------------------------------------------------------------------
//
// _HandleCompositionArrowKey
//
// Update the selection within a composition.
//
//----------------------------------------------------------------------------

HRESULT CDIME::_HandleCompositionArrowKey(TfEditCookie ec, _In_ ITfContext *pContext, KEYSTROKE_FUNCTION keyFunction)
{
    ITfRange* pRangeComposition = nullptr;
    TF_SELECTION tfSelection = {};
    ULONG fetched = 0;

    // 遊戲降级模式（空 text store）沒有真正的 ITfComposition，本函式需要 composition range，
    // 這裡直接讓方向鍵直通（S_FALSE = 不吃鍵），避免 _pComposition null 解參考而当機。
    if (_pComposition == nullptr)
    {
        debugPrint(L"CDIME::_HandleCompositionArrowKey() _pComposition = nullptr, key passthrough");
        return S_FALSE;
    }

    // get the selection
    if (FAILED(pContext->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &tfSelection, &fetched))
        || fetched != 1)
    {
        // no selection, eat the keystroke
        return S_OK;
    }

    // get the composition range
    if (FAILED(_pComposition->GetRange(&pRangeComposition)))
    {
        goto Exit;
    }

    // For incremental candidate list
    if (_pUIPresenter)
    {
        _pUIPresenter->AdviseUIChangedByArrowKey(keyFunction);
    }

    pContext->SetSelection(ec, 1, &tfSelection);

    pRangeComposition->Release();

Exit:
    if (tfSelection.range != nullptr)
    {
        tfSelection.range->Release();
    }
    return S_OK;
}


//+---------------------------------------------------------------------------
//
// _HandleCompositionDoubleSingleByte
//
//----------------------------------------------------------------------------

HRESULT CDIME::_HandleCompositionDoubleSingleByte(TfEditCookie ec, _In_ ITfContext *pContext, WCHAR wch)
{
    HRESULT hr = S_OK;

    WCHAR fullWidth = Global::FullWidthCharTable[wch - 0x20];

    CStringRange fullWidthString;
    fullWidthString.Set(&fullWidth, 1);

    // Finalize character
    hr = _AddCharAndFinalize(ec, pContext, &fullWidthString);
    if (FAILED(hr))
    {
        return hr;
    }

    _HandleCancel(ec, pContext);

    return S_OK;
}


//+---------------------------------------------------------------------------
//
// _HandleCompositionShiftEnglishInput
//
// Handle Shift+printable ASCII for English input:
// - CapsLock OFF: produce base characters (a, 1, -)
// - CapsLock ON: produce shifted characters (A, !, _)
//----------------------------------------------------------------------------

HRESULT CDIME::_HandleCompositionShiftEnglishInput(TfEditCookie ec, _In_ ITfContext *pContext, UINT code, WCHAR wch)
{
    HRESULT hr = S_OK;
    const BOOL wasPhraseCandidate = (_candidateMode == CANDIDATE_MODE::CANDIDATE_PHRASE);

    // If candidate list is present, finalize it (selects highlighted/default candidate;
    // for associated phrase with no selection, this dismisses it).
    if (_candidateMode != CANDIDATE_MODE::CANDIDATE_NONE)
    {
        _HandleCandidateFinalize(ec, pContext);
    }

    WCHAR outputChar = wch; // Default fallback
    BOOL isCapsLockOn = (GetKeyState(VK_CAPITAL) & 0x0001) != 0;

    // For alphabetic characters, simply apply case conversion based on CapsLock
    if (iswalpha(wch))
    {
        outputChar = isCapsLockOn ? towupper(wch) : towlower(wch);
    }
    else if (code >= '0' && code <= '9')
    {
        // VK_0–VK_9 equal ASCII '0'–'9', so (WCHAR)code is the base digit directly.
        // wch is the shifted symbol ('!', '@', '$', etc.) from the key event.
        WCHAR symbol = wch;
        WCHAR digit  = (WCHAR)code;

        switch (CConfig::GetShiftEnglishDigitMode())
        {
        case IME_SHIFT_ENGLISH_DIGIT_MODE::SHIFT_ENGLISH_DIGIT_CAPS_OFF_DIGIT:
            outputChar = isCapsLockOn ? symbol : digit;
            break;
        case IME_SHIFT_ENGLISH_DIGIT_MODE::SHIFT_ENGLISH_DIGIT_ALWAYS_SYMBOL:
            outputChar = symbol;
            break;
        default: // SHIFT_ENGLISH_DIGIT_CAPS_OFF_SYMBOL — default, current behaviour
            outputChar = isCapsLockOn ? digit : symbol;
            break;
        }
    }
    else if (!wasPhraseCandidate)
    {
        // Other symbol keys: CapsLock OFF → base char, CapsLock ON → shifted char
        // Note: Space is unaffected by CapsLock/Shift - ToUnicodeEx always returns space
        UINT vKey = VkKeyScanExW(wch, GetKeyboardLayout(0));

        if (vKey != 0xFFFF)  // Valid key found
        {
            BYTE scanCode = (BYTE)MapVirtualKey(LOBYTE(vKey), MAPVK_VK_TO_VSC);
            BYTE keyState[256] = {0};
            WCHAR result[2] = {0};

            if (!isCapsLockOn)
            {
                // Clear shift to get base character
                keyState[VK_SHIFT] = 0x00;
                keyState[VK_LSHIFT] = 0x00;
                keyState[VK_RSHIFT] = 0x00;
                keyState[VK_CAPITAL] = 0x00;
            }
            else
            {
                // Keep shift pressed to get shifted character
                keyState[VK_SHIFT] = 0x80;
                keyState[VK_CAPITAL] = 0x01;
            }

            if (ToUnicodeEx(LOBYTE(vKey), scanCode, keyState, result, 2, 0, GetKeyboardLayout(0)) == 1)
            {
                outputChar = result[0];
            }
        }
    }

    // Convert to full-width if in full-shape mode
    if (_isFullShape && outputChar >= 0x20 && outputChar <= 0x7E)
        outputChar = Global::FullWidthCharTable[outputChar - 0x20];

    CStringRange charString;
    charString.Set(&outputChar, 1);

    hr = _AddCharAndFinalize(ec, pContext, &charString);
    if (FAILED(hr))
    {
        return hr;
    }

    _HandleCancel(ec, pContext);
    return hr;
}

//+---------------------------------------------------------------------------
//
// _HandleAddressChar
//
//----------------------------------------------------------------------------

HRESULT CDIME::_HandleCompositionAddressChar(TfEditCookie ec, _In_ ITfContext *pContext, WCHAR wch)
{
	HRESULT hr = S_OK;

   //
    // Get punctuation char from composition processor engine
    //
    CCompositionProcessorEngine* pCompositionProcessorEngine = nullptr;
    pCompositionProcessorEngine = _pCompositionProcessorEngine;

	if (pCompositionProcessorEngine == nullptr) return S_FALSE;

	if (_IsComposing())  _HandleCancel(ec, pContext);

	WCHAR addressChar = pCompositionProcessorEngine->GetDayiAddressChar(wch);

    CStringRange addressCharString;
    addressCharString.Set(&addressChar, 1);

    // Finalize character
    hr = _AddCharAndFinalize(ec, pContext, &addressCharString);
    if (FAILED(hr))
    {
        return hr;
    }

    _HandleCancel(ec, pContext);

    return S_OK;
}

//+---------------------------------------------------------------------------
//
// _InvokeKeyHandler
//
// This text service is interested in handling keystrokes to demonstrate the
// use the compositions. Some apps will cancel compositions if they receive
// keystrokes while a compositions is ongoing.
//
// param
//    [in] uCode - virtual key code of WM_KEYDOWN wParam
//    [in] dwFlags - WM_KEYDOWN lParam
//    [in] dwKeyFunction - Function regarding virtual key
//----------------------------------------------------------------------------

HRESULT CDIME::_InvokeKeyHandler(_In_ ITfContext *pContext, UINT code, WCHAR wch, DWORD flags, _KEYSTROKE_STATE keyState)
{
    flags;

    CKeyHandlerEditSession* pEditSession = nullptr;
    HRESULT hr = E_FAIL;

    // we'll insert a char ourselves in place of this keystroke
    pEditSession = new (std::nothrow) CKeyHandlerEditSession(this, pContext, code, wch, keyState);
    if (pEditSession == nullptr)
    {
        goto Exit;
    }

    //
    // Call CKeyHandlerEditSession::DoEditSession().
    //
    // Do not specify TF_ES_SYNC so edit session is not invoked on WinWord
    //
    if (_isGameMode)
    {
        // 遊戲降级模式：空 text store 的 host 上 RequestEditSession 可能無法執行
        // （TSF 可能根本不回呼 DoEditSession），改為在目前 UI 執行緒直接同步呼叫。
        // 傳 ec=0 沒問題：game mode 下所有 text store 操作都已跳過，
        // ec 在整條 KeyStateCategory / KeyHandler 路徑上不會被真正使用到。
        hr = pEditSession->DoEditSession(0);
        pEditSession->Release();
        goto Exit;
    }

    hr = pContext->RequestEditSession(_tfClientId, pEditSession, TF_ES_ASYNCDONTCARE | TF_ES_READWRITE, &hr);

    pEditSession->Release();

Exit:
    return hr;
}

//+---------------------------------------------------------------------------
//
// _GameStartCandidateList
//
// 遊戲降级模式專用：空 text store 的 host 沒有 _pComposition，無法像
// _CreateAndStartCandidate 那樣用 _pComposition->GetRange 取候選窗錨點
// （會 null-deref）。這裡改以 null range 啟動候選窗，_StartCandidateList
// 允許 pRangeComposition 為 null（phrase 候選已是這種用法），定位交給
// GetGUIThreadInfo／快取 rect。僅在尚無候選窗（CANDIDATE_NONE）時啟動，
// 語意與 _CreateAndStartCandidate 一致。
//----------------------------------------------------------------------------

HRESULT CDIME::_GameStartCandidateList(TfEditCookie ec, _In_ ITfContext *pContext)
{
	debugPrint(L"CDIME::_GameStartCandidateList(), _candidateMode = %d", (int)_candidateMode);
    if (!_pUIPresenter || !_pCompositionProcessorEngine || !pContext)
    {
        return E_UNEXPECTED;
    }
    if (_candidateMode != CANDIDATE_MODE::CANDIDATE_NONE)
    {
        return S_OK;
    }

    ITfDocumentMgr* pDocumentMgr = nullptr;
    HRESULT hr = pContext->GetDocumentMgr(&pDocumentMgr);
    if (FAILED(hr) || !pDocumentMgr)
    {
        return FAILED(hr) ? hr : E_UNEXPECTED;
    }
    hr = _pUIPresenter->_StartCandidateList(_tfClientId, pDocumentMgr, pContext, ec,
        nullptr, _pCompositionProcessorEngine->GetCandidateWindowWidth());
    pDocumentMgr->Release();
    return hr;
}
