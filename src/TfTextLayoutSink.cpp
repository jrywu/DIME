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
#include "TfTextLayoutSink.h"
#include "DIME.h"
#include "GetTextExtentEditSession.h"

CTfTextLayoutSink::CTfTextLayoutSink(_In_ CDIME *pTextService)
{
	debugPrint(L"CTfTextLayoutSink::CTfTextLayoutSink() constructor");
    _pTextService = pTextService;
	if(_pTextService)
		_pTextService->AddRef();

    _pRangeComposition = nullptr;
    _pContextDocument = nullptr;

    _dwCookieTextLayoutSink = TF_INVALID_COOKIE;

    _refCount = 1;

    DllAddRef();
}

CTfTextLayoutSink::~CTfTextLayoutSink()
{
    _CancelLayoutRead();
	debugPrint(L"CTfTextLayoutSink::~CTfTextLayoutSink() destructor");
    if (_pTextService)
    {
        _pTextService->Release();
    }

    DllRelease();
}

STDAPI CTfTextLayoutSink::QueryInterface(REFIID riid, _Outptr_ void **ppvObj)
{
    if (ppvObj == nullptr)
    {
        return E_INVALIDARG;
    }

    *ppvObj = nullptr;

    if (IsEqualIID(riid, IID_IUnknown) ||
        IsEqualIID(riid, IID_ITfTextLayoutSink))
    {
        *ppvObj = (ITfTextLayoutSink *)this;
    }

    if (*ppvObj)
    {
        AddRef();
        return S_OK;
    }

    return E_NOINTERFACE;
}

STDAPI_(ULONG) CTfTextLayoutSink::AddRef()
{
    return ++_refCount;
}

STDAPI_(ULONG) CTfTextLayoutSink::Release()
{
    LONG cr = --_refCount;

    assert(_refCount >= 0);

    if (_refCount == 0)
    {
        delete this;
    }

    return cr;
}

//+---------------------------------------------------------------------------
//
// ITfTextLayoutSink::OnLayoutChange
//
//----------------------------------------------------------------------------

STDAPI CTfTextLayoutSink::OnLayoutChange(_In_ ITfContext *pContext, TfLayoutCode lcode, _In_ ITfContextView *)
try
{
    // we're interested in only document context.
    if (pContext != _pContextDocument)
    {
        return S_OK;
    }

    switch (lcode)
    {
    case TF_LC_CHANGE:
        _RequestLayout();
        break;

    case TF_LC_DESTROY:
		debugPrint(L"CTfTextLayoutSink::OnLayoutChange() TF_LC_DESTROY");
        _LayoutDestroyNotification();
        break;

    }
    return S_OK;
}
CATCH_AT_COM_BORDER

HRESULT CTfTextLayoutSink::_RequestLayout(DWORD timing)
{
    if (!_pContextDocument || !_pTextService || !_pRangeComposition)
        return S_FALSE;
    if (_pendingRead)
        return TF_S_ASYNC;

    auto* read = new (std::nothrow) CGetTextExtentEditSession(_pTextService, _pContextDocument, this);
    if (!read)
        return E_OUTOFMEMORY;

    _pendingRead = read;
    HRESULT session = E_FAIL;
    HRESULT hr = _pContextDocument->RequestEditSession(_pTextService->_GetClientId(), read,
        timing | TF_ES_READ, &session);
    read->Release();
    return FAILED(hr) ? hr : session;
}

void CTfTextLayoutSink::_CancelLayoutRead()
{
    if (_pendingRead)
    {
        _pendingRead->Cancel();
        _pendingRead = nullptr;
    }
}

HRESULT CTfTextLayoutSink::_StartLayout(_In_ ITfContext *pContextDocument, _In_opt_ ITfRange *pRangeComposition)
{
    _CancelLayoutRead();
    const bool changed = _pContextDocument != pContextDocument;
    if (changed)
    {
        _EndLayout();
        _pContextDocument = pContextDocument;
        if (_pContextDocument)
            _pContextDocument->AddRef();
    }

    if (pRangeComposition)
        pRangeComposition->AddRef();
    auto* previous = _pRangeComposition;
    _pRangeComposition = pRangeComposition;
    if (previous)
        previous->Release();
    return changed ? _AdviseTextLayoutSink() : S_OK;
}

VOID CTfTextLayoutSink::_EndLayout()
{
    _CancelLayoutRead();
	debugPrint(L"CTfTextLayoutSink::_EndLayout()\n");
    auto* range = _pRangeComposition;
    auto* context = _pContextDocument;
    const DWORD cookie = _dwCookieTextLayoutSink;
    _pRangeComposition = nullptr;
    _pContextDocument = nullptr;
    _dwCookieTextLayoutSink = TF_INVALID_COOKIE;

    if (range)
        range->Release();
    if (context)
    {
        if (cookie != TF_INVALID_COOKIE)
            _UnadviseTextLayoutSink(context, cookie);
        context->Release();
    }
}

HRESULT CTfTextLayoutSink::_AdviseTextLayoutSink()
{
    HRESULT hr = S_OK;
    ITfSource* pSource = nullptr;
    auto* context = _pContextDocument;
    if (!context) return S_OK;
    hr = context->QueryInterface(IID_ITfSource, (void **)&pSource);
    if (FAILED(hr) || !pSource)
        return FAILED(hr) ? hr : E_NOINTERFACE;
    if (_pContextDocument != context)
    {
        pSource->Release();
        return E_ABORT;
    }

    DWORD cookie = TF_INVALID_COOKIE;
#ifdef DIME_UNIT_TESTING
    if (failNextLayoutRegistration)
    {
        failNextLayoutRegistration = false;
        hr = E_FAIL;
    }
    else
#endif
        hr = pSource->AdviseSink(IID_ITfTextLayoutSink, (ITfTextLayoutSink*)this, &cookie);
    if (SUCCEEDED(hr))
    {
        if (_pContextDocument == context && _dwCookieTextLayoutSink == TF_INVALID_COOKIE)
            _dwCookieTextLayoutSink = cookie;
        else
        {
            pSource->UnadviseSink(cookie);
            hr = E_ABORT;
        }
    }
    pSource->Release();

    return hr;
}

HRESULT CTfTextLayoutSink::_UnadviseTextLayoutSink(ITfContext* context, DWORD cookie)
{
    ITfSource* pSource = nullptr;
    HRESULT hr = context->QueryInterface(IID_ITfSource, (void **)&pSource);
    if (FAILED(hr) || !pSource)
        return FAILED(hr) ? hr : E_NOINTERFACE;

    hr = pSource->UnadviseSink(cookie);
    pSource->Release();

    return hr;
}

HRESULT CTfTextLayoutSink::_GetTextExt(TfEditCookie ec, _Out_ RECT *lpRect)
{
    if (!lpRect || !_pContextDocument || !_pRangeComposition)
        return E_ABORT;

    // The host can change focus while TSF calls into the text store.
    ITfRange* range = _pRangeComposition;
    range->AddRef();
    const LONG trailing = _pTextService ? _pTextService->_SmartCaretTrailingLength() : -1;
    ITfContextView* view = nullptr;
    HRESULT hr = _pContextDocument->GetActiveView(&view);
    if (SUCCEEDED(hr) && view)
    {
        BOOL clipped = FALSE;
        // 智慧選字的游標可能在句中。只移動副本，保留原組字範圍供後續排版使用。
        ITfRange* caret = nullptr;
        LONG moved = 0;
        hr = E_FAIL;
        if (trailing >= 0 && range->Clone(&caret) == S_OK && caret &&
            (!trailing || (SUCCEEDED(caret->ShiftEnd(ec, -trailing, &moved, nullptr)) && moved == -trailing)) &&
            caret->Collapse(ec, TF_ANCHOR_END) == S_OK)
            hr = view->GetTextExt(ec, caret, lpRect, &clipped);
        if (caret) caret->Release();
        if (hr != S_OK)
            hr = view->GetTextExt(ec, range, lpRect, &clipped);
        // Some text stores return a point on the view boundary for hidden text.
        if (hr == S_OK && clipped && lpRect->top == lpRect->bottom)
            SetRectEmpty(lpRect);
        view->Release();
    }
    else if (SUCCEEDED(hr))
        hr = E_FAIL;
    range->Release();
    return hr;
}
