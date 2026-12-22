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
#include "CompositionProcessorEngine.h"
#include "SmartSelection.h"
#include <wrl/client.h>

//////////////////////////////////////////////////////////////////////
//
//    ITfEditSession
//        CEditSessionBase
// CEndCompositionEditSession class
//
//////////////////////////////////////////////////////////////////////+---------------------------------------------------------------------------
//
// CEndCompositionEditSession
//
//----------------------------------------------------------------------------

class CEndCompositionEditSession : public CEditSessionBase
{
public:
    CEndCompositionEditSession(CDIME* service, ITfContext* context, ITfComposition* composition, bool commitSmart)
        : CEditSessionBase(service, context), _expected(composition), _commitSmart(commitSmart)
    {
    }

    // ITfEditSession
    STDMETHODIMP DoEditSession(TfEditCookie ec)
    {
        // 非同步要求可能在下一次組字開始後才執行。
        if (!_pTextService || _pTextService->_pComposition != _expected.Get()) return S_OK;
        if (_commitSmart && !_pTextService->_smart.empty())
            return _pTextService->_CommitSmart(ec, _pContext);
        _pTextService->_KeepSmartText(ec, _pContext, _expected.Get(), _pTextService->_smart, _pTextService->_smartDisplay);
        _pTextService->_TerminateComposition(ec, _pContext, FALSE, _expected.Get());
        if (!_pTextService->_pComposition) _pTextService->_DeleteCandidateList(TRUE, _pContext);
        return S_OK;
    }

private:
    Microsoft::WRL::ComPtr<ITfComposition> _expected;
    const bool _commitSmart;
};

// The user clicked outside the visible list. A click in the text moves the insertion point. Another click ends the text.
class CClickEditSession : public CEditSessionBase
{
public:
    CClickEditSession(CDIME* service, ITfContext* context, ITfComposition* composition, POINT point)
        : CEditSessionBase(service, context), _expected(composition), _point(point)
    {
    }

    STDMETHODIMP DoEditSession(TfEditCookie ec)
    {
        // The application can end the text while it handles the click.
        if (!_pTextService || _pTextService->_pComposition != _expected.Get()) return S_OK;
        if (_pTextService->_smart.empty()) return _pTextService->_HandleCancel(ec, _pContext);
        if (InText(ec)) return _pTextService->_smart.twoKey ? S_OK : _pTextService->_CancelSmartKey(ec, _pContext);
        _pTextService->_EndComposition(_pContext);
        return S_OK;
    }

private:
    bool InText(TfEditCookie ec)
    {
        using Microsoft::WRL::ComPtr;
        ComPtr<ITfContextView> view;
        ComPtr<ITfRange> range;
        RECT place = {};
        BOOL clipped = FALSE;
        return SUCCEEDED(_pContext->GetActiveView(&view)) && view && SUCCEEDED(_expected->GetRange(&range)) && range &&
            view->GetTextExt(ec, range.Get(), &place, &clipped) == S_OK && PtInRect(&place, _point);
    }

    Microsoft::WRL::ComPtr<ITfComposition> _expected;
    const POINT _point;
};

//////////////////////////////////////////////////////////////////////
//
// CDIME class
//
//////////////////////////////////////////////////////////////////////+---------------------------------------------------------------------------
//
// _TerminateComposition
//
//----------------------------------------------------------------------------

bool CDIME::_TerminateComposition(TfEditCookie ec, _In_ ITfContext *pContext, BOOL isCalledFromDeactivate, ITfComposition* expected)
{
	debugPrint(L"CDIME::_TerminateComposition()\n");


    auto* composition = _pComposition;
    if (!composition || (expected && composition != expected))
        return false;
    _compositionPrefix = {};
    auto* context = _pContext;
    _pComposition = nullptr;
    _smart = {};
    lastReadingString.Set(nullptr,0);
    _smartDisplay.clear();
    if (_pCompositionProcessorEngine) _pCompositionProcessorEngine->PurgeVirtualKey();
    _pContext = nullptr;

    if (isCalledFromDeactivate)
        _RemoveDummyCompositionForComposing(ec, composition);
    else
        _ClearCompositionDisplayAttributes(ec, pContext, composition);

    const HRESULT ended = composition->EndComposition(ec);
    if (FAILED(ended) && !_pComposition)
        _DeleteCandidateList(TRUE, pContext);
    composition->Release();
    if (context)
        context->Release();
    return ended == S_OK && !_pComposition;
}

//+---------------------------------------------------------------------------
//
// _KeepSmartText
//
// 組字不是由使用者送出時，保留已轉換的文字，並移除還沒完成的字碼。只修改組字範圍，不移動使用者的游標。
// display 是 DIME 最後顯示的文字。應用程式已經修改或移除這段文字時，不寫入任何內容。
// 沒有已轉換的文字時，組字範圍只有字碼，因此全部移除。
//----------------------------------------------------------------------------

void CDIME::_KeepSmartText(TfEditCookie ec, ITfContext* context, ITfComposition* composition,
    const Smart::Buffer& buffer, const std::wstring& display)
{
    using Microsoft::WRL::ComPtr;
    // 寫入文字時，應用程式可能結束組字並清除原本的內容，因此先複製。
    const std::wstring shown = display, text = buffer.text();
    const size_t caret = buffer.empty() ? 0 : buffer.caretOffset();
    CStringRange original, converted;
    original.Set(text.c_str(), text.size());
    converted = original;
    if (CConfig::GetDoHanConvert() && _pCompositionProcessorEngine)
        _pCompositionProcessorEngine->GetSCFromTC(&original, &converted);
    if (!converted.Get()) return;
    const std::wstring result(converted.Get(), converted.GetLength());
    TF_STATUS status = {};
    ComPtr<ITfRange> range;
    if ((result == shown && !buffer.empty()) || !context || !composition || FAILED(context->GetStatus(&status)) ||
        (status.dwDynamicFlags & TF_SD_READONLY) || FAILED(composition->GetRange(&range)) || !range) return;

    std::wstring current(shown.size() + 1, L'\0');
    ULONG read = 0;
    if (!buffer.empty() && (FAILED(range->GetText(ec, 0, &current[0], ULONG(current.size()), &read)) || read != shown.size() ||
        current.compare(0, read, shown))) return;

    TF_SELECTION selection = {};
    ULONG count = 0;
    if (context->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &selection, &count) != S_OK || count != 1) selection.range = nullptr;
    ComPtr<ITfRange> place;
    place.Attach(selection.range);
    const bool inside = place && _IsRangeCovered(ec, place.Get(), range.Get());

    if (buffer.empty())
    {
        if (FAILED(range->SetText(ec, 0, nullptr, 0))) return;
    }
    else if (result == text && shown.size() > text.size())
    {
        // 只刪除字碼。
        LONG moved = 0;
        const LONG left = LONG(caret), right = LONG(caret) - LONG(text.size());
        ComPtr<ITfRange> code;
        if (shown.compare(0, caret, text, 0, caret) || shown.compare(shown.size() + right, std::wstring::npos, text, caret, std::wstring::npos) ||
            FAILED(range->Clone(&code)) || FAILED(code->ShiftStart(ec, left, &moved, nullptr)) || moved != left ||
            FAILED(code->ShiftEnd(ec, right, &moved, nullptr)) || moved != right ||
            FAILED(code->SetText(ec, 0, nullptr, 0))) return;
    }
    else
    {
        if (FAILED(range->SetText(ec, 0, result.c_str(), LONG(result.size())))) return;
        if (inside)
        {
            _PlaceCompositionCaret(ec, context, range.Get(), 0);
            return;
        }
    }
    // 有些應用程式在修改文字後移動游標。
    if (place) context->SetSelection(ec, 1, &selection);
}

// The result is false when there is no composition.
bool CDIME::_EndTextAfterClick(POINT point)
{
    if (!_pComposition || !_pContext) return false;
    Microsoft::WRL::ComPtr<ITfContext> context = _pContext;
    Microsoft::WRL::ComPtr<ITfEditSession> session;
    session.Attach(new (std::nothrow) CClickEditSession(this, context.Get(), _pComposition, point));
    HRESULT result = S_OK;
    if (session) context->RequestEditSession(_tfClientId, session.Get(), TF_ES_ASYNCDONTCARE | TF_ES_READWRITE, &result);
    return true;
}

//+---------------------------------------------------------------------------
//
// _EndComposition
//
//----------------------------------------------------------------------------

void CDIME::_EndComposition(_In_opt_ ITfContext *pContext, bool commitSmart)
{
	debugPrint(L"CDIME::_EndComposition()\n");

	if (!pContext || !_pComposition) return;

	CEndCompositionEditSession *pEditSession = new (std::nothrow) CEndCompositionEditSession(this, pContext, _pComposition, commitSmart);
	HRESULT hr = S_OK;
	if (pEditSession)
	{
		pContext->RequestEditSession(_tfClientId, pEditSession, TF_ES_ASYNCDONTCARE | TF_ES_READWRITE, &hr);
		pEditSession->Release();
	}

}

