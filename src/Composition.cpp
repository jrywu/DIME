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
#include <wrl/client.h>
#include "Globals.h"
#include "DIME.h"
#include "CompositionProcessorEngine.h"
#include "UIPresenter.h"
#include "GetTextExtentEditSession.h"

//+---------------------------------------------------------------------------
//
// ITfCompositionSink::OnCompositionTerminated
//
// Callback for ITfCompositionSink.  The system calls this method whenever
// someone other than this service ends a composition.
//----------------------------------------------------------------------------

STDAPI CDIME::OnCompositionTerminated(TfEditCookie ecWrite, _In_ ITfComposition *pComposition)
try
{
	debugPrint(L"CDIME::OnCompositionTerminated()");
	HRESULT hr = S_OK;
    if (!pComposition || pComposition != _pComposition)
        return S_OK;
    // Release both also after an allocation error.
    Microsoft::WRL::ComPtr<ITfContext> openContext;
    Microsoft::WRL::ComPtr<ITfComposition> openComposition;
    auto* context = _pContext;
    openContext.Attach(_pContext);
    openComposition.Attach(_pComposition);
    _pContext = nullptr;
    _pComposition = nullptr;
    _FollowOpenText();
    _ResetCommitState();
    const Smart::Buffer buffer = std::move(_smart);
    const std::wstring display = std::move(_smartDisplay);
    _smart = {};
    lastReadingString.Set(nullptr,0);
    _smartDisplay.clear();
    if (_pCompositionProcessorEngine) _pCompositionProcessorEngine->PurgeVirtualKey();
    _KeepSmartText(ecWrite, context, pComposition, buffer, display);
    _ClearCompositionDisplayAttributes(ecWrite, context, pComposition);
    if (!_pComposition)
        _DeleteCandidateList(TRUE, context);
    return hr;
}
CATCH_AT_COM_BORDER


//+---------------------------------------------------------------------------
//
// _IsComposing
//
//----------------------------------------------------------------------------

BOOL CDIME::_IsComposing()
{
    // 遊戲降级模式沒有真正的 ITfComposition，改用 _isGameComposing 旗標代表「正在組字」，
    // 讓既有按鍵狀態機（依賴 _IsComposing 判斷）在降级模式下仍能正確運作。
    return _pComposition != nullptr || _isGameComposing;
}

//+---------------------------------------------------------------------------
//
// _SetComposition
//
//----------------------------------------------------------------------------

void CDIME::_SetComposition(_In_ ITfComposition *pComposition)
{
    _pComposition = pComposition;
    _FollowOpenText();
	lastReadingString.Set(nullptr, 0); //reset lastReadingString
}

//+---------------------------------------------------------------------------
//
// _ShowGameComposingString
//
// 遊戲降级模式：把字根顯示到自繪通知列（NOTIFY_COMPOSING 插槽），
// 因為空 text store 上無法用 TSF composition 顯示組字內容。
//----------------------------------------------------------------------------

void CDIME::_ShowGameComposingString(_In_ CStringRange* pstrAddString)
{
    if (_pUIPresenter == nullptr)
    {
        return;
    }

    // 字根清空 → 隱藏組字列。
    if (pstrAddString == nullptr || pstrAddString->GetLength() == 0)
    {
        _HideGameComposing();
        return;
    }

    // 沿用專案既有自繪通知列慣例（DIME.cpp 的 showChnEngNotify 也是走
    // MakeNotifyWindow／ShowNotifyText）：先建好視窗，再顯示。
    // delayShow=0、timeToHide=0 = 立即顯示、不自動隱藏（組字列要持續可見，
    // 直到下一次 ClearNotify／_HideGameComposing）。
    _pUIPresenter->MakeNotifyWindow(nullptr, pstrAddString, NOTIFY_TYPE::NOTIFY_COMPOSING);
    _pUIPresenter->ShowNotifyText(pstrAddString, 0, 0, NOTIFY_TYPE::NOTIFY_COMPOSING);

    lastReadingString = *pstrAddString;
}

//+---------------------------------------------------------------------------
//
// _HideGameComposing
//
// 遊戲降级模式：隱藏自繪組字列。
//----------------------------------------------------------------------------

void CDIME::_HideGameComposing()
{
    if (_pUIPresenter == nullptr)
    {
        return;
    }

    // 只用 ShowNotify(FALSE) 讓組字列不可見（保留視窗物件給下次重用）。
    // 刻意不用 ClearNotify()——它會釋放全部插槽（含反查根／特別碼）；
    // 而 DisposeNotifyWindow(NOTIFY_COMPOSING)（僅釋放單一分插槽）是 private，
    // 無法在此直接呼叫，故以 ShowNotify(FALSE) 作為安全的隱藏手段。
    _pUIPresenter->ShowNotify(FALSE, 0, 0, NOTIFY_TYPE::NOTIFY_COMPOSING);
}

//+---------------------------------------------------------------------------
//
// Queue characters only while the original control has foreground focus.
//----------------------------------------------------------------------------

static BOOL PostFocusedGameChar(HWND target, WCHAR ch)
{
    GUITHREADINFO info = {};
    info.cbSize = sizeof(info);
    if (!target || GetFocus() != target || !GetGUIThreadInfo(0, &info) || info.hwndFocus != target ||
        GetWindowThreadProcessId(target, nullptr) != GetCurrentThreadId())
    {
        return FALSE;
    }
    return PostMessageW(target, WM_CHAR, ch, 1);
}

HRESULT CDIME::_SendGameTextToApp(HWND target, const WCHAR* text, UINT length, PostGameChar post)
{
    if (!text || !length)
    {
        return E_INVALIDARG;
    }
    if (!target || target != _gameTarget || (_gameQueued && (length <= _gameQueued ||
        _gamePrefix.compare(0, _gameQueued, text, _gameQueued) != 0)))
    {
        return E_FAIL;
    }

    _gamePrefix.assign(text, length);
    while (_gameQueued < length)
    {
        if (!post(target, text[_gameQueued]))
        {
            return E_FAIL;
        }
        ++_gameQueued;
    }
    _gameQueued = 0;
    return S_OK;
}

//+---------------------------------------------------------------------------
//
// _AddComposingAndChar
//
//----------------------------------------------------------------------------

HRESULT CDIME::_AddComposingAndChar(TfEditCookie ec, _In_ ITfContext *pContext, _In_ CStringRange *pstrAddString)
{
	// 守衛：debugPrint 的引數會先解參考 pstrAddString（只有 DiagnosticLogging 版會編譯進去）。
	if (pstrAddString == nullptr)
	{
		return S_FALSE;
	}
	debugPrint(L"CDIME::_AddComposingAndChar() reading string length = %d", (int)pstrAddString->GetLength());
    HRESULT hr = S_OK;

    // 遊戲降级模式分支：完全不做 text store 操作（空 context 上 GetSelection 會失敗），
    // 改把字根顯示到自繪組字列。
    if (_isGameMode)
    {
        _ShowGameComposingString(pstrAddString);
        return S_OK;
    }

    ULONG fetched = 0;
    TF_SELECTION tfSelection = {};
    bool accepted = false;

    if (pContext->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &tfSelection, &fetched) != S_OK || fetched == 0 || !tfSelection.range)
        return S_FALSE;

    //
    // make range start to selection
    //
    ITfRange* pAheadSelection = nullptr;
    hr = pContext->GetStart(ec, &pAheadSelection);
    if (SUCCEEDED(hr) && pAheadSelection)
    {
		debugPrint(L"CDIME::_AddComposingAndChar() SUCCEEDED( pContext->GetStart( &pAheadSelection))");
        hr = pAheadSelection->ShiftEndToRange(ec, tfSelection.range, TF_ANCHOR_START);
        if (SUCCEEDED(hr))
        {
			debugPrint(L"CDIME::_AddComposingAndChar() SUCCEEDED( pAheadSelection->ShiftEndToRange())");
            ITfRange* pRange = nullptr;
			BOOL exist_composing = _FindComposingRange(ec, pContext, pAheadSelection, &pRange);

            hr = _SetInputString(ec, pContext, pRange, pstrAddString, exist_composing, 0, &accepted);
            if (pRange) pRange->Release();
            // 文件接受文字後，設定格式失敗也不應再寫一次。
            if (accepted) lastReadingString = *pstrAddString;
        }
    }

    tfSelection.range->Release();

    if (pAheadSelection)
    {
        pAheadSelection->Release();
    }

    return accepted ? S_OK : (FAILED(hr) ? hr : E_FAIL);
}

//+---------------------------------------------------------------------------
//
// _AddCharAndFinalize
//
//----------------------------------------------------------------------------

HRESULT CDIME::_AddCharAndFinalize(TfEditCookie ec, _In_ ITfContext *pContext, _In_ CStringRange *pstrAddString)
{
	debugPrint(L"CDIME::_AddCharAndFinalize()");
    HRESULT hr = E_FAIL;

    // 遊戲降级模式分支：把選好的字用 PostMessage(WM_CHAR) 送給遊戲，
    // 然後隱藏組字列並清掉降级組字旗標（沒有 text store 可寫）。
    if (_isGameMode)
    {
        if (pstrAddString == nullptr)
        {
            return E_FAIL;
        }
        hr = _SendGameTextToApp(GetFocus(), pstrAddString->Get(),
            static_cast<UINT>(pstrAddString->GetLength()), PostFocusedGameChar);
        if (FAILED(hr))
        {
            return hr;
        }
        _HideGameComposing();
        _isGameComposing = FALSE;
        return S_OK;
    }

    ULONG fetched = 0;
    TF_SELECTION tfSelection;

	if ((hr = pContext->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &tfSelection, &fetched)) != S_OK || fetched != 1 || tfSelection.range==nullptr || pstrAddString ==nullptr)
        return hr;

    // we use SetText here instead of InsertTextAtSelection because we've already started a composition
    // we don't want the app to adjust the insertion point inside our composition
    hr = tfSelection.range->SetText(ec, 0, pstrAddString->Get(), (LONG)pstrAddString->GetLength());
    if (hr == S_OK)
    {
        // update the selection, we'll make it an insertion point just past
        // the inserted text.
        tfSelection.range->Collapse(ec, TF_ANCHOR_END);
		if(pContext)
			pContext->SetSelection(ec, 1, &tfSelection);
    }

    tfSelection.range->Release();

    return hr;
}

//+---------------------------------------------------------------------------
//
// _FindComposingRange
//
//----------------------------------------------------------------------------

BOOL CDIME::_FindComposingRange(TfEditCookie ec, _In_ ITfContext *pContext, _In_ ITfRange *pSelection, _Outptr_result_maybenull_ ITfRange **ppRange)
{
	debugPrint(L"CDIME::_FindComposingRange()");

    if (pContext == nullptr || ppRange == nullptr)
    {
		debugPrint(L"CDIME::_FindComposingRange() failed with null pContext or pRange");
        return FALSE;
    }

    *ppRange = nullptr;

    // find GUID_PROP_COMPOSING
    ITfProperty* pPropComp = nullptr;
    IEnumTfRanges* enumComp = nullptr;

    HRESULT hr = pContext->GetProperty(GUID_PROP_COMPOSING, &pPropComp);
    if (FAILED(hr) || pPropComp == nullptr)
    {
		if (FAILED(hr))
			debugPrint(L"CDIME::_FindComposingRange()  pContext->GetProperty() failed");
		else
			debugPrint(L"CDIME::_FindComposingRange() failed with null pPropComp");
        return FALSE;
    }

    hr = pPropComp->EnumRanges(ec, &enumComp, pSelection);
    if (FAILED(hr) || enumComp == nullptr)
    {
		if (FAILED(hr))
			debugPrint(L"CDIME::_FindComposingRange()  pPropComp->EnumRanges failed");
		else
			debugPrint(L"CDIME::_FindComposingRange() failed with null enumComp");
        pPropComp->Release();
        return FALSE;
    }

    BOOL isCompExist = FALSE;
    VARIANT var;
    ULONG  fetched = 0;

    while (enumComp->Next(1, ppRange, &fetched) == S_OK && fetched == 1)
    {
		debugPrint(L"CDIME::_FindComposingRange() enumComp->Next() ");
        hr = pPropComp->GetValue(ec, *ppRange, &var);
        if (hr == S_OK)
        {
            if (var.vt == VT_I4 && var.lVal != 0)
            {
				WCHAR rangeText[4096];
				rangeText[0] = NULL;
				fetched = 0;
				hr = (*ppRange)->GetText(ec, 0, rangeText, 4096, &fetched);
				if (SUCCEEDED(hr))
				{
					if (lastReadingString.GetLength() > 0) // The last reading string is null when composing is just started and the range should be empty.
					{
						debugPrint(L"CDIME::_FindComposingRange() text in range with %d characters, last reading string with %d characters",
							fetched, (int)lastReadingString.GetLength());
						UINT cmpCount = (int)lastReadingString.GetLength();
						BOOL rangeMatchReadingString = FALSE;
						if (fetched > 0 && fetched > cmpCount)
						{
							LONG shifted = 0;
							// range contains other characters than last reading string, and these characters should be skipped with shifting the start anchor
							(*ppRange)->ShiftStart(ec, fetched - cmpCount, &shifted, NULL);
							debugPrint(L"CDIME::_FindComposingRange() shift start anchor with %d characters", shifted);
							rangeText[0] = NULL;
							hr = (*ppRange)->GetText(ec, 0, rangeText, 4096, &fetched);
							if (SUCCEEDED(hr))
								debugPrint(L"CDIME::_FindComposingRange() text in range with shifted anchor has %d characters", fetched);
						}
						// The range we are composing should always matched with the last reading string.
						rangeMatchReadingString = CompareString(GetLocale(), 0, rangeText, cmpCount, lastReadingString.Get(), cmpCount) == CSTR_EQUAL;
				
						if (rangeMatchReadingString)
						{
							isCompExist = TRUE;
							debugPrint(L"CDIME::_FindComposingRange() text in this range mathced with last reading string. isCompExist = TRUE");
							break;
						}
					}
					
				}
				else
				{
					debugPrint(L"CDIME::_FindComposingRange() cannot getText from range isCompExist = TRUE");
				}
            }
        }
		debugPrint(L"CDIME::_FindComposingRange() release *ppRange");
        if(*ppRange)
			(*ppRange)->Release();
        *ppRange = nullptr;
    }

    pPropComp->Release();
    enumComp->Release();

    return isCompExist;
}

//+---------------------------------------------------------------------------
//
// _SetInputString
//
//----------------------------------------------------------------------------

// stored 是文件中的文字，sent 是送出的文字。回傳 sent 在 stored 中的長度。內容不同時回傳 0。
// 應用程式可能改用另一種換行字元，因此 \r\n、\r 和 \n 視為相同。
static LONG StoredLength(const std::wstring& stored, const CStringRange& sent)
{
    const auto step = [](const WCHAR* value, size_t length, size_t& place) {
        const WCHAR unit = value[place++];
        if (unit != L'\n' && unit != L'\r') return unit;
        if (unit == L'\r' && place < length && value[place] == L'\n') ++place;
        return L'\n';
    };
    size_t i = 0, j = 0;
    while (j < sent.GetLength())
        if (i == stored.size() || step(stored.data(), stored.size(), i) != step(sent.Get(), sent.GetLength(), j)) return 0;
    return LONG(i);
}

// 記事本把 \r\n 存成一個字元。文字範圍的結尾仍可能依照送出的長度計算，因此超過文字的結尾，記事本就不移動游標。
// 從範圍的開頭讀回文字，再把結尾移到這段文字的實際結尾。
static void EndAtStoredText(TfEditCookie ec, ITfRange* range, const CStringRange& sent)
{
    const LONG length = LONG(sent.GetLength());
    if (!sent.Get() || !wmemchr(sent.Get(), L'\r', length)) return;
    Microsoft::WRL::ComPtr<ITfRange> stored;
    LONG moved = 0;
    ULONG read = 0;
    std::wstring text(length, L'\0');
    if (range->Clone(&stored) != S_OK || !stored || FAILED(stored->Collapse(ec, TF_ANCHOR_START)) ||
        FAILED(stored->ShiftEnd(ec, length, &moved, nullptr)) || FAILED(stored->GetText(ec, 0, &text[0], ULONG(length), &read))) return;
    text.resize(min(size_t(read), text.size()));
    const LONG end = StoredLength(text, sent);
    if (end && SUCCEEDED(stored->Collapse(ec, TF_ANCHOR_START)) && SUCCEEDED(stored->ShiftEnd(ec, end, &moved, nullptr)) && moved == end)
        range->ShiftEndToRange(ec, stored.Get(), TF_ANCHOR_END);
}

HRESULT CDIME::_PlaceCompositionCaret(TfEditCookie ec, ITfContext* context, ITfRange* range, LONG trailing, const CStringRange* sent)
{
    Microsoft::WRL::ComPtr<ITfRange> caret;
    if (range->Clone(&caret) != S_OK || !caret) return S_OK;
    if (sent) EndAtStoredText(ec, caret.Get(), *sent);
    if (trailing > 0)
    {
        LONG moved = 0;
        if (FAILED(caret->ShiftEnd(ec, -trailing, &moved, nullptr)) || moved != -trailing)
            caret->ShiftEndToRange(ec, range, TF_ANCHOR_END);
    }
    HRESULT hr = caret->Collapse(ec, TF_ANCHOR_END);
    if (SUCCEEDED(hr))
    {
        TF_SELECTION selection = { caret.Get(), { TF_AE_NONE, FALSE } };
        context->SetSelection(ec, 1, &selection);
    }
    return hr;
}

HRESULT CDIME::_SetInputString(TfEditCookie ec, _In_ ITfContext *pContext, _Out_opt_ ITfRange *pRange, _In_ CStringRange *pstrAddString, BOOL exist_composing, LONG trailing, bool* accepted)
{
    if (accepted) *accepted = false;
#ifdef DIME_RUST_SESSION
    const auto pending = _smart.pending;
#endif
	debugPrint(L"CDIME::_SetInputString() exist_composing = %x", exist_composing);
    ITfRange* pRangeInsert = nullptr;
    bool written = false;
	HRESULT hr = S_OK;
    if (!exist_composing)
    {
        hr = _InsertAtSelection(ec, pContext, pstrAddString, &pRangeInsert);
        if (FAILED(hr) || !pRangeInsert) return FAILED(hr) ? hr : E_FAIL;
        pRange = pRangeInsert;
    }
    if (pRange != nullptr)
    {
        hr = pRange->SetText(ec, 0, pstrAddString->Get(), (LONG)pstrAddString->GetLength());
		if (FAILED(hr))
		{
			debugPrint(L"CDIME::_SetInputString() pRange->SetText() failed with hr = %x", hr);			
			goto exit;
		}
        written = true;
        if (accepted) *accepted = true;
#ifdef DIME_RUST_SESSION
        // The document has the new text. A later formatting error must not restore the old buffer.
        if (_smart.pending == pending) _smart.pending = 0;
#endif

    }
	
	if (!_SetCompositionLanguage(ec, pContext))
	{
		debugPrint(L"CDIME::_SetInputString() _SetCompositionLanguage failed");
		hr = E_FAIL;
		goto exit;
	}

	if (!_SetCompositionDisplayAttributes(ec, pContext, _gaDisplayAttributeInput))
	{
		debugPrint(L"CDIME::_SetInputString() _SetCompositionDisplayAttributes() failed");
		hr = E_FAIL;
		goto exit;
	}

exit:
    // 文件已經有新的文字。設定語言或格式失敗時，游標也要移到文字後面。
    if (pRange && written)
    {
        const HRESULT placed = _PlaceCompositionCaret(ec, pContext, pRange, trailing, pstrAddString);
        if (SUCCEEDED(hr)) hr = placed;
    }
    if (pRangeInsert)
        pRangeInsert->Release();

    return hr;
}

//+---------------------------------------------------------------------------
//
// _InsertAtSelection
//
//----------------------------------------------------------------------------

HRESULT CDIME::_InsertAtSelection(TfEditCookie ec, _In_ ITfContext *pContext, _In_ CStringRange *pstrAddString, _Outptr_ ITfRange **ppCompRange)
{
	debugPrint(L"CDIME::_InsertAtSelection()");
    ITfRange* rangeInsert = nullptr;
    ITfInsertAtSelection* pias = nullptr;
    HRESULT hr = S_OK;

    if (ppCompRange == nullptr || pContext == nullptr || pstrAddString == nullptr)
    {
		debugPrint(L"CDIME::_InsertAtSelection() failed with null ppCompRange or pContext or pstrAddstring");
        hr = E_INVALIDARG;
        goto Exit;
    }

    *ppCompRange = nullptr;

    hr = pContext->QueryInterface(IID_ITfInsertAtSelection, (void **)&pias);
    if (FAILED(hr) || pias == nullptr)
    {
		debugPrint(L"CDIME::_InsertAtSelection() failed with null pias or QueryInterface failed");
        goto Exit;
    }

    hr = pias->InsertTextAtSelection(ec, TF_IAS_QUERYONLY, pstrAddString->Get(), (LONG)pstrAddString->GetLength(), &rangeInsert);

    if ( FAILED(hr) || rangeInsert == nullptr)
    {
		debugPrint(L"CDIME::_InsertAtSelection() InsertTextAtSelection failed");
        rangeInsert = nullptr;
        pias->Release();
        goto Exit;
    }
	WCHAR rangeText[256];
	rangeText[0] = NULL;
	ULONG fetched = 0;
	hr = rangeInsert->GetText(ec, 0, rangeText, 256, &fetched);
	if (SUCCEEDED(hr) && rangeText)
		debugPrint(L"CDIME::_InsertAtSelection() text in range has %d characters", fetched);
    *ppCompRange = rangeInsert;
    pias->Release();
    hr = S_OK;

Exit:
    return hr;
}

//+---------------------------------------------------------------------------
//
// _RemoveDummyCompositionForComposing
//
//----------------------------------------------------------------------------

HRESULT CDIME::_RemoveDummyCompositionForComposing
	(TfEditCookie ec, _In_ ITfComposition *pComposition)
{
	debugPrint(L"CDIME::_RemoveDummyCompositionForComposing()\n");
    HRESULT hr = S_OK;

    ITfRange* pRange = nullptr;
    
    if (pComposition)
    {
        hr = pComposition->GetRange(&pRange);
        if (SUCCEEDED(hr) && pRange)
        {
            pRange->SetText(ec, 0, nullptr, 0);
            pRange->Release();
        }
    }

    return hr;
}

//+---------------------------------------------------------------------------
//
// _SetCompositionLanguage
//
//----------------------------------------------------------------------------

BOOL CDIME::_SetCompositionLanguage(TfEditCookie ec, _In_ ITfContext *pContext)
{
	debugPrint(L"CDIME::_SetCompositionLanguage()");
    HRESULT hr = S_OK;
    BOOL ret = TRUE;
    ITfRange* pRangeComposition = nullptr;
    ITfProperty* pLanguageProperty = nullptr;

	if (pContext == nullptr || _pComposition == nullptr)
    {
		debugPrint(L"CDIME::_SetCompositionLanguage() failed with null pContext or _pComposition");
		ret = FALSE;
        goto Exit;
    }

    hr = _pComposition->GetRange(&pRangeComposition);
    if (FAILED(hr) || pRangeComposition == nullptr)
    {
		if (FAILED(hr))
			debugPrint(L"CDIME::_SetCompositionLanguage() _pComposition->GetRange() failed");
		else
			debugPrint(L"CDIME::_SetCompositionLanguage() failed with null pRangeComposition");

        ret = FALSE;
        goto Exit;
    }

    // get our the language property
    hr = pContext->GetProperty(GUID_PROP_LANGID, &pLanguageProperty);
    if (FAILED(hr) || pLanguageProperty == nullptr)
    {
		if (FAILED(hr))
			debugPrint(L"CDIME::_SetCompositionLanguage() pContext->GetProperty() failed hr = %x", hr);
		else
			debugPrint(L"CDIME::_SetCompositionLanguage() failed with null pLanguageProperty");

        ret = FALSE;
        goto Exit;
    }

    VARIANT var;
    var.vt = VT_I4;   // we're going to set DWORD
    var.lVal = _langid; 

    hr = pLanguageProperty->SetValue(ec, pRangeComposition, &var);
    if (FAILED(hr) || pRangeComposition == nullptr)
    {
		if (FAILED(hr))
			debugPrint(L"CDIME::_SetCompositionLanguage() pLanguageProperty->SetValue() failed hr = %x", hr);
		else
			debugPrint(L"CDIME::_SetCompositionLanguage() failed with null pRangeComposition ");

        ret = FALSE;
        goto Exit;
    }

Exit:
    if (pLanguageProperty)
        pLanguageProperty->Release();
    if (pRangeComposition)
        pRangeComposition->Release();
    return ret;
}


//+---------------------------------------------------------------------------
//
// CProbeComposistionEditSession
//
//----------------------------------------------------------------------------

class CProbeComposistionEditSession : public CEditSessionBase
{
public:
    CProbeComposistionEditSession(_In_ CDIME *pTextService, _In_ ITfContext *pContext) : CEditSessionBase(pTextService, pContext)
    {
    }

    // ITfEditSession
    STDMETHODIMP DoEditSession(TfEditCookie ec);
};

//+---------------------------------------------------------------------------
//
// ITfEditSession::DoEditSession
//
//----------------------------------------------------------------------------

STDAPI CProbeComposistionEditSession::DoEditSession(TfEditCookie ec)
try
{
	debugPrint(L"CProbeComposistionEditSession::DoEditSession()\n");
	if(_pTextService) 
		_pTextService->_ProbeCompositionRangeNotification(ec, _pContext);
	
    return S_OK;
}
CATCH_AT_COM_BORDER

//////////////////////////////////////////////////////////////////////
//
// CDIME class
//
//////////////////////////////////////////////////////////////////////+---------------------------------------------------------------------------
//
// _ProbeComposition
//
// starts a new (std::nothrow) pProbeComposistionEditSession at the selection of the current 
// focus context to get correct caret position.
//----------------------------------------------------------------------------

void CDIME::_ProbeComposition(_In_ ITfContext *pContext)
{
	debugPrint(L"CDIME::_ProbeComposition() pContext = %x\n", pContext);

	CProbeComposistionEditSession* pProbeComposistionEditSession = new (std::nothrow) CProbeComposistionEditSession(this, pContext);

	if (pProbeComposistionEditSession && pContext)
	{

		HRESULT hrES = S_OK, hr = S_OK;
		hr = pContext->RequestEditSession(_tfClientId, pProbeComposistionEditSession, TF_ES_ASYNCDONTCARE | TF_ES_READWRITE, &hrES);

		debugPrint(L"CDIME::_ProbeComposition() RequestEdisession HRESULT = %x, return HRESULT  = %x\n", hrES, hr );

		pProbeComposistionEditSession->Release();
	}
	
   
}

HRESULT CDIME::_ProbeCompositionRangeNotification(_In_ TfEditCookie ec, _In_ ITfContext *pContext)
{
	debugPrint(L"CDIME::_ProbeCompositionRangeNotification()\n");

	if (pContext == nullptr)
		return E_INVALIDARG;

	HRESULT hr = E_FAIL;
	ULONG fetched = 0;
	TF_SELECTION tfSelection;

	// Get selection range (collapsed = caret position) — no composition needed
	hr = pContext->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &tfSelection, &fetched);
	if (FAILED(hr) || fetched != 1 || tfSelection.range == nullptr)
		return hr;

	// Get text extent of selection range directly
	ITfContextView* pContextView = nullptr;
	hr = pContext->GetActiveView(&pContextView);
	if (SUCCEEDED(hr) && pContextView)
	{
		RECT rcExt = {0, 0, 0, 0};
		BOOL isClipped = TRUE;
		hr = pContextView->GetTextExt(ec, tfSelection.range, &rcExt, &isClipped);
		debugPrint(L"CDIME::_ProbeCompositionRangeNotification() GetTextExt hr=0x%08X top=%d bottom=%d left=%d right=%d",
			hr, rcExt.top, rcExt.bottom, rcExt.left, rcExt.right);
		if (SUCCEEDED(hr) && _pUIPresenter && (rcExt.bottom - rcExt.top > 0))  // require non-zero height; LINE returns zero-height junk rects on initial focus
		{
			// Pad rect height — Chromium selection ranges return ~2px height instead of full text line.
			// Use last known composition height if available, otherwise use a DPI-scaled default minimum.
			LONG rectHeight = rcExt.bottom - rcExt.top;
			LONG compHeight = _pUIPresenter->GetCompRangeHeight();
			if (compHeight > 0 && rectHeight < compHeight)
				rcExt.bottom = rcExt.top + compHeight;
			else if (rectHeight < (LONG)MulDiv(16, CConfig::GetDpiForHwnd(NULL), 96))
				rcExt.bottom = rcExt.top + MulDiv(16, CConfig::GetDpiForHwnd(NULL), 96);
			debugPrint(L"CDIME::_ProbeCompositionRangeNotification() padded bottom=%d", rcExt.bottom);

			// Sanity check: if the system caret is in a different window from the
			// TSF context, GetTextExt likely returns the wrong UI element's rect
			// (e.g. Excel formula bar instead of cell, CMD console host).
			// Skip the probe so the notify keeps its position from GetGUIThreadInfo.
			BOOL rectIsReliable = TRUE;
			HWND hwndParent = nullptr;
			pContextView->GetWnd(&hwndParent);
			if (!hwndParent) hwndParent = GetForegroundWindow();
			{
				GUITHREADINFO gti = { sizeof(GUITHREADINFO) };
				if (GetGUIThreadInfo(0, &gti))
				{
					debugPrint(L"CDIME::_ProbeCompositionRangeNotification() sanity check: hwndParent=0x%X hwndCaret=0x%X",
						hwndParent, gti.hwndCaret);
					if (gti.hwndCaret != 0 && gti.hwndCaret != hwndParent)
					{
						debugPrint(L"CDIME::_ProbeCompositionRangeNotification() caret in different window, skipping layout update");
						rectIsReliable = FALSE;
					}
				}
			}

			if (rectIsReliable)
			{
				ITfDocumentMgr* pDocumgr = nullptr;
				if (_pThreadMgr && SUCCEEDED(pContext->GetDocumentMgr(&pDocumgr)) && pDocumgr)
				{
					ITfDocumentMgr* pFocusDocuMgr = nullptr;
					_pThreadMgr->GetFocus(&pFocusDocuMgr);
					if (pFocusDocuMgr == pDocumgr)
						_pUIPresenter->_LayoutChangeNotification(&rcExt);
					else
						_pUIPresenter->ClearNotify();
                    if (pFocusDocuMgr)
                        pFocusDocuMgr->Release();
					pDocumgr->Release();
				}
			}
		}
		pContextView->Release();
	}

	tfSelection.range->Release();
	return hr;
}
