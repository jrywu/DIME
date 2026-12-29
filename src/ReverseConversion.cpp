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
#include "UIPresenter.h"
#include <wrl/client.h>




//+---------------------------------------------------------------------------
//
// CReverseConversionEditSession
//
//----------------------------------------------------------------------------

class CReverseConversionEditSession : public CEditSessionBase
{
public:
    CReverseConversionEditSession(CDIME* service, ITfContext* context, CUIPresenter* presenter)
        : CEditSessionBase(service, context), _presenter(presenter)
    {}

    // ITfEditSession
    STDMETHODIMP DoEditSession(TfEditCookie ec);

private:
    Microsoft::WRL::ComPtr<CUIPresenter> _presenter;
};

//+---------------------------------------------------------------------------
//
// ITfEditSession::DoEditSession
//
//----------------------------------------------------------------------------

STDAPI CReverseConversionEditSession::DoEditSession(TfEditCookie ec)
try
{
	debugPrint(L"CReverseConversionEditSession::DoEditSession()\n");
	if(_pTextService && _pContext) 
		_pTextService->_AsyncReverseConversionNotification(ec, _pContext, _presenter.Get());
	
    return S_OK;
}
CATCH_AT_COM_BORDER

void CDIME::_AsyncReverseConversion(_In_ ITfContext* pContext)
{
	debugPrint(L"CDIME::_AsyncReverseConversion() pContext = %x\n", pContext);
    if (!pContext || !_pUIPresenter)
        return;
    auto* pReverseConversionEditSession = new (std::nothrow) CReverseConversionEditSession(this, pContext, _pUIPresenter);

	if ( pReverseConversionEditSession)
	{
		
		HRESULT hrES = S_OK, hr = S_OK;
		hr = pContext->RequestEditSession(_tfClientId, pReverseConversionEditSession, TF_ES_ASYNC | TF_ES_READWRITE, &hrES);
		
		debugPrint(L"CDIME::_AsyncReverseConversion() RequestEdisession HRESULT = %x, return HRESULT  = %x\n", hrES, hr );

		pReverseConversionEditSession->Release();
	}
	
}

HRESULT CDIME::_AsyncReverseConversionNotification(TfEditCookie ec, ITfContext* pContext, CUIPresenter* expected)
{
	ec;
	debugPrint(L"CDIME::_AsyncReverseConversionNotification() pContext = %x\n", pContext);
    if (!expected || expected != _pUIPresenter)
        return S_FALSE;
    const UINT mode = static_cast<UINT>(Global::imeMode);
    Microsoft::WRL::ComPtr<ITfReverseConversion> provider(_pITfReverseConversion[mode]);
    if (!provider)
        return S_FALSE;
	HRESULT hr = S_FALSE;
	BSTR bstr = nullptr;
	BSTR bstrResult = nullptr;
	WCHAR* pwch = nullptr;
	ITfReverseConversionList* reverseConversionList = nullptr;

	bstr = SysAllocStringLen(_commitString.c_str(), (UINT)_commitString.size());
	if (bstr == nullptr)
	{
		hr = E_OUTOFMEMORY;
		goto Exit;
	}
    if (SUCCEEDED(provider->DoReverseConversion(bstr, &reverseConversionList)) && reverseConversionList)
	{
		UINT hasResult;
		if(SUCCEEDED(reverseConversionList->GetLength(&hasResult)) && hasResult)
		{
			if(SUCCEEDED(reverseConversionList->GetString(0, &bstrResult)) && bstrResult && SysStringLen(bstrResult))
			{
				CStringRange reverseConvNotify;
				pwch = new (std::nothrow) WCHAR[SysStringLen(bstrResult)+1];
				if (pwch)
				{
					StringCchCopy(pwch, SysStringLen(bstrResult)+1, (WCHAR*) bstrResult);
                    if (expected != _pUIPresenter || mode != static_cast<UINT>(Global::imeMode) ||
                        provider.Get() != _pITfReverseConversion[mode])
                        goto Exit;
                    expected->ShowNotifyText(&reverseConvNotify.Set(pwch, wcslen(pwch)), 0, 0, NOTIFY_TYPE::NOTIFY_REVERSE_LOOKUP);
				}
			}
		}
		hr = S_OK;
	}

Exit:
	if (reverseConversionList)
	{
		reverseConversionList->Release();
	}
	SysFreeString(bstrResult);
	SysFreeString(bstr);
	delete[] pwch;
	return hr;
}


