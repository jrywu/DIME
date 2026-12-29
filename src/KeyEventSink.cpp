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
#include "SmartSelection.h"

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
	debugPrint(L"CDIME::_IsKeyEaten()");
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

    if (!_ReadKeyboardState(pContext, isOpen, isOpen || isDoubleSingleByte))
    {
        return FALSE;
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
        // 尚未組字時，先套用外部修改的注音設定，再判斷標點鍵是否由輸入法處理。
        if (Global::imeMode == IME_MODE::IME_MODE_PHONETIC && !_IsComposing() &&
            _candidateMode == CANDIDATE_MODE::CANDIDATE_NONE && wch < 128 && iswpunct(wch) &&
            CConfig::LoadConfig(Global::imeMode))
            _LoadConfig(FALSE, Global::imeMode);
#ifdef DIME_TWO_CODE
        // 二碼模式的第一個按鍵就使用不同的規則，所以判斷按鍵前先讀取設定。
        if (Global::imeMode == IME_MODE::IME_MODE_DAYI && !_IsComposing() &&
            _candidateMode == CANDIDATE_MODE::CANDIDATE_NONE && wch >= L' ' && wch < 127 &&
            CConfig::LoadConfig(Global::imeMode))
        {
            _LoadConfig(FALSE, Global::imeMode);
            pCompositionProcessorEngine->SetupConfiguration(Global::imeMode);
            pCompositionProcessorEngine->SetupKeystroke(Global::imeMode);
            pCompositionProcessorEngine->SetupCandidateListRange(Global::imeMode);
        }
#endif

		//
		// The candidate or phrase list handles the keys through ITfKeyEventSink.
		//
		// eat only keys that CKeyHandlerEditSession can handles.
		//
		UINT candiCount = 0, wordCount = 0; // The emoji do not change the keys, so the rules for the keys use the number of words.
		INT candiSelection = -1;
		if (_pUIPresenter)
		{
			_pUIPresenter->GetCount(&candiCount);
			wordCount = _pUIPresenter->_GetWordCount();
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
	
		// 二碼模式的按鍵不經過全碼模式的規則。不處理的按鍵只套用全形設定。
		bool twoKey = false;
#ifdef DIME_TWO_CODE
		twoKey = _UsesTwoKeys();
		if (twoKey && _TakesTwoKey(*pCodeOut, wch))
		{
			if (pKeyState)
			{
				pKeyState->Category = KEYSTROKE_CATEGORY::CATEGORY_COMPOSING;
				pKeyState->Function = KEYSTROKE_FUNCTION::FUNCTION_DAYI_TWO_KEY;
			}
			return TRUE;
		}
#endif

		// If already in shifted english mode and wildcard char is typed, continue as shifted english
		if (!twoKey && _isShiftedEnglish && !_IsComposing() && pwch && (*pwch == L'*' || *pwch == L'?') &&
			(Global::ModifiersValue & (TF_MOD_LSHIFT | TF_MOD_RSHIFT | TF_MOD_SHIFT)) != 0)
		{
			debugPrint(L"_IsKeyEaten: wildcard blocked by _isShiftedEnglish=TRUE -> ShiftEnglish output");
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
		if (!twoKey && _pendingWildcardInput &&
			(Global::ModifiersValue & (TF_MOD_LSHIFT | TF_MOD_RSHIFT | TF_MOD_SHIFT)) != 0)
		{
			BOOL isValidWildcard = pwch && pCompositionProcessorEngine->IsWildcardChar(*pwch) &&
				!(Global::imeMode == IME_MODE::IME_MODE_PHONETIC && *pwch == L'*');
			if (!isValidWildcard)
				return TRUE;  // eat and ignore non-wildcard keys
		}

		if (!twoKey && pCompositionProcessorEngine->IsVirtualKeyNeed(*pCodeOut, pwch, _IsComposing(), _candidateMode, _isCandidateWithWildcard, wordCount, candiSelection, pKeyState,
            _pUIPresenter && _pUIPresenter->InlinePreview(),
            _pUIPresenter && _pUIPresenter->IsCandidateGridExpanded()))
        {
            return TRUE;
		}
        // Dismiss the list even when the application handles the key.
        if (_candidateMode == CANDIDATE_MODE::CANDIDATE_PHRASE && *pCodeOut != VK_SHIFT && pKeyState)
        {
            pKeyState->Category = KEYSTROKE_CATEGORY::CATEGORY_CANDIDATE;
            pKeyState->Function = KEYSTROKE_FUNCTION::FUNCTION_CANCEL;
        }
    }

    //
    // Double/Single byte
    //
    if (isDoubleSingleByte && pCompositionProcessorEngine && pCompositionProcessorEngine->IsDoubleSingleByte(wch))
    {
        if (_candidateMode == CANDIDATE_MODE::CANDIDATE_NONE ||
            _candidateMode == CANDIDATE_MODE::CANDIDATE_PHRASE)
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
// Read the two TSF flags independently. An unset compartment returns S_FALSE.
//----------------------------------------------------------------------------

BOOL CDIME::_ReadContextFlags(ITfContext* context, BOOL& disabled, BOOL& empty)
{
    if (!context) return FALSE;
    CCompartment keyboard(context, _tfClientId, GUID_COMPARTMENT_KEYBOARD_DISABLED);
    CCompartment store(context, _tfClientId, GUID_COMPARTMENT_EMPTYCONTEXT);
    return SUCCEEDED(keyboard._GetCompartmentBOOL(disabled)) &&
           SUCCEEDED(store._GetCompartmentBOOL(empty));
}

// 滑鼠和保留鍵未經一般按鍵檢查。只向原本取得焦點的可寫入視窗送字。
HRESULT CDIME::_InvokeGameKey(ITfContext* context, UINT code, WCHAR ch, _KEYSTROKE_STATE state)
{
    const HWND target = _gameTarget;
    if (!_isGameMode || !target || GetFocus() != target || !context || !_pThreadMgr) return S_FALSE;
    BOOL open = FALSE;
    CCompartment mode(_pThreadMgr, _tfClientId, Global::DIMEGuidCompartmentIMEMode);
    if (mode._GetCompartmentBOOL(open) != S_OK || !open ||
        !_ReadKeyboardState(context, open, TRUE, true) || !_isGameMode || _gameTarget != target ||
        GetFocus() != target) return S_FALSE;
    return _InvokeKeyHandler(context, code, ch, 0, state);
}

BOOL CDIME::_ReadKeyboardState(ITfContext* keyContext, BOOL isOpen, BOOL converts, bool requireScope)
{
    ITfDocumentMgr* focus = nullptr;
    ITfContext* context = nullptr;
    BOOL disabled = FALSE;
    BOOL empty = FALSE;
    HWND target = nullptr;
    BOOL valid = _pThreadMgr && _pThreadMgr->GetFocus(&focus) == S_OK && focus &&
        focus->GetTop(&context) == S_OK && _ReadContextFlags(context, disabled, empty);

    // The keys of a password field go to the application. A composition can only start in another field.
    if (valid && converts && !_pComposition && _IsPasswordField(context, requireScope))
    {
        valid = FALSE;
        // The mode notification of this key also stays hidden.
        if (_pUIPresenter) _pUIPresenter->ClearNotify();
    }

    // Only an empty context can use the fallback. Keep normal TSF input independent of HWNDs.
    if (valid && empty && isOpen && !_IsSecureMode() && context == keyContext)
    {
        TF_STATUS status = {};
        GUITHREADINFO info = {};
        info.cbSize = sizeof(info);
        HWND window = GetFocus();
        if (window && GetGUIThreadInfo(0, &info) && info.hwndFocus == window &&
            GetWindowThreadProcessId(window, nullptr) == GetCurrentThreadId() &&
            context->GetStatus(&status) == S_OK && !(status.dwDynamicFlags & TF_SD_READONLY))
        {
            target = window;
        }
    }
    // Record why a key goes to the application. A diagnostic log needs these values.
    debugPrint(L"CDIME::_ReadKeyboardState() valid = %d, disabled = %d, empty = %d, isOpen = %d, target = %p",
        valid, disabled, empty, isOpen, target);
    if (context) context->Release();
    if (focus) focus->Release();
    if (!valid)
    {
        _LeaveGameMode();
        return FALSE;
    }
    return _ApplyKeyboardState(disabled, empty, target);
}

BOOL CDIME::_ApplyKeyboardState(BOOL disabled, BOOL empty, HWND target)
{
    if (!empty)
    {
        _LeaveGameMode();
        return !disabled;
    }

    // The empty text store can also set KEYBOARD_DISABLED. Never borrow a TSF buffer.
    if (_isGameMode && _gameTarget != target) _LeaveGameMode();
    if (!target || _pComposition || (!_isGameMode &&
        (_candidateMode != CANDIDATE_MODE::CANDIDATE_NONE ||
         (_pCompositionProcessorEngine && _pCompositionProcessorEngine->GetVirtualKeyLength()))))
    {
        _LeaveGameMode();
        return FALSE;
    }
    _gameTarget = target;
    _isGameMode = TRUE;
    return TRUE;
}

void CDIME::_LeaveGameMode()
{
    if (!_isGameMode && !_isGameComposing) return;
    _isGameMode = FALSE;
    _isGameComposing = FALSE;
    _gameQueued = 0;
    _gameTarget = nullptr;
    _HideGameComposing();
    if (!_pComposition) _DeleteCandidateList(TRUE, nullptr);
}

//+---------------------------------------------------------------------------
//
// ITfKeyEventSink::OnSetFocus
//
// Called by the system whenever this service gets the keystroke device focus.
//----------------------------------------------------------------------------

STDAPI CDIME::OnSetFocus(BOOL fForeground)
try
{
    if (!fForeground)
    {
        _ResetCommitState();
        _LeaveGameMode();
    }
    return S_OK;
}
CATCH_AT_COM_BORDER

// 滾輪在文件邊界也會中斷輸入。只記錄事件次序，不保留滑鼠位置或輸入法物件。
thread_local unsigned CDIME::_mouseSequence = 0;

void CDIME::_ObserveCommitMouse(WPARAM message)
{
    switch (message)
    {
    case WM_MOUSEWHEEL: case WM_MOUSEHWHEEL:
    case WM_LBUTTONDOWN: case WM_MBUTTONDOWN: case WM_RBUTTONDOWN: case WM_XBUTTONDOWN:
    case WM_NCLBUTTONDOWN: case WM_NCMBUTTONDOWN: case WM_NCRBUTTONDOWN: case WM_NCXBUTTONDOWN:
        ++_mouseSequence;
    }
}

LRESULT CALLBACK CDIME::_PreviousCommitMouse(int code, WPARAM message, LPARAM data)
{
    if (code == HC_ACTION) _ObserveCommitMouse(message);
    return CallNextHookEx(nullptr, code, message, data);
}

bool CDIME::_WatchCommitMouse()
{
    if (!_commitHook)
    {
        _commitMouseSequence = _mouseSequence;
        _commitHook = SetWindowsHookExW(WH_MOUSE, _PreviousCommitMouse, nullptr, GetCurrentThreadId());
    }
    return _commitHook && _commitMouseSequence == _mouseSequence;
}

void CDIME::_ResetCommitState()
{
    _compositionPrefix = {};
    _previousCommit = {};
    _nextWords.reset();
    _ClearAutoSpace();
}

void CDIME::_ClearAutoSpace()
{
    _autoSpaceContext = nullptr;
    _awaitingCommitEdit = false;
    _ReleaseIdleMouseHook();
}

void CDIME::_ForgetPreviousCommit()
{
    _previousCommit = {};
    _ReleaseIdleMouseHook();
}

void CDIME::_ReleaseIdleMouseHook()
{
    // 預選與四碼上字共用監聽。兩者都不再需要時才解除。
    if (_commitHook && !_autoSpaceContext && !_previousCommit.length)
    {
        UnhookWindowsHookEx(_commitHook);
        _commitHook = nullptr;
    }
}

void CDIME::_CheckCommitBoundary(WPARAM key)
{
    if (_previousCommit.length && (_commitMouseSequence != _mouseSequence ||
        key == VK_RETURN || key == VK_TAB || key == VK_PRIOR || key == VK_NEXT))
        _ForgetPreviousCommit();
}

bool CDIME::_SkipAutoSpace(ITfContext* context, WPARAM key, LPARAM, bool test)
{
    if (!_autoSpaceContext) return false;
    const bool skip = key == VK_SPACE && context == _autoSpaceContext && _commitMouseSequence == _mouseSequence &&
        (CConfig::FourCodeMode(Global::imeMode) || CConfig::FullCodeMode(Global::imeMode)) && _isChinese &&
        !((GetKeyState(VK_SHIFT) | GetKeyState(VK_CONTROL) | GetKeyState(VK_MENU) |
           GetKeyState(VK_LWIN) | GetKeyState(VK_RWIN)) & 0x8000);
    if (!test || !skip) _ClearAutoSpace();
    // 略過的空白鍵只關閉聯想清單。不要要求寫入作業，以免編輯通知清除上一字。
    if (skip && !test && _candidateMode == CANDIDATE_MODE::CANDIDATE_PHRASE && !_IsComposing())
        _DeleteCandidateList(TRUE, context);
    return skip;
}

// 應用程式自行處理的按鍵只需關閉上字後的聯想清單。直接關閉，不要求編輯工作階段。
// 在 Windows 11 記事本中，按鍵測試階段要求的編輯工作階段不會關閉清單。
bool CDIME::_DismissPhraseForPassedKey(ITfContext* context, BOOL eaten, const _KEYSTROKE_STATE& state)
{
    if (eaten || state.Function != KEYSTROKE_FUNCTION::FUNCTION_CANCEL ||
        _candidateMode != CANDIDATE_MODE::CANDIDATE_PHRASE || _IsComposing()) return false;
    _DeleteCandidateList(TRUE, context);
    return true;
}

//+---------------------------------------------------------------------------
//
// ITfKeyEventSink::OnTestKeyDown
//
// Called by the system to query this service wants a potential keystroke.
//----------------------------------------------------------------------------

STDAPI CDIME::OnTestKeyDown(ITfContext *pContext, WPARAM wParam, LPARAM lParam, BOOL *pIsEaten)
try
 {
    const Smart::KeyBudget budget;
	debugPrint(L"OnTestKeyDown: _isShiftedEnglish=%d _pendingWildcard=%d", _isShiftedEnglish, _pendingWildcardInput);
    _CheckCommitBoundary(wParam);
    Global::UpdateModifiers(wParam, lParam);
    if (_previousCommit.length && (!_previousCommit.anchored || pContext != _previousCommit.context ||
        !_isChinese || (GetKeyState(VK_CONTROL) & 0x8000) || (GetKeyState(VK_MENU) & 0x8000) ||
        (GetKeyState(VK_LWIN) & 0x8000) || (GetKeyState(VK_RWIN) & 0x8000)))
        _ForgetPreviousCommit();
    if (_SkipAutoSpace(pContext, wParam, lParam, true))
    {
        *pIsEaten = TRUE;
        return S_OK;
    }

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

    // 其他程式可以在焦點不變時修改設定。先讀取設定，中英提示才會使用新的值。
    if (wParam == VK_SHIFT && !(lParam & 0x40000000) && !_IsComposing() && _candidateMode == CANDIDATE_MODE::CANDIDATE_NONE)
        _LoadConfig();

	_KEYSTROKE_STATE KeystrokeState = { KEYSTROKE_CATEGORY::CATEGORY_NONE, KEYSTROKE_FUNCTION::FUNCTION_NONE };
    WCHAR wch = '\0';
    UINT code = 0;

	
	if (_pUIPresenter)
	{
		_pUIPresenter->ClearNotify();
		showChnEngNotify(_isChinese, 3000);
	}


    *pIsEaten = _IsKeyEaten(pContext, (UINT)wParam, &code, &wch, &KeystrokeState);

    if (_previousCommit.length && (!*pIsEaten || KeystrokeState.Function != KEYSTROKE_FUNCTION::FUNCTION_INPUT))
        _ForgetPreviousCommit();

    if (_DismissPhraseForPassedKey(pContext, *pIsEaten, KeystrokeState))
        return S_OK;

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
    _EndTextBeforeKey(wParam, *pIsEaten);
    return S_OK;
}
CATCH_AT_COM_BORDER

//+---------------------------------------------------------------------------
//
// ITfKeyEventSink::OnKeyDown
//
// Called by the system to offer this service a keystroke.  If *pIsEaten == TRUE
// on exit, the application will not handle the keystroke.
//----------------------------------------------------------------------------

STDAPI CDIME::OnKeyDown(ITfContext *pContext, WPARAM wParam, LPARAM lParam, BOOL *pIsEaten)
try
{
    const Smart::KeyBudget budget;
	debugPrint(L"OnKeyDown: _isShiftedEnglish=%d _pendingWildcard=%d", _isShiftedEnglish, _pendingWildcardInput);
    _CheckCommitBoundary(wParam);
    Global::UpdateModifiers(wParam, lParam);
    if (_SkipAutoSpace(pContext, wParam, lParam, false))
    {
        *pIsEaten = TRUE;
        return S_OK;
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

    if (*pIsEaten)
    {
		debugPrint(L" CDIME::OnKeyDown() eating the key");
	
        bool needInvokeKeyHandler = true;
        //
        // Invoke key handler edit session
        //
        if (code == VK_ESCAPE && _pUIPresenter && _pUIPresenter->CollapseCandidateGrid())
            return S_OK;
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
            _InvokeKeyHandler(pContext, code, wch, (DWORD)lParam, KeystrokeState, pIsEaten);
            if (!*pIsEaten) return S_OK;
            _ShowTableNotice();
        }
    }
    else if (_DismissPhraseForPassedKey(pContext, *pIsEaten, KeystrokeState))
    {
        // 應用程式未先測試按鍵時，在此關閉聯想清單。
    }
    else if (KeystrokeState.Category == KEYSTROKE_CATEGORY::CATEGORY_INVOKE_COMPOSITION_EDIT_SESSION)
    {
        // Invoke key handler edit session
        KeystrokeState.Category = KEYSTROKE_CATEGORY::CATEGORY_COMPOSING;
        _InvokeKeyHandler(pContext, code, wch, (DWORD)lParam, KeystrokeState);
    }

    // The application did not test the key first.
    _EndTextBeforeKey(wParam, *pIsEaten);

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
    debugPrint(L"OnKeyDown end: eaten=%d func=%d _isShiftedEnglish=%d _pendingWildcard=%d", *pIsEaten, (int)KeystrokeState.Function, _isShiftedEnglish, _pendingWildcardInput);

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
CATCH_AT_COM_BORDER

//+---------------------------------------------------------------------------
//
// ITfKeyEventSink::OnTestKeyUp
//
// Called by the system to query this service wants a potential keystroke.
//----------------------------------------------------------------------------

STDAPI CDIME::OnTestKeyUp(ITfContext *pContext, WPARAM wParam, LPARAM lParam, BOOL *pIsEaten)
try
{
	debugPrint(L" CDIME::OnTestKeyUp()");
    if (pIsEaten == nullptr)
    {
        return E_INVALIDARG;
    }

    Global::UpdateModifiers(wParam, lParam);

    WCHAR wch = '\0';
    UINT code = 0;

    // 應用程式處理上字後，才可取得新的游標位置。
    if (_previousCommit.length && !_previousCommit.anchored)
    {
        GUITHREADINFO gui = { sizeof(gui) };
        if (pContext == _previousCommit.context && GetGUIThreadInfo(GetCurrentThreadId(), &gui) &&
            gui.hwndFocus == _previousCommit.focus && gui.hwndCaret == gui.hwndFocus && gui.hwndCaret)
        {
            _previousCommit.caret = gui.rcCaret;
            if (_WatchCommitMouse()) _previousCommit.anchored = true;
            else _ForgetPreviousCommit();
        }
        else _ForgetPreviousCommit();
    }
    *pIsEaten = _IsKeyEaten(pContext, (UINT)wParam, &code, &wch, NULL);

    return S_OK;
}
CATCH_AT_COM_BORDER

//+---------------------------------------------------------------------------
//
// ITfKeyEventSink::OnKeyUp
//
// Called by the system to offer this service a keystroke.  If *pIsEaten == TRUE
// on exit, the application will not handle the keystroke.
//----------------------------------------------------------------------------

STDAPI CDIME::OnKeyUp(ITfContext *pContext, WPARAM wParam, LPARAM lParam, BOOL *pIsEaten)
try
{
	debugPrint(L"OnKeyUp: _isShiftedEnglish=%d _pendingWildcard=%d", _isShiftedEnglish, _pendingWildcardInput);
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
CATCH_AT_COM_BORDER

//+---------------------------------------------------------------------------
//
// ITfKeyEventSink::OnPreservedKey
//
// Called when a hotkey (registered by us, or by the system) is typed.
//----------------------------------------------------------------------------

STDAPI CDIME::OnPreservedKey(ITfContext *pContext, REFGUID rguid, BOOL *pIsEaten)
try
{
	pContext;
    _ResetCommitState();
	debugPrint(L" CDIME::OnPreservedKey()");
	
    CCompositionProcessorEngine *pCompositionProcessorEngine;
    pCompositionProcessorEngine = _pCompositionProcessorEngine;

	if(pCompositionProcessorEngine)
		pCompositionProcessorEngine->OnPreservedKey(rguid, pIsEaten, _GetThreadMgr(), _GetClientId());

    return S_OK;
}
CATCH_AT_COM_BORDER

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
