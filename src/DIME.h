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
#ifndef DIME_H
#define DIME_H

#pragma once

#include "KeyHandlerEditSession.h"
#include <InputScope.h>
#include "BaseStructure.h"
#include "Compartment.h"
#include <string>
#include "SmartBuffer.h"
#include "NextWords.h"
#include "LanguageBar.h"

#ifdef DIME_UNIT_TESTING
// Forward declaration for integration tests
namespace DIMEIntegratedTests {
    class TSFIntegrationTest;
    class DayiTwoCodeTest;
    class TSFCoreLogicIntegrationTest;
}
#endif


#ifdef DIME_TWO_CODE
namespace LimeStore { struct TwoKeyAction; }
#endif

class CLangBarItemButton;
class CUIPresenter;
class CCompositionProcessorEngine;
class CReverseConversion;

//const DWORD WM_CheckGlobalCompartment = WM_USER;
//LRESULT CALLBACK CDIME_WindowProc(HWND wndHandle, UINT uMsg, WPARAM wParam, LPARAM lParam);

class CDIME : 
	public ITfTextInputProcessorEx,
    public ITfThreadMgrEventSink,
    public ITfTextEditSink,
    public ITfKeyEventSink,
    public ITfCompositionSink,
    public ITfDisplayAttributeProvider,
    public ITfActiveLanguageProfileNotifySink,
    public ITfThreadFocusSink,
    public ITfFunctionProvider,
    public ITfFnGetPreferredTouchKeyboardLayout,
	public ITfFnConfigure,//control panel application
	public ITfReverseConversionMgr
{
public:
    CDIME();
    ~CDIME();

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, _Outptr_ void **ppvObj);
    STDMETHODIMP_(ULONG) AddRef(void);
    STDMETHODIMP_(ULONG) Release(void);

    // ITfTextInputProcessor
    STDMETHODIMP Activate(ITfThreadMgr *pThreadMgr, TfClientId tfClientId) {
        return ActivateEx(pThreadMgr, tfClientId, 0);
    }
    // ITfTextInputProcessorEx
    STDMETHODIMP ActivateEx(ITfThreadMgr *pThreadMgr, TfClientId tfClientId, DWORD dwFlags);
    STDMETHODIMP Deactivate();

    // ITfThreadMgrEventSink
    STDMETHODIMP OnInitDocumentMgr(_In_ ITfDocumentMgr *pDocMgr);
    STDMETHODIMP OnUninitDocumentMgr(_In_ ITfDocumentMgr *pDocMgr);
    STDMETHODIMP OnSetFocus(_In_ ITfDocumentMgr *pDocMgrFocus, _In_opt_ ITfDocumentMgr *pDocMgrPrevFocus);
    STDMETHODIMP OnPushContext(_In_ ITfContext *pContext);
    STDMETHODIMP OnPopContext(_In_ ITfContext *pContext);

    // ITfTextEditSink
    STDMETHODIMP OnEndEdit(__RPC__in_opt ITfContext *pContext, TfEditCookie ecReadOnly, __RPC__in_opt ITfEditRecord *pEditRecord);

    // ITfKeyEventSink
    STDMETHODIMP OnSetFocus(BOOL fForeground);
    STDMETHODIMP OnTestKeyDown(ITfContext *pContext, WPARAM wParam, LPARAM lParam, BOOL *pIsEaten);
    STDMETHODIMP OnKeyDown(ITfContext *pContext, WPARAM wParam, LPARAM lParam, BOOL *pIsEaten);
    STDMETHODIMP OnTestKeyUp(ITfContext *pContext, WPARAM wParam, LPARAM lParam, BOOL *pIsEaten);
    STDMETHODIMP OnKeyUp(ITfContext *pContext, WPARAM wParam, LPARAM lParam, BOOL *pIsEaten);
    STDMETHODIMP OnPreservedKey(ITfContext *pContext, REFGUID rguid, BOOL *pIsEaten);

    // ITfCompositionSink
    STDMETHODIMP OnCompositionTerminated(TfEditCookie ecWrite, _In_ ITfComposition *pComposition);

    // ITfDisplayAttributeProvider
    STDMETHODIMP EnumDisplayAttributeInfo(__RPC__deref_out_opt IEnumTfDisplayAttributeInfo **ppEnum);
    STDMETHODIMP GetDisplayAttributeInfo(__RPC__in REFGUID guidInfo, __RPC__deref_out_opt ITfDisplayAttributeInfo **ppInfo);

    // ITfActiveLanguageProfileNotifySink
    STDMETHODIMP OnActivated(_In_ REFCLSID clsid, _In_ REFGUID guidProfile, _In_ BOOL isActivated);

    // ITfThreadFocusSink
    STDMETHODIMP OnSetThreadFocus();
    STDMETHODIMP OnKillThreadFocus();

    // ITfFunctionProvider
    STDMETHODIMP GetType(__RPC__out GUID *pguid);
    STDMETHODIMP GetDescription(__RPC__deref_out_opt BSTR *pbstrDesc);
    STDMETHODIMP GetFunction(__RPC__in REFGUID rguid, __RPC__in REFIID riid, __RPC__deref_out_opt IUnknown **ppunk);

    // ITfFunction
    STDMETHODIMP GetDisplayName(_Out_ BSTR *pbstrDisplayName);

    // ITfFnGetPreferredTouchKeyboardLayout, it is the Optimized layout feature.
    STDMETHODIMP GetLayout(_Out_ TKBLayoutType *ptkblayoutType, _Out_ WORD *pwPreferredLayoutId);

	//ITfFnConfigure 
	STDMETHODIMP Show(_In_opt_ HWND hwndParent, _In_ LANGID langid, _In_ REFGUID rguidProfile);
	
	//ITfReverseConversionMgr 
	STDMETHODIMP GetReverseConversion(_In_ LANGID langid, _In_   REFGUID guidProfile, _In_ DWORD dwflag, _Out_ ITfReverseConversion **ppReverseConversion);

	void _AsyncReverseConversion(_In_ ITfContext* pContext);
	HRESULT _AsyncReverseConversionNotification(TfEditCookie ec, ITfContext* pContext, CUIPresenter* expected);

	void ReleaseReverseConversion();
	 // Get language profile.
    GUID GetLanguageProfile(LANGID *plangid){ *plangid = _langid;  return _guidProfile;}
    // Get locale
    LCID GetLocale(){return MAKELCID(_langid, SORT_DEFAULT);}
    

    // CClassFactory factory callback
    static HRESULT CreateInstance(_In_ IUnknown *pUnkOuter, REFIID riid, _Outptr_ void **ppvObj);

    // utility function for thread manager.
    ITfThreadMgr* _GetThreadMgr() { return _pThreadMgr; }
    TfClientId _GetClientId() { return _tfClientId; }
    BOOL _GetFullShape() { return _isFullShape; }

    // functions for the composition object.
    void _SetComposition(_In_ ITfComposition *pComposition);
    void _KeepSmartText(TfEditCookie ec, ITfContext* context, ITfComposition* composition,
        const Smart::Buffer& buffer, const std::wstring& display);
    bool _TerminateComposition(TfEditCookie ec, _In_ ITfContext *pContext, BOOL isCalledFromDeactivate = FALSE,
                               ITfComposition* expected = nullptr);
    void _SaveCompositionContext(_In_ ITfContext *pContext);

    // key event handlers for composition/candidate/phrase common objects.
    HRESULT _HandleComplete(TfEditCookie ec, _In_ ITfContext *pContext);
    HRESULT _HandleCancel(TfEditCookie ec, _In_ ITfContext *pContext);
    void _ClearFailedCode(TfEditCookie ec, ITfContext* context);

    // key event handlers for composition object.
    HRESULT _HandleCompositionInput(TfEditCookie ec, _In_ ITfContext *pContext, WCHAR wch, bool justCommitted = false);
    HRESULT _HandleCompositionFinalize(TfEditCookie ec, _In_ ITfContext *pContext, BOOL fCandidateList);
    HRESULT _HandleCompositionConvert(TfEditCookie ec, _In_ ITfContext *pContext, BOOL isWildcardSearch, BOOL isArrayPhraseEnding = FALSE, bool automatic = false, bool refresh = false);
    HRESULT _HandleCompositionBackspace(TfEditCookie ec, _In_ ITfContext *pContext);
    HRESULT _HandleCompositionArrowKey(TfEditCookie ec, _In_ ITfContext *pContext, KEYSTROKE_FUNCTION keyFunction);
    HRESULT _HandleCompositionDoubleSingleByte(TfEditCookie ec, _In_ ITfContext *pContext, WCHAR wch);
	HRESULT _HandleCompositionShiftEnglishInput(TfEditCookie ec, _In_ ITfContext *pContext, UINT code, WCHAR wch);
	HRESULT _HandleCompositionAddressChar(TfEditCookie ec, _In_ ITfContext *pContext, WCHAR wch);
	
    // key event handlers for candidate object.
    HRESULT _HandleCandidateFinalize(TfEditCookie ec, _In_ ITfContext *pContext, bool continuing = false);
    HRESULT _RenderSmart(TfEditCookie ec, ITfContext* context, const CStringRange* reading = nullptr);
    HRESULT _RestoreSmart(TfEditCookie ec, ITfContext* context, bool reveal = false);
    bool _SyncSmartPhrases(ULONGLONG deadline = 0);
    bool _ReadAgain();
    HRESULT _ShiftSmart(TfEditCookie ec, ITfContext* context);
    HRESULT _CommitSmart(TfEditCookie ec, ITfContext* context, WCHAR suffix = 0, bool keepInsertionPoint = false);
    bool _SmartBufferFull() const;
    HRESULT _CancelSmartKey(TfEditCookie ec, ITfContext* context);
#ifdef DIME_TWO_CODE
    // 大易二碼模式。docs/DAYI_TWO_CODE.md 說明狀態和按鍵。
    HRESULT _HandleTwoKey(TfEditCookie ec, ITfContext* context, UINT code, WCHAR wch);
    HRESULT _SelectTwoKey(TfEditCookie ec, ITfContext* context);
    HRESULT _ShowTwoKey(TfEditCookie ec, ITfContext* context);
#endif
    void _SetSmartArrayInput(CDIMEArray<CCandidateListItem>& list, Smart::ArrayInput kind);
    HRESULT _SelectSmartArrayInput(TfEditCookie ec, ITfContext* context);
    HRESULT _HandleCandidateConvert(TfEditCookie ec, _In_ ITfContext *pContext);
    HRESULT _HandleCandidateArrowKey(TfEditCookie ec, _In_ ITfContext *pContext, _In_ KEYSTROKE_FUNCTION keyFunction);
    HRESULT _HandleCandidateSelectByNumber(TfEditCookie ec, _In_ ITfContext *pContext, _In_ UINT uCode, _In_ WCHAR wch);

    // key event handlers for phrase object.
    HRESULT _HandlePhraseFinalize(TfEditCookie ec, _In_ ITfContext *pContext);
    HRESULT _HandlePhraseArrowKey(TfEditCookie ec, _In_ ITfContext *pContext, _In_ KEYSTROKE_FUNCTION keyFunction);
    HRESULT _HandlePhraseSelectByNumber(TfEditCookie ec, _In_ ITfContext *pContext, _In_ UINT uCode, _In_ WCHAR wch);

    static BOOL _IsSecureMode(void) { return (_dwActivateFlags & TF_TMAE_SECUREMODE) ? TRUE : FALSE; }
    bool _HasOpenText() const { return _pComposition != nullptr; }
    static BOOL _IsComLess(void) { return (_dwActivateFlags & TF_TMAE_COMLESS) ? TRUE : FALSE; }
	static BOOL _IsStoreAppMode(void) { return (_dwActivateFlags & TF_TMF_IMMERSIVEMODE) ? TRUE : FALSE; }
	BOOL _IsUILessMode(void);

    CCompositionProcessorEngine* GetCompositionProcessorEngine() { return (_pCompositionProcessorEngine); }

    // comless helpers
    static HRESULT CreateInstance(REFCLSID rclsid, REFIID riid, _Outptr_result_maybenull_ LPVOID* ppv, _Out_opt_ HINSTANCE* phInst, BOOL isComLessMode);
    static HRESULT ComLessCreateInstance(REFGUID rclsid, REFIID riid, _Outptr_result_maybenull_ void **ppv, _Out_opt_ HINSTANCE *phInst);
    static HRESULT GetComModuleName(REFGUID rclsid, _Out_writes_(cchPath)WCHAR* wchPath, DWORD cchPath);
	
	
	//Called when compartment status changed.
	void OnKeyboardClosed();
	void OnKeyboardOpen();
	void OnSwitchedToFullShape();
	void OnSwitchedToHalfShape();
	void showChnEngNotify(BOOL isChinese, UINT delayShow = 0);
	void showFullHalfShapeNotify(BOOL isFullShape, UINT delayShow = 0);
	void showHanConvertNotify(BOOL isSimplified, UINT delayShow = 0);

	
	// function for probe caret position when showing notify 
	HRESULT _ProbeCompositionRangeNotification(_In_ TfEditCookie ec,_In_ ITfContext *pContext);
	void _ProbeComposition(_In_ ITfContext *pContext);

	BOOL _IsComposing();
    LONG _SmartCaretTrailingLength() const
    {
        return _pComposition && !_smart.empty() ? static_cast<LONG>(_smart.trailingLength()) : -1;
    }

	//warning beeps and messages in notify window
	void DoBeep(BEEP_TYPE type);
	// 使用者的碼表無法讀取時，在插入點旁顯示訊息。下一個按鍵會清除通知，所以在期限內重新顯示。
	void _ShowTableNotice();

	//integrity level and process name specific functions
	BOOL isHighIntegrityProcess(){ return (_processIntegrityLevel == PROCESS_INTEGRITY_LEVEL::PROCESS_INTEGRITY_LEVEL_HIGH || _processIntegrityLevel == PROCESS_INTEGRITY_LEVEL::PROCESS_INTEGRITY_LEVEL_SYSTEM); }
	BOOL isLowIntegrityProcess() { return (_processIntegrityLevel == PROCESS_INTEGRITY_LEVEL::PROCESS_INTEGRITY_LEVEL_LOW || _processIntegrityLevel == PROCESS_INTEGRITY_LEVEL::PROCESS_INTEGRITY_LEVEL_UNKNOWN); }
	BOOL isWin7IEProcess() { return  !Global::isWindows8 && (CompareString(GetLocale(), NORM_IGNORECASE, _processName, -1, L"IEXPLORE.EXE", -1) == CSTR_EQUAL); }
	BOOL isCMDShell() { return  !Global::isWindows8 && (CompareString(GetLocale(), NORM_IGNORECASE, _processName, -1, L"CMD.EXE", -1) == CSTR_EQUAL); }
	BOOL isBlackListedProcessForProbeComposition() { return  (CompareString(GetLocale(), NORM_IGNORECASE, _processName, -1, L"firefox.exe", -1) == CSTR_EQUAL); }
	PROCESS_INTEGRITY_LEVEL GetProcessIntegrityLevel() { return _processIntegrityLevel; }

private:
	PROCESS_INTEGRITY_LEVEL _processIntegrityLevel;
	WCHAR _processName[MAX_PATH];
	
	void _LoadConfig(BOOL isForce = FALSE, IME_MODE imeMode = Global::imeMode);

    // functions for the composition object.
    HRESULT _HandleCompositionInputWorker(_In_ CCompositionProcessorEngine *pCompositionProcessorEngine, TfEditCookie ec, _In_ ITfContext *pContext, bool added = false, bool refresh = false);
    HRESULT _CreateAndStartCandidate(_In_ CCompositionProcessorEngine *pCompositionProcessorEngine, TfEditCookie ec, _In_ ITfContext *pContext);
    HRESULT _HandleCandidateWorker(TfEditCookie ec, _In_ ITfContext *pContext, bool automatic = false);

	//for probing the composition range to get correct caret position
	
    void _StartComposition(_In_ ITfContext *pContext, bool reloadConfig = true);
    void _EndComposition(_In_opt_ ITfContext *pContext, bool commitSmart = false);
    friend class CEndCompositionEditSession;
    friend class CClickEditSession;
    friend class CPasswordEditSession;
    friend class CKeyHandlerEditSession;
    friend class CUIPresenter;
    HRESULT _InvokeGameKey(ITfContext* context, UINT code, WCHAR ch, _KEYSTROKE_STATE state);
    BOOL _ReadKeyboardState(ITfContext* keyContext, BOOL isOpen, BOOL converts, bool requireScope = false);
    bool _IsPasswordField(ITfContext* context, bool requireScope = false);
    friend class CCompositionProcessorEngine;
    bool _IsFocusInPasswordField(ITfThreadMgr* manager);
    BOOL _ReadContextFlags(ITfContext* context, BOOL& disabled, BOOL& empty);
    BOOL _ApplyKeyboardState(BOOL disabled, BOOL empty, HWND target);
    void _LeaveGameMode();
    void _ShowGameComposingString(_In_ CStringRange* pstrAddString);
    void _HideGameComposing();
    using PostGameChar = BOOL (*)(HWND, WCHAR);
    HRESULT _SendGameTextToApp(HWND target, const WCHAR* text, UINT length, PostGameChar post);
    // A retry must resume at the first character that Windows did not queue.
    UINT _gameQueued = 0;
    HWND _gameTarget = nullptr;
    std::wstring _gamePrefix; // 已送進遊戲的文字。
    HRESULT _GameStartCandidateList(TfEditCookie ec, _In_ ITfContext *pContext);

    
    HRESULT _AddCharAndFinalize(TfEditCookie ec, _In_ ITfContext *pContext, _In_ CStringRange *pstrAddString);
	HRESULT _AddComposingAndChar(TfEditCookie ec, _In_ ITfContext *pContext, _In_ CStringRange *pstrAddString);
	BOOL _FindComposingRange(TfEditCookie ec, _In_ ITfContext *pContext, _In_ ITfRange *pSelection, _Outptr_result_maybenull_ ITfRange **ppRange);
    HRESULT _SetInputString(TfEditCookie ec, _In_ ITfContext *pContext, _Out_opt_ ITfRange *pRange, _In_ CStringRange *pstrAddString, BOOL exist_composing, LONG trailing = 0, bool* accepted = nullptr);
    static HRESULT _PlaceCompositionCaret(TfEditCookie ec, ITfContext* context, ITfRange* range, LONG trailing, const CStringRange* sent = nullptr);
    HRESULT _InsertAtSelection(TfEditCookie ec, _In_ ITfContext *pContext, _In_ CStringRange *pstrAddString, _Outptr_ ITfRange **ppCompRange);

    HRESULT _RemoveDummyCompositionForComposing(TfEditCookie ec, _In_ ITfComposition *pComposition);

    // Invoke key handler edit session
    HRESULT _InvokeKeyHandler(_In_ ITfContext *pContext, UINT code, WCHAR wch, DWORD flags, _KEYSTROKE_STATE keyState, _Inout_opt_ BOOL* eaten = nullptr);

    // function for the language property
    BOOL _SetCompositionLanguage(TfEditCookie ec, _In_ ITfContext *pContext);

    // function for the display attribute
    void _ClearCompositionDisplayAttributes(TfEditCookie ec, _In_ ITfContext *pContext, ITfComposition* composition);
    BOOL _SetCompositionDisplayAttributes(TfEditCookie ec, _In_ ITfContext *pContext, TfGuidAtom gaDisplayAttribute);
    BOOL _InitDisplayAttributeGuidAtom();

    BOOL _InitThreadMgrEventSink();
    void _UninitThreadMgrEventSink();

    BOOL _InitTextEditSink(_In_ ITfDocumentMgr *pDocMgr);
	void _UnInitTextEditSink();

    BOOL _UpdateLanguageBarOnSetFocus(_In_ ITfDocumentMgr *pDocMgrFocus);

    BOOL _InitKeyEventSink();
    void _UninitKeyEventSink();

    //BOOL _InitMouseEventSink();
    //void _UninitMouseEventSink();

    BOOL _InitActiveLanguageProfileNotifySink();
    void _UninitActiveLanguageProfileNotifySink();

    BOOL _IsKeyEaten(_In_ ITfContext *pContext, UINT codeIn, _Out_ UINT *pCodeOut, _Out_writes_(1) WCHAR *pwch, _Inout_opt_ _KEYSTROKE_STATE *pKeyState);

    BOOL _IsRangeCovered(TfEditCookie ec, _In_ ITfRange *pRangeTest, _In_ ITfRange *pRangeCover);
   

    WCHAR ConvertVKey(UINT code);

    BOOL _InitThreadFocusSink();
    void _UninitThreadFocusSink();

    BOOL _InitFunctionProviderSink();
    void _UninitFunctionProviderSink();
    void _DisconnectUI();

	BOOL _AddTextProcessorEngine(LANGID inLangID = 0, GUID inGuidProfile = GUID_NULL);

    BOOL VerifyDIMECLSID(_In_ REFCLSID clsid);

	//friend LRESULT CALLBACK CDIME_WindowProc(HWND wndHandle, UINT uMsg, WPARAM wParam, LPARAM lParam);

#ifdef DIME_UNIT_TESTING
	// Friend declaration for integration tests - allows access to private members for testing
	friend class DIMEIntegratedTests::TSFIntegrationTest;
    friend class DIMEIntegratedTests::DayiTwoCodeTest;
    friend class DIMEIntegratedTests::TSFCoreLogicIntegrationTest;
#endif

	// function for process candidate
	VOID _DeleteCandidateList(BOOL fForce, _In_opt_ ITfContext *pContext);

	//language bar private
    BOOL InitLanguageBar(_In_ CLangBarItemButton *pLanguageBar, _In_ ITfThreadMgr *pThreadMgr, TfClientId tfClientId, REFGUID guidCompartment);
    void SetupLanguageBar(_In_ ITfThreadMgr *pThreadMgr, TfClientId tfClientId, BOOL isSecureMode);
	void InitializeDIMECompartment(_In_ ITfThreadMgr *pThreadMgr, TfClientId tfClientId);
    void CreateLanguageBarButton(DWORD dwEnable, GUID guidLangBar, _In_z_ LPCWSTR pwszDescriptionValue, _In_z_ LPCWSTR pwszTooltipValue, DWORD dwOnIconIndex, DWORD dwOffIconIndex, _Outptr_result_maybenull_ CLangBarItemButton **ppLangBarItemButton, BOOL isSecureMode);
    static HRESULT CompartmentCallback(_In_ void *pv, REFGUID guidCompartment);
    void PrivateCompartmentsUpdated(_In_ ITfThreadMgr *pThreadMgr);
    void KeyboardOpenCompartmentUpdated(_In_ ITfThreadMgr *pThreadMgr, _In_ REFGUID guidCompartment);
	// Language bar control
    BOOL SetupLanguageProfile(LANGID langid, REFGUID guidLanguageProfile, _In_ ITfThreadMgr *pThreadMgr, TfClientId tfClientId, BOOL isSecureMode);
    void SetLanguageBarStatus(DWORD status, BOOL isSet);
    void ConversionModeCompartmentUpdated(_In_ ITfThreadMgr *pThreadMgr, BOOL *setKeyboardOpenClose = NULL);
    void ShowAllLanguageBarIcons();
    void HideAllLanguageBarIcons();
	


private:
	
	LANGID _langid;
    GUID _guidProfile;
	// Language bar data
    CLangBarItemButton* _pLanguageBar_IMEModeW8;
	CLangBarItemButton* _pLanguageBar_IMEMode;
    CLangBarItemButton* _pLanguageBar_DoubleSingleByte;

    // Compartment
    CCompartment* _pCompartmentConversion;
	CCompartmentEventSink* _pCompartmentIMEModeEventSink;
    CCompartmentEventSink* _pCompartmentConversionEventSink;
    CCompartmentEventSink* _pCompartmentKeyboardOpenEventSink;
    CCompartmentEventSink* _pCompartmentDoubleSingleByteEventSink;


    ITfThreadMgr* _pThreadMgr;
    TfClientId _tfClientId;
    static DWORD _dwActivateFlags;

    // The cookie of ThreadMgrEventSink
    DWORD _threadMgrEventSinkCookie;

    ITfContext* _pTextEditSinkContext;
    DWORD _textEditSinkCookie;

    // The cookie of ActiveLanguageProfileNotifySink
    DWORD _activeLanguageProfileNotifySinkCookie;

    // The cookie of ThreadFocusSink
    DWORD _dwThreadFocusSinkCookie;

    // Composition Processor Engine object.
    CCompositionProcessorEngine* _pCompositionProcessorEngine;

    // Language bar item object.
    CLangBarItemButton* _pLangBarItem;

    // the current composition object.
    ITfComposition* _pComposition;

    // guidatom for the display attribute.
    TfGuidAtom _gaDisplayAttributeInput;
    TfGuidAtom _gaDisplayAttributeConverted;

    CANDIDATE_MODE _candidateMode;
    CUIPresenter *_pUIPresenter;
    BOOL _isCandidateWithWildcard : 1;

    ITfDocumentMgr* _pDocMgrLastFocused;

    ITfContext* _pContext;

    ITfCompartment* _pSIPIMEOnOffCompartment;
    DWORD _dwSIPIMEOnOffCompartmentSinkCookie;

    HWND _msgWndHandle; 

    LONG _refCount;

    // Support the search integration
    ITfFnSearchCandidateProvider* _pITfFnSearchCandidateProvider;

	
	//ReverseConversion COM provider object
	CReverseConversion * _pReverseConversion[IM_SLOTS];
	//ReverseConversion Interface object
	ITfReverseConversion* _pITfReverseConversion[IM_SLOTS];

	std::wstring _commitString;
	WCHAR _commitKeyCode[MAX_KEY_LENGTH];

	BOOL _isChinese;
	BOOL _isFullShape;
	BOOL _isShiftedEnglish;
	BOOL _pendingWildcardInput;
	BOOL _lastKeyboardMode;
    // 只保留同一輸入欄位剛上字的最後一個字元。context 僅供比對。
    struct PreviousCommit
    {
        ITfContext* context = nullptr;
        HWND focus = nullptr;
        RECT caret = {};
        IME_MODE mode = {};
        WCHAR text[2] = {};
        ULONG length = 0;
        bool anchored = false;

        bool matches(ITfContext* current, IME_MODE currentMode, const GUITHREADINFO& gui) const
        {
            return anchored && context && current == context && mode == currentMode &&
                focus && gui.hwndFocus == focus && gui.hwndCaret == focus &&
                EqualRect(&caret, &gui.rcCaret);
        }
    };
    // Open text follows the clicks and the Alt keys of its thread, also when no list is visible.
    static thread_local CDIME* _openText;
    static LRESULT CALLBACK _ClickHook(int code, WPARAM message, LPARAM data);
    static LRESULT CALLBACK _AltKeyHook(int code, WPARAM key, LPARAM data);
    void _FollowOpenText();
    void _RemoveHooks();
    void _EndTextBeforeClick(POINT point);
    static bool _KeyLeavesText(WPARAM key);
    void _EndTextBeforeKey(WPARAM key, BOOL eaten);
    HHOOK _clickHook = nullptr;
    HHOOK _altKeyHook = nullptr;
    static thread_local unsigned _mouseSequence;
    static LRESULT CALLBACK _PreviousCommitMouse(int code, WPARAM message, LPARAM data);
    static void _ObserveCommitMouse(WPARAM message);
    bool _WatchCommitMouse();
    void _ReleaseIdleMouseHook();
    void _ClearAutoSpace();
    void _ResetCommitState();
    void _ForgetPreviousCommit();
    void _CheckCommitBoundary(WPARAM key);
    HHOOK _commitHook = nullptr;
    unsigned _commitMouseSequence = 0;
    PreviousCommit _previousCommit;
    PreviousCommit _compositionPrefix;
    bool _preselectAtInsertion = false;
    void _PreparePreselection(TfEditCookie ec, ITfContext* context, bool justCommitted);
    void _DismissPhraseList(TfEditCookie ec, ITfContext* context);
    bool _SmartLearningAllowed(TfEditCookie ec, ITfContext* context);
    bool _PreselectionAllowed(TfEditCookie ec, ITfContext* context, ITfRange* range);
    // 自建輸入法使用詞庫的碼表時，選字紀錄的內容。context 是目前候選字的字碼，沒有紀錄時是空字串。
    std::wstring _ChosenTableContext(const CStringRange& word);
    void _AddChosenTableUses(const Smart::Buffer& buffer, std::vector<std::pair<std::wstring, std::wstring>>& pairs) const;
    enum class ScopeAnswer { No, Yes, Unknown };
    static ScopeAnswer _HasInputScope(TfEditCookie ec, ITfContext* context, ITfRange* range, bool (*match)(InputScope));
    void _RememberCandidate(TfEditCookie ec, ITfContext* context, const CStringRange& value);
    // 聯想字。docs/NEXT_WORDS.md 說明規則。
    Smart::NextWords _nextWords;
    bool _continuesCommit = false; // 這次組字緊接上一次送出的文字。應用程式無法提供前文時使用。
    static bool _UsesNextWords();
    bool _ReadTextBefore(TfEditCookie ec, ITfContext* context, bool picked, std::wstring& text);
    size_t _NextWordsContextLength() const;
    bool _FindNextWords(const Smart::NextWords::Context& context, std::vector<Smart::NextWord>& words);
#ifdef DIME_TWO_CODE
    bool _UsesTwoKeys() const;
    bool _TakesTwoKey(UINT code, WCHAR wch);
    LimeStore::TwoKeyAction _DecideTwoKey(UINT code, WCHAR wch);
    UINT _TwoKeyPage(bool* first = nullptr, UINT* words = nullptr);
    bool _StartTwoKey(TfEditCookie ec, ITfContext* context);
    HRESULT _MakeTwoKeyRoom(TfEditCookie ec, ITfContext* context);
    void _RescoreTwoKey(bool appended);
    HRESULT _ConvertTwoKey(TfEditCookie ec, ITfContext* context, const std::wstring& code);
    HRESULT _AppendTwoKey(TfEditCookie ec, ITfContext* context, Smart::Unit unit);
#endif
    // 候選字清單的表情符號。docs/EMOJI_CANDIDATES.md 說明規則。C++ 核心的組建沒有表情符號，清單一律是空的。
    std::vector<std::wstring> _EmojiFor(const std::wstring& word) const;
    std::vector<std::wstring> _EmojiFor(CDIMEArray<CCandidateListItem>& words) const;
    std::vector<std::wstring> _SmartEmoji(size_t target);
    bool _ReplaceWithEmoji();
    static std::vector<std::wstring> _PickedEmoji(const Smart::Buffer& buffer);
    size_t _emojiStart = 0, _emojiCount = 0; // 選出表情符號時，它取代 _smart 的這些字。
    Smart::Buffer _smart;
    std::wstring _tableNotice;
    ULONGLONG _tableNoticeEnd = 0;
    Smart::Unit _arrayInput;
    std::wstring _smartDisplay;
    ITfContext* _autoSpaceContext = nullptr; // 僅比對識別值，不透過此指標存取內容。
    LONG _autoSpacePosition = -1;
    bool _awaitingCommitEdit = false;
    static LONG _CaretPosition(ITfContext* context, TfEditCookie ec);
    bool _SkipAutoSpace(ITfContext* context, WPARAM key, LPARAM flags, bool test);
    bool _DismissPhraseForPassedKey(ITfContext* context, BOOL eaten, const _KEYSTROKE_STATE& state);
    static bool _ShouldConvertFourthCode(bool added, DWORD_PTR length, bool wildcard, bool escape, bool fullCode = false);
    static bool _ShouldAutoConvert(_In_ CCompositionProcessorEngine* engine, bool added, bool wildcard);
    static bool _KeepsAutomaticSmartUnit();
    UINT _Preselect(TfEditCookie ec, ITfContext* context, CDIMEArray<CCandidateListItem>& candidates, Smart::Unit& unit, bool incremental = false);
	// 遊戲降级模式旗標：_isGameMode = host 是空 text store（遊戲／舊式 non-TSF app）；
	// _isGameComposing = 此模式下已緩衝字根（沒有真正的 ITfComposition，故另設旗標）。
	BOOL _isGameMode;
	BOOL _isGameComposing;
	
	CStringRange lastReadingString;

	BOOL _newlyActivated;
};



#endif
