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
#include "ReverseConversionProvider.h"
#include "DIME.h"


//---------------------------------------------------------------------------------
//ITfReverseConversionMgr::GetReverseConversion()
//  Reverse conversion COM provider for other TSF IM to lookup key sequence from us.
//---------------------------------------------------------------------------------
HRESULT CDIME::GetReverseConversion(_In_ LANGID, _In_ REFGUID guidProfile, _In_ DWORD, _Out_ ITfReverseConversion **ppReverseConversion)
{
    if (!ppReverseConversion) return E_POINTER;
    *ppReverseConversion = nullptr;
    if (_pCompositionProcessorEngine) return E_FAIL;
    const auto mode = CCompositionProcessorEngine::GetImeModeFromGuidProfile(guidProfile);
    if (mode == IME_MODE::IME_MODE_NONE || mode == Global::imeMode)
        return E_NOTIMPL;

    auto& provider = _pReverseConversion[static_cast<UINT>(mode)];
    if (!provider)
        provider = new (std::nothrow) CReverseConversion(GetLocale(), mode);
    if (!provider) return E_OUTOFMEMORY;
    provider->AddRef();
    *ppReverseConversion = provider;
    return S_OK;
}

CReverseConversion::CReverseConversion(LCID locale, IME_MODE imeMode)
    : _refCount(1), _engine(nullptr), _imeMode(imeMode)
{
    _engine.SetupDictionaryFile(imeMode, locale);
    DllAddRef();
}

CReverseConversion::~CReverseConversion()
{
    DllRelease();
}

HRESULT CReverseConversion::DoReverseConversion(_In_ LPCWSTR lpstrToConvert, _Inout_opt_ ITfReverseConversionList **ppList)
{
    if (!ppList) return E_POINTER;
    *ppList = nullptr;
    if (!lpstrToConvert) return E_INVALIDARG;

    CDIMEArray<CCandidateListItem> candidates;
    HRESULT hr = _engine.GetReverseConversionResults(_imeMode, lpstrToConvert, &candidates);
    if (FAILED(hr)) return hr;

    auto* result = new (std::nothrow) CReverseConversionList();
    if (!result) return E_OUTOFMEMORY;
    result->SetResultList(&candidates, _engine.GetRadicalMap(_imeMode));
    *ppList = result;
    return hr;
}

STDAPI CReverseConversion::QueryInterface(REFIID riid, _Outptr_ void **ppvObj)
{
	debugPrint(L"CReverseConversion(ITfReverseConversion)::QueryInterface() ");
    if (ppvObj == nullptr)
    {
        return E_INVALIDARG;
    }

    *ppvObj = nullptr;

    if (IsEqualIID(riid, IID_IUnknown) ||
        IsEqualIID(riid, IID_ITfReverseConversion))
    {
        *ppvObj = (ITfReverseConversion *)this;
    }

    if (*ppvObj)
    {
        AddRef();
        return S_OK;
    }

    return E_NOINTERFACE;
}

STDAPI_(ULONG) CReverseConversion::AddRef()
{
	debugPrint(L"CReverseConversion(ITfReverseConversion)::AddRef() _refCount = %d ", _refCount+1);
    return ++_refCount;
}

STDAPI_(ULONG) CReverseConversion::Release()
{
	debugPrint(L"CReverseConversion(ITfReverseConversion)::Release() _refCount = %d ", _refCount-1);
    LONG cr = --_refCount;

    assert(_refCount >= 0);

    if (_refCount == 0)
    {
        delete this;
    }

    return cr;
}

CReverseConversionList::CReverseConversionList() : _refCount(1), _resultFound(FALSE)
{
    DllAddRef();
}

CReverseConversionList::~CReverseConversionList()
{
    DllRelease();
}

STDAPI CReverseConversionList::QueryInterface(REFIID riid, _Outptr_ void **ppvObj)
{
	debugPrint(L"CReverseConversionList(ITfReverseConversionList)::QueryInterface() ");
    if (ppvObj == nullptr)
    {
        return E_INVALIDARG;
    }

    *ppvObj = nullptr;

    if (IsEqualIID(riid, IID_IUnknown) ||
        IsEqualIID(riid, IID_ITfReverseConversionList))
    {
        *ppvObj = (ITfReverseConversionList *)this;
    }

    if (*ppvObj)
    {
        AddRef();
        return S_OK;
    }

    return E_NOINTERFACE;
}

STDAPI_(ULONG) CReverseConversionList::AddRef()
{
	debugPrint(L"CReverseConversionList::AddRef() _refCount = %d ", _refCount+1);
    return ++_refCount;
}

STDAPI_(ULONG) CReverseConversionList::Release()
{
	debugPrint(L"CReverseConversionList::Release() _refCount = %d ", _refCount-1);
    LONG cr = --_refCount;

    assert(_refCount >= 0);

    if (_refCount == 0)
    {
        delete this;
    }

    return cr;
}

HRESULT CReverseConversionList::GetLength(__RPC__out UINT *puIndex)
{
    if (!puIndex) return E_POINTER;
	if(_resultFound)
		*puIndex = 1;
	else
		*puIndex = 0;
	debugPrint(L"CReverseConversionList(ITfReverseConversionList)::GetLength() puIndex = %d", *puIndex);
	return S_OK;
}
HRESULT CReverseConversionList::GetString(UINT uIndex, _Inout_ BSTR *pbstr)
{
	debugPrint(L"CReverseConversionList(ITfReverseConversionList)::GetString() uIndex = %d", uIndex);
	
    if (!pbstr) return E_POINTER;
    *pbstr = nullptr;
    if (!_resultFound || uIndex != 0) return E_INVALIDARG;
    *pbstr = SysAllocString(_resultString);
    return *pbstr ? S_OK : E_OUTOFMEMORY;
}

void CReverseConversionList::SetResultList(CDIMEArray<CCandidateListItem>* pCandidateList, _T_RadicalMap* radicals)
{
	debugPrint(L"CReverseConversionList(ITfReverseConversionList)::SetResultList()");
	_resultFound = TRUE;
	
	if(pCandidateList == nullptr || pCandidateList->Count() == 0) 
	{
		_resultFound = FALSE;
		return;
	}
	*_resultString = L'\0';
	for (UINT index = 0; index < pCandidateList->Count(); index++)
    {
		if(pCandidateList->GetAt(index)->_FindKeyCode.GetLength() && radicals && !radicals->empty())
		{
			if(index)
			{
				assert(wcslen(_resultString) + 2 < REVERSE_CONV_RESULT_LENGTH-1);
				StringCchCat(_resultString, REVERSE_CONV_RESULT_LENGTH, L"|"); 
			}
			for(UINT i=0; i <pCandidateList->GetAt(index)->_FindKeyCode.GetLength(); i++)
			{ // query keyname from keymap
				map<WCHAR, PWCH>::iterator item = 
					radicals->find(towupper(*(pCandidateList->GetAt(index)->_FindKeyCode.Get() + i)));
				if(item != radicals->end() )
				{
					assert(wcslen(_resultString) + 1 < REVERSE_CONV_RESULT_LENGTH-1);
					StringCchCat(_resultString, REVERSE_CONV_RESULT_LENGTH, item->second); 
				}
			}
		}
		else
		{
			if(index)
			{
				assert(wcslen(_resultString) + 2 < REVERSE_CONV_RESULT_LENGTH-1);
				StringCchCat(_resultString, REVERSE_CONV_RESULT_LENGTH, L", ");
			}
			assert(wcslen(_resultString) + pCandidateList->GetAt(index)->_FindKeyCode.GetLength() < REVERSE_CONV_RESULT_LENGTH-1);
			StringCchCatN(_resultString, REVERSE_CONV_RESULT_LENGTH, pCandidateList->GetAt(index)->_FindKeyCode.Get(), pCandidateList->GetAt(index)->_FindKeyCode.GetLength());
		}
    }
}


void CDIME::ReleaseReverseConversion()
{
 
	for (UINT i = 0; i < IM_SLOTS; ++i)
	{
		if(_pReverseConversion[i])
		{
			auto* provider = _pReverseConversion[i];
			_pReverseConversion[i] = nullptr;
			provider->Release();
		}
		if(_pITfReverseConversion[i])
		{
			auto* provider = _pITfReverseConversion[i];
			_pITfReverseConversion[i] = nullptr;
			provider->Release();
		}
	}

}
