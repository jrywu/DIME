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
#include "globals.h"
#include "DIME.h"
#include "UIPresenter.h"
#include "CompositionProcessorEngine.h"
#include "Compartment.h"
#include "RegKey.h"
#include "TfInputProcessorProfile.h"
#include <Prsht.h>
#include <Psapi.h>
//////////////////////////////////////////////////////////////////////
//
// CDIME implementation.
//
//////////////////////////////////////////////////////////////////////+---------------------------------------------------------------------------
//
// _AddTextProcessorEngine
//
//----------------------------------------------------------------------------

DWORD CDIME::_dwActivateFlags =0;

BOOL CDIME::_AddTextProcessorEngine(LANGID inLangID, GUID inGuidProfile)
 {
	debugPrint(L"CDIME::_AddTextProcessorEngine()");
    LANGID langid = inLangID;
    GUID guidProfile = inGuidProfile;

	if(langid ==0 || guidProfile == GUID_NULL)
	{
		 CLSID clsid = GUID_NULL;
		// Get default profile.
		CTfInputProcessorProfile profile;

		if (FAILED(profile.CreateInstance()))
		{
			return FALSE;
		}

		if (FAILED(profile.GetCurrentLanguage(&langid)))
		{
			return FALSE;
		}

		if((FAILED(profile.GetDefaultLanguageProfile(langid, GUID_TFCAT_TIP_KEYBOARD, &clsid, &guidProfile))))
		{
			return FALSE;
		}
		

	}

    if (_pCompositionProcessorEngine != nullptr)
    {
       
        if ((langid == _langid) && IsEqualGUID(guidProfile, _guidProfile))
        {
			debugPrint(L"CDIME::_AddTextProcessorEngine() _pCompositionProcessorEngine with the coming guidProfile exist, return true.");
            return TRUE;
        }
		else
		{

			debugPrint(L"CDIME::_AddTextProcessorEngine() _pCompositionProcessorEngine with the diff. guidProfile exist, recreate one." );
			//_LoadConfig(TRUE);
			//_lastKeyboardMode = CConfig::GetActivatedKeyboardMode();

			if(_pUIPresenter) _pUIPresenter->ClearAll();

			_UninitFunctionProviderSink();  // reset the function provider sink to get updated UI less candidate provider
			_InitFunctionProviderSink();
			
		}
    }

    // Create composition processor engine
    if (_pCompositionProcessorEngine == nullptr)
    {		
		_pCompositionProcessorEngine = new (std::nothrow) CCompositionProcessorEngine(this);

		//_LoadConfig(TRUE);
		//_lastKeyboardMode = CConfig::GetActivatedKeyboardMode();

		debugPrint(L"CDIME::_AddTextProcessorEngine() create new CompositionProcessorEngine . ");
        
    }
    if (!_pCompositionProcessorEngine)
    {
        return FALSE;
    }


	if(_pUIPresenter == nullptr)
	{
		debugPrint(L"CDIME::_AddTextProcessorEngine() create new UIPresenter .");
		_pUIPresenter = new (std::nothrow) CUIPresenter(this, _pCompositionProcessorEngine);
	}
	if (_pUIPresenter == nullptr)
	{
		return FALSE;    
	}

    // setup composition processor engine
    if (FALSE == SetupLanguageProfile(langid, guidProfile, _GetThreadMgr(), _GetClientId(), _IsSecureMode()))
    {
        return FALSE;
    }


    return TRUE;
}

//+---------------------------------------------------------------------------
//
// CreateInstance
//
//----------------------------------------------------------------------------

/* static */
HRESULT CDIME::CreateInstance(_In_ IUnknown *pUnkOuter, REFIID riid, _Outptr_ void **ppvObj)
{
    CDIME* pDIME = nullptr;
    HRESULT hr = S_OK;

    if (ppvObj == nullptr)
    {
        return E_INVALIDARG;
    }

    *ppvObj = nullptr;

    if (nullptr != pUnkOuter)
    {
        return CLASS_E_NOAGGREGATION;
    }

    pDIME = new (std::nothrow) CDIME();
    if (pDIME == nullptr)
    {
        return E_OUTOFMEMORY;
    }

    hr = pDIME->QueryInterface(riid, ppvObj);

    pDIME->Release();

    return hr;
}

//+---------------------------------------------------------------------------
//
// ctor
//
//----------------------------------------------------------------------------

CDIME::CDIME()
{
	debugPrint(L"CDIME:CDIME() constructor");
    DllAddRef();

    _pThreadMgr = nullptr;

    _commitKeyCode[0] = L'\0';

    _threadMgrEventSinkCookie = TF_INVALID_COOKIE;

    _pTextEditSinkContext = nullptr;
    _textEditSinkCookie = TF_INVALID_COOKIE;

    _activeLanguageProfileNotifySinkCookie = TF_INVALID_COOKIE;

    _dwThreadFocusSinkCookie = TF_INVALID_COOKIE;

    _pComposition = nullptr;

    _pCompositionProcessorEngine = nullptr;

    _candidateMode = CANDIDATE_MODE::CANDIDATE_NONE;
    _pUIPresenter = nullptr;
    _isCandidateWithWildcard = FALSE;

    _pDocMgrLastFocused = nullptr;

    _pSIPIMEOnOffCompartment = nullptr;
    _dwSIPIMEOnOffCompartmentSinkCookie = 0;
    _msgWndHandle = nullptr;

    _pContext = nullptr;

    _refCount = 1;
	
    _commitKeyCode[0] = L'\0';
    _commitString[0] = L'\0';

    _gaDisplayAttributeConverted = 0;
    _gaDisplayAttributeInput = 0;
    _guidProfile = GUID_NULL;

    _tfClientId = 0;

    _pITfFnSearchCandidateProvider = nullptr;

    _pLangBarItem = nullptr;
	_pLanguageBar_IMEModeW8 = nullptr;
    _pLanguageBar_IMEMode = nullptr;
    _pLanguageBar_DoubleSingleByte = nullptr;

	_langid = 1028; // CHT

    _pCompartmentConversion = nullptr;
	_pCompartmentIMEModeEventSink = nullptr;
    _pCompartmentKeyboardOpenEventSink = nullptr;
    _pCompartmentConversionEventSink = nullptr;
    _pCompartmentDoubleSingleByteEventSink = nullptr;
	
	for (UINT i = 0; i < IM_SLOTS; ++i)
	{
		_pReverseConversion[i] = nullptr;
		_pITfReverseConversion[i] = nullptr;
	}

	_isChinese = FALSE;
	_lastKeyboardMode = FALSE;
	_isFullShape = FALSE;
	_isShiftedEnglish = FALSE;
	_pendingWildcardInput = FALSE;
	// 遊戲降级模式旗標：建構子集中清零，後續由 _IsKeyEaten 依 host 狀態動態設定。
	_isGameMode = FALSE;
	_isGameComposing = FALSE;

	// Get Process Integrity level
	DWORD err = 0;
	_processIntegrityLevel = PROCESS_INTEGRITY_LEVEL::PROCESS_INTEGRITY_LEVEL_UNKNOWN;
	try {
		HANDLE hToken = NULL;
		if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &hToken))
			throw GetLastError();

		DWORD cbBuf = 0;
		if (GetTokenInformation(hToken, TokenIntegrityLevel, NULL, 0, &cbBuf) != 0)
			throw GetLastError();
		TOKEN_MANDATORY_LABEL * pTml =
			reinterpret_cast<TOKEN_MANDATORY_LABEL*> (new char[cbBuf]);
		if (pTml &&
			GetTokenInformation(
			hToken,
			TokenIntegrityLevel,
			pTml,
			cbBuf,
			&cbBuf)) {
			CloseHandle(hToken);
			hToken = NULL;
			DWORD ridIl = *GetSidSubAuthority(pTml->Label.Sid, 0);
			if (ridIl < SECURITY_MANDATORY_LOW_RID)
				_processIntegrityLevel = PROCESS_INTEGRITY_LEVEL::PROCESS_INTEGRITY_LEVEL_UNKNOWN;
			else if (ridIl >= SECURITY_MANDATORY_LOW_RID &&
				ridIl < SECURITY_MANDATORY_MEDIUM_RID)
				_processIntegrityLevel = PROCESS_INTEGRITY_LEVEL::PROCESS_INTEGRITY_LEVEL_LOW;
			else if (ridIl >= SECURITY_MANDATORY_MEDIUM_RID &&
				ridIl < SECURITY_MANDATORY_HIGH_RID)
				_processIntegrityLevel = PROCESS_INTEGRITY_LEVEL::PROCESS_INTEGRITY_LEVEL_MEDIUM;
			else if (ridIl >= SECURITY_MANDATORY_HIGH_RID &&
				ridIl < SECURITY_MANDATORY_SYSTEM_RID)
				_processIntegrityLevel = PROCESS_INTEGRITY_LEVEL::PROCESS_INTEGRITY_LEVEL_HIGH;
			else if (ridIl >= SECURITY_MANDATORY_SYSTEM_RID)
				_processIntegrityLevel = PROCESS_INTEGRITY_LEVEL::PROCESS_INTEGRITY_LEVEL_SYSTEM;
			if (ridIl > SECURITY_MANDATORY_LOW_RID &&
				ridIl != SECURITY_MANDATORY_MEDIUM_RID &&
				ridIl != SECURITY_MANDATORY_HIGH_RID &&
				ridIl != SECURITY_MANDATORY_SYSTEM_RID)
				_processIntegrityLevel = PROCESS_INTEGRITY_LEVEL::PROCESS_INTEGRITY_LEVEL_LOW;
			delete[] reinterpret_cast<char*>(pTml);
			pTml = NULL;
		}
		else {
			throw GetLastError();
		}
	}
	catch (DWORD dwErr) {
		err = dwErr;
		debugPrint(L"Error %d", GetLastError());
	}
	catch (std::bad_alloc e) {
		err = ERROR_OUTOFMEMORY;
		debugPrint(L"Error %d", err);
	}
	//Retrieve current process name
	if (!GetModuleBaseName(GetCurrentProcess(), NULL, _processName, MAX_PATH))
    {
        _processName[0] = 0;
    }
    _processName[MAX_PATH - 1] = 0;

	_newlyActivated = FALSE;

}

//+---------------------------------------------------------------------------
//
// dtor
//
//----------------------------------------------------------------------------

static void DisconnectSink(CCompartmentEventSink*& member)
{
    auto* sink = member;
    member = nullptr;
    if (sink)
    {
        sink->_Unadvise();
        sink->Release();
    }
}

void CDIME::_DisconnectUI()
{
    auto* presenter = _pUIPresenter;
    _pUIPresenter = nullptr;
    if (presenter)
    {
        presenter->Shutdown();
        presenter->Release();
    }
    DisconnectSink(_pCompartmentKeyboardOpenEventSink);
    DisconnectSink(_pCompartmentIMEModeEventSink);
    DisconnectSink(_pCompartmentConversionEventSink);
    DisconnectSink(_pCompartmentDoubleSingleByteEventSink);
}

CDIME::~CDIME()
{
    _ResetCommitState();
	debugPrint(L"CDIME:~CDIME() destructor");
    _DisconnectUI();
    if (_pITfFnSearchCandidateProvider)
        _UninitFunctionProviderSink();
    ReleaseReverseConversion();

    // Clean up other resources
    if (_pCompartmentConversion) {
        delete _pCompartmentConversion;
        _pCompartmentConversion = nullptr;
    }

    DllRelease();
}

//+---------------------------------------------------------------------------
//
// QueryInterface
//
//----------------------------------------------------------------------------

STDAPI CDIME::QueryInterface(REFIID riid, _Outptr_ void **ppvObj)
{
	debugPrint(L"\nCDIME::QueryInterface()");
    if (ppvObj == nullptr)
    {
        return E_INVALIDARG;
    }

    *ppvObj = nullptr;

    if (IsEqualIID(riid, IID_IUnknown) ||
        IsEqualIID(riid, IID_ITfTextInputProcessor))
    {
		debugPrint(L"CDIME::QueryInterface() :IID_IUnknown, IID_ITfTextInputProcessor");
        *ppvObj = (ITfTextInputProcessor *)this;
    }
    else if (IsEqualIID(riid, IID_ITfTextInputProcessorEx))
    {
		debugPrint(L"CDIME::QueryInterface() :IID_ITfTextInputProcessorEx");
        *ppvObj = (ITfTextInputProcessorEx *)this;
    }
    else if (IsEqualIID(riid, IID_ITfThreadMgrEventSink))
    {
		debugPrint(L"CDIME::QueryInterface() :IID_ITfThreadMgrEventSink");
        *ppvObj = (ITfThreadMgrEventSink *)this;
    }
    else if (IsEqualIID(riid, IID_ITfTextEditSink))
    {
		debugPrint(L"CDIME::QueryInterface() :IID_ITfTextEditSink");
        *ppvObj = (ITfTextEditSink *)this;
    }
    else if (IsEqualIID(riid, IID_ITfKeyEventSink))
    {
		debugPrint(L"CDIME::QueryInterface() :IID_ITfKeyEventSink");
        *ppvObj = (ITfKeyEventSink *)this;
    }
    else if (IsEqualIID(riid, IID_ITfActiveLanguageProfileNotifySink))
    {
		debugPrint(L"CDIME::QueryInterface() :IID_ITfActiveLanguageProfileNotifySink");
        *ppvObj = (ITfActiveLanguageProfileNotifySink *)this;
    }
    else if (IsEqualIID(riid, IID_ITfCompositionSink))
    {
		debugPrint(L"CDIME::QueryInterface() :IID_ITfCompositionSink");
        *ppvObj = (ITfKeyEventSink *)this;
    }
    else if (IsEqualIID(riid, IID_ITfDisplayAttributeProvider))
    {
		debugPrint(L"CDIME::QueryInterface() :IID_ITfDisplayAttributeProvider");
        *ppvObj = (ITfDisplayAttributeProvider *)this;
    }
    else if (IsEqualIID(riid, IID_ITfThreadFocusSink))
    {
		debugPrint(L"CDIME::QueryInterface() :IID_ITfThreadFocusSink");
        *ppvObj = (ITfThreadFocusSink *)this;
    }
    else if (IsEqualIID(riid, IID_ITfFunctionProvider))
    {
		debugPrint(L"CDIME::QueryInterface() :IID_ITfFunctionProvider");
        *ppvObj = (ITfFunctionProvider *)this;
    }
    else if (IsEqualIID(riid, IID_ITfFnGetPreferredTouchKeyboardLayout))
    {
		debugPrint(L"CDIME::QueryInterface() :IID_ITfFnGetPreferredTouchKeyboardLayout");
        *ppvObj = (ITfFnGetPreferredTouchKeyboardLayout *)this;
    }
	else if (IsEqualIID(riid, IID_ITfFnConfigure))
    {
		debugPrint(L"CDIME::QueryInterface() :IID_ITfFnConfigure");
        *ppvObj = (ITfFnConfigure *)this;
    }
	else if (IsEqualIID(riid, IID_ITfReverseConversionMgr ))
    {
		debugPrint(L"CDIME::QueryInterface() :IID_ITfReverseConversionMgr");
        *ppvObj = (ITfReverseConversionMgr  *)this;
    }



    if (*ppvObj)
    {
        AddRef();
        return S_OK;
    }

    return E_NOINTERFACE;
}


//+---------------------------------------------------------------------------
//
// AddRef
//
//----------------------------------------------------------------------------

STDAPI_(ULONG) CDIME::AddRef()
{
	debugPrint(L"CDIME::AddRef(), _refCount = %d", _refCount+1); 
    return ++_refCount;
}

//+---------------------------------------------------------------------------
//
// Release
//
//----------------------------------------------------------------------------

STDAPI_(ULONG) CDIME::Release()
{
	debugPrint(L"CDIME::Release(), _refCount = %d", _refCount-1);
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
// ITfTextInputProcessorEx::ActivateEx
//
//----------------------------------------------------------------------------

STDAPI CDIME::ActivateEx(ITfThreadMgr *pThreadMgr, TfClientId tfClientId, DWORD dwFlags)
{
	debugPrint(L"CDIME::ActivateEx(); ITfTextInputProcessorEx::ActivateEx()");
    _pThreadMgr = pThreadMgr;
	if(_pThreadMgr)
		_pThreadMgr->AddRef();

    _tfClientId = tfClientId;
    _dwActivateFlags = dwFlags;

    // 每次啟動都重置降级模式旗標，確保不同 host（遊戲 vs 一般 TSF app）間不會殘留狀態。
    _isGameMode = FALSE;
    _isGameComposing = FALSE;
    _gameTarget = nullptr;
    _gameQueued = 0;


	debugPrint(L"CDIME::ActivateEx(); _InitThreadMgrEventSink.");
    if (!_InitThreadMgrEventSink())
    {
		debugPrint(L"CDIME::ActivateEx(); _InitThreadMgrEventSink failed.");
        goto ExitError;
    }

	
    ITfDocumentMgr* pDocMgrFocus = nullptr;
    if ( _pThreadMgr && SUCCEEDED(_pThreadMgr->GetFocus(&pDocMgrFocus)) && pDocMgrFocus)
    {
		debugPrint(L"CDIME::ActivateEx(); _InitTextEditSink.");
        _InitTextEditSink(pDocMgrFocus);
        pDocMgrFocus->Release();
    }


	debugPrint(L"CDIME::ActivateEx(); _InitKeyEventSink.");
    if (!_InitKeyEventSink())
    {
		debugPrint(L"CDIME::ActivateEx(); _InitKeyEventSink failed.");
        goto ExitError;
    }

	debugPrint(L"CDIME::ActivateEx(); _InitActiveLanguageProfileNotifySink.");
    if (!_InitActiveLanguageProfileNotifySink())
    {
		debugPrint(L"CDIME::ActivateEx(); _InitActiveLanguageProfileNotifySink failed.");
        goto ExitError;
    }

	debugPrint(L"CDIME::ActivateEx(); _InitThreadFocusSink.");
    if (!_InitThreadFocusSink())
    {
		debugPrint(L"CDIME::ActivateEx(); _InitThreadFocusSink failed.");
        goto ExitError;
    }

	debugPrint(L"CDIME::ActivateEx(); _InitDisplayAttributeGuidAtom.");
    if (!_InitDisplayAttributeGuidAtom())
    {
		debugPrint(L"CDIME::ActivateEx(); _InitDisplayAttributeGuidAtom failed.");
        goto ExitError;
    }

	debugPrint(L"CDIME::ActivateEx(); _InitFunctionProviderSink.");
    if (!_InitFunctionProviderSink())
    {
		debugPrint(L"CDIME::ActivateEx(); _InitFunctionProviderSink failed.");
        goto ExitError;
    }

	debugPrint(L"CDIME::ActivateEx(); _AddTextProcessorEngine.");
    if (!_AddTextProcessorEngine())
    {
		debugPrint(L"CDIME::ActivateEx(); _AddTextProcessorEngine failed.");
        goto ExitError;
    }

    return S_OK;

ExitError:
    Deactivate();
    return E_FAIL;
}

// Record who deactivates DIME and which profile is active. The offsets, time stamps and sizes identify the module symbols.
void CDIME::_LogDeactivation()
{
#ifdef DEBUG_PRINT
    _LogKeyHost(L"deactivation");
    ITfInputProcessorProfileMgr* profiles = nullptr;
    if (_pThreadMgr && SUCCEEDED(CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
        IID_ITfInputProcessorProfileMgr, reinterpret_cast<void**>(&profiles))))
    {
        TF_INPUTPROCESSORPROFILE profile = {};
        const HRESULT result = profiles->GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD, &profile);
        debugPrint(L"CDIME::_LogDeactivation() result = 0x%08X, type = %lu, language = 0x%04X, isDIME = %d, hkl = %p, threadLayout = %p",
            result, profile.dwProfileType, profile.langid, IsEqualCLSID(profile.clsid, Global::DIMECLSID), profile.hkl, GetKeyboardLayout(0));
        profiles->Release();
    }
    void* frames[48] = {};
    const USHORT count = CaptureStackBackTrace(1, ARRAYSIZE(frames), frames, nullptr);
    for (USHORT i = 0; i < count; ++i)
    {
        HMODULE module = nullptr;
        WCHAR path[MAX_PATH] = {};
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            static_cast<LPCWSTR>(frames[i]), &module) || !GetModuleFileNameW(module, path, ARRAYSIZE(path)))
        {
            debugPrint(L"CDIME::_LogDeactivation() #%u %p", i, frames[i]);
            continue;
        }
        const BYTE* base = reinterpret_cast<const BYTE*>(module);
        const auto* headers = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
        const WCHAR* name = wcsrchr(path, L'\\');
        debugPrint(L"CDIME::_LogDeactivation() #%u %s+0x%IX stamp = %08lX, size = %lX", i, name ? name + 1 : path,
            static_cast<const BYTE*>(frames[i]) - base, headers->FileHeader.TimeDateStamp, headers->OptionalHeader.SizeOfImage);
    }
#endif
}

//+---------------------------------------------------------------------------
//
// ITfTextInputProcessorEx::Deactivate
//
//----------------------------------------------------------------------------

STDAPI CDIME::Deactivate()
{
    _ResetCommitState();
    _LeaveGameMode();
	debugPrint(L"CDIME::Deactivate()");
    _LogDeactivation();
    _UninitFunctionProviderSink();
    if (_pContext)
        _EndComposition(_pContext);
    _DisconnectUI();
    _candidateMode = CANDIDATE_MODE::CANDIDATE_NONE;
    _isCandidateWithWildcard = FALSE;
    ReleaseReverseConversion();
    if (_pCompositionProcessorEngine)
    {
        auto* engine = _pCompositionProcessorEngine;
		_pCompositionProcessorEngine = nullptr;
        delete engine;

		//original do this in deconstructor of compositionprocessorengine
		if (_pLanguageBar_IMEModeW8 && Global::isWindows8)
		{
			_pLanguageBar_IMEModeW8->CleanUp();
			_pLanguageBar_IMEModeW8->Release();
			_pLanguageBar_IMEModeW8 = nullptr;
		}


		if (_pLanguageBar_IMEMode)
		{
			_pLanguageBar_IMEMode->CleanUp();
			_pLanguageBar_IMEMode->Release();
			_pLanguageBar_IMEMode = nullptr;
		}
		if (_pLanguageBar_DoubleSingleByte)
		{
			_pLanguageBar_DoubleSingleByte->CleanUp();
			_pLanguageBar_DoubleSingleByte->Release();
			_pLanguageBar_DoubleSingleByte = nullptr;
		}

		if (_pCompartmentConversion)
		{
			delete _pCompartmentConversion;
			_pCompartmentConversion = nullptr;
		}
    }

    _UninitThreadFocusSink();

    _UninitActiveLanguageProfileNotifySink();

    _UninitKeyEventSink();

	_UnInitTextEditSink();

    _UninitThreadMgrEventSink();

	HideAllLanguageBarIcons();

	CCompartment CompartmentIMEMode(_pThreadMgr, _tfClientId, Global::DIMEGuidCompartmentIMEMode);
    CompartmentIMEMode._ClearCompartment();


    CCompartment CompartmentDoubleSingleByte(_pThreadMgr, _tfClientId, Global::DIMEGuidCompartmentDoubleSingleByte);
    CompartmentDoubleSingleByte._ClearCompartment();
	
    
    if (_pThreadMgr != nullptr)
    {
        auto* manager = _pThreadMgr;
        _pThreadMgr = nullptr;
        manager->Release();
    }

    _tfClientId = TF_CLIENTID_NULL;

    if (_pDocMgrLastFocused)
    {
        auto* document = _pDocMgrLastFocused;
        _pDocMgrLastFocused = nullptr;
        document->Release();
    }

	
    return S_OK;
}

//+---------------------------------------------------------------------------
//
// ITfFunctionProvider::GetType
//
//----------------------------------------------------------------------------
HRESULT CDIME::GetType(__RPC__out GUID *pguid)
{
    HRESULT hr = E_INVALIDARG;
    if (pguid)
    {
        *pguid = Global::DIMECLSID;
        hr = S_OK;
    }
    return hr;
}

//+---------------------------------------------------------------------------
//
// ITfFunctionProvider::::GetDescription
//
//----------------------------------------------------------------------------
HRESULT CDIME::GetDescription(__RPC__deref_out_opt BSTR *pbstrDesc)
{
    HRESULT hr = E_INVALIDARG;
    if (pbstrDesc != nullptr)
    {
        *pbstrDesc = nullptr;
        hr = E_NOTIMPL;
    }
    return hr;
}

//+---------------------------------------------------------------------------
//
// ITfFunctionProvider::::GetFunction
//
//----------------------------------------------------------------------------
HRESULT CDIME::GetFunction(__RPC__in REFGUID rguid, __RPC__in REFIID riid, __RPC__deref_out_opt IUnknown **ppunk)
{
	debugPrint(L"CDIME::GetFunction()");
    HRESULT hr = E_NOINTERFACE;
	
    if ((IsEqualGUID(rguid, GUID_NULL)) 
        && (IsEqualGUID(riid, __uuidof(ITfFnSearchCandidateProvider))) && _pITfFnSearchCandidateProvider)
    {
        hr = _pITfFnSearchCandidateProvider->QueryInterface(riid, (void**)ppunk);
    }
    else if (IsEqualGUID(rguid, GUID_NULL))
    {
        hr = QueryInterface(riid, (void **)ppunk);
    }
	
    return hr;
}

//+---------------------------------------------------------------------------
//
// ITfFunction::GetDisplayName
//
//----------------------------------------------------------------------------
HRESULT CDIME::GetDisplayName(_Out_ BSTR *pbstrDisplayName)
{
	debugPrint(L"CDIME::GetDisplayName()");
	
	if(pbstrDisplayName == NULL)
		return E_INVALIDARG;
	

	BSTR bstrName = new (std::nothrow) WCHAR[64];
	if (bstrName == NULL)	return E_OUTOFMEMORY;

	*bstrName = { 0 };
	if(Global::imeMode == IME_MODE::IME_MODE_DAYI)
		LoadString(Global::dllInstanceHandle, IDS_DAYI_DESCRIPTION, bstrName, 64);
	if(Global::imeMode == IME_MODE::IME_MODE_ARRAY)
		LoadString(Global::dllInstanceHandle, IDS_ARRAY_DESCRIPTION, bstrName, 64);
	if(Global::imeMode == IME_MODE::IME_MODE_PHONETIC)
		LoadString(Global::dllInstanceHandle, IDS_PHONETIC_DESCRIPTION, bstrName, 64);
	if(Global::imeMode == IME_MODE::IME_MODE_GENERIC)
		LoadString(Global::dllInstanceHandle, IDS_GENERIC_DESCRIPTION, bstrName, 64);
	
	*pbstrDisplayName = SysAllocString(bstrName);
	delete[] bstrName;
	return S_OK;

}

//+---------------------------------------------------------------------------
//
// ITfFnGetPreferredTouchKeyboardLayout::GetLayout
// The tkblayout will be Optimized layout.
//----------------------------------------------------------------------------
HRESULT CDIME::GetLayout(_Out_ TKBLayoutType *ptkblayoutType, _Out_ WORD *pwPreferredLayoutId)
{
	debugPrint(L"CDIME::GetLayout(), imeMode = %d ", Global::imeMode);
    HRESULT hr = E_INVALIDARG;
    if ((ptkblayoutType != nullptr) && (pwPreferredLayoutId != nullptr))
    {
		if(Global::imeMode==IME_MODE::IME_MODE_DAYI)
		{
			*ptkblayoutType = TKBLT_CLASSIC;
			*pwPreferredLayoutId = TKBL_CLASSIC_TRADITIONAL_CHINESE_DAYI;
		}
		else if(Global::imeMode==IME_MODE::IME_MODE_PHONETIC)
		{
			*ptkblayoutType = TKBLT_OPTIMIZED;
			*pwPreferredLayoutId = TKBL_OPT_TRADITIONAL_CHINESE_PHONETIC;
		}
		else
		{
			*ptkblayoutType = TKBLT_CLASSIC;
			*pwPreferredLayoutId = TKBL_UNDEFINED;
		}
        hr = S_OK;

	
    }
    return hr;
}


//+---------------------------------------------------------------------------
//
// CDIME::CreateInstance 
//
//----------------------------------------------------------------------------

HRESULT CDIME::CreateInstance(REFCLSID rclsid, REFIID riid, _Outptr_result_maybenull_ LPVOID* ppv, _Out_opt_ HINSTANCE* phInst, BOOL isComLessMode)
{
    HRESULT hr = S_OK;
    if (phInst == nullptr)
    {
        return E_INVALIDARG;
    }

    *phInst = nullptr;

    if (!isComLessMode)
    {
        hr = ::CoCreateInstance(rclsid, 
            NULL, 
            CLSCTX_INPROC_SERVER,
            riid,
            ppv);
    }
    else
    {
        hr = CDIME::ComLessCreateInstance(rclsid, riid, ppv, phInst);
    }

    return hr;
	}

//+---------------------------------------------------------------------------
//
// CDIME::ComLessCreateInstance
//
//----------------------------------------------------------------------------

HRESULT CDIME::ComLessCreateInstance(REFGUID rclsid, REFIID riid, _Outptr_result_maybenull_ void **ppv, _Out_opt_ HINSTANCE *phInst)
{
    HRESULT hr = S_OK;
    HINSTANCE DIMEDllHandle = nullptr;
    WCHAR wchPath[MAX_PATH] = {'\0'}; // Initialize with null characters
    WCHAR szExpandedPath[MAX_PATH] = {'\0'}; // Initialize with null characters
    DWORD dwCnt = 0;
    *ppv = nullptr;

    hr = phInst ? S_OK : E_FAIL;
    if (SUCCEEDED(hr))
    {
        *phInst = nullptr;
        hr = CDIME::GetComModuleName(rclsid, wchPath, ARRAYSIZE(wchPath));
        if (SUCCEEDED(hr))
        {
            dwCnt = ExpandEnvironmentStringsW(wchPath, szExpandedPath, ARRAYSIZE(szExpandedPath));
            hr = (0 < dwCnt && dwCnt <= ARRAYSIZE(szExpandedPath)) ? S_OK : E_FAIL;
            if (SUCCEEDED(hr))
            {
                DIMEDllHandle = LoadLibraryEx(szExpandedPath, NULL, 0);
                hr = DIMEDllHandle ? S_OK : E_FAIL;
                if (SUCCEEDED(hr))
                {
                    *phInst = DIMEDllHandle;
                    FARPROC pfn = GetProcAddress(DIMEDllHandle, "DllGetClassObject");
                    hr = pfn ? S_OK : E_FAIL;
                    if (SUCCEEDED(hr))
                    {
                        IClassFactory *pClassFactory = nullptr;
                        hr = ((HRESULT (STDAPICALLTYPE *)(REFCLSID rclsid, REFIID riid, LPVOID *ppv))(pfn))(rclsid, IID_IClassFactory, (void **)&pClassFactory);
                        if (SUCCEEDED(hr) && pClassFactory)
                        {
                            hr = pClassFactory->CreateInstance(NULL, riid, ppv);
                            pClassFactory->Release();
                        }
                    }
                }
            }
        }
    }

    if (!SUCCEEDED(hr) && phInst && *phInst)
    {
        FreeLibrary(*phInst);
        *phInst = 0;
    }
    return hr;
}

//+---------------------------------------------------------------------------
//
// CDIME::GetComModuleName
//
//----------------------------------------------------------------------------

HRESULT CDIME::GetComModuleName(REFGUID rclsid, _Out_writes_(cchPath)WCHAR* wchPath, DWORD cchPath)
{
    HRESULT hr = S_OK;

    CRegKey key;
    WCHAR wchClsid[CLSID_STRLEN + 1];
    hr = CLSIDToString(rclsid, wchClsid) ? S_OK : E_FAIL;
    if (SUCCEEDED(hr))
    {
        WCHAR wchKey[MAX_PATH];
        hr = StringCchPrintfW(wchKey, ARRAYSIZE(wchKey), L"CLSID\\%s\\InProcServer32", wchClsid);
        if (SUCCEEDED(hr))
        {
            hr = (key.Open(HKEY_CLASSES_ROOT, wchKey, KEY_READ) == ERROR_SUCCESS) ? S_OK : E_FAIL;
            if (SUCCEEDED(hr))
            {
                WCHAR wszModel[MAX_PATH];
                ULONG cch = ARRAYSIZE(wszModel);
                hr = (key.QueryStringValue(L"ThreadingModel", wszModel, &cch) == ERROR_SUCCESS) ? S_OK : E_FAIL;
                if (SUCCEEDED(hr))
                {
                    if (CompareStringOrdinal(wszModel, 
                        -1, 
                        L"Apartment", 
                        -1,
                        TRUE) == CSTR_EQUAL)
                    {
                        hr = (key.QueryStringValue(NULL, wchPath, &cchPath) == ERROR_SUCCESS) ? S_OK : E_FAIL;
                    }
                    else
                    {
                        hr = E_FAIL;
                    }
                }
            }
        }
    }

    return hr;
}

//+---------------------------------------------------------------------------
//
// SetupLanguageProfile
//
// Setup language profile for Composition Processor Engine.
// param
//     [in] LANGID langid = Specify language ID
//     [in] GUID guidLanguageProfile - Specify GUID language profile which GUID is as same as Text Service Framework language profile.
//     [in] ITfThreadMgr - pointer ITfThreadMgr.
//     [in] tfClientId - TfClientId value.
//     [in] isSecureMode - secure mode
// returns
//     If setup succeeded, returns true. Otherwise returns false.
// N.B. For reverse conversion, ITfThreadMgr is NULL, TfClientId is 0 and isSecureMode is ignored.
//+---------------------------------------------------------------------------

BOOL CDIME::SetupLanguageProfile(LANGID langid, REFGUID guidLanguageProfile, _In_ ITfThreadMgr *pThreadMgr, TfClientId tfClientId, BOOL isSecureMode)
{
    _langid = langid;
	_guidProfile = guidLanguageProfile;
	
	debugPrint(L"CDIME::SetupLanguageProfile()\n");

    BOOL ret = TRUE;
    if ((tfClientId == 0) && (pThreadMgr == nullptr))
    {
        ret = FALSE;
        goto Exit;
    }

	if(_pCompositionProcessorEngine)
	{
		IME_MODE imeMode = _pCompositionProcessorEngine->GetImeModeFromGuidProfile(_guidProfile);

		if (pThreadMgr)  // pThreadMgr = Null for reverse conversion
		{
			Global::imeMode = imeMode;
			debugPrint(L"CDIME::SetupLanguageProfile() imeMode = %d \n", imeMode);



			InitializeDIMECompartment(pThreadMgr, tfClientId);
			SetupLanguageBar(pThreadMgr, tfClientId, isSecureMode);


			_pCompositionProcessorEngine->SetupPreserved(pThreadMgr, tfClientId);
			// 注音必須先讀取字集設定，才能選擇主碼表。
			if (imeMode == IME_MODE::IME_MODE_PHONETIC)
				CConfig::LoadConfig(imeMode);
			_pCompositionProcessorEngine->SetupDictionaryFile(imeMode, GetLocale());
			if (imeMode != IME_MODE::IME_MODE_PHONETIC)
				CConfig::LoadConfig(imeMode);
			_pCompositionProcessorEngine->SetupConfiguration(imeMode);
            _pCompositionProcessorEngine->SetupKeystroke(imeMode);
            _pCompositionProcessorEngine->SetupCandidateListRange(imeMode);

		}
	}

    
Exit:
	debugPrint(L"CDIME::SetupLanguageProfile()finished \n");
    return ret;
}

BOOL CDIME::_IsUILessMode()
{
	if(_pUIPresenter)
		return _pUIPresenter->isUILessMode();
	else
		return FALSE;
}

void CDIME::_LoadConfig(BOOL isForce, IME_MODE imeMode)
{
    if (!isForce)
    {
        BOOL configUpdated = CConfig::LoadConfig(Global::imeMode);
        // Record the values in use. A diagnostic log must show when a settings change arrives.
        debugPrint(L"CDIME::_LoadConfig() imeMode = %d, updated = %d, preselect = %d, notify = %d",
            (int)Global::imeMode, configUpdated, CConfig::GetPreselectCandidate(), CConfig::GetShowNotifyDesktop());
        BOOL dictionaryUpdated = FALSE;
        if (_pCompositionProcessorEngine)
            dictionaryUpdated = _pCompositionProcessorEngine->SetupDictionaryFile(Global::imeMode, GetLocale());
        if (configUpdated || dictionaryUpdated) // config file updated
        {
            _pCompositionProcessorEngine->SetupConfiguration(Global::imeMode);
            _pCompositionProcessorEngine->SetupKeystroke(Global::imeMode);
            _pCompositionProcessorEngine->SetupCandidateListRange(Global::imeMode);
        }
    }

	// Self-heal: detect inconsistency between the in-memory CLSID/GUIDProfile and
	// the cached provider pointer. Either direction (CLSID null but provider
	// cached, or CLSID set but provider null) means the user's saved selection
	// does not match the runtime cache and we must reload. This covers stale
	// .ini state from older DIME builds that wrote ReloadReverseConversion=0
	// after a UI change (REVERSE_CONV_REFACTOR.md item B regression).
	{
		BOOL clsidIsNull = IsEqualCLSID(CConfig::GetReverseConverstionCLSID(), CLSID_NULL)
		               || IsEqualCLSID(CConfig::GetReverseConversionGUIDProfile(), CLSID_NULL);
		BOOL providerCached = (_pITfReverseConversion[(UINT)imeMode] != nullptr);
		if (clsidIsNull == providerCached)  // mismatch in either direction
			CConfig::SetReloadReverseConversion(TRUE);
	}

	if(CConfig::GetReloadReverseConversion() || isForce)
	{
		if(_pITfReverseConversion[(UINT)imeMode])
		{
            auto* previous = _pITfReverseConversion[(UINT)imeMode];
            _pITfReverseConversion[(UINT)imeMode] = nullptr;
            previous->Release();
		}
		if(!IsEqualCLSID(CConfig::GetReverseConverstionCLSID(), CLSID_NULL) && !IsEqualCLSID(CConfig::GetReverseConversionGUIDProfile(), CLSID_NULL))
		{
			ITfReverseConversionMgr * pITfReverseConversionMgr = nullptr;
			if(SUCCEEDED(CoCreateInstance(CConfig::GetReverseConverstionCLSID(), nullptr, CLSCTX_INPROC_SERVER, 
				IID_ITfReverseConversionMgr, (void**)&pITfReverseConversionMgr)) && pITfReverseConversionMgr)
			{
				if(SUCCEEDED( pITfReverseConversionMgr->GetReverseConversion(_langid, 
					CConfig::GetReverseConversionGUIDProfile(), NULL, &_pITfReverseConversion[(UINT)imeMode])) && _pITfReverseConversion[(UINT)imeMode])
				{   //test if the interface can really do reverse conversion
					BSTR bstr = nullptr;
					bstr = SysAllocStringLen(L"一" , (UINT) 1);
					ITfReverseConversionList* reverseConversionList = nullptr;
                    auto*& provider = _pITfReverseConversion[(UINT)imeMode];
                    if (!bstr || FAILED(provider->DoReverseConversion(bstr, &reverseConversionList)) || !reverseConversionList)
                    {
                        auto* failed = provider;
                        provider = nullptr;
                        failed->Release();
                    }
                    if (reverseConversionList)
                        reverseConversionList->Release();
					SysFreeString(bstr);
				}
				pITfReverseConversionMgr->Release();
			}
		}
		CConfig::SetReloadReverseConversion(FALSE);
	}


}

//+---------------------------------------------------------------------------
//
// CDIME::doBeep
//
//----------------------------------------------------------------------------

void CDIME::DoBeep(BEEP_TYPE type)
{
	if (CConfig::GetDoBeep() || type == BEEP_TYPE::BEEP_ON_CANDI)
		MessageBeep(MB_OK);
	if (CConfig::GetDoBeepNotify() && type == BEEP_TYPE::BEEP_COMPOSITION_ERROR)
	{
		CStringRange notify;
		if (_pUIPresenter)
            _pUIPresenter->ShowNotifyText(&notify.Set(L"錯誤組字", 4), 0, 1000, NOTIFY_TYPE::NOTIFY_BEEP);
	}
		
}