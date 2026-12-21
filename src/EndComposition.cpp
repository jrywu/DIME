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
        if (_commitSmart)
            return _pTextService->_CommitSmart(ec, _pContext);
        _pTextService->_TerminateComposition(ec, _pContext, TRUE, _expected.Get());
        return S_OK;
    }

private:
    Microsoft::WRL::ComPtr<ITfComposition> _expected;
    const bool _commitSmart;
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

