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
#include <algorithm>
#include "Globals.h"
#include "EditSession.h"
#include "DIME.h"
#include "UIPresenter.h"
#include "CompositionProcessorEngine.h"
#include "BaseStructure.h"
#include "SmartSelection.h"
#include <InputScope.h>
#include <wrl/client.h>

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

void CDIME::_ClearFailedCode(TfEditCookie ec, ITfContext* context)
{
    if (!CConfig::GetClearOnBeep()) return;
    // 錯碼只影響目前的字根。保留尚未上字的文字、選字結果和游標。
    if (!_smart.empty()) _RestoreSmart(ec, context);
    else _HandleCancel(ec, context);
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
    _preselectAtInsertion = _continuesCommit = false;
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
    {
        _compositionPrefix = previous;
        _continuesCommit = true;
    }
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
	debugPrint(L"CDIME::_HandleCompositionInput(), _candidateMode = %d", _candidateMode);
    ITfRange* pRangeComposition = nullptr;
    TF_SELECTION tfSelection;
    ULONG fetched = 0;
    BOOL isCovered = TRUE;

    CCompositionProcessorEngine* pCompositionProcessorEngine = nullptr;
    pCompositionProcessorEngine = _pCompositionProcessorEngine;


	if (_pUIPresenter 
		&& _candidateMode != CANDIDATE_MODE::CANDIDATE_INCREMENTAL &&_candidateMode != CANDIDATE_MODE::CANDIDATE_NONE )
    {
        if (!_smart.empty() && pCompositionProcessorEngine->IsPhoneticPunctuation(wch))
        {
            HRESULT result = _HandleCandidateFinalize(ec,pContext,true);
            if (result != S_OK) return result;
        }
        else if (_candidateMode == CANDIDATE_MODE::CANDIDATE_PHRASE) _DismissPhraseList(ec, pContext);
        else if (!_smart.empty()) _DeleteCandidateList(TRUE,pContext);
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
            debugPrint(L"CDIME::_HandleCompositionInput() [GameMode] AddVirtualKey succeeded");
            _HandleCompositionInputWorker(pCompositionProcessorEngine, ec, pContext, true);
        }
        else
        {
            debugPrint(L"CDIME::_HandleCompositionInput() [GameMode] AddVirtualKey FAILED");
            if (Global::imeMode == IME_MODE::IME_MODE_PHONETIC)
                DoBeep(BEEP_TYPE::BEEP_WARNING);
            else
            {
                // 加入 virtual key 失敗（超過最大碼數等）。
                _ClearFailedCode(ec, pContext);
                DoBeep(BEEP_TYPE::BEEP_COMPOSITION_ERROR);
            }
        }
        return S_OK;
    }

    // Start the new (std::nothrow) compositon if there is no composition.
    if (!_IsComposing())
    {
        // 先套用設定檔的變更，預選才會使用新的重碼選字方式。
        _LoadConfig();
        _PreparePreselection(ec, pContext, justCommitted);
        _StartComposition(pContext, false);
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
		debugPrint(L"CDIME::_HandleCompositionInput() AddVirtualKey succeeded");
		_HandleCompositionInputWorker(pCompositionProcessorEngine, ec, pContext, true);
	}
	else
	{
		debugPrint(L"CDIME::_HandleCompositionInput() AddVirtualKey FAILED");
		if (Global::imeMode == IME_MODE::IME_MODE_PHONETIC)
			DoBeep(BEEP_TYPE::BEEP_WARNING);
		else
		{
			_ClearFailedCode(ec, pContext);
			DoBeep(BEEP_TYPE::BEEP_COMPOSITION_ERROR);
		}
	}
	

    

Exit:
    tfSelection.range->Release();
    return S_OK;
}

// 行列在第四碼自動查字。自建輸入法在碼表的滿碼自動查字，fullCode 由 IsFullCode 判斷。
bool CDIME::_ShouldConvertFourthCode(bool added, DWORD_PTR length, bool wildcard, bool escape, bool fullCode)
{
    if (!added || wildcard || escape) return false;
    return (length == 4 && CConfig::FourCodeMode(Global::imeMode)) ||
        (fullCode && CConfig::FullCodeMode(Global::imeMode));
}

// 加入一個字根後，判斷是否自動查字。只有開啟滿碼自動上字時才查詢碼表的滿碼。
bool CDIME::_ShouldAutoConvert(_In_ CCompositionProcessorEngine* engine, bool added, bool wildcard)
{
    return _ShouldConvertFourthCode(added, engine->GetVirtualKeyLength(), wildcard, engine->IsEscapeInput() != FALSE,
        added && CConfig::FullCodeMode(Global::imeMode) && engine->IsFullCode());
}

// 智慧選字下，自建輸入法的滿碼自動查字和空白鍵一樣把字加入組字。行列的四碼自動查字維持直接上字。
bool CDIME::_KeepsAutomaticSmartUnit()
{
    return CConfig::FullCodeMode(Global::imeMode);
}

//+---------------------------------------------------------------------------
//
// _HandleCompositionInputWorker
//
// If the keystroke happens within a composition, eat the key and return S_OK.
//
//----------------------------------------------------------------------------

HRESULT CDIME::_HandleCompositionInputWorker(_In_ CCompositionProcessorEngine *pCompositionProcessorEngine, TfEditCookie ec, _In_ ITfContext *pContext, bool added, bool refresh)
{
	debugPrint(L"CDIME::_HandleCompositionInputWorker()");
    HRESULT hr = S_OK;
    
	CStringRange readingString;
    BOOL isWildcardIncluded = TRUE;

    //
    // Get reading string from composition processor engine
    //
    pCompositionProcessorEngine->GetReadingString(&readingString, &isWildcardIncluded);

   
	hr = _smart.empty() ? _AddComposingAndChar(ec, pContext, &readingString) : _RenderSmart(ec,pContext,&readingString);
		
    if (FAILED(hr))
    {
        return hr;
    }
    //
    // Get candidate string from composition processor engine
    //
    if (refresh && hr == S_OK && _IsComposing() && _pCompositionProcessorEngine == pCompositionProcessorEngine)
        return _HandleCompositionConvert(ec,pContext,isWildcardIncluded,FALSE,false,true);
    if (_ShouldAutoConvert(pCompositionProcessorEngine, added, isWildcardIncluded != FALSE))
        return _HandleCompositionConvert(ec, pContext, FALSE, FALSE, true);

    if (pCompositionProcessorEngine->HasPhoneticPunctuation()) return hr;
    const bool smartRow = CConfig::GetPreselectCandidate() == 2 && !_isGameMode && _pComposition &&
        pCompositionProcessorEngine->GetVirtualKeyLength() && pCompositionProcessorEngine->IsArrayShortCode() && !isWildcardIncluded &&
        !pCompositionProcessorEngine->IsEscapeInput() && !_IsSecureMode();
    if (_arrayInput.arrayInput != Smart::ArrayInput::None)
    {
        _arrayInput = {};
        if (!smartRow && _pUIPresenter)
        {
            _candidateMode = CANDIDATE_MODE::CANDIDATE_NONE;
            _pUIPresenter->_EndCandidateList();
        }
    }
	if (smartRow || (CConfig::GetAutoCompose() && CConfig::GetPreselectCandidate() != 2))
	{
		CDIMEArray<CCandidateListItem> candidateList;
	    pCompositionProcessorEngine->GetCandidateList(&candidateList, TRUE, isWildcardIncluded);
		
		UINT nCount = candidateList.Count();
        if (smartRow)
        {
            bool available = false;
            for (UINT i = 0; i < nCount; ++i)
            {
                const auto& value = candidateList.GetAt(i)->_ItemString;
                if (value.Get() && value.GetLength() && !(value.GetLength() == 1 && *value.Get() == 0x2394))
                    available = true;
            }
            if (!available)
            {
                _candidateMode = CANDIDATE_MODE::CANDIDATE_NONE;
                if (_pUIPresenter) _pUIPresenter->_EndCandidateList();
                return hr;
            }
            if (_pUIPresenter) _pUIPresenter->SetInlinePreview(false);
        }

		if (nCount)
		{
			hr = _isGameMode ? _GameStartCandidateList(ec, pContext) : _CreateAndStartCandidate(pCompositionProcessorEngine, ec, pContext);
			if (SUCCEEDED(hr))
			{
				_pUIPresenter->_ClearCandidateList();
				// 第一個候選字還需要輸入其他字碼時，清單只有預覽，不列出表情符號。
				const bool exact = !smartRow && !isWildcardIncluded && !pCompositionProcessorEngine->IsEscapeInput() &&
					!pCompositionProcessorEngine->IsArrayShortCode() && !candidateList.GetAt(0)->_FindKeyCode.GetLength();
				_pUIPresenter->_SetCandidateText(&candidateList, _pCompositionProcessorEngine->GetCandidateListIndexRange(),
							TRUE, pCompositionProcessorEngine->GetCandidateWindowWidth(), false,
							exact ? _EmojiFor(candidateList) : std::vector<std::wstring>());
				
                
				_candidateMode = CANDIDATE_MODE::CANDIDATE_INCREMENTAL;
                _isCandidateWithWildcard = FALSE;
                if (smartRow) _SetSmartArrayInput(candidateList, Smart::ArrayInput::ShortCode);
                const bool live = Global::imeMode == IME_MODE::IME_MODE_DAYI ||
                    Global::imeMode == IME_MODE::IME_MODE_GENERIC || Global::imeMode == IME_MODE::IME_MODE_CANGJIE ||
                    (Global::imeMode == IME_MODE::IME_MODE_ARRAY && CConfig::GetArrayScope() == ARRAY_SCOPE::ARRAY40_BIG5);
                if (live && !_isGameMode && CConfig::GetPreselectCandidate() == 1 &&
                    !isWildcardIncluded && !pCompositionProcessorEngine->IsEscapeInput() &&
                    CCompositionProcessorEngine::HasExactDuplicates(candidateList, pCompositionProcessorEngine->GetCandidatePageSize()))
                {
                    Smart::Unit unit;
                    const UINT index = _Preselect(ec, pContext, candidateList, unit, true);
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

    if (!_smart.empty()) return _CommitSmart(ec,pContext);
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

bool CDIME::_SmartLearningAllowed(TfEditCookie ec, ITfContext* context)
{
    if (_smart.learningBlocked || !_pComposition) return false;
    ITfRange* range = nullptr;
    auto composition = _pComposition;
    bool allowed = SUCCEEDED(composition->GetRange(&range)) && range && _PreselectionAllowed(ec,context,range);
    if (range) range->Release();
    if (_pComposition != composition) return false;
    if (!allowed) _smart.learningBlocked = true;
    return allowed;
}

// Win32 密碼欄位。
static bool IsPasswordWindow(HWND window)
{
    if (!window || !(GetWindowLongPtrW(window, GWL_STYLE) & ES_PASSWORD)) return false;
    WCHAR name[32] = {};
    // WinForms、Delphi 和 VB6 以自己的類別名稱包裝 Edit。RealGetWindowClassW 傳回原本的名稱。
    if (RealGetWindowClassW(window, name, ARRAYSIZE(name)) &&
        (!_wcsicmp(name, L"Edit") || !_wcsnicmp(name, L"RichEdit", 8))) return true;
    // 程式包裝 RichEdit 或視覺樣式的 Edit 時，RealGetWindowClassW 仍傳回新名稱，因此須詢問控制項的密碼字元。其他控制項傳回 0。
    // 焦點視窗屬於目前的執行緒，因此 SendMessageW 直接呼叫控制項。
    return SendMessageW(window, EM_GETPASSWORDCHAR, 0, 0) != 0;
}

// IS_PRIVATE 不是密碼。瀏覽器的私密視窗將所有欄位設為 IS_PRIVATE，使用者仍須能輸入中文。
static bool IsPasswordScope(InputScope scope)
{
    return scope == IS_PASSWORD || scope == IS_NUMERIC_PASSWORD || scope == IS_NUMERIC_PIN ||
        scope == IS_ALPHANUMERIC_PIN || scope == IS_ALPHANUMERIC_PIN_SET;
}

static bool IsPrivateOrPasswordScope(InputScope scope)
{
    return scope == IS_PRIVATE || IsPasswordScope(scope);
}

// 輸入範圍由應用程式提供，須透過唯讀屬性查詢。
// No：沒有符合的輸入範圍。應用程式不支援輸入範圍（沒有值或 E_NOTIMPL）時也是 No。
// Unknown：應用程式回報錯誤，或提供無法讀取的內容。欄位可能是密碼欄位，因此不得學習，也不得讀取前文。
CDIME::ScopeAnswer CDIME::_HasInputScope(TfEditCookie ec, ITfContext* context, ITfRange* range, bool (*match)(InputScope))
{
    const auto failure = [](const WCHAR* step, HRESULT hr) {
        debugPrint(L"CDIME::_HasInputScope() %s = 0x%08X", step, hr);
        return ScopeAnswer::Unknown;
    };
    Microsoft::WRL::ComPtr<ITfReadOnlyProperty> property;
    HRESULT hr = context->GetAppProperty(GUID_PROP_INPUTSCOPE, &property);
    if (hr == E_NOTIMPL || (SUCCEEDED(hr) && !property)) return ScopeAnswer::No;
    if (FAILED(hr)) return failure(L"GetAppProperty", hr);
    VARIANT v = {};
    hr = property->GetValue(ec, range, &v);
    // Windows 在應用程式沒有提供輸入範圍時傳回 E_FAIL。這種應用程式與一般欄位相同。
    if (hr == E_FAIL || hr == E_NOTIMPL) return ScopeAnswer::No;
    if (FAILED(hr)) return failure(L"GetValue", hr);
    ScopeAnswer answer = ScopeAnswer::No;
    if (v.vt == VT_UNKNOWN && v.punkVal)
    {
        Microsoft::WRL::ComPtr<ITfInputScope> scope;
        InputScope* scopes = nullptr;
        UINT count = 0;
        hr = v.punkVal->QueryInterface(IID_PPV_ARGS(&scope));
        if (SUCCEEDED(hr)) hr = scope->GetInputScopes(&scopes, &count);
        if (FAILED(hr) || (count && !scopes))
        {
            failure(L"GetInputScopes", hr);
            answer = ScopeAnswer::Unknown;
        }
        else
            for (UINT i = 0; i < count; ++i)
                if (match(scopes[i])) answer = ScopeAnswer::Yes;
        CoTaskMemFree(scopes);
    }
    else if (v.vt != VT_EMPTY && v.vt != VT_NULL && v.vt != VT_UNKNOWN)
        answer = ScopeAnswer::Unknown;
    VariantClear(&v);
    return answer;
}

class CPasswordEditSession : public CEditSessionBase
{
public:
    CPasswordEditSession(CDIME* service, ITfContext* context, bool (*match)(InputScope), bool& password)
        : CEditSessionBase(service, context), _match(match), _password(password)
    {
    }

    STDMETHODIMP DoEditSession(TfEditCookie ec)
    {
        TF_SELECTION selection = {};
        ULONG count = 0;
        if (_pContext->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &selection, &count) != S_OK || count != 1 || !selection.range) return S_OK;
        // 查詢發生錯誤時仍可輸入中文，以免一般欄位無法使用。學習紀錄另有檢查。
        const auto scope = CDIME::_HasInputScope(ec, _pContext, selection.range, _match);
        if (scope != CDIME::ScopeAnswer::Unknown) _password = scope == CDIME::ScopeAnswer::Yes;
        selection.range->Release();
        return S_OK;
    }

private:
    bool (*const _match)(InputScope);
    bool& _password; // 只要求同步作業，因此呼叫端的變數仍然存在。
};

// Edge 的密碼欄位和遊戲相同，都將文字存放區標示為空白，並停用鍵盤。密碼欄位另外提供輸入範圍 IS_PRIVATE，遊戲沒有。
// 私密視窗的一般欄位也是 IS_PRIVATE，但沒有這兩個標示，因此仍可輸入中文。
bool CDIME::_IsPasswordField(ITfContext* context, bool requireScope)
{
    if (IsPasswordWindow(GetFocus())) return true;
    // 遊戲視窗的滑鼠和保留鍵必須先確認欄位可接受輸入。
    bool password = requireScope;
    BOOL disabled = FALSE, empty = FALSE;
    const bool blocked = _ReadContextFlags(context, disabled, empty) && (disabled || empty);
    auto* session = context ? new (std::nothrow) CPasswordEditSession(this, context,
        (requireScope || blocked) ? IsPrivateOrPasswordScope : IsPasswordScope, password) : nullptr;
    if (!session) return requireScope;
    HRESULT result = S_OK;
    const HRESULT request = context->RequestEditSession(_tfClientId, session, TF_ES_SYNC | TF_ES_READ, &result);
    // 應用程式拒絕讀取時仍可輸入中文，以免一般欄位無法使用。學習紀錄另有檢查。
    if (FAILED(request) || FAILED(result))
        debugPrint(L"CDIME::_IsPasswordField() the read session is refused, request=%08X result=%08X", request, result);
    session->Release();
    return password || (requireScope && (request != S_OK || result != S_OK));
}

bool CDIME::_IsFocusInPasswordField(ITfThreadMgr* manager)
{
    Microsoft::WRL::ComPtr<ITfDocumentMgr> document;
    Microsoft::WRL::ComPtr<ITfContext> context;
    if (manager && manager->GetFocus(&document) == S_OK && document) document->GetTop(&context);
    return _IsPasswordField(context.Get());
}

bool CDIME::_PreselectionAllowed(TfEditCookie ec, ITfContext* context, ITfRange* range)
{
    TF_STATUS status = {};
    if (_IsSecureMode() || !context || !range || FAILED(context->GetStatus(&status)) ||
        (status.dwDynamicFlags & TF_SD_READONLY)) return false;
    HWND focus = GetFocus();
    if (!focus) return false;
    return !IsPasswordWindow(focus) &&
        _HasInputScope(ec, context, range, IsPrivateOrPasswordScope) == ScopeAnswer::No;
}

// 詞庫依字碼計算選字次數。計數不會改變碼表的順序。
std::wstring CDIME::_ChosenTableContext(const CStringRange& word)
{
    if (Global::imeMode != IME_MODE::IME_MODE_GENERIC || !_pUIPresenter || !word.GetLength()) return {};
    const std::wstring table = _pCompositionProcessorEngine->ChosenTableCode();
    if (table.empty()) return {};
    std::wstring code;
    bool pattern = false;
    for (DWORD_PTR i = 0; i < _pCompositionProcessorEngine->GetVirtualKeyLength(); ++i)
    {
        code.push_back(_pCompositionProcessorEngine->GetVirtualKey(i));
        pattern = pattern || _pCompositionProcessorEngine->IsWildcardChar(code.back());
    }
    if (code.empty()) return {};
    const WCHAR* rest = nullptr;
    const DWORD_PTR length = _pUIPresenter->_GetSelectedCandidateKeyCode(&rest);
    const bool incremental = _candidateMode == CANDIDATE_MODE::CANDIDATE_INCREMENTAL;
    // 同步組字的清單只有尚未輸入的字碼。輸入萬用字元時，清單不能提供完整的字碼，所以重新查詢。
    if (pattern && incremental) code = _pCompositionProcessorEngine->FindChosenTableCode(code, word);
    else if (pattern) code.assign(rest ? rest : L"", rest ? length : 0);
    else if (incremental && rest) code.append(rest, length);
    if (code.empty()) return {};
    for (auto& key : code) key = static_cast<WCHAR>(towlower(key));
    return L"^#" + table + L'/' + code;
}

// 將智慧選字中逐字選過的字計入清單的選字次數。pairs 已有智慧選字的更正，兩者使用不同的列。
void CDIME::_AddChosenTableUses(const Smart::Buffer& buffer, std::vector<std::pair<std::wstring, std::wstring>>& pairs) const
{
    if (Global::imeMode != IME_MODE::IME_MODE_GENERIC || buffer.learningBlocked) return;
    const std::wstring table = _pCompositionProcessorEngine->ChosenTableCode();
    if (table.empty()) return;
    Smart::Pairs uses;
    for (const auto& unit : buffer.units)
    {
        const size_t start = unit.key.find(L'/');
        // 只計算使用者逐字選出的字。詞語中的字沒有個別選過。
        if (!unit.locked || unit.span != 1 || unit.emoji || start == std::wstring::npos || unit.value().empty()) continue;
        // 智慧選字的選字紀錄在另一列，所以清單的次數不會重複計算。
        uses.emplace_back(L"^#" + table + unit.key.substr(start), unit.value());
    }
    pairs.insert(pairs.end(), uses.begin(), uses.end());
}

// 智慧選字有自己的學習方式，也不顯示聯想字。
bool CDIME::_UsesNextWords()
{
    const int selection = CConfig::GetPreselectCandidate();
    return selection == 1 || (selection != 2 && CConfig::GetMakePhrase());
}

// 讀取插入點前面的文字，不含組字中的字根。欄位允許學習時才讀取，並回傳 true。
bool CDIME::_ReadTextBefore(TfEditCookie ec, ITfContext* context, bool picked, std::wstring& text)
{
    text.clear();
    if (_isGameMode || !context) return false;
    Microsoft::WRL::ComPtr<ITfRange> range;
    if (_pComposition)
    {
        if (FAILED(_pComposition->GetRange(&range))) return false;
    }
    else
    {
        TF_SELECTION selection = {};
        ULONG count = 0;
        if (context->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &selection, &count) != S_OK || count != 1) return false;
        range.Attach(selection.range);
    }
    if (!range || !_PreselectionAllowed(ec, context, range.Get())) return false;
    // 讀取完整的最後一次上字，才能找到接在這段文字後面的字詞。
    std::wstring previous(_NextWordsContextLength(), L'\0');
    LONG moved = 0;
    ULONG read = 0;
    if (FAILED(range->Collapse(ec, TF_ANCHOR_START)) || FAILED(range->ShiftStart(ec, -LONG(previous.size()), &moved, nullptr))) return true;
    if (moved < 0)
    {
        if (SUCCEEDED(range->GetText(ec, 0, &previous[0], ULONG(previous.size()), &read)) && read == ULONG(-moved)) text.assign(previous, 0, read);
    }
    // 聯想字清單緊接上一次送出的文字。
    else if (picked || _continuesCommit) text = _nextWords.recent();
    return true;
}

// 前文至少讀取 16 個單位，可以放入 8 個字。最後一次上字較長時，讀取完整的文字。
// 應用程式可能把一個換行字元存成兩個，因此多讀取每個換行的一個單位。
size_t CDIME::_NextWordsContextLength() const
{
    const auto& recent = _nextWords.recent();
    return max(size_t(16), recent.size() + std::count(recent.begin(), recent.end(), L'\n') + std::count(recent.begin(), recent.end(), L'\r'));
}

bool CDIME::_FindNextWords(const Smart::NextWords::Context& context, std::vector<Smart::NextWord>& words)
{
    std::vector<std::wstring> own;
    const auto& text = context.text;
    if (!text.empty() && _pCompositionProcessorEngine->HasCustomPhrases())
    {
        const size_t units = text.size() >= 2 && IS_SURROGATE_PAIR(text[text.size() - 2], text[text.size() - 1]) ? 2 : 1;
        CStringRange key;
        CDIMEArray<CCandidateListItem> phrases;
        _pCompositionProcessorEngine->GetCandidateStringInConverted(key.Set(text.data() + text.size() - units, units), &phrases, true);
        for (UINT i = 0; i < phrases.Count(); ++i)
        {
            const auto& item = phrases.GetAt(i)->_ItemString;
            if (item.Get() && item.GetLength()) own.emplace_back(item.Get(), item.GetLength());
        }
    }
    return _nextWords.find(context, own, words);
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

UINT CDIME::_Preselect(TfEditCookie ec, ITfContext* context, CDIMEArray<CCandidateListItem>& candidates, Smart::Unit& unit, bool incremental)
{
    const auto prefixCommit = _compositionPrefix;
    // 同一次組字可能多次更新即時清單。保留前文到正式轉換或下一次組字。
    if (!incremental) _compositionPrefix = {};
    if (!_preselectAtInsertion || !_pComposition || _IsSecureMode()) return 0;
    ITfRange* range = nullptr;
    if (FAILED(_pComposition->GetRange(&range)) || !range) return 0;
    if (!_PreselectionAllowed(ec, context, range)) { range->Release(); return 0; }
    const bool smart = CConfig::GetPreselectCandidate() == 2;
    const LONG capacity = smart ? 16 : static_cast<LONG>(_NextWordsContextLength());
    std::wstring previous(capacity, L'\0');
    LONG moved = 0;
    ULONG read = 0;
    const bool shifted = SUCCEEDED(range->Collapse(ec, TF_ANCHOR_START)) &&
        SUCCEEDED(range->ShiftStart(ec, -capacity, &moved, nullptr));
    const bool ok = shifted && moved < 0 &&
        SUCCEEDED(range->GetText(ec, 0, &previous[0], capacity, &read)) && read == ULONG(-moved);
    range->Release();
    if (smart)
    {
        if (Global::imeMode == IME_MODE::IME_MODE_PHONETIC)
        {
            try
            {
                _smart.phonetic = true;
                for (DWORD_PTR i=0; i<_pCompositionProcessorEngine->GetVirtualKeyLength(); ++i)
                    unit.key.push_back(towlower(_pCompositionProcessorEngine->GetVirtualKey(i)));
                unit.readingScores.reserve(candidates.Count());
                for (UINT i = 0; i < candidates.Count(); ++i)
                    unit.readingScores.push_back(log10(_pCompositionProcessorEngine->PhoneticReadingShare(*candidates.GetAt(i))));
            }
            catch (...) { unit.readingScores.clear(); }
        }
        else if (_pCompositionProcessorEngine->GetVirtualKeyLength())
        {
            // 各輸入法的字碼分開儲存，避免同一組按鍵與注音讀音混用。
            // 學習時會清除同一組字碼下其他字的次數，因此行列 30 和行列 40 也須分開。
            unit.key = Global::imeMode == IME_MODE::IME_MODE_DAYI ? L"#d/" :
                Global::imeMode == IME_MODE::IME_MODE_ARRAY ?
                    (CConfig::GetArrayScope() == ARRAY_SCOPE::ARRAY40_BIG5 ? L"#array40/" : L"#a/") :
                Global::imeMode == IME_MODE::IME_MODE_CANGJIE ? L"#c/" : L"#g/";
            // 詞庫的其他碼表使用自己的代號。custom 沿用 #g/，和 LIME 相同。
            const std::wstring table = Global::imeMode == IME_MODE::IME_MODE_GENERIC ?
                _pCompositionProcessorEngine->ChosenTableCode() : std::wstring();
            if (!table.empty() && table != L"custom") unit.key = L"#" + table + L"/";
            for (DWORD_PTR i=0; i<_pCompositionProcessorEngine->GetVirtualKeyLength(); ++i)
                unit.key.push_back(towlower(_pCompositionProcessorEngine->GetVirtualKey(i)));
        }
        if (_smart.cursor+1 < _smart.units.size()) return 0;
        if (_smart.empty())
        {
            _smart.before = ok && read <= ULONG(capacity) ? Smart::tail(previous.substr(0,read)) : L"";
        }
        const auto prefix = Smart::tail(_smart.before + _smart.text());
        if (prefix.empty())
        {
            if (!unit.key.empty())
            {
                try
                {
                    Smart::Words words;
                    for (UINT i=0; i<candidates.Count(); ++i)
                    {
                        const auto& value = candidates.GetAt(i)->_ItemString;
                        if (!value.Get()) return 0;
                        words.emplace_back(value.Get(),value.GetLength());
                    }
                    if (!_smart.model || !*_smart.model) _smart.model = std::make_shared<Smart::Model>();
                    auto& model = *_smart.model;
                    if (Smart::beginRead(_smart,model))
                    {
                        Smart::Model::Read readScope{model};
                        const auto index = Smart::revise(model,_smart,words,unit.readingScores,unit.key);
                        _smart.unread = !model;
                        return index;
                    }
                    _smart.unread = true;
                }
                catch (...) { _smart.unread = true; return 0; }
            }
            if (!_smart.empty()) return 0;
            if (!_smart.model || !*_smart.model) _smart.model = std::make_shared<Smart::Model>();
            auto& model = *_smart.model;
            if (!Smart::beginRead(_smart,model)) return 0;
            Smart::Model::Read readScope{model};
            int best = 0;
            UINT selected = 0;
            for (UINT i = 0; i < candidates.Count(); ++i)
            {
                const auto& item = candidates.GetAt(i)->_ItemString;
                if (!item.Get() || !item.GetLength()) continue;
                const int uses = model.lookup(L"",Smart::Text(item.Get(),item.GetLength())).uses;
                if (uses > best) { best = uses; selected = i; }
            }
            return selected;
        }
        read = ULONG(prefix.size());
        previous = prefix;
    }
    else if (shifted && moved == 0 && prefixCommit.length && prefixCommit.context == context &&
        prefixCommit.focus == GetFocus() && prefixCommit.mode == Global::imeMode)
    {
        read = prefixCommit.length;
        previous.assign(prefixCommit.text, read);
    }
    else if (!ok || read == 0 || read > ULONG(capacity)) return 0;
    ULONG len = 1;
    if (IS_LOW_SURROGATE(previous[read - 1]))
    {
        if (read < 2 || !IS_HIGH_SURROGATE(previous[read-2])) return 0;
        len = 2;
    }
    else if (IS_HIGH_SURROGATE(previous[read - 1])) return 0;

    if (!smart)
    {
        const bool unreadable = shifted && moved == 0 && !_nextWords.recent().empty();
        std::vector<Smart::NextWord> words;
        if (_FindNextWords(_nextWords.context(unreadable ? _nextWords.recent() : previous.substr(0, read)), words))
            return CCompositionProcessorEngine::BestNextWord(candidates, words, _pCompositionProcessorEngine->GetCandidatePageSize(), incremental);
    }

    // 智慧選字，或沒有詞庫時的聯想預選。
    CStringRange key;
    key.Set(previous.data() + read - len, len);
    CDIMEArray<CCandidateListItem> phrases;
    _pCompositionProcessorEngine->GetCandidateStringInConverted(key, &phrases, true);
    if (smart)
    {
        try
        {
            Smart::Text prefix = Smart::tail(previous.substr(0,read));
            if (prefix.empty()) return 0;
            if (!_smart.model || !*_smart.model) _smart.model = std::make_shared<Smart::Model>();
            auto& model = *_smart.model;
            Smart::Words words;
            words.reserve(candidates.Count());
            for (UINT i = 0; i < candidates.Count(); ++i)
            {
                const auto& value = candidates.GetAt(i)->_ItemString;
                words.emplace_back(value.Get() ? value.Get() : L"", value.Get() ? value.GetLength() : 0);
            }
            const auto head = Smart::tail(prefix,1);
            if (model && Smart::syncPhrases(model,head,phrases,_pCompositionProcessorEngine->HasCustomPhrases()) && Smart::beginRead(_smart,model))
            {
                Smart::Model::Read readScope{model};
                auto index = Smart::revise(model,_smart,words,unit.readingScores,unit.key);
                if (model)
                {
                    _smart.unread = false;
                    return index;
                }
            }
        }
        catch (...) {}
        _smart.unread = true;
    }
    return CCompositionProcessorEngine::FirstPhraseMatch(candidates, phrases, smart ? candidates.Count() : _pCompositionProcessorEngine->GetCandidatePageSize(), incremental);
}

//+---------------------------------------------------------------------------
//
// _HandleCompositionConvert
//
//----------------------------------------------------------------------------

HRESULT CDIME::_HandleCompositionConvert(TfEditCookie ec, _In_ ITfContext *pContext, BOOL isWildcardSearch, BOOL isArrayPhraseEnding, bool automatic, bool refresh)
{
    debugPrint(L"CDIME::_HandleCompositionConvert() isWildcardSearch = %d, isArrayPhraseEnding =%d. ", isWildcardSearch, isArrayPhraseEnding);
    HRESULT hr = S_OK;

    CDIMEArray<CCandidateListItem> candidateList;

    //
    // Get candidate string from composition processor engine
    //
    CCompositionProcessorEngine* pCompositionProcessorEngine = nullptr;
    pCompositionProcessorEngine = _pCompositionProcessorEngine;
    // 候選清單無法重新開啟時，若已無待查字碼，按 Enter 或空白鍵仍可上字。
    if (!automatic && !refresh && _candidateMode == CANDIDATE_MODE::CANDIDATE_NONE &&
        !_smart.empty() && !pCompositionProcessorEngine->GetVirtualKeyLength())
        return _CommitSmart(ec, pContext);
    pCompositionProcessorEngine->GetCandidateList(&candidateList, FALSE, isWildcardSearch, isArrayPhraseEnding);

    const UINT nCount = candidateList.Count();
    if (nCount)
    {
        const bool hadShortCode = _arrayInput.arrayInput == Smart::ArrayInput::ShortCode;
        _arrayInput = {};
        const bool symbols = CConfig::GetPreselectCandidate() == 2 && !_isGameMode && _pComposition &&
            Global::imeMode == IME_MODE::IME_MODE_ARRAY && CConfig::GetArrayScope() != ARRAY_SCOPE::ARRAY40_BIG5 &&
            pCompositionProcessorEngine->IsEscapeInput() && !_IsSecureMode();
        const bool preview = CConfig::GetPreselectCandidate() == 2 && !symbols;
        if (hadShortCode && preview && _pUIPresenter) _pUIPresenter->Show(FALSE);
        if (_pUIPresenter) _pUIPresenter->SetInlinePreview(preview);
        hr = _isGameMode ? _GameStartCandidateList(ec, pContext) : _CreateAndStartCandidate(pCompositionProcessorEngine, ec, pContext);
        if (hr != S_OK || !_pUIPresenter)
        {
            if (_pUIPresenter) _pUIPresenter->SetInlinePreview(false);
            return S_FALSE;
        }
        _candidateMode = CANDIDATE_MODE::CANDIDATE_ORIGINAL;
        _isCandidateWithWildcard = isWildcardSearch;
        _pUIPresenter->_ClearCandidateList();
        // 只有一個候選字時直接上字。智慧選字在使用者打開清單時才列出表情符號。
        const bool lists = nCount > 1 && !preview && !symbols && !isWildcardSearch && !isArrayPhraseEnding &&
            !pCompositionProcessorEngine->IsEscapeInput() && !pCompositionProcessorEngine->HasPhoneticPunctuation();
        _pUIPresenter->_SetCandidateText(&candidateList, pCompositionProcessorEngine->GetCandidateListIndexRange(),
            TRUE, pCompositionProcessorEngine->GetCandidateWindowWidth(), false,
            lists ? _EmojiFor(candidateList) : std::vector<std::wstring>());
        if (symbols)
        {
            _SetSmartArrayInput(candidateList, Smart::ArrayInput::Symbol);
            return S_OK;
        }
        Smart::Unit unit;
        Smart::PreviewEdit edit(_smart,preview && !_isGameMode && _pComposition);
        unit.punctuation = pCompositionProcessorEngine->HasPhoneticPunctuation();
        if (preview && !_isGameMode && _pComposition) _SmartLearningAllowed(ec,pContext);
        if (!unit.punctuation && (nCount > 1 || preview) && CConfig::GetPreselectCandidate() && !_isGameMode &&
            !isWildcardSearch && !isArrayPhraseEnding && !pCompositionProcessorEngine->IsEscapeInput())
        {
            UINT index = _Preselect(ec, pContext, candidateList, unit);
            if (index) _pUIPresenter->_SetCandidateSelection(index, FALSE, !preview);
        }
        if (!edit.current()) return S_FALSE;
        if (preview && !_isGameMode && _pComposition && !_IsSecureMode() &&
            (!_smart.empty() || (!isWildcardSearch && !isArrayPhraseEnding && !pCompositionProcessorEngine->IsEscapeInput() &&
            !(Global::imeMode == IME_MODE::IME_MODE_ARRAY && CConfig::GetArrayForceSP()) &&
            (!automatic || _KeepsAutomaticSmartUnit()))))
        {
            if (unit.punctuation && _smart.empty())
            {
                _smart.phonetic = true;
            }
            for (UINT i = 0; i < nCount; ++i)
            {
                const auto& value = candidateList.GetAt(i)->_ItemString;
                if (!value.Get() || !value.GetLength()) return _HandleCancel(ec,pContext);
                unit.words.emplace_back(value.Get(), value.GetLength());
            }
            const int selected = _pUIPresenter->_GetCandidateSelection();
            unit.initial = unit.selected = selected >= 0 && UINT(selected) < nCount ? UINT(selected) : 0;
            // 符號不記錄字碼。倉頡的字碼同時有符號和字時，仍須記錄使用者的選擇，例如 xi 的、和丶。
            const bool selectable = (Global::imeMode == IME_MODE::IME_MODE_CANGJIE ||
                (Global::imeMode == IME_MODE::IME_MODE_GENERIC && !pCompositionProcessorEngine->ChosenTableCode().empty())) &&
                std::any_of(unit.words.begin(), unit.words.end(), [](const std::wstring& word) { return Smart::tail(word,1) == word; });
            if (!_smart.phonetic && !selectable && Smart::tail(unit.value(),1) != unit.value()) unit.key.clear();
            bool insert = _smart.cursor+1 < _smart.units.size();
            const bool showSymbols = pCompositionProcessorEngine->OpensSymbolList();
            _smart.append(std::move(unit));
            if (showSymbols) return edit.finish(_RestoreSmart(ec,pContext,true));
            if (insert)
            {
                if (!_IsSecureMode()) Smart::reconsider(_smart);
                return edit.finish(_RestoreSmart(ec,pContext));
            }
            return edit.finish(_RenderSmart(ec,pContext));
        }
        if (preview && (nCount > 1 || refresh))
        {
            const WCHAR* text = nullptr;
            const auto length = _pUIPresenter->_GetSelectedCandidateString(&text);
            CStringRange selected;
            if (text && length)
            {
                selected.Set(text, length);
                if (_AddComposingAndChar(ec, pContext, &selected) == S_OK) return S_OK;
            }
            _pUIPresenter->RevealCandidates();
        }
    }
    else
    {
        if (refresh) return S_OK;
        if (automatic && _pUIPresenter)
        {
            _pUIPresenter->_ClearCandidateList();
            _pUIPresenter->Show(FALSE);
        }
		if (Global::imeMode == IME_MODE::IME_MODE_PHONETIC)
			DoBeep(BEEP_TYPE::BEEP_WARNING);
		else
		{
			_ClearFailedCode(ec, pContext);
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
    if (!_smart.empty() && _candidateMode == CANDIDATE_MODE::CANDIDATE_ORIGINAL)
    {
        Smart::PreviewEdit edit(_smart);
        _smart.erase();
        if (!_IsSecureMode()) Smart::reconsider(_smart);
        return edit.finish(_smart.empty() ? _HandleCancel(ec,pContext) : _RestoreSmart(ec,pContext));
    }
    if (!_IsComposing()) return S_FALSE;

    // 遊戲模式沒有 TSF 組字範圍。兩種模式都要依縮短後的字碼更新預覽。
    const BOOL gameMode = _isGameMode;
    if (!gameMode)
    {
        TF_SELECTION current = {};
        ULONG fetched = 0;
        if (!pContext || FAILED(pContext->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &current, &fetched)) ||
            fetched != 1 || !current.range) return S_FALSE;

        ITfRange* composition = nullptr;
        BOOL covered = TRUE;
        if (_pComposition && SUCCEEDED(_pComposition->GetRange(&composition)) && composition)
        {
            covered = _IsRangeCovered(ec, current.range, composition);
            composition->Release();
        }
        current.range->Release();
        if (!_pComposition) return S_FALSE;
        if (!covered) return S_OK;
    }

    auto* pCompositionProcessorEngine = _pCompositionProcessorEngine;
    if (!pCompositionProcessorEngine || gameMode != _isGameMode || !_IsComposing()) return S_FALSE;
    DWORD_PTR vKeyLen = pCompositionProcessorEngine->GetVirtualKeyLength();

    if (vKeyLen)
    {
		BOOL symbolMode = pCompositionProcessorEngine->IsEscapeInput();
        const bool refresh = _smart.empty() && _candidateMode == CANDIDATE_MODE::CANDIDATE_ORIGINAL &&
            _pUIPresenter && _pUIPresenter->InlinePreview() && Global::imeMode != IME_MODE::IME_MODE_PHONETIC;
        pCompositionProcessorEngine->RemoveVirtualKey(vKeyLen - 1);
        if (refresh)
        {
            // 保留縮短的字碼，先清除舊候選，再依剩下的字碼查表。
            _candidateMode = CANDIDATE_MODE::CANDIDATE_NONE;
            _isCandidateWithWildcard = FALSE;
            _pUIPresenter->_EndCandidateList();
            if (gameMode != _isGameMode || !_IsComposing() ||
                pCompositionProcessorEngine != _pCompositionProcessorEngine) return S_OK;
        }

		if ((pCompositionProcessorEngine->GetVirtualKeyLength() && !symbolMode) &&
			!(Global::imeMode == IME_MODE::IME_MODE_PHONETIC && _candidateMode != CANDIDATE_MODE::CANDIDATE_NONE))
        {
            _HandleCompositionInputWorker(pCompositionProcessorEngine, ec, pContext, false, refresh);
        }
        else
        {
            if (!_smart.empty()) _RestoreSmart(ec,pContext);
            else _HandleCancel(ec, pContext);
        }
    }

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
    if (keyFunction == KEYSTROKE_FUNCTION::FUNCTION_MOVE_DOWN && CConfig::GetPreselectCandidate() == 2)
    {
        CStringRange reading;
        BOOL wildcard = FALSE;
        _pCompositionProcessorEngine->GetReadingString(&reading, &wildcard);
        HRESULT result = _HandleCompositionConvert(ec, pContext, wildcard);
        if (_pUIPresenter && _pUIPresenter->InlinePreview()) _pUIPresenter->RevealCandidates();
        return result;
    }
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
#ifdef DIME_TWO_CODE
    // Shift 加空白由保留鍵送來，不經過一般按鍵的檢查。這個鍵不能完成字碼。
    if (_pComposition && _UsesTwoKeys())
    {
        if (!_pCompositionProcessorEngine->GetVirtualKeyLength()) return _HandleTwoKey(ec, pContext, code, wch);
        DoBeep(BEEP_TYPE::BEEP_WARNING);
        return S_OK;
    }
#endif
    HRESULT hr = S_OK;

    // 保留鍵略過一般的組字處理。捨棄未完成的字碼，將已選文字和空白一起上字。
    if (code == VK_SPACE && _candidateMode == CANDIDATE_MODE::CANDIDATE_NONE && !_smart.empty())
        return _CommitSmart(ec, pContext, _isFullShape ? Global::FullWidthCharTable[0] : L' ');

    const BOOL isCapsLockOn = (GetKeyState(VK_CAPITAL) & 1) != 0;
    // Finalize any remaining conversion candidate before inserting English text.
    if (_candidateMode != CANDIDATE_MODE::CANDIDATE_NONE)
    {
        _HandleCandidateFinalize(ec, pContext);
    }

    WCHAR outputChar = wch; // Default fallback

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

	WCHAR addressChar = pCompositionProcessorEngine->GetDayiAddressChar(wch);
	if (!_smart.empty()) return _CommitSmart(ec, pContext, addressChar);
	if (_IsComposing())  _HandleCancel(ec, pContext);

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
    debugPrint(L"CDIME::_InvokeKeyHandler() request = 0x%08X, session = 0x%08X", request, result);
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
