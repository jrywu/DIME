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
#include "DIME.h"
#include "UIPresenter.h"
#include "CompositionProcessorEngine.h"
#include "KeyHandlerEditSession.h"
#include "Compartment.h"

// 0xF003, 0xF004 are the keys that the touch keyboard sends for next/previous
#define THIRDPARTY_NEXTPAGE  static_cast<WORD>(0xF003)
#define THIRDPARTY_PREVPAGE  static_cast<WORD>(0xF004)

// Because the code mostly works with VKeys, here map a WCHAR back to a VKKey for certain
// vkeys that the IME handles specially
__inline UINT VKeyFromVKPacketAndWchar(UINT vk, WCHAR wch)
{
    UINT vkRet = vk;
	
	if (LOWORD(vk) == VK_PACKET)
    {
        if (wch == L' ')
        {
            vkRet = VK_SPACE;
        }
        else if ((wch >= L'0') && (wch <= L'9'))
        {
            vkRet = static_cast<UINT>(wch);
        }
        else if ((wch >= L'a') && (wch <= L'z'))
        {
            vkRet = (UINT)(L'A') + ((UINT)(L'z') - static_cast<UINT>(wch));
        }
        else if ((wch >= L'A') && (wch <= L'Z'))
        {
            vkRet = static_cast<UINT>(wch);
        }
		
        else if (wch == THIRDPARTY_NEXTPAGE)
        {
            vkRet = VK_NEXT;
        }
        else if (wch == THIRDPARTY_PREVPAGE)
        {
            vkRet = VK_PRIOR;
        }
    }
    return vkRet;
}

//+---------------------------------------------------------------------------
//
// _IsKeyEaten
//
//----------------------------------------------------------------------------

BOOL CDIME::_IsKeyEaten(_In_ ITfContext *pContext, UINT codeIn, _Out_ UINT *pCodeOut, _Out_writes_(1) WCHAR *pwch, _Inout_opt_ _KEYSTROKE_STATE *pKeyState)
{
	debugPrint(L"CDIME::_IsKeyEaten(), codein = %d", codeIn);
    pContext;
    *pCodeOut = codeIn;


    BOOL isOpen = FALSE;
	CCompartment CompartmentKeyboardOpen(_pThreadMgr, _tfClientId, Global::DIMEGuidCompartmentIMEMode);
    CompartmentKeyboardOpen._GetCompartmentBOOL(isOpen);

    BOOL isDoubleSingleByte = FALSE;
    CCompartment CompartmentDoubleSingleByte(_pThreadMgr, _tfClientId, Global::DIMEGuidCompartmentDoubleSingleByte);
    CompartmentDoubleSingleByte._GetCompartmentBOOL(isDoubleSingleByte);

  
    if (pKeyState)
    {
        pKeyState->Category = KEYSTROKE_CATEGORY::CATEGORY_NONE;
        pKeyState->Function = KEYSTROKE_FUNCTION::FUNCTION_NONE;
    }
    if (pwch)
    {
        *pwch = L'\0';
    }

    // if the keyboard is disabled, we don't eat keys.
    // 但「空 context（遊戲／舊式 non-TSF host）」是降级路徑而非真的停用：
    // 此時仍要吃鍵走 Game Mode，讓下方英文模式守衛照常生效（英數原字直通）。
    BOOL isEmptyContext = FALSE;
    BOOL oldGameMode = _isGameMode; // 記錄切換前狀態，供下方同步清除降级組字用
    if (_IsKeyboardDisabled(&isEmptyContext))
    {
        if (!isEmptyContext)
        {
            // 真的停用鍵盤（無 focus document manager / 無 top context）：維持原行為，不吃鍵。
            _isGameMode = FALSE;
            return FALSE;
        }
        // 空 context：進入遊戲／舊式 non-TSF host 的降级輸入模式（Game Mode），繼續往下判斷吃鍵。
        _isGameMode = TRUE;
    }
    else
    {
        // 正常 TSF host（Notepad／Word／Edge）：維持原行為。
        _isGameMode = FALSE;
    }

    // 模式切換時必須同步清除降级組字狀態：
    // _isGameMode 每次按鍵都會重算，但 _isGameComposing 只有正常結尾才會清，
    // 殘留會造成「_isGameComposing = TRUE、_isGameMode = FALSE、_pComposition = nullptr」，
    // 於是所有以 _IsComposing() 當守衛的非 game 分支都會解參考 null 而当機。
    if (_isGameMode != oldGameMode && _isGameComposing)
    {
        debugPrint(L"CDIME::_IsKeyEaten() game mode changed (%d -> %d), clear game composing",
                   oldGameMode, _isGameMode);
        _isGameComposing = FALSE;
        _HideGameComposing();
        if (_pCompositionProcessorEngine != nullptr)
        {
            // 順帶清掉尚未送出的字根緩衝，避免切回一般程式時多出一串殘留字根。
            _pCompositionProcessorEngine->PurgeVirtualKey();
        }
    }

    //
    // Map virtual key to character code
    //
    BOOL isTouchKeyboardSpecialKeys = FALSE;
    WCHAR wch = ConvertVKey(codeIn);
    *pCodeOut = VKeyFromVKPacketAndWchar(codeIn, wch);
    if ((wch == THIRDPARTY_NEXTPAGE) || (wch == THIRDPARTY_PREVPAGE))
    {
        // We always eat the above soft keyboard special keys
        isTouchKeyboardSpecialKeys = TRUE;
        if (pwch)
        {
            *pwch = wch;
        }
    }

    // if the keyboard is closed, we don't eat keys, with the exception of the touch keyboard specials keys
    if (!isOpen && !isDoubleSingleByte )
    {
        return isTouchKeyboardSpecialKeys;
    }

    if (pwch)
    {
        *pwch = wch;
    }

    //
    // Get composition engine
    //
    CCompositionProcessorEngine *pCompositionProcessorEngine;
    pCompositionProcessorEngine = _pCompositionProcessorEngine;

	//
	// check if the normal composition  need the key
	//
	if (isOpen && pCompositionProcessorEngine)
	{
		//
		// The candidate or phrase list handles the keys through ITfKeyEventSink.
		//
		// eat only keys that CKeyHandlerEditSession can handles.
		//
		UINT candiCount = 0;
		INT candiSelection = -1;
		if (_pUIPresenter)
		{
			_pUIPresenter->GetCount(&candiCount);
			candiSelection = _pUIPresenter->_GetCandidateSelection();
		}

		// Issue #126: stale _candidateMode without an actual candidate window.
		// Make-phrase sets _candidateMode = PHRASE before _StartCandidateList
		// completes, leaving a window where candidate UI is not yet alive but
		// _candidateMode says PHRASE. A numpad key that hits IsKeystrokeRange
		// would then be eaten as SELECT_BY_NUMBER and crash on null _pCandidateWnd.
		// If the candidate UI is not actually present, treat as no candidate mode.
		// Do NOT reset CANDIDATE_INCREMENTAL: zero incremental candidates is a normal
		// composing state (phrase-code suffix has no short-code match). Resetting it
		// drops the VK_OEM_7 phrase handler that lives only in the INCREMENTAL branch
		// of IsVirtualKeyNeed (#132).
		if (_candidateMode != CANDIDATE_MODE::CANDIDATE_NONE &&
			_candidateMode != CANDIDATE_MODE::CANDIDATE_INCREMENTAL &&
			candiCount == 0)
		{
			debugPrint(L"_IsKeyEaten: stale _candidateMode=%d with candiCount=0, resetting to NONE",
				(int)_candidateMode);
			_candidateMode = CANDIDATE_MODE::CANDIDATE_NONE;
			_isCandidateWithWildcard = FALSE;
		}
	
		// If already in shifted english mode and wildcard char is typed, continue as shifted english
		if (_isShiftedEnglish && !_IsComposing() && pwch && (*pwch == L'*' || *pwch == L'?') &&
			(Global::ModifiersValue & (TF_MOD_LSHIFT | TF_MOD_RSHIFT | TF_MOD_SHIFT)) != 0)
		{
			debugPrint(L"_IsKeyEaten: wildcard 0x%04X blocked by _isShiftedEnglish=TRUE -> ShiftEnglish output", (UINT)*pwch);
			if (pKeyState)
			{
				pKeyState->Category = KEYSTROKE_CATEGORY::CATEGORY_COMPOSING;
				pKeyState->Function = KEYSTROKE_FUNCTION::FUNCTION_SHIFT_ENGLISH_INPUT;
			}
			return TRUE;
		}

		// If pending wildcard composition and Shift still held:
		// Only allow wildcard chars through to composition; block everything else.
		// Shifted keys are not radicals — user must release Shift to type radicals.
		// Flag is cleared only when Shift is released (in OnKeyDown).
		if (_pendingWildcardInput &&
			(Global::ModifiersValue & (TF_MOD_LSHIFT | TF_MOD_RSHIFT | TF_MOD_SHIFT)) != 0)
		{
			BOOL isValidWildcard = pwch && pCompositionProcessorEngine->IsWildcardChar(*pwch) &&
				!(Global::imeMode == IME_MODE::IME_MODE_PHONETIC && *pwch == L'*');
			if (!isValidWildcard)
				return TRUE;  // eat and ignore non-wildcard keys
		}

		// Associated phrase showing + Shift held with non-digit printable char:
		// Dismiss phrase and handle as Shift English (with CapsLock conversion).
		// Must be before IsVirtualKeyNeed, which would misroute radical keys as composition input.
		if (_candidateMode == CANDIDATE_MODE::CANDIDATE_PHRASE &&
			(Global::ModifiersValue & (TF_MOD_LSHIFT | TF_MOD_RSHIFT | TF_MOD_SHIFT)) != 0 &&
			pwch && *pwch && iswprint(*pwch) && *pwch != L' ' &&
			!(*pCodeOut >= '0' && *pCodeOut <= '9'))  // digits are selkeys
		{
			if (pKeyState)
			{
				pKeyState->Category = KEYSTROKE_CATEGORY::CATEGORY_COMPOSING;
				pKeyState->Function = KEYSTROKE_FUNCTION::FUNCTION_SHIFT_ENGLISH_INPUT;
			}
			return TRUE;
		}

		if (pCompositionProcessorEngine->IsVirtualKeyNeed(*pCodeOut, pwch, _IsComposing(), _candidateMode, _isCandidateWithWildcard, candiCount, candiSelection, pKeyState))
        {
            return TRUE;
		}
    }

    

    //
    // Double/Single byte
    //
    if (isDoubleSingleByte && pCompositionProcessorEngine && pCompositionProcessorEngine->IsDoubleSingleByte(wch))
    {
        if (_candidateMode == CANDIDATE_MODE::CANDIDATE_NONE)
        {
            if (pKeyState)
            {
                pKeyState->Category = KEYSTROKE_CATEGORY::CATEGORY_COMPOSING;
                pKeyState->Function = KEYSTROKE_FUNCTION::FUNCTION_DOUBLE_SINGLE_BYTE;
            }
            return TRUE;
        }
    }

    return isTouchKeyboardSpecialKeys;
}

//+---------------------------------------------------------------------------
//
// ConvertVKey
//
//----------------------------------------------------------------------------

WCHAR CDIME::ConvertVKey(UINT code)
{
    //
    // Map virtual key to scan code
    //
    UINT scanCode = 0;
    scanCode = MapVirtualKey(code, 0);

    //
    // Keyboard state
    //
    BYTE abKbdState[256] = {'\0'};
    if (!GetKeyboardState(abKbdState))
    {
        return 0;
    }

    //
    // Map virtual key to character code
    //
    WCHAR wch = '\0';
    if (ToUnicode(code, scanCode, abKbdState, &wch, 1, 0) == 1)
    {
        return wch;
    }

    return 0;
}

//+---------------------------------------------------------------------------
//
// _IsKeyboardDisabled
//
//----------------------------------------------------------------------------

BOOL CDIME::_IsKeyboardDisabled(_Out_opt_ BOOL* pIsEmptyContext)
{
    ITfDocumentMgr* pDocMgrFocus = nullptr;
    ITfContext* pContext = nullptr;
    BOOL isDisabled = FALSE;
    BOOL isEmptyContext = FALSE;

    if (pIsEmptyContext)
    {
        *pIsEmptyContext = FALSE;
    }

    if ((_pThreadMgr && _pThreadMgr->GetFocus(&pDocMgrFocus) != S_OK) ||
        (pDocMgrFocus == nullptr))
    {
        // if there is no focus document manager object, the keyboard 
        // is disabled.
        isDisabled = TRUE;
    }
    else if ((pDocMgrFocus && pDocMgrFocus->GetTop(&pContext) != S_OK) ||
        (pContext == nullptr))
    {
        // if there is no context object, the keyboard is disabled.
        isDisabled = TRUE;
    }
    else
    {
        CCompartment CompartmentKeyboardDisabled(_pThreadMgr, _tfClientId, GUID_COMPARTMENT_KEYBOARD_DISABLED);
        CompartmentKeyboardDisabled._GetCompartmentBOOL(isDisabled);

        // 上游 SampleIME 同型行為：empty context 旗標無條件覆蓋 isDisabled，
        // 這裡維持最終語意不變（不回退）。若 empty context 為 TRUE，
        // 用 out 參數告知呼叫端「停用原因是空 text store」而非真的停用。
        CCompartment CompartmentEmptyContext(_pThreadMgr, _tfClientId, GUID_COMPARTMENT_EMPTYCONTEXT);
        CompartmentEmptyContext._GetCompartmentBOOL(isDisabled);
        if (isDisabled)
        {
            // isDisabled 被 EMPTYCONTEXT 覆蓋為 TRUE：代表 host 沒有可用的 text store，
            // 這正是遊戲／舊式 non-TSF host 的降级路徑。
            isEmptyContext = TRUE;
        }
    }

    if (pContext)
    {
        pContext->Release();
    }

    if (pDocMgrFocus)
    {
        pDocMgrFocus->Release();
    }

	if (pIsEmptyContext)
	{
		*pIsEmptyContext = isEmptyContext;
	}

	debugPrint(L" CDIME::_IsKeyboardDisabled(), isDisabled = %d, isEmptyContext = %d", isDisabled, isEmptyContext);

    return isDisabled;
}

//+---------------------------------------------------------------------------
//
// ITfKeyEventSink::OnSetFocus
//
// Called by the system whenever this service gets the keystroke device focus.
//----------------------------------------------------------------------------

STDAPI CDIME::OnSetFocus(BOOL fForeground)
{
	fForeground;

    return S_OK;
}

//+---------------------------------------------------------------------------
//
// ITfKeyEventSink::OnTestKeyDown
//
// Called by the system to query this service wants a potential keystroke.
//----------------------------------------------------------------------------

STDAPI CDIME::OnTestKeyDown(ITfContext *pContext, WPARAM wParam, LPARAM lParam, BOOL *pIsEaten)
 {
	debugPrint(L"OnTestKeyDown: vk=0x%02X _isShiftedEnglish=%d _pendingWildcard=%d", (UINT)wParam, _isShiftedEnglish, _pendingWildcardInput);
    Global::UpdateModifiers(wParam, lParam);

    // Windows 10: OnKeyDown and OnKeyUp are NEVER called for VK_SHIFT when the IME did not
    // eat the key — only OnTestKeyDown fires.  Detect a *fresh* Shift press by checking
    // lParam bit 30 (previous key-state: 0 = key was up, 1 = was already down / auto-repeat).
    // A fresh press means the user released and re-pressed Shift, ending the Shift gesture;
    // clear _isShiftedEnglish so that the subsequent Shift+wildcard enters composition.
    if (wParam == VK_SHIFT && _isShiftedEnglish && !(lParam & 0x40000000))
    {
        debugPrint(L"OnTestKeyDown: fresh VK_SHIFT press detected, clearing _isShiftedEnglish and _pendingWildcardInput");
        _isShiftedEnglish = FALSE;
        _pendingWildcardInput = FALSE;
    }

	_KEYSTROKE_STATE KeystrokeState = { KEYSTROKE_CATEGORY::CATEGORY_NONE, KEYSTROKE_FUNCTION::FUNCTION_NONE };
    WCHAR wch = '\0';
    UINT code = 0;

	
	if (_pUIPresenter)
	{
		_pUIPresenter->ClearNotify();
		showChnEngNotify(_isChinese, 3000);
	}


    *pIsEaten = _IsKeyEaten(pContext, (UINT)wParam, &code, &wch, &KeystrokeState);

    if (KeystrokeState.Category == KEYSTROKE_CATEGORY::CATEGORY_INVOKE_COMPOSITION_EDIT_SESSION)
    {
        //
        // Invoke key handler edit session
        //
        KeystrokeState.Category = KEYSTROKE_CATEGORY::CATEGORY_COMPOSING;
        _InvokeKeyHandler(pContext, code, wch, (DWORD)lParam, KeystrokeState);
    }
	else if (!*pIsEaten
        && KeystrokeState.Category == KEYSTROKE_CATEGORY::CATEGORY_CANDIDATE
        && KeystrokeState.Function == KEYSTROKE_FUNCTION::FUNCTION_CANCEL) //cancel associated phrase with anykey.
	{
		_InvokeKeyHandler(pContext, code, wch, (DWORD)lParam, KeystrokeState);
	}
    return S_OK;
}

//+---------------------------------------------------------------------------
//
// ITfKeyEventSink::OnKeyDown
//
// Called by the system to offer this service a keystroke.  If *pIsEaten == TRUE
// on exit, the application will not handle the keystroke.
//----------------------------------------------------------------------------

STDAPI CDIME::OnKeyDown(ITfContext *pContext, WPARAM wParam, LPARAM lParam, BOOL *pIsEaten)
{
	debugPrint(L"OnKeyDown: vk=0x%02X _isShiftedEnglish=%d _pendingWildcard=%d", (UINT)wParam, _isShiftedEnglish, _pendingWildcardInput);
    Global::UpdateModifiers(wParam, lParam);
   
	_KEYSTROKE_STATE KeystrokeState = { KEYSTROKE_CATEGORY::CATEGORY_NONE, KEYSTROKE_FUNCTION::FUNCTION_NONE };
    WCHAR wch = '\0';
    UINT code = 0;

	if (_pUIPresenter)
	{
		_pUIPresenter->ClearNotify();
		showChnEngNotify(_isChinese, 3000);
	}

    *pIsEaten = _IsKeyEaten(pContext, (UINT)wParam, &code, &wch, &KeystrokeState);

    if (*pIsEaten)
    {
		debugPrint(L" CDIME::OnKeyDown() eating the key");
	
        bool needInvokeKeyHandler = true;
        //
        // Invoke key handler edit session
        //
        if (code == VK_ESCAPE &&
            !(_candidateMode == CANDIDATE_MODE::CANDIDATE_PHRASE &&
              KeystrokeState.Category == KEYSTROKE_CATEGORY::CATEGORY_CANDIDATE &&
              KeystrokeState.Function == KEYSTROKE_FUNCTION::FUNCTION_CANCEL))
        {
            KeystrokeState.Category = KEYSTROKE_CATEGORY::CATEGORY_COMPOSING;
        }

        // Always eat THIRDPARTY_NEXTPAGE and THIRDPARTY_PREVPAGE keys, but don't always process them.
        if ((wch == THIRDPARTY_NEXTPAGE) || (wch == THIRDPARTY_PREVPAGE))
        {
            needInvokeKeyHandler = !((KeystrokeState.Category == KEYSTROKE_CATEGORY::CATEGORY_NONE) 
                && (KeystrokeState.Function == KEYSTROKE_FUNCTION::FUNCTION_NONE));
        }

        if (needInvokeKeyHandler)
        {
            _InvokeKeyHandler(pContext, code, wch, (DWORD)lParam, KeystrokeState);
        }
    }
    else if (KeystrokeState.Category == KEYSTROKE_CATEGORY::CATEGORY_INVOKE_COMPOSITION_EDIT_SESSION)
    {
        // Invoke key handler edit session
        KeystrokeState.Category = KEYSTROKE_CATEGORY::CATEGORY_COMPOSING;
        _InvokeKeyHandler(pContext, code, wch, (DWORD)lParam, KeystrokeState);
    }

    // Track shifted english mode for wildcard key handling
    // §5 fix: preserve _isShiftedEnglish across Shift+Backspace (VK_BACK with Shift held)
    // so that Shift+A, Shift+Backspace, Shift+* still treats * as Shift English.
    // VK_SHIFT key-down (Shift re-press after release) correctly clears the flag
    // because code == VK_SHIFT != VK_BACK.
    if (KeystrokeState.Function == KEYSTROKE_FUNCTION::FUNCTION_SHIFT_ENGLISH_INPUT)
        _isShiftedEnglish = TRUE;
    else if (code != VK_BACK ||
             !(Global::ModifiersValue & (TF_MOD_LSHIFT | TF_MOD_RSHIFT | TF_MOD_SHIFT)))
        _isShiftedEnglish = FALSE;
    debugPrint(L"OnKeyDown end: vk=0x%02X eaten=%d func=%d _isShiftedEnglish=%d _pendingWildcard=%d", (UINT)wParam, *pIsEaten, (int)KeystrokeState.Function, _isShiftedEnglish, _pendingWildcardInput);

    // Track pending wildcard: set when wildcard FUNCTION_INPUT queued with Shift held,
    // persist while Shift is held (non-radical keys are ignored, not Shift English),
    // clear when Shift is released or composition actually starts (_IsKeyEaten clears it)
    if (KeystrokeState.Function == KEYSTROKE_FUNCTION::FUNCTION_INPUT &&
        !_isShiftedEnglish &&
        (Global::ModifiersValue & (TF_MOD_LSHIFT | TF_MOD_RSHIFT | TF_MOD_SHIFT)) != 0 &&
        wch && (wch == L'*' || wch == L'?'))
        _pendingWildcardInput = TRUE;
    else if (!(Global::ModifiersValue & (TF_MOD_LSHIFT | TF_MOD_RSHIFT | TF_MOD_SHIFT)))
        _pendingWildcardInput = FALSE;

    return S_OK;
}

//+---------------------------------------------------------------------------
//
// ITfKeyEventSink::OnTestKeyUp
//
// Called by the system to query this service wants a potential keystroke.
//----------------------------------------------------------------------------

STDAPI CDIME::OnTestKeyUp(ITfContext *pContext, WPARAM wParam, LPARAM lParam, BOOL *pIsEaten)
{
	debugPrint(L" CDIME::OnTestKeyUp()");
    if (pIsEaten == nullptr)
    {
        return E_INVALIDARG;
    }

    Global::UpdateModifiers(wParam, lParam);

    WCHAR wch = '\0';
    UINT code = 0;

    *pIsEaten = _IsKeyEaten(pContext, (UINT)wParam, &code, &wch, NULL);

    return S_OK;
}

//+---------------------------------------------------------------------------
//
// ITfKeyEventSink::OnKeyUp
//
// Called by the system to offer this service a keystroke.  If *pIsEaten == TRUE
// on exit, the application will not handle the keystroke.
//----------------------------------------------------------------------------

STDAPI CDIME::OnKeyUp(ITfContext *pContext, WPARAM wParam, LPARAM lParam, BOOL *pIsEaten)
{
	debugPrint(L"OnKeyUp: vk=0x%02X _isShiftedEnglish=%d _pendingWildcard=%d", (UINT)wParam, _isShiftedEnglish, _pendingWildcardInput);
    Global::UpdateModifiers(wParam, lParam);

    // Defense in depth: clear flags when Shift key-up is received.
    // NOTE: On Windows 10, OnKeyUp(VK_SHIFT) is also never called (TSF drops both
    // OnKeyDown and OnKeyUp for non-eaten keys).  The primary fix is in OnTestKeyDown
    // via the lParam bit-30 fresh-press detection.  This block handles any platform
    // where OnKeyUp(VK_SHIFT) does fire (e.g., future TSF changes or other edge cases).
    if (wParam == VK_SHIFT && _isShiftedEnglish)
    {
        debugPrint(L"OnKeyUp: VK_SHIFT released, clearing _isShiftedEnglish and _pendingWildcardInput");
        _isShiftedEnglish = FALSE;
        _pendingWildcardInput = FALSE;
    }

    WCHAR wch = '\0';
    UINT code = 0;

    *pIsEaten = _IsKeyEaten(pContext, (UINT)wParam, &code, &wch, NULL);

    return S_OK;
}

//+---------------------------------------------------------------------------
//
// ITfKeyEventSink::OnPreservedKey
//
// Called when a hotkey (registered by us, or by the system) is typed.
//----------------------------------------------------------------------------

STDAPI CDIME::OnPreservedKey(ITfContext *pContext, REFGUID rguid, BOOL *pIsEaten)
{
	pContext;
	debugPrint(L" CDIME::OnPreservedKey()");
	
    CCompositionProcessorEngine *pCompositionProcessorEngine;
    pCompositionProcessorEngine = _pCompositionProcessorEngine;

	if(pCompositionProcessorEngine)
		pCompositionProcessorEngine->OnPreservedKey(rguid, pIsEaten, _GetThreadMgr(), _GetClientId());

    return S_OK;
}

//+---------------------------------------------------------------------------
//
// _InitKeyEventSink
//
// Advise a keystroke sink.
//----------------------------------------------------------------------------

BOOL CDIME::_InitKeyEventSink()
{
	debugPrint(L"CDIME::_InitKeyEventSink()");
    ITfKeystrokeMgr* pKeystrokeMgr = nullptr;
    HRESULT hr = S_OK;

    if ( (_pThreadMgr && FAILED(_pThreadMgr->QueryInterface(IID_ITfKeystrokeMgr, (void **)&pKeystrokeMgr)) )|| pKeystrokeMgr==nullptr )
    {
		debugPrint(L"CDIME::_InitKeyEventSink() failed");
        return FALSE;
    }

    hr = pKeystrokeMgr->AdviseKeyEventSink(_tfClientId, (ITfKeyEventSink *)this, TRUE);

    pKeystrokeMgr->Release();

    return (hr == S_OK);
}

//+---------------------------------------------------------------------------
//
// _UninitKeyEventSink
//
// Unadvise a keystroke sink.  Assumes we have advised one already.
//----------------------------------------------------------------------------

void CDIME::_UninitKeyEventSink()
{
	debugPrint(L"CDIME::_UninitKeyEventSink()");
    ITfKeystrokeMgr* pKeystrokeMgr = nullptr;

    if ( ( _pThreadMgr && FAILED(_pThreadMgr->QueryInterface(IID_ITfKeystrokeMgr, (void **)&pKeystrokeMgr))) || pKeystrokeMgr == nullptr)
    {
		debugPrint(L"CDIME::_UninitKeyEventSink() failed");
        return;
    }

    pKeystrokeMgr->UnadviseKeyEventSink(_tfClientId);

    pKeystrokeMgr->Release();
}
