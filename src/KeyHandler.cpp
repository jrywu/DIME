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
#include <InputScope.h>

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
        _HideGameComposing();
        _isGameComposing = FALSE;
        return S_OK;
    }

    if (!_TerminateComposition(ec, pContext)) _ForgetPreviousCommit();
    return S_OK;
}

//+---------------------------------------------------------------------------
//
// _HandleCancel
//
//----------------------------------------------------------------------------

HRESULT CDIME::_HandleCancel(TfEditCookie ec, _In_ ITfContext *pContext)
{
    _ResetCommitState();
	debugPrint(L"CDIME::_HandleCancel()");

    _RemoveDummyCompositionForComposing(ec, _pComposition);

    _DeleteCandidateList(TRUE, pContext);

    // 遊戲降级模式：沒有真正的 composition 可 terminate（_TerminateComposition 內部
    // 已被 if (_pComposition) 包住，是 no-op），這裡確保降级組字旗標清乾淨並隱藏自繪組字列。
    if (_isGameMode)
    {
        _gameQueued = 0;
        _HideGameComposing();
        _isGameComposing = FALSE;
        return S_OK;
    }

    _TerminateComposition(ec, pContext);

    return S_OK;
}

void CDIME::_DismissPhraseList(TfEditCookie ec, ITfContext* context)
{
    // 關閉上字後的聯想清單時，保留剛輸入的字。真正取消組字時仍須清除暫存。
    if (_IsComposing()) _HandleCancel(ec, context);
    else _DeleteCandidateList(TRUE, context);
}

void CDIME::_PreparePreselection(TfEditCookie ec, ITfContext* context, bool justCommitted)
{
    _compositionPrefix = {};
    _preselectAtInsertion = false;
    const auto previous = _previousCommit;
    const bool uninterrupted = _commitMouseSequence == _mouseSequence;
    _ForgetPreviousCommit();
    if (!context || !CConfig::GetPreselectCandidate()) return;

    TF_SELECTION selection = {};
    ULONG count = 0;
    if (context->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &selection, &count) != S_OK ||
        count != 1 || !selection.range) return;
    BOOL empty = FALSE;
    _preselectAtInsertion = selection.range->IsEmpty(ec, &empty) == S_OK && empty;
    selection.range->Release();
    if (!_preselectAtInsertion || !previous.length || !uninterrupted ||
        CConfig::GetPreselectCandidate() != 1 || previous.context != context ||
        previous.mode != Global::imeMode || !previous.focus || previous.focus != GetFocus()) return;

    // 同一個按鍵上字並開始下一字時，兩次操作之間沒有放開按鍵的事件。
    GUITHREADINFO gui = { sizeof(gui) };
    if (justCommitted || (previous.anchored && GetGUIThreadInfo(GetCurrentThreadId(), &gui) &&
        previous.matches(context, Global::imeMode, gui)))
        _compositionPrefix = previous;
}

//+---------------------------------------------------------------------------
//
// _HandleCompositionInput
//
// If the keystroke happens within a composition, eat the key and return S_OK.
//
//----------------------------------------------------------------------------

HRESULT CDIME::_HandleCompositionInput(TfEditCookie ec, _In_ ITfContext *pContext, WCHAR wch, bool justCommitted)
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
        if (_candidateMode == CANDIDATE_MODE::CANDIDATE_PHRASE) _DismissPhraseList(ec, pContext);
        else _HandleCompositionFinalize(ec, pContext, TRUE);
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
            _HandleCompositionInputWorker(pCompositionProcessorEngine, ec, pContext, true);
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
        _PreparePreselection(ec, pContext, justCommitted);
        _StartComposition(pContext);
        if (!_pComposition) return S_FALSE;
    }

    // first, test where a keystroke would go in the document if we did an insert
    if (pContext->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &tfSelection, &fetched) != S_OK || fetched != 1)
    {
        return S_FALSE;
    }

    // The host can end composition during GetSelection.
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
		_HandleCompositionInputWorker(pCompositionProcessorEngine, ec, pContext, true);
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

bool CDIME::_ShouldConvertFourthCode(bool added, DWORD_PTR length, bool wildcard, bool escape)
{
    return added && length == 4 && !wildcard && !escape && CConfig::FourCodeMode(Global::imeMode);
}

//+---------------------------------------------------------------------------
//
// _HandleCompositionInputWorker
//
// If the keystroke happens within a composition, eat the key and return S_OK.
//
//----------------------------------------------------------------------------

HRESULT CDIME::_HandleCompositionInputWorker(_In_ CCompositionProcessorEngine *pCompositionProcessorEngine, TfEditCookie ec, _In_ ITfContext *pContext, bool added)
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
    if (_ShouldConvertFourthCode(added, pCompositionProcessorEngine->GetVirtualKeyLength(),
        isWildcardIncluded != FALSE, pCompositionProcessorEngine->IsEscapeInput() != FALSE))
        return _HandleCompositionConvert(ec, pContext, FALSE, FALSE, true);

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
                const bool live = Global::imeMode == IME_MODE::IME_MODE_DAYI ||
                    Global::imeMode == IME_MODE::IME_MODE_GENERIC ||
                    (Global::imeMode == IME_MODE::IME_MODE_ARRAY && CConfig::GetArrayScope() == ARRAY_SCOPE::ARRAY40_BIG5);
                if (live && !_isGameMode && CConfig::GetPreselectCandidate() == 1 &&
                    !isWildcardIncluded && !pCompositionProcessorEngine->IsEscapeInput() &&
                    CCompositionProcessorEngine::HasExactDuplicates(candidateList, pCompositionProcessorEngine->GetCandidatePageSize()))
                {
                    const UINT index = _Preselect(ec, pContext, candidateList, true);
                    if (index) _pUIPresenter->_SetCandidateSelection(index, FALSE, true);
                }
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

bool CDIME::_PreselectionAllowed(TfEditCookie ec, ITfContext* context, ITfRange* range)
{
    TF_STATUS status = {};
    if (_IsSecureMode() || !context || !range || FAILED(context->GetStatus(&status)) ||
        (status.dwDynamicFlags & TF_SD_READONLY)) return false;
    HWND focus = GetFocus();
    WCHAR name[32] = {};
    if (!focus || !GetClassNameW(focus, name, ARRAYSIZE(name))) return false;
    if ((!_wcsicmp(name, L"Edit") || !_wcsnicmp(name, L"RichEdit", 8)) &&
        (GetWindowLongPtrW(focus, GWL_STYLE) & ES_PASSWORD)) return false;
    // 輸入範圍由應用程式提供，須透過唯讀屬性查詢。
    ITfReadOnlyProperty* property = nullptr;
    if (SUCCEEDED(context->GetAppProperty(GUID_PROP_INPUTSCOPE, &property)) && property)
    {
        VARIANT v = {};
        bool sensitive = false;
        if (SUCCEEDED(property->GetValue(ec, range, &v)) && v.vt == VT_UNKNOWN && v.punkVal)
        {
            ITfInputScope* scope = nullptr;
            if (SUCCEEDED(v.punkVal->QueryInterface(IID_PPV_ARGS(&scope))))
            {
                InputScope* scopes = nullptr;
                UINT count = 0;
                if (SUCCEEDED(scope->GetInputScopes(&scopes, &count)))
                    for (UINT i = 0; i < count; ++i)
                        if (scopes[i] == IS_PASSWORD || scopes[i] == IS_PRIVATE || scopes[i] == IS_NUMERIC_PASSWORD ||
                            scopes[i] == IS_NUMERIC_PIN || scopes[i] == IS_ALPHANUMERIC_PIN || scopes[i] == IS_ALPHANUMERIC_PIN_SET)
                            sensitive = true;
                CoTaskMemFree(scopes);
                scope->Release();
            }
        }
        VariantClear(&v);
        property->Release();
        if (sensitive) return false;
    }
    return true;
}

void CDIME::_RememberCandidate(TfEditCookie ec, ITfContext* context, const CStringRange& value)
{
    // 點選聯想詞也會上字，須先取消前一次四碼上字的空白鍵記錄。
    _ClearAutoSpace();
    _ForgetPreviousCommit();
    if (!_preselectAtInsertion || !_pComposition || _isGameMode || CConfig::GetPreselectCandidate() != 1 ||
        !value.Get() || !value.GetLength()) return;
    ITfRange* range = nullptr;
    if (FAILED(_pComposition->GetRange(&range)) || !range) return;
    const bool allowed = _PreselectionAllowed(ec, context, range);
    range->Release();
    if (!allowed) return;
    const WCHAR* end = value.Get() + value.GetLength();
    const ULONG units = value.GetLength() >= 2 && IS_SURROGATE_PAIR(end[-2], end[-1]) ? 2 : 1;
    if (units == 1 && (IS_HIGH_SURROGATE(end[-1]) || IS_LOW_SURROGATE(end[-1]))) return;
    _commitMouseSequence = _mouseSequence;
    _previousCommit.context = context;
    _previousCommit.focus = GetFocus();
    _previousCommit.mode = Global::imeMode;
    _previousCommit.length = units;
    wmemcpy(_previousCommit.text, end - units, units);
}

UINT CDIME::_Preselect(TfEditCookie ec, ITfContext* context, CDIMEArray<CCandidateListItem>& candidates, bool incremental)
{
    const auto prefixCommit = _compositionPrefix;
    // 同一次組字可能多次更新即時清單。保留前文到正式轉換或下一次組字。
    if (!incremental) _compositionPrefix = {};
    if (!_preselectAtInsertion || !_pComposition || _IsSecureMode()) return 0;
    ITfRange* range = nullptr;
    if (FAILED(_pComposition->GetRange(&range)) || !range) return 0;
    if (!_PreselectionAllowed(ec, context, range)) { range->Release(); return 0; }
    WCHAR previous[3] = {};
    const LONG capacity = 2;
    LONG moved = 0;
    ULONG read = 0;
    const bool shifted = SUCCEEDED(range->Collapse(ec, TF_ANCHOR_START)) &&
        SUCCEEDED(range->ShiftStart(ec, -capacity, &moved, nullptr));
    const bool ok = shifted && moved < 0 &&
        SUCCEEDED(range->GetText(ec, 0, previous, capacity, &read)) && read == ULONG(-moved);
    range->Release();
    if (shifted && moved == 0 && prefixCommit.length && prefixCommit.context == context &&
        prefixCommit.focus == GetFocus() && prefixCommit.mode == Global::imeMode)
    {
        read = prefixCommit.length;
        wmemcpy(previous, prefixCommit.text, read);
    }
    else if (!ok || read == 0 || read > ULONG(capacity)) return 0;
    ULONG len = 1;
    if (IS_LOW_SURROGATE(previous[read - 1]))
    {
        if (read != 2 || !IS_HIGH_SURROGATE(previous[0])) return 0;
        len = 2;
    }
    else if (IS_HIGH_SURROGATE(previous[read - 1])) return 0;

    CStringRange key;
    key.Set(previous + read - len, len);
    CDIMEArray<CCandidateListItem> phrases;
    _pCompositionProcessorEngine->GetCandidateStringInConverted(key, &phrases, true);
    return CCompositionProcessorEngine::FirstPhraseMatch(candidates, phrases, _pCompositionProcessorEngine->GetCandidatePageSize(), incremental);
}

//+---------------------------------------------------------------------------
//
// _HandleCompositionConvert
//
//----------------------------------------------------------------------------

HRESULT CDIME::_HandleCompositionConvert(TfEditCookie ec, _In_ ITfContext *pContext, BOOL isWildcardSearch, BOOL isArrayPhraseEnding, bool automatic)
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

    const UINT nCount = candidateList.Count();
    if (nCount)
    {
        hr = _isGameMode ? _GameStartCandidateList(ec, pContext) : _CreateAndStartCandidate(pCompositionProcessorEngine, ec, pContext);
        if (hr != S_OK || !_pUIPresenter) return S_FALSE;
        _candidateMode = CANDIDATE_MODE::CANDIDATE_ORIGINAL;
        _isCandidateWithWildcard = isWildcardSearch;
        _pUIPresenter->_ClearCandidateList();
        _pUIPresenter->_SetCandidateText(&candidateList, pCompositionProcessorEngine->GetCandidateListIndexRange(),
            TRUE, pCompositionProcessorEngine->GetCandidateWindowWidth());
        if (nCount > 1 && CConfig::GetPreselectCandidate() && !_isGameMode &&
            !isWildcardSearch && !isArrayPhraseEnding && !pCompositionProcessorEngine->IsEscapeInput())
        {
            UINT index = _Preselect(ec, pContext, candidateList);
            if (index) _pUIPresenter->_SetCandidateSelection(index, FALSE, true);
        }
    }
    else
    {
        if (automatic && _pUIPresenter)
        {
            _pUIPresenter->_ClearCandidateList();
            _pUIPresenter->Show(FALSE);
        }
		if (Global::imeMode == IME_MODE::IME_MODE_PHONETIC)
			DoBeep(BEEP_TYPE::BEEP_WARNING);
		else
		{
			// Add virtual key failed. exceed max codes or something. 
			if (CConfig::GetClearOnBeep()) _HandleCancel(ec, pContext);
			DoBeep(BEEP_TYPE::BEEP_COMPOSITION_ERROR);
		}
		
	}
    if (nCount == 1)
        hr = _HandleCandidateWorker(ec, pContext, automatic);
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
        return S_FALSE;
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
//----------------------------------------------------------------------------

HRESULT CDIME::_HandleCompositionShiftEnglishInput(TfEditCookie ec, _In_ ITfContext *pContext, UINT code, WCHAR wch)
{
    HRESULT hr = S_OK;

    // Finalize any remaining conversion candidate before inserting English text.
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
    else
    {
        HKL layout = GetKeyboardLayout(0);
        SHORT vKey = VkKeyScanExW(wch, layout);
        if (vKey != -1)
        {
            BYTE scanCode = (BYTE)MapVirtualKeyExW(LOBYTE(vKey), MAPVK_VK_TO_VSC, layout);
            BYTE keyState[256] = {0};
            WCHAR result[2] = {0};
            keyState[VK_SHIFT] = CConfig::UseShiftedPunctuation(isCapsLockOn != FALSE) ? 0x80 : 0;
            keyState[VK_CAPITAL] = isCapsLockOn ? 1 : 0;

            if (ToUnicodeEx(LOBYTE(vKey), scanCode, keyState, result, 2, 0, layout) == 1)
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

HRESULT CDIME::_InvokeKeyHandler(_In_ ITfContext *pContext, UINT code, WCHAR wch, DWORD flags, _KEYSTROKE_STATE keyState, _Inout_opt_ BOOL* eaten)
{
    UNREFERENCED_PARAMETER(flags);
    auto session = new (std::nothrow) CKeyHandlerEditSession(this, pContext, code, wch, keyState, _gameTarget);
    if (!session)
    {
        if (eaten) *eaten = FALSE;
        return E_OUTOFMEMORY;
    }
    if (_isGameMode)
    {
        HRESULT result = session->DoEditSession(0);
        if (eaten && result == S_FALSE) *eaten = FALSE;
        session->Release();
        return result;
    }

    // TSF reports the request and the edit session separately. Pending edits still own the key.
    HRESULT result = E_FAIL;
    HRESULT request = pContext->RequestEditSession(_tfClientId, session,
        TF_ES_ASYNCDONTCARE | TF_ES_READWRITE, &result);
    session->Release();
    if (FAILED(request))
    {
        if (eaten) *eaten = FALSE;
        return request;
    }

    if (eaten && (result == TF_E_SYNCHRONOUS || result == TF_E_READONLY ||
        (result == S_FALSE && keyState.Category == KEYSTROKE_CATEGORY::CATEGORY_COMPOSING)))
    {
        *eaten = FALSE;
    }
    return result;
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
