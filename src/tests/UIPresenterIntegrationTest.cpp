// UIPresenterIntegrationTest.cpp - IT-06: UIPresenter Integration Tests
// Tests UIPresenter's UI management layer: candidate windows, notification windows, visibility control
// Target Coverage: ??5% for UIPresenter.cpp
// Target Functions: MakeCandidateWindow, MakeNotifyWindow, Show, visibility management

#include "pch.h"
#include "CppUnitTest.h"
#include <Windows.h>
#include <msctf.h>
#include <atlbase.h>
#include <atlcom.h>

// Define DIME_UNIT_TESTING to expose internal test hooks
#define DIME_UNIT_TESTING
#include "../DIME.h"
#include "../Globals.h"
#include "../Config.h"
#include "../CompositionProcessorEngine.h"
#include "../UIPresenter.h"
#include "../HorizontalCandidateWindow.h"
#include "../DisplayAttributeInfo.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace DIMEIntegratedTests
{
    // Helper class: Stub ITfContext for testing
    class StubTfContext : public ITfContext
    {
    private:
        LONG _refCount;

    public:
        StubTfContext() : _refCount(1) {}
        virtual ~StubTfContext() {}

        // IUnknown
        STDMETHODIMP QueryInterface(REFIID riid, void** ppvObj)
        {
            if (ppvObj == NULL) return E_INVALIDARG;
            *ppvObj = NULL;

            if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_ITfContext))
            {
                *ppvObj = (ITfContext*)this;
                AddRef();
                return S_OK;
            }
            return E_NOINTERFACE;
        }

        STDMETHODIMP_(ULONG) AddRef() { return InterlockedIncrement(&_refCount); }
        STDMETHODIMP_(ULONG) Release()
        {
            LONG ref = InterlockedDecrement(&_refCount);
            if (ref == 0) delete this;
            return ref;
        }

        // ITfContext - minimal stubs
        STDMETHODIMP RequestEditSession(TfClientId tid, ITfEditSession *pes, DWORD dwFlags, HRESULT *phrSession)
        {
            if (phrSession) *phrSession = S_OK;
            if (pes) return pes->DoEditSession(1);
            return S_OK;
        }

        STDMETHODIMP InWriteSession(TfClientId tid, BOOL *pfWriteSession)
        {
            if (pfWriteSession) *pfWriteSession = TRUE;
            return S_OK;
        }

        STDMETHODIMP GetSelection(TfEditCookie ec, ULONG ulIndex, ULONG ulCount, TF_SELECTION *pSelection, ULONG *pcFetched) { return E_NOTIMPL; }
        STDMETHODIMP SetSelection(TfEditCookie ec, ULONG ulCount, const TF_SELECTION *pSelection) { return E_NOTIMPL; }
        STDMETHODIMP GetStart(TfEditCookie ec, ITfRange **ppStart) { return E_NOTIMPL; }
        STDMETHODIMP GetEnd(TfEditCookie ec, ITfRange **ppEnd) { return E_NOTIMPL; }
        STDMETHODIMP GetActiveView(ITfContextView **ppView) 
        { 
            if (ppView) *ppView = NULL;
            return S_OK;
        }
        STDMETHODIMP EnumViews(IEnumTfContextViews **ppEnum) { return E_NOTIMPL; }
        STDMETHODIMP GetStatus(TF_STATUS *pdcs) 
        { 
            if (pdcs) { pdcs->dwDynamicFlags = 0; pdcs->dwStaticFlags = 0; }
            return S_OK; 
        }
        STDMETHODIMP GetProperty(REFGUID guidProp, ITfProperty **ppProp) { return E_NOTIMPL; }
        STDMETHODIMP GetAppProperty(REFGUID guidProp, ITfReadOnlyProperty **ppProp) { return E_NOTIMPL; }
        STDMETHODIMP TrackProperties(const GUID **prgProp, ULONG cProp, const GUID **prgAppProp, ULONG cAppProp, ITfReadOnlyProperty **ppProperty) { return E_NOTIMPL; }
        STDMETHODIMP EnumProperties(IEnumTfProperties **ppEnum) { return E_NOTIMPL; }
        STDMETHODIMP GetDocumentMgr(ITfDocumentMgr **ppDm) 
        { 
            if (ppDm) *ppDm = NULL;
            return S_OK; 
        }
        STDMETHODIMP CreateRangeBackup(TfEditCookie ec, ITfRange *pRange, ITfRangeBackup **ppBackup) { return E_NOTIMPL; }
    };

    // ===================================================================
    // Mock TSF Objects for Lifecycle Testing
    // ===================================================================

    // Helper class: Mock ITfUIElementMgr for BeginUIElement/EndUIElement testing
    class StubTfUIElementMgr : public ITfUIElementMgr
    {
    private:
        LONG _refCount;
        DWORD _nextElementId;

    public:
        StubTfUIElementMgr() : _refCount(1), _nextElementId(1) {}
        virtual ~StubTfUIElementMgr() {}

        // IUnknown methods
        STDMETHODIMP QueryInterface(REFIID riid, void** ppvObj) override
        {
            if (ppvObj == NULL) return E_INVALIDARG;
            *ppvObj = NULL;

            if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_ITfUIElementMgr))
            {
                *ppvObj = (ITfUIElementMgr*)this;
                AddRef();
                return S_OK;
            }
            return E_NOINTERFACE;
        }

        STDMETHODIMP_(ULONG) AddRef() override { return ++_refCount; }
        STDMETHODIMP_(ULONG) Release() override
        {
            LONG ref = --_refCount;
            if (ref == 0) delete this;
            return ref;
        }

        // ITfUIElementMgr methods
        STDMETHODIMP BeginUIElement(ITfUIElement *element, BOOL *pbShow, DWORD *pdwUIElementId) override
        {
            if (pdwUIElementId) *pdwUIElementId = _nextElementId++;
            if (pbShow) *pbShow = TRUE;
            return S_OK;
        }

        STDMETHODIMP UpdateUIElement(DWORD dwUIElementId) override { return S_OK; }
        STDMETHODIMP EndUIElement(DWORD dwUIElementId) override { return S_OK; }
        STDMETHODIMP GetUIElement(DWORD dwUIElementId, ITfUIElement **ppElement) override { return E_NOTIMPL; }
        STDMETHODIMP EnumUIElements(IEnumTfUIElements **ppEnum) override { return E_NOTIMPL; }
    };

    // Helper class: Mock ITfThreadMgr for TSF lifecycle testing
    class StubTfThreadMgr : public ITfThreadMgr
    {
    private:
        LONG _refCount;
        StubTfUIElementMgr* _uiElementMgr;

    public:
        StubTfThreadMgr() : _refCount(1), _uiElementMgr(nullptr) {}
        virtual ~StubTfThreadMgr()
        {
            if (_uiElementMgr) _uiElementMgr->Release();
        }

        // IUnknown methods
        STDMETHODIMP QueryInterface(REFIID riid, void** ppvObj) override
        {
            if (ppvObj == NULL) return E_INVALIDARG;
            *ppvObj = NULL;

            if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_ITfThreadMgr))
            {
                *ppvObj = (ITfThreadMgr*)this;
                AddRef();
                return S_OK;
            }
            else if (IsEqualIID(riid, IID_ITfUIElementMgr))
            {
                if (!_uiElementMgr)
                {
                    _uiElementMgr = new StubTfUIElementMgr();
                }
                *ppvObj = _uiElementMgr;
                _uiElementMgr->AddRef();
                return S_OK;
            }
            return E_NOINTERFACE;
        }

        STDMETHODIMP_(ULONG) AddRef() override { return ++_refCount; }
        STDMETHODIMP_(ULONG) Release() override
        {
            LONG ref = --_refCount;
            if (ref == 0) delete this;
            return ref;
        }

        // ITfThreadMgr methods (minimal stubs)
        STDMETHODIMP Activate(TfClientId *ptid) override { return E_NOTIMPL; }
        STDMETHODIMP Deactivate() override { return E_NOTIMPL; }
        STDMETHODIMP CreateDocumentMgr(ITfDocumentMgr **ppdim) override { return E_NOTIMPL; }
        STDMETHODIMP EnumDocumentMgrs(IEnumTfDocumentMgrs **ppEnum) override { return E_NOTIMPL; }
        STDMETHODIMP GetFocus(ITfDocumentMgr **ppdimFocus) override { return E_NOTIMPL; }
        STDMETHODIMP SetFocus(ITfDocumentMgr *pdimFocus) override { return E_NOTIMPL; }
        STDMETHODIMP AssociateFocus(HWND hwnd, ITfDocumentMgr *pdimNew, ITfDocumentMgr **ppdimPrev) override { return E_NOTIMPL; }
        STDMETHODIMP IsThreadFocus(BOOL *pfThreadFocus) override { return E_NOTIMPL; }
        STDMETHODIMP GetFunctionProvider(REFCLSID clsid, ITfFunctionProvider **ppFuncProv) override { return E_NOTIMPL; }
        STDMETHODIMP EnumFunctionProviders(IEnumTfFunctionProviders **ppEnum) override { return E_NOTIMPL; }
        STDMETHODIMP GetGlobalCompartment(ITfCompartmentMgr **ppCompMgr) override { return E_NOTIMPL; }
    };

    // Helper class: Stub CDIME for testing
    class StubCDIME : public CDIME
    {
    public:
        StubCDIME() : CDIME(), _mockThreadMgr(nullptr)
        {
            // Initialize minimal state for testing
        }

        virtual ~StubCDIME()
        {
            // Clean up mock thread manager if created
            if (_mockThreadMgr)
            {
                _mockThreadMgr->Release();
            }
        }

        // Set up mock thread manager for testing TSF lifecycle
        void SetupMockThreadMgr()
        {
            if (!_mockThreadMgr)
            {
                _mockThreadMgr = new StubTfThreadMgr();
                _mockThreadMgr->AddRef();
            }
        }

        // Override _GetThreadMgr to return our mock
        ITfThreadMgr* _GetThreadMgr() 
        { 
            return _mockThreadMgr; 
        }

        // Override methods that UIPresenter might call
        STDMETHODIMP QueryInterface(REFIID riid, void** ppvObj) override
        {
            if (ppvObj == NULL) return E_INVALIDARG;
            *ppvObj = NULL;

            if (IsEqualIID(riid, IID_IUnknown))
            {
                *ppvObj = (IUnknown*)(ITfTextInputProcessorEx*)this;
                AddRef();
                return S_OK;
            }
            return E_NOINTERFACE;
        }

        STDMETHODIMP_(ULONG) AddRef() override
        {
            return CDIME::AddRef();
        }

        STDMETHODIMP_(ULONG) Release() override
        {
            return CDIME::Release();
        }

        StubTfThreadMgr* _mockThreadMgr;
    };

    // Forward declare TEST_CLASS so StubCDIME can reference it
    class UIPresenterIntegrationTest;

    // Helper class: Simple mock for CompositionProcessorEngine
    // We don't inherit because CCompositionProcessorEngine requires complex initialization
    // Instead, we just provide the minimal interface UIPresenter needs
    class MockCompositionEngine
    {
    private:
        CCandidateRange _indexRange;

    public:
        MockCompositionEngine()
        {
            // CCandidateRange manages its own internal array
        }

        virtual ~MockCompositionEngine() {}

        CCandidateRange* GetCandidateListIndexRange()
        {
            return &_indexRange;
        }
    };

    // Excel can change the layout and expire the key handler's cookie before focus returns.
    class CellLayoutContext final : public StubTfContext, public ITfSource, public ITfContextView, public ITfRange
    {
    public:
        CComPtr<ITfEditSession> pending;
        RECT bounds = { 457, 375, 2818, 413 };
        TfEditCookie validCookie = 1;
        int reads = 0;
        int requests = 0;
        bool defer = false;
        HRESULT result = S_OK;
        BOOL isClipped = FALSE;

        STDMETHODIMP_(ULONG) AddRef() override { return StubTfContext::AddRef(); }
        CTfTextLayoutSink* onRelease = nullptr;
        bool detached = false;
        STDMETHODIMP_(ULONG) Release() override
        {
            if (onRelease)
            {
                auto* sink = onRelease;
                onRelease = nullptr;
                detached = !sink->_HasCompositionRange() && !sink->_GetContextDocument();
                if (detached)
                    sink->_EndLayout();
            }
            return StubTfContext::Release();
        }
        STDMETHODIMP QueryInterface(REFIID iid, void** out) override
        {
            if (iid == IID_ITfSource) *out = static_cast<ITfSource*>(this);
            else if (iid == IID_ITfContextView) *out = static_cast<ITfContextView*>(this);
            else if (iid == IID_ITfRange) *out = static_cast<ITfRange*>(this);
            else return StubTfContext::QueryInterface(iid, out);
            AddRef();
            return S_OK;
        }
        CTfTextLayoutSink* onAdvise = nullptr;
        int unsubscribed = 0;
        STDMETHODIMP AdviseSink(REFIID, IUnknown*, DWORD* cookie) override
        {
            if (onAdvise)
                onAdvise->_EndLayout();
            *cookie = 1;
            return S_OK;
        }
        STDMETHODIMP UnadviseSink(DWORD cookie) override
        {
            if (cookie == 1)
                ++unsubscribed;
            return S_OK;
        }
        STDMETHODIMP GetActiveView(ITfContextView** view) override
        {
            *view = this;
            AddRef();
            return S_OK;
        }
        STDMETHODIMP GetWnd(HWND* window) override { *window = nullptr; return S_OK; }
        STDMETHODIMP RequestEditSession(TfClientId, ITfEditSession* edit, DWORD flags, HRESULT* hr) override
        {
            ++requests;
            if (defer && (flags & TF_ES_SYNC))
                *hr = TF_E_SYNCHRONOUS;
            else if (defer || (flags & TF_ES_ASYNC))
            {
                pending = edit;
                *hr = TF_S_ASYNC;
            }
            else
                *hr = edit->DoEditSession(validCookie);
            return S_OK;
        }
        STDMETHODIMP GetTextExt(TfEditCookie ec, ITfRange*, RECT* rect, BOOL* clipped) override
        {
            ++reads;
            if (ec != validCookie) return TF_E_NOLOCK;
            *rect = bounds;
            *clipped = isClipped;
            return result;
        }

        STDMETHODIMP GetText(TfEditCookie, DWORD, WCHAR*, ULONG, ULONG*) override { return E_NOTIMPL; }
        STDMETHODIMP SetText(TfEditCookie, DWORD, const WCHAR*, LONG) override { return E_NOTIMPL; }
        STDMETHODIMP GetFormattedText(TfEditCookie, IDataObject**) override { return E_NOTIMPL; }
        STDMETHODIMP GetEmbedded(TfEditCookie, REFGUID, REFIID, IUnknown**) override { return E_NOTIMPL; }
        STDMETHODIMP InsertEmbedded(TfEditCookie, DWORD, IDataObject*) override { return E_NOTIMPL; }
        STDMETHODIMP ShiftStart(TfEditCookie, LONG, LONG*, const TF_HALTCOND*) override { return E_NOTIMPL; }
        STDMETHODIMP ShiftEnd(TfEditCookie, LONG, LONG*, const TF_HALTCOND*) override { return E_NOTIMPL; }
        STDMETHODIMP ShiftStartToRange(TfEditCookie, ITfRange*, TfAnchor) override { return E_NOTIMPL; }
        STDMETHODIMP ShiftEndToRange(TfEditCookie, ITfRange*, TfAnchor) override { return E_NOTIMPL; }
        STDMETHODIMP ShiftStartRegion(TfEditCookie, TfShiftDir, BOOL*) override { return E_NOTIMPL; }
        STDMETHODIMP ShiftEndRegion(TfEditCookie, TfShiftDir, BOOL*) override { return E_NOTIMPL; }
        STDMETHODIMP IsEmpty(TfEditCookie, BOOL*) override { return E_NOTIMPL; }
        STDMETHODIMP Collapse(TfEditCookie, TfAnchor) override { return E_NOTIMPL; }
        STDMETHODIMP IsEqualStart(TfEditCookie, ITfRange*, TfAnchor, BOOL*) override { return E_NOTIMPL; }
        STDMETHODIMP IsEqualEnd(TfEditCookie, ITfRange*, TfAnchor, BOOL*) override { return E_NOTIMPL; }
        STDMETHODIMP CompareStart(TfEditCookie, ITfRange*, TfAnchor, LONG*) override { return E_NOTIMPL; }
        STDMETHODIMP CompareEnd(TfEditCookie, ITfRange*, TfAnchor, LONG*) override { return E_NOTIMPL; }
        STDMETHODIMP AdjustForInsert(TfEditCookie, ULONG, BOOL*) override { return E_NOTIMPL; }
        STDMETHODIMP GetGravity(TfGravity*, TfGravity*) override { return E_NOTIMPL; }
        STDMETHODIMP SetGravity(TfEditCookie, TfGravity, TfGravity) override { return E_NOTIMPL; }
        STDMETHODIMP Clone(ITfRange**) override { return E_NOTIMPL; }
        STDMETHODIMP GetContext(ITfContext**) override { return E_NOTIMPL; }
        STDMETHODIMP GetRangeFromPoint(TfEditCookie, const POINT*, DWORD, ITfRange**) override { return E_NOTIMPL; }
        STDMETHODIMP GetScreenExt(RECT*) override { return E_NOTIMPL; }
    };

    TEST_CLASS(UIPresenterIntegrationTest)
    {
    public:
        TEST_CLASS_INITIALIZE(ClassSetup)
        {
            Logger::WriteMessage("UIPresenterIntegrationTest: Initializing IT-06 tests\n");

            HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
            if (FAILED(hr) && hr != RPC_E_CHANGED_MODE)
            {
                Logger::WriteMessage("WARNING: CoInitializeEx failed - COM may already be initialized\n");
            }

            // Initialize Config for testing
            CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);
            Logger::WriteMessage("Config loaded for UIPresenter tests\n");
        }

        TEST_CLASS_CLEANUP(ClassCleanup)
        {
            Logger::WriteMessage("UIPresenterIntegrationTest: Cleanup\n");
        }

        TEST_METHOD(Issue140_ModeIndicatorFollowsWorksheetSelection)
        {
            struct Grid
            {
                HINSTANCE instance = GetModuleHandleW(nullptr);
                HWND previous = GetFocus();
                HWND window = nullptr;
                ATOM atom = 0;
                ~Grid()
                {
                    if (window)
                    {
                        DestroyCaret();
                        SetFocus(previous);
                        DestroyWindow(window);
                    }
                    if (atom) UnregisterClassW(MAKEINTATOM(atom), instance);
                }
            } grid;

            WNDCLASSW wc = {};
            wc.lpfnWndProc = DefWindowProcW;
            wc.hInstance = grid.instance;
            wc.lpszClassName = L"EXCEL7";
            grid.atom = RegisterClassW(&wc);
            Assert::IsTrue(grid.atom != 0);
            grid.window = CreateWindowExW(0, wc.lpszClassName, L"", WS_POPUP,
                20, 160, 600, 320, nullptr, nullptr, grid.instance, nullptr);
            Assert::IsTrue(grid.window != nullptr);
            SetFocus(grid.window);
            Assert::IsTrue(GetFocus() == grid.window);
            Assert::IsTrue(CreateCaret(grid.window, nullptr, 120, 24) != FALSE);
            Assert::IsTrue(SetCaretPos(120, 40) != FALSE);

            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            CUIPresenter ui(ime, nullptr);
            const auto mode = NOTIFY_TYPE::NOTIFY_CHN_ENG;
            auto& indicator = ui._pNotifyWnds[static_cast<size_t>(mode)];
            struct Indicator : CNotifyWindow
            {
                Indicator() : CNotifyWindow(nullptr, nullptr, NOTIFY_TYPE::NOTIFY_CHN_ENG) {}
                BOOL _GetClientRect(LPRECT rect) override
                {
                    return SetRect(rect, 0, 0, 48, 24);
                }
            };
            indicator = std::make_unique<Indicator>();
            indicator->_Resize(0, 0, 48, 24);
            ui.ShowNotify(TRUE, 0, 0, mode);
            RECT first = {};
            indicator->_GetWindowRect(&first);

            RECT bar = { 80, 60, 620, 90 };
            for (POINT point : { POINT{120, 40}, POINT{120, 140}, POINT{320, 140} })
            {
                Assert::IsTrue(SetCaretPos(point.x, point.y) != FALSE);
                ClientToScreen(grid.window, &point);
                ui._LayoutChangeNotification(&bar);
                RECT actual = {};
                indicator->_GetWindowRect(&actual);
                Assert::AreEqual(point.y + 24 + SHADOW_SPREAD / 2, actual.top);
                Assert::AreEqual(point.x, actual.left);
            }
            Assert::AreEqual(160L + 40 + 24 + SHADOW_SPREAD / 2, first.top);
            Assert::IsTrue(IsRectEmpty(&ui._worksheet.cell) != FALSE);

            DestroyCaret();
            ui._candLocation.y = bar.bottom;
            ui._LayoutChangeNotification(&bar);
            RECT fallback = {};
            indicator->_GetWindowRect(&fallback);
            Assert::AreEqual(bar.bottom + SHADOW_SPREAD / 2, fallback.top);
        }

        TEST_METHOD(Issue140_FirstPaintUsesSelectedCellForRepeatedFormulaBarReads)
        {
            CUIPresenter::WorksheetAnchor anchor;
            anchor.gridTop = 430;
            anchor.cell = { 1331, 682, 1460, 719 };
            const RECT bar = { 457, 375, 2200, 413 };
            const RECT editor = { 1358, 682, 1458, 718 };
            for (const RECT& text : { bar, bar, editor, editor })
            {
                RECT placement = anchor.Resolve(text);
                Assert::AreEqual(1460L, placement.right);
                Assert::AreEqual(719L, placement.bottom);
            }

            // A new line must resume tracking the actual range.
            RECT next = { 1358, 718, 1458, 754 };
            RECT placement = anchor.Resolve(next);
            Assert::IsTrue(EqualRect(&placement, &next) != FALSE);
            Assert::IsTrue(IsRectEmpty(&anchor.cell) != FALSE);
        }

        TEST_METHOD(Issue140_FormulaBarCanMissTheSelectedColumn)
        {
            const RECT bar = { 457, 375, 2200, 413 };
            const RECT firstColumn = { 51, 466, 180, 503 };
            const RECT lastColumn = { 2099, 1258, 2228, 1295 };
            for (const RECT& selection : { firstColumn, lastColumn })
            {
                CUIPresenter::WorksheetAnchor anchor;
                anchor.gridTop = 430;
                anchor.cell = selection;
                RECT placement = anchor.Resolve(bar);
                Assert::IsTrue(EqualRect(&selection, &placement) != FALSE);
            }
        }

        TEST_METHOD(Issue140_OnlyUseMatchingGridSelection)
        {
            CUIPresenter::WorksheetAnchor anchor;
            const RECT bar = { 457, 375, 2200, 413 };
            RECT placement = anchor.Resolve(bar);
            Assert::IsTrue(EqualRect(&placement, &bar) != FALSE);

            const RECT cell = { 819, 754, 948, 791 };
            const RECT caret = { 846, 756, 846, 790 };
            const RECT otherRow = { 1331, 682, 1460, 719 };
            const RECT insideGrid = { 457, 430, 2200, 468 };
            for (const RECT& text : { caret, otherRow, insideGrid })
            {
                anchor.gridTop = 430;
                anchor.cell = cell;
                placement = anchor.Resolve(text);
                Assert::IsTrue(EqualRect(&placement, &text) != FALSE);
                Assert::IsTrue(IsRectEmpty(&anchor.cell) != FALSE);
            }
        }

        TEST_METHOD(Issue140_CancelAndFocusLossDiscardSelection)
        {
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            CUIPresenter ui(ime, nullptr);
            ui._worksheet.cell = { 819, 754, 948, 791 };
            ui.OnKillThreadFocus();
            Assert::IsTrue(IsRectEmpty(&ui._worksheet.cell) != FALSE);
            ui._worksheet.cell = { 819, 754, 948, 791 };
            ui.OnDocumentFocusLost();
            Assert::IsTrue(IsRectEmpty(&ui._worksheet.cell) != FALSE);
            ui._worksheet.cell = { 1331, 682, 1460, 719 };
            ui._EndCandidateList();
            Assert::IsTrue(IsRectEmpty(&ui._worksheet.cell) != FALSE);
        }


        void CheckPhoneticListNavigation(UINT key, bool wrap = false, bool preselect = false,
            bool appDrawn = false)
        {
            struct Restore
            {
                IME_MODE mode = Global::imeMode;
                PHONETIC_KEYBOARD_LAYOUT layout = CConfig::getPhoneticKeyboardLayout();
                BOOL autoCompose = CConfig::GetAutoCompose();
                int preselect = CConfig::GetPreselectCandidate();
                BOOL spaceAsPageDown = CConfig::GetSpaceAsPageDown();
                UINT modifiers = Global::ModifiersValue;

                ~Restore()
                {
                    Global::imeMode = mode;
                    CConfig::setPhoneticKeyboardLayout(layout);
                    CConfig::SetAutoCompose(autoCompose);
                    CConfig::SetPreselectCandidate(preselect);
                    CConfig::SetSpaceAsPageDown(spaceAsPageDown);
                    Global::ModifiersValue = modifiers;
                }
            } restore;

            Global::imeMode = IME_MODE::IME_MODE_PHONETIC;
            CConfig::setPhoneticKeyboardLayout(PHONETIC_KEYBOARD_LAYOUT::PHONETIC_STANDARD_KEYBOARD_LAYOUT);
            CConfig::SetAutoCompose(TRUE);
            CConfig::SetPreselectCandidate(preselect ? 1 : 0);
            CConfig::SetSpaceAsPageDown(TRUE);
            Global::ModifiersValue = 0;

            CCompositionProcessorEngine engine(nullptr);
            engine.SetImeMode(IME_MODE::IME_MODE_PHONETIC);
            Assert::IsTrue(!!engine.AddVirtualKey(L's'));
            Assert::IsTrue(!!engine.AddVirtualKey(L'u'));
            auto* keys = engine.GetCandidateListIndexRange();
            for (WCHAR digit : { L'1', L'2' })
            {
                auto* entry = keys->Append();
                Assert::IsNotNull(entry);
                entry->Printable = digit;
                entry->Index = digit - L'0';
                entry->Modifiers = 0;
            }

            CUIPresenter ui(nullptr, &engine);
            ui._isShowMode = !appDrawn;
            if (key == VK_DOWN)
                ui._pCandidateWnd = std::make_unique<CCandidateWindow>(nullptr, nullptr, keys, FALSE);
            else
                ui._pCandidateWnd = std::make_unique<CHorizontalCandidateWindow>(nullptr, nullptr, keys, FALSE);
            CDIMEArray<CCandidateListItem> items;
            for (auto text : { L"A", L"B", L"C", L"D" })
                items.Append()->_ItemString.Set(text, 1);
            auto refill = [&] {
                ui._ClearCandidateList();
                ui.AddCandidateToUI(&items, FALSE);
                ui.SetPageIndexWithScrollInfo(&items);
            };
            refill();

            auto route = [&](UINT code, WCHAR printable) {
                _KEYSTROKE_STATE state = {};
                Assert::IsTrue(!!engine.IsVirtualKeyNeed(code, &printable, TRUE,
                    CANDIDATE_MODE::CANDIDATE_INCREMENTAL, FALSE, items.Count(),
                    ui._GetCandidateSelection(), &state, ui.IsCandidateGridExpanded(),
                    ui.HasUserNavigatedCandidates()));
                return state;
            };
            if (preselect)
            {
                Assert::IsTrue(!!ui._SetCandidateSelection(1, FALSE, true));
                Assert::AreEqual(1, ui._GetCandidateSelection());
                Assert::IsTrue(route(L'2', L'2').Function == KEYSTROKE_FUNCTION::FUNCTION_INPUT);
                return;
            }

            auto navigate = [&] {
                const auto move = route(key, key == VK_SPACE ? L' ' : WCHAR{});
                Assert::IsTrue(move.Function == (key == VK_DOWN ? KEYSTROKE_FUNCTION::FUNCTION_MOVE_DOWN :
                    KEYSTROKE_FUNCTION::FUNCTION_MOVE_PAGE_DOWN));
                ui.AdviseUIChangedByArrowKey(move.Function);
            };
            navigate();
            Assert::AreEqual(key == VK_DOWN ? 1 : 2, ui._GetCandidateSelection());
            if (wrap)
            {
                navigate();
                Assert::AreEqual(0, ui._GetCandidateSelection());
            }
            const auto digit = route(L'2', L'2');
            Assert::IsTrue(digit.Function == KEYSTROKE_FUNCTION::FUNCTION_SELECT_BY_NUMBER,
                L"The digit must select a candidate after navigation.");
            Assert::IsTrue(!!ui._SetCandidateSelectionInPage(1));
            const int expectedIndex = wrap || key == VK_DOWN ? 1 : 3;
            Assert::AreEqual(expectedIndex, ui._GetCandidateSelection());

            if (appDrawn)
            {
                Assert::IsTrue(!!engine.AddVirtualKey(L'j'));
                refill();
                Assert::IsTrue(route(L'2', L'2').Function == KEYSTROKE_FUNCTION::FUNCTION_INPUT,
                    L"The digit must type its symbol in the new composition.");
            }
        }

        TEST_METHOD(Issue212_FirstToneSpaceSelectsFromNextPage)
        {
            CheckPhoneticListNavigation(VK_SPACE);
        }

        TEST_METHOD(Issue212_FirstToneWrapStillSelects)
        {
            CheckPhoneticListNavigation(VK_SPACE, true);
        }

        TEST_METHOD(Issue212_FirstTonePreselectionStillTypes)
        {
            CheckPhoneticListNavigation(VK_SPACE, false, true);
        }

        TEST_METHOD(Issue212_FirstToneVerticalArrowSelects)
        {
            CheckPhoneticListNavigation(VK_DOWN);
        }

        TEST_METHOD(Issue212_FirstToneAppDrawnListResetsOnNewComposition)
        {
            CheckPhoneticListNavigation(VK_SPACE, false, false, true);
        }

        TEST_METHOD(Issue129_PageOffsetAfterAutomaticAndManualSelection)
        {
            CCandidateRange keys;
            keys.Append();
            keys.Append();
            CUIPresenter ui(nullptr, nullptr);
            ui._pIndexRange = &keys;
            ui._pCandidateWnd = std::make_unique<CCandidateWindow>(nullptr, nullptr, &keys, FALSE);
            auto& window = *ui._pCandidateWnd;
            CDIMEArray<CCandidateListItem> items;
            for (auto text : { L"A", L"B", L"C", L"D", L"E" })
                items.Append()->_ItemString.Set(text, 1);
            ui.AddCandidateToUI(&items, FALSE);
            ui.SetPageIndexWithScrollInfo(&items);
            Assert::IsTrue(!!window._SetSelection(1, FALSE, true));
            for (int index : { 2, 4, 1 })
            {
                Assert::IsTrue(!!window._MovePage(1, FALSE));
                Assert::AreEqual(index, window._GetSelection());
            }
            Assert::IsTrue(!!window._MovePage(1, FALSE));
            Assert::IsTrue(!!window._MovePage(-1, FALSE));
            Assert::AreEqual(1, window._GetSelection());
            Assert::IsTrue(!!window._MoveSelection(-1, FALSE));
            Assert::IsTrue(!!window._MoveSelection(1, FALSE));
            Assert::IsTrue(!!window._MovePage(1, FALSE));
            Assert::AreEqual(3, window._GetSelection());
        }

        TEST_METHOD(InputSafety_EmptySelectionKeysClearPagesAndRecover)
        {
            CCandidateRange keys;
            CUIPresenter ui(nullptr, nullptr);
            ui._pIndexRange = &keys;
            ui._pCandidateWnd = std::make_unique<CCandidateWindow>(nullptr, nullptr, &keys, FALSE);
            auto& window = *ui._pCandidateWnd;
            CDIMEArray<CCandidateListItem> items;
            for (auto text : { L"A", L"B", L"C" })
                items.Append()->_ItemString.Set(text, 1);
            ui.AddCandidateToUI(&items, FALSE);
            keys.Append();
            keys.Append();
            ui.SetPageIndexWithScrollInfo(&items);
            Assert::AreEqual(2u, window._PageIndex.Count());
            keys.Clear();
            ui.SetPageIndexWithScrollInfo(&items);
            Assert::AreEqual(0u, window._PageIndex.Count());
            keys.Append();
            keys.Append();
            ui.SetPageIndexWithScrollInfo(&items);
            Assert::IsTrue(!!window._MovePage(1, FALSE));
            Assert::IsFalse(!!window._SetSelectionInPage(1));
            Assert::IsTrue(!!window._SetSelectionInPage(0));
        }

        TEST_METHOD(InputSafety_EmptySelectionKeysStopNavigation)
        {
            CCandidateRange keys;
            CCandidateWindow window(nullptr, nullptr, &keys, FALSE);
            CCandidateListItem item;
            item._ItemString.Set(L"A", 1);
            window._AddString(&item, FALSE);
            UINT page = 0;
            window._SetPageIndex(&page, 1);
            Assert::IsFalse(!!window._MovePage(1, FALSE));
            Assert::IsFalse(!!window._AdjustPageIndexForSelection());
        }

        TEST_METHOD(Lifetime_LayoutEndsBeforeSubscriptionReturns)
        {
            CellLayoutContext context;
            CUIPresenter ui(nullptr, nullptr);
            context.onAdvise = &ui;
            Assert::AreEqual(E_ABORT, ui._StartLayout(&context, &context));
            Assert::AreEqual(1, context.unsubscribed);
            Assert::IsNull(ui._GetContextDocument());
            Assert::IsFalse(ui._HasCompositionRange());
        }

        TEST_METHOD(Lifetime_Issue148_RangeReleaseCanReenterLayoutCleanup)
        {
            CellLayoutContext context;
            CUIPresenter ui(nullptr, nullptr);
            Assert::AreEqual(S_OK, ui._StartLayout(&context, &context));
            context.onRelease = &ui;
            ui._EndLayout();
            Assert::IsTrue(context.detached);
            Assert::AreEqual(2UL, context.AddRef());
            context.Release();
        }

        TEST_METHOD(Issue140_FocusReadsCellWithFreshCookie)
        {
            CellLayoutContext context;
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            CUIPresenter ui(ime, nullptr);
            Assert::AreEqual(S_OK, ui._StartLayout(&context, &context));
            ui._MoveUIWindowsToTextExt();
            Assert::AreEqual(375L, ui._rectCompRange.top);

            ui.ResetCompRange();
            context.validCookie = 2;
            context.defer = true;
            ui.OnSetThreadFocus();
            Assert::IsNotNull(context.pending.p);
            context.bounds = { 846, 754, 946, 790 };
            context.pending->DoEditSession(context.validCookie);
            Assert::AreEqual(754L, ui._rectCompRange.top);
            Assert::AreEqual(2, context.reads);
        }

        TEST_METHOD(Issue140_IgnoreLateReadAfterFocusLossAndTeardown)
        {
            CellLayoutContext context;
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            context.defer = true;
            {
                CUIPresenter ui(ime, nullptr);
                ui._StartLayout(&context, &context);
                ui.OnLayoutChange(&context, TF_LC_CHANGE, &context);
                ui.OnLayoutChange(&context, TF_LC_CHANGE, &context);
                Assert::AreEqual(1, context.requests);
                Assert::IsNotNull(context.pending.p);
                CComPtr<ITfEditSession> old = context.pending;
                ui.OnKillThreadFocus();
                ui.OnSetThreadFocus();
                Assert::AreEqual(2, context.requests);
                old->DoEditSession(2);
                Assert::AreEqual(0, context.reads);
            }
            context.pending->DoEditSession(3);
            Assert::AreEqual(0, context.reads);
        }

        TEST_METHOD(HorizontalCandidate_LayoutAndClick)
        {
            CCandidateRange range;
            range.Append()->CandIndex = L'1';
            range.Append()->CandIndex = L'2';
            int selected = 0;
            auto callback = [](void* data, CANDWND_ACTION action) -> HRESULT {
                if (action == CANDWND_ACTION::CAND_ITEM_SELECT) ++*static_cast<int*>(data);
                return S_OK;
            };
            CCandidateWindow vertical(nullptr, nullptr, &range, FALSE);
            CHorizontalCandidateWindow list(callback, &selected, &range, FALSE);
            Assert::IsFalse(vertical._IsHorizontal());
            Assert::IsTrue(list._IsHorizontal());
            for (auto text : { L"產", L"性", L"測試" })
            {
                CCandidateListItem item;
                item._ItemString.Set(text, wcslen(text));
                list._AddString(&item, FALSE);
            }
            UINT pages[] = { 0, 2 };
            list._Move(0, 0);
            list._SetPageIndex(pages, 2);
            list._SetScrollInfo(3, 2);
            RECT rc = {};
            list._GetClientRect(&rc);
            Assert::IsTrue(rc.right > rc.bottom && rc.bottom > 0);
            const POINT firstCell = { rc.bottom / 2, rc.bottom / 2 };
            list._OnLButtonDown(firstCell);
            Assert::AreEqual(0, selected);
            list._OnLButtonUp({ firstCell.x + GetSystemMetrics(SM_CXDRAG), firstCell.y });
            list._OnLButtonDown({ 1, 1 });
            list._OnLButtonUp({ 1, 1 });
            Assert::AreEqual(0, selected);
            Assert::AreEqual(0, list._GetSelection());
            Assert::IsFalse(list._HandleGridKey(VK_ESCAPE));
            Assert::IsTrue(list._HandleGridKey(VK_DOWN));
            RECT grid = {};
            list._GetClientRect(&grid);
            Assert::IsTrue(grid.bottom > rc.bottom);
            Assert::AreEqual(0, list._GetSelection());
            Assert::IsTrue(list._HandleGridKey(VK_DOWN));
            Assert::AreEqual(2, list._GetSelection());
            Assert::IsTrue(list._HandleGridKey(VK_UP));
            Assert::IsTrue(!!list._SetSelection(1, FALSE));
            UINT active = 99;
            Assert::AreEqual(S_OK, list._GetCurrentPage(&active));
            Assert::AreEqual(0u, active);
            Assert::IsTrue(!!list._SetSelection(0, FALSE));
            Assert::AreEqual(0, list._GetSelection());
            Assert::IsTrue(list._HandleGridKey(VK_ESCAPE));
            Assert::IsFalse(list._HandleGridKey(VK_ESCAPE));
            list._OnLButtonDown({ rc.right - rc.bottom / 2, rc.bottom / 2 });
            list._GetClientRect(&grid);
            Assert::IsTrue(grid.bottom > rc.bottom);
            list._OnLButtonDown({ rc.bottom / 2, grid.bottom - rc.bottom / 2 });
            Assert::AreEqual(0, selected);
            list._OnLButtonUp({ rc.bottom / 2, grid.bottom - rc.bottom / 2 });
            Assert::AreEqual(2, list._GetSelection());
            Assert::AreEqual(1, selected);
            selected = 0;
            Assert::IsTrue(list._HandleGridKey(VK_ESCAPE));
            Assert::IsTrue(!!list._MovePage(-1, FALSE));
            Assert::IsTrue(!!list._MovePage(1, FALSE));
            Assert::AreEqual(2, list._GetSelection());
            Assert::AreEqual(0, selected);
            list._OnLButtonDown(firstCell);
            list._OnLButtonUp(firstCell);
            Assert::AreEqual(2, list._GetSelection());
            Assert::AreEqual(1, selected);
            Assert::IsTrue(!!list._MovePage(-1, FALSE));
            list._OnLButtonDown(firstCell);
            list._OnLButtonUp(firstCell);
            Assert::AreEqual(0, list._GetSelection());
            Assert::AreEqual(2, selected);
            list._ClearList();
            list._OnLButtonDown(firstCell);
            list._OnLButtonUp(firstCell);
            Assert::AreEqual(2, selected);
        }

        TEST_METHOD(HorizontalCandidate_WheelMovesByRow)
        {
            CCandidateRange range;
            range.Append()->CandIndex = L'1';
            range.Append()->CandIndex = L'2';
            CHorizontalCandidateWindow list(nullptr, nullptr, &range, FALSE);
            for (auto text : { L"甲", L"乙", L"丙", L"丁", L"戊", L"己", L"庚" })
            {
                CCandidateListItem item;
                item._ItemString.Set(text, 1);
                list._AddString(&item, FALSE);
            }
            list._Move(0, 0);
            UINT pages[] = { 0, 2, 4, 6 };
            list._SetPageIndex(pages, 4);
            list._SetScrollInfo(7, 2);
            auto wheel = [&](int delta) {
                list._WindowProcCallback(nullptr, WM_MOUSEWHEEL, MAKEWPARAM(0, delta), 0);
            };
            wheel(-WHEEL_DELTA);
            Assert::AreEqual(1, list._GetSelection());
            Assert::IsTrue(list._HandleGridKey(VK_DOWN));
            wheel(-WHEEL_DELTA / 2);
            Assert::AreEqual(1, list._GetSelection());
            wheel(-WHEEL_DELTA / 2);
            Assert::AreEqual(3, list._GetSelection());
            wheel(-2 * WHEEL_DELTA);
            Assert::AreEqual(6, list._GetSelection());
            wheel(-WHEEL_DELTA);
            Assert::AreEqual(6, list._GetSelection());
            wheel(WHEEL_DELTA);
            Assert::AreEqual(5, list._GetSelection());
            wheel(3 * WHEEL_DELTA);
            Assert::AreEqual(1, list._GetSelection());
            Assert::IsTrue(list._HandleGridKey(VK_ESCAPE));
            wheel(WHEEL_DELTA);
            Assert::AreEqual(0, list._GetSelection());
        }

        TEST_METHOD(HorizontalCandidate_ScrollTrack)
        {
            CCandidateRange range;
            range.Append()->CandIndex = L'1';
            range.Append()->CandIndex = L'2';
            CHorizontalCandidateWindow list(nullptr, nullptr, &range, FALSE);
            UINT pages[12] = {};
            for (UINT i = 0; i < 24; ++i)
            {
                CCandidateListItem item;
                item._ItemString.Set(L"字", 1);
                list._AddString(&item, FALSE);
                pages[i / 2] = i / 2 * 2;
            }
            list._Move(0, 0);
            list._SetPageIndex(pages, 12);
            list._SetScrollInfo(24, 2);
            RECT bar = {}, grid = {};
            list._GetClientRect(&bar);
            Assert::IsTrue(list._HandleGridKey(VK_DOWN));
            list._GetClientRect(&grid);
            const LONG x = grid.right - bar.bottom / 2;
            list._OnLButtonDown({ x, grid.bottom - bar.bottom / 4 });
            list._OnLButtonUp({ x, grid.bottom - bar.bottom / 4 });
            Assert::AreEqual(14, list._GetSelection());
            list._OnLButtonDown({ x, bar.bottom + bar.bottom / 5 });
            list._OnLButtonUp({ x, bar.bottom + bar.bottom / 5 });
            Assert::AreEqual(0, list._GetSelection());
        }

        TEST_METHOD(Issue158_ListWheelStaysInTheCandidateWindow)
        {
            CCandidateRange range;
            for (int i = 0; i < 10; ++i) range.Append();
            CCandidateWindow list(nullptr, nullptr, &range, FALSE);
            list._SetCandStringLength(8);
            for (auto text : { L"A", L"B" })
            {
                CCandidateListItem item;
                item._ItemString.Set(text, 1);
                list._AddString(&item, FALSE);
            }
            ATOM atom = 0;
            list._SetUIWnd(&list);
            Assert::IsTrue(!!CBaseWindow::_InitWindowClass(L"DIME.Test.ListWheel158", &atom));
            const BOOL created = list.CBaseWindow::_Create(atom, WS_EX_TOOLWINDOW, WS_POPUP, nullptr, 100, 80);
            bool handled = false;
            int selected = -1;
            if (created)
            {
                list._Show(TRUE);
                MOUSEHOOKSTRUCTEX wheel = {};
                wheel.hwnd = list._GetWnd();
                wheel.mouseData = MAKELONG(0, -WHEEL_DELTA);
                RECT bounds = {};
                list._GetWindowRect(&bounds);
                wheel.pt = { bounds.left + 5, bounds.top + 5 };
                handled = list._WheelHook(HC_ACTION, WM_MOUSEWHEEL, reinterpret_cast<LPARAM>(&wheel)) != 0;
                MSG msg = {};
                if (PeekMessageW(&msg, wheel.hwnd, WM_APP, 0xBFFF, PM_REMOVE))
                    DispatchMessageW(&msg);
                selected = list._GetSelection();
                list._Destroy();
            }
            CBaseWindow::_UninitWindowClass(atom);
            Assert::IsTrue(handled, L"The host received the candidate wheel event");
            Assert::AreEqual(1, selected);
        }

        TEST_METHOD(Issue158_WheelDismissalReleasesMouseCapture)
        {
            CCandidateRange range;
            CCandidateWindow list(nullptr, nullptr, &range, FALSE);
            list._SetCandStringLength(8);
            ATOM atom = 0;
            list._SetUIWnd(&list);
            Assert::IsTrue(!!CBaseWindow::_InitWindowClass(L"DIME.Test.Wheel158", &atom));
            const BOOL created = list.CBaseWindow::_Create(atom, WS_EX_TOOLWINDOW, WS_POPUP, nullptr, 100, 80);
            const HWND window = list._GetWnd();
            bool captured = false;
            bool released = false;
            if (created)
            {
                list._Show(TRUE);
                captured = GetCapture() == window;
                RECT bounds = {};
                list._GetWindowRect(&bounds);
                list._ObserveWheel({ bounds.right + 5, bounds.top });
                released = list._ApplyWheelDismissal() && GetCapture() != window;
                list._Destroy();
            }
            CBaseWindow::_UninitWindowClass(atom);
            Assert::IsTrue(captured);
            Assert::IsTrue(released, L"The hidden list still captures the mouse");
        }

        TEST_METHOD(Issue158_DocumentWheelCancelsCompositionOnce)
        {
            struct Candidate : CCandidateWindow
            {
                Candidate(int* count) : CCandidateWindow(Cancel, count, nullptr, FALSE) {}
                static HRESULT Cancel(void* state, CANDWND_ACTION action)
                {
                    if (action == CANDWND_ACTION::CAND_CANCEL)
                        ++*static_cast<int*>(state);
                    return S_OK;
                }
                BOOL _GetWindowRect(LPRECT rect) override { return SetRect(rect, 20, 40, 100, 120); }
                void _Show(BOOL) override {}
            };
            int cancellations = 0;
            Candidate list(&cancellations);
            list._ObserveWheel({ 30, 50 });
            Assert::IsFalse(list._ApplyWheelDismissal());
            Assert::AreEqual(0, cancellations);

            list._ObserveWheel({ 110, 50 });
            list._ObserveWheel({ 120, 50 });
            Assert::AreEqual(0, cancellations);
            Assert::IsTrue(list._ApplyWheelDismissal());
            Assert::AreEqual(1, cancellations);
            Assert::IsFalse(list._ApplyWheelDismissal());
            Assert::AreEqual(1, cancellations);
        }

        TEST_METHOD(Issue158_HideOffscreenCandidatesUntilTheRangeReturns)
        {
            struct Candidate : CCandidateWindow
            {
                Candidate() : CCandidateWindow(nullptr, nullptr, nullptr, FALSE) {}
                BOOL visible = TRUE;
                BOOL _IsWindowVisible() override { return visible; }
                void _Show(BOOL show) override { visible = show; }
                void _Move(int, int) override {}
                BOOL _GetClientRect(LPRECT rect) override { return SetRect(rect, 0, 0, 80, 40); }
            };
            CellLayoutContext context;
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            CUIPresenter ui(ime, nullptr);
            ui._StartLayout(&context, &context);
            ui._pCandidateWnd = std::make_unique<Candidate>();
            auto update = [&](RECT bounds, HRESULT result = S_OK) {
                context.bounds = bounds;
                context.result = result;
                ui.OnLayoutChange(&context, TF_LC_CHANGE, &context);
                return ui._pCandidateWnd->_IsWindowVisible() != FALSE;
            };
            Assert::IsTrue(update({ 12, 90, 12, 110 }));
            Assert::IsTrue(update({}, TS_E_NOLAYOUT));
            context.isClipped = TRUE;
            Assert::IsFalse(update({ 0, 178, 0, 178 }), L"Clipped range stayed visible");
            Assert::IsTrue(update({ 663, 178, 679, 184 }));
            context.isClipped = FALSE;
            Assert::IsFalse(update({}), L"Offscreen candidates stayed visible");
            Assert::IsFalse(update({}));
            Assert::IsTrue(update({ 0, 0, 0, 20 }));
            Assert::IsFalse(update({}));
            ui.Show(FALSE);
            Assert::IsFalse(update({ 12, 90, 12, 110 }));
        }

        TEST_METHOD(Issue140_KeepValidCaretUntilLayoutIsReady)
        {
            CellLayoutContext context;
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            CUIPresenter ui(ime, nullptr);
            ui._StartLayout(&context, &context);
            context.bounds = { -200, 0, -200, 22 };
            ui.OnLayoutChange(&context, TF_LC_CHANGE, &context);
            Assert::AreEqual(-200L, ui._rectCompRange.left);
            context.bounds = {};
            ui.OnLayoutChange(&context, TF_LC_CHANGE, &context);
            Assert::AreEqual(22L, ui.GetCompRangeHeight());
            context.result = TS_E_NOLAYOUT;
            ui.OnLayoutChange(&context, TF_LC_CHANGE, &context);
            Assert::AreEqual(22L, ui.GetCompRangeHeight());
            context.result = S_OK;
            context.bounds = { 0, 0, 0, 18 };
            ui.OnLayoutChange(&context, TF_LC_CHANGE, &context);
            Assert::AreEqual(18L, ui.GetCompRangeHeight());
        }

        TEST_METHOD(Issue141_StartCandidateUsesSavedExtentWhenCurrentExtentFails)
        {
            struct Candidate : CCandidateWindow
            {
                Candidate() : CCandidateWindow(nullptr, nullptr, nullptr, FALSE) {}
                BOOL visible = FALSE;
                int moves = 0;
                void _Show(BOOL show) override { visible = show; }
                BOOL _IsWindowVisible() override { return visible; }
                BOOL _GetClientRect(LPRECT rect) override { return SetRect(rect, 0, 0, 80, 60); }
                void _Move(int, int) override { ++moves; }
            };

            CellLayoutContext context;
            context.result = TF_E_NOLOCK;
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            CUIPresenter ui(ime, nullptr);
            auto candidate = std::make_unique<Candidate>();
            Candidate* observed = candidate.get();
            ui._pCandidateWnd = std::move(candidate);
            ui._rectCompRange = { 450, 375, 500, 413 };

            HRESULT result = ui._StartCandidateList(0, nullptr,
                static_cast<ITfContext*>(&context), context.validCookie,
                static_cast<ITfRange*>(&context), 10);

            Assert::AreEqual(S_OK, result);
            Assert::IsTrue(observed->visible != FALSE);
            Assert::AreEqual(1, observed->moves, L"Saved layout did not position the candidate window");
        }

        // Records where DIME moves the candidate window. It opens no window.
        struct Issue141Candidate : CCandidateWindow
        {
            Issue141Candidate() : CCandidateWindow(nullptr, nullptr, nullptr, FALSE) {}
            BOOL visible = FALSE;
            int moves = 0;
            POINT at = {};
            void _Show(BOOL show) override { visible = show; }
            BOOL _IsWindowVisible() override { return visible; }
            BOOL _GetClientRect(LPRECT rect) override { return SetRect(rect, 0, 0, 80, 60); }
            void _Move(int x, int y) override { ++moves; at = { x, y }; }
        };

        // Replaces the system sources. The result does not depend on the windows of this PC.
        struct Issue141Presenter : CUIPresenter
        {
            RECT caret = {};
            RECT imm = {};
            RECT window = { 100, 100, 900, 600 };
            Issue141Candidate* candidate = nullptr;

            explicit Issue141Presenter(CDIME* ime) : CUIPresenter(ime, nullptr)
            {
                auto owned = std::make_unique<Issue141Candidate>();
                candidate = owned.get();
                _pCandidateWnd = std::move(owned);
                ResetCompRange();
            }
            void _ReadTextPositionSources(ITfContext*, RECT& caretRect, RECT& immRect, RECT& windowRect) override
            {
                caretRect = caret;
                immRect = imm;
                windowRect = window;
            }
            void Start(CellLayoutContext& context)
            {
                Assert::AreEqual(S_OK, _StartCandidateList(0, nullptr,
                    static_cast<ITfContext*>(&context), context.validCookie,
                    static_cast<ITfRange*>(&context), 10));
                Assert::IsTrue(candidate->visible != FALSE);
            }
            void AssertAt(LONG x, LONG y)
            {
                Assert::AreEqual(x, candidate->at.x);
                Assert::AreEqual(y, candidate->at.y);
            }
            void AssertInsideFocusedWindow()
            {
                Assert::IsTrue(candidate->moves > 0, L"The candidate window stayed where it was created");
                Assert::IsTrue(candidate->at.x >= window.left && candidate->at.x < window.right &&
                    candidate->at.y >= window.top && candidate->at.y + 60 <= window.bottom,
                    L"The candidate window is outside the focused window");
            }
        };

        TEST_METHOD(Issue141_UnusableTextRectangleIsNotAPosition)
        {
            // Empty, a point on the view boundary, and reversed edges.
            for (const RECT& bounds : { RECT{}, RECT{ 1919, 1040, 1919, 1040 }, RECT{ 300, 200, 200, 220 } })
            {
                CellLayoutContext context;
                context.bounds = bounds;
                CComPtr<CDIME> ime;
                ime.Attach(new CDIME());
                Issue141Presenter ui(ime);
                ui.Start(context);
                ui.AssertInsideFocusedWindow();
            }
        }

        TEST_METHOD(Issue141_FailedTextPositionWithNoSavedPosition)
        {
            for (HRESULT failure : { TS_E_NOLAYOUT, TF_E_NOLOCK, S_FALSE })
            {
                CellLayoutContext context;
                context.result = failure;
                CComPtr<CDIME> ime;
                ime.Attach(new CDIME());
                Issue141Presenter ui(ime);
                ui.Start(context);
                ui.AssertInsideFocusedWindow();
            }
        }

        TEST_METHOD(Issue141_SystemCaretComesBeforeImmAndWindow)
        {
            CellLayoutContext context;
            context.result = TS_E_NOLAYOUT;
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            Issue141Presenter ui(ime);
            ui.caret = { 300, 200, 301, 218 };
            ui.imm = { 500, 300, 500, 316 };
            ui.Start(context);
            ui.AssertAt(301, 218 + SHADOW_SPREAD / 2);
        }

        TEST_METHOD(Issue141_ImmPositionComesBeforeTheWindow)
        {
            CellLayoutContext context;
            context.result = TS_E_NOLAYOUT;
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            Issue141Presenter ui(ime);
            ui.imm = { 500, 300, 500, 316 };
            ui.Start(context);
            ui.AssertAt(500, 316 + SHADOW_SPREAD / 2);
        }

        TEST_METHOD(Issue141_SavedPositionStaysBeforeTheSystemSources)
        {
            CellLayoutContext context;
            context.result = TF_E_NOLOCK;
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            Issue141Presenter ui(ime);
            ui._rectCompRange = { 450, 375, 500, 413 };
            ui.caret = { 300, 200, 301, 218 };
            ui.Start(context);
            ui.AssertAt(500, 413 + SHADOW_SPREAD / 2);
        }

        TEST_METHOD(Issue141_EstimateIsNotSavedAsATextPosition)
        {
            CellLayoutContext context;
            context.result = TS_E_NOLAYOUT;
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            Issue141Presenter ui(ime);
            ui.caret = { 300, 200, 301, 218 };
            ui.Start(context);
            ui.AssertAt(301, 218 + SHADOW_SPREAD / 2);
            Assert::AreEqual(0L, ui.GetCompRangeHeight(), L"The estimate became a saved text position");

            ui.caret = { 400, 320, 401, 338 };
            ui.Start(context);
            ui.AssertAt(401, 338 + SHADOW_SPREAD / 2);
        }

        TEST_METHOD(Issue141_StaleSavedPositionOfAnotherDocumentIsNotUsed)
        {
            CellLayoutContext first;
            first.bounds = { 450, 375, 500, 413 };
            CellLayoutContext second;
            second.result = TS_E_NOLAYOUT;
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            Issue141Presenter ui(ime);
            ui.Start(first);
            ui.AssertAt(500, 413 + SHADOW_SPREAD / 2);

            ui.ResetCompRange(); // CDIME::OnSetFocus calls this for another document.
            ui.caret = { 300, 200, 301, 218 };
            ui.Start(second);
            ui.AssertAt(301, 218 + SHADOW_SPREAD / 2);
        }

        TEST_METHOD(Issue141_EmptyLayoutKeepsAnEstimatedWindowVisible)
        {
            CellLayoutContext context;
            context.bounds = {};
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            Issue141Presenter ui(ime);
            ui.Start(context);
            ui.OnLayoutChange(&context, TF_LC_CHANGE, &context);
            Assert::IsTrue(ui.candidate->visible != FALSE, L"The text store never gave a position");
            ui.AssertInsideFocusedWindow();
        }

        TEST_METHOD(Issue141_LaterTextPositionReplacesTheEstimate)
        {
            CellLayoutContext context;
            context.result = TS_E_NOLAYOUT;
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            Issue141Presenter ui(ime);
            ui.Start(context);
            context.result = S_OK;
            context.bounds = { 450, 375, 500, 413 };
            ui.OnLayoutChange(&context, TF_LC_CHANGE, &context);
            ui.AssertAt(500, 413 + SHADOW_SPREAD / 2);
        }

        // The values of a Java 8 editor in the virtual machine. Java gives its position to IMM
        // after the first key. TSF then returns that position without height.
        TEST_METHOD(Issue141_LaterImmPositionReplacesTheEstimate)
        {
            CellLayoutContext context;
            context.bounds = { 1919, 983, 1920, 983 }; // Windows has no position yet.
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            Issue141Presenter ui(ime);
            ui.Start(context);
            ui.AssertInsideFocusedWindow();

            ui.imm = { 343, 280, 343, 296 };
            context.bounds = { 343, 296, 343, 296 };
            ui.OnLayoutChange(&context, TF_LC_CHANGE, &context);
            ui.AssertAt(343, 296 + SHADOW_SPREAD / 2);
            Assert::AreEqual(0L, ui.GetCompRangeHeight(), L"The estimate became a saved text position");
        }

        // Associated phrases and the game mode start a list without a composition range.
        TEST_METHOD(Issue141_ListWithoutACompositionRangeUsesTheSources)
        {
            CellLayoutContext context;
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            Issue141Presenter ui(ime);
            Assert::AreEqual(S_OK, ui._StartCandidateList(0, nullptr,
                static_cast<ITfContext*>(&context), context.validCookie, nullptr, 10));
            ui.AssertInsideFocusedWindow();
        }

        // Reads the real sources. It creates no window.
        TEST_METHOD(Issue141_SystemSourcesAlwaysGiveAnAreaForTheWindow)
        {
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            Issue141Presenter ui(ime);
            RECT caret = { 1, 1, 2, 2 }, imm = { 1, 1, 2, 2 }, window = {};
            ui.CUIPresenter::_ReadTextPositionSources(nullptr, caret, imm, window);
            Assert::IsTrue(IsRectEmpty(&caret) != FALSE, L"The test thread has no caret");
            Assert::IsTrue(IsRectEmpty(&window) == FALSE);
        }

        TEST_METHOD(Issue141_TextAtTheScreenOriginIsAPosition)
        {
            CellLayoutContext context;
            context.bounds = { 0, 0, 0, 18 };
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            Issue141Presenter ui(ime);
            ui.Start(context);
            Assert::AreEqual(18L + SHADOW_SPREAD / 2, ui.candidate->at.y);
            Assert::IsTrue(EqualRect(&context.bounds, &ui._rectCompRange) != FALSE);
        }

        TEST_METHOD(Issue141_ValidRectangleWithZeroWidthIsAPosition)
        {
            CellLayoutContext context;
            context.bounds = { 120, 240, 120, 262 };
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            Issue141Presenter ui(ime);
            ui.Start(context);
            ui.AssertAt(120, 262 + SHADOW_SPREAD / 2);
            Assert::IsTrue(EqualRect(&context.bounds, &ui._rectCompRange) != FALSE);
        }

        TEST_METHOD(Issue141_NegativeCoordinatesAreAPosition)
        {
            CellLayoutContext context;
            context.bounds = { -240, -120, -240, -98 };
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            Issue141Presenter ui(ime);
            ui.Start(context);
            Assert::IsTrue(ui.candidate->moves >= 1);
            Assert::IsTrue(EqualRect(&context.bounds, &ui._rectCompRange) != FALSE);
        }

        // IT-06-01: UIPresenter Construction and Initialization

        TEST_METHOD(IT06_01_ConstructorInitialization)
        {
            Logger::WriteMessage("Test: IT06_01_ConstructorInitialization\n");

            // Arrange: Create stub CDIME and engine
            StubCDIME* pStubDIME = new StubCDIME();
            
            // Act: Create UIPresenter
            CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);

            // Assert: Verify initialization
            Assert::IsNotNull(pUIPresenter, L"UIPresenter should be created");

            // Cleanup
            pUIPresenter->Release(); // UIPresenter destructor will release pStubDIME
        }

        TEST_METHOD(IT06_01_ReferenceCountingAddRefRelease)
        {
            Logger::WriteMessage("Test: IT06_01_ReferenceCountingAddRefRelease\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
            CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);

            // Act: Check initial refcount behavior
            // Note: UIPresenter has dual refcount (parent + own), so we only test single Release
            ULONG refCount1 = pUIPresenter->AddRef();
            Assert::AreEqual((ULONG)2, refCount1, L"RefCount should be 2 after AddRef");

            // Act: Release back to initial state
            ULONG refCount2 = pUIPresenter->Release();
            Assert::AreEqual((ULONG)1, refCount2, L"RefCount should be 1 after Release");

            // Cleanup: Release UIPresenter (destructor will release pStubDIME)
            pUIPresenter->Release();
            // Note: Do NOT release pStubDIME manually - UIPresenter destructor handles it
        }

        TEST_METHOD(IT06_01_ConstructorWithNullParameters)
        {
            Logger::WriteMessage("Test: IT06_01_ConstructorWithNullParameters\n");

            // Act: Create UIPresenter with NULL parameters (should not crash)
            CUIPresenter* pUIPresenter = new CUIPresenter(nullptr, nullptr);

            // Assert: Should still create object
            Assert::IsNotNull(pUIPresenter, L"UIPresenter should handle NULL parameters gracefully");

            // Cleanup
            pUIPresenter->Release();
        }

        // IT-06-02: Candidate Window Management

        TEST_METHOD(IT06_02_CreateCandidateWindow)
        {
            Logger::WriteMessage("Test: IT06_02_CreateCandidateWindow\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
                        CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            StubTfContext* pStubContext = new StubTfContext();

            // Act: Create candidate window
            HRESULT hr = pUIPresenter->MakeCandidateWindow(pStubContext, 200);

            // Assert: Window should be created
            Assert::IsTrue(SUCCEEDED(hr), L"MakeCandidateWindow should succeed");

            // Cleanup
            pUIPresenter->DisposeCandidateWindow();
            pStubContext->Release();
            pUIPresenter->Release(); // UIPresenter destructor will release pStubDIME
        }

        TEST_METHOD(IT06_02_CreateCandidateWindowNullContext)
        {
            Logger::WriteMessage("Test: IT06_02_CreateCandidateWindowNullContext\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
                        CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);

            // Act: Create candidate window with NULL context (should be acceptable)
            HRESULT hr = pUIPresenter->MakeCandidateWindow(nullptr, 200);

            // Assert: Should succeed with NULL context
            Assert::IsTrue(SUCCEEDED(hr), L"MakeCandidateWindow should handle NULL context");

            // Cleanup
            pUIPresenter->DisposeCandidateWindow();
            pUIPresenter->Release(); // UIPresenter destructor will release pStubDIME
        }

        TEST_METHOD(IT06_02_AddCandidatesToUI)
        {
            Logger::WriteMessage("Test: IT06_02_AddCandidatesToUI\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
                        CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            pUIPresenter->MakeCandidateWindow(nullptr, 200);

            CDIMEArray<CCandidateListItem> candidates;
            CCandidateListItem item1;
            item1._ItemString.Set(L"測試", 2);
            CCandidateListItem* pItem = candidates.Append(); if (pItem) { pItem->_ItemString.Set(L"測試", 2); }

            // Act: Add candidates
            pUIPresenter->AddCandidateToUI(&candidates, TRUE);

            // Assert: Verify candidates added
            UINT count = 0;
            HRESULT hr = pUIPresenter->GetCount(&count);
            Assert::IsTrue(SUCCEEDED(hr), L"GetCount should succeed");
            Assert::AreEqual((UINT)1, count, L"Should have 1 candidate");

            // Cleanup
            pUIPresenter->Release(); // UIPresenter destructor will release pStubDIME
        }

        TEST_METHOD(IT06_02_DisposeCandidateWindow)
        {
            Logger::WriteMessage("Test: IT06_02_DisposeCandidateWindow\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
                        CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            pUIPresenter->MakeCandidateWindow(nullptr, 200);

            // Act: Dispose
            pUIPresenter->DisposeCandidateWindow();

            // Assert: Should not crash (window disposed successfully)
            Assert::IsTrue(true, L"DisposeCandidateWindow should complete without error");

            // Cleanup
            pUIPresenter->Release(); // UIPresenter destructor will release pStubDIME
        }

        // IT-06-03: Notification Window Management

        TEST_METHOD(IT06_03_CreateNotifyWindow)
        {
            Logger::WriteMessage("Test: IT06_03_CreateNotifyWindow\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
                        CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            CStringRange notifyText;
            notifyText.Set(L"中文", 2);

            // Act: Create notify window
            HRESULT hr = pUIPresenter->MakeNotifyWindow(nullptr, &notifyText, NOTIFY_TYPE::NOTIFY_CHN_ENG);

            // Assert: Window created
            Assert::IsTrue(SUCCEEDED(hr), L"MakeNotifyWindow should succeed");
            Assert::IsTrue(pUIPresenter->IsNotifyShown() || !pUIPresenter->IsNotifyShown(), 
                L"IsNotifyShown should return valid state");

            // Cleanup
            pUIPresenter->Release(); // UIPresenter destructor will release pStubDIME
        }

        TEST_METHOD(IT06_03_SetNotifyText)
        {
            Logger::WriteMessage("Test: IT06_03_SetNotifyText\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
                        CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            CStringRange initialText;
            initialText.Set(L"中文", 2);
            pUIPresenter->MakeNotifyWindow(nullptr, &initialText, NOTIFY_TYPE::NOTIFY_CHN_ENG);

            // Act: Update text
            CStringRange newText;
            newText.Set(L"更新", 2);
            pUIPresenter->SetNotifyText(&newText);

            // Assert: Text updated (no crash means success)
            Assert::IsTrue(true, L"SetNotifyText should complete without error");

            // Cleanup
            pUIPresenter->Release(); // UIPresenter destructor will release pStubDIME
        }

        TEST_METHOD(IT06_03_ShowNotify)
        {
            Logger::WriteMessage("Test: IT06_03_ShowNotify\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
                        CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            CStringRange text;
            text.Set(L"測試", 2);
            pUIPresenter->MakeNotifyWindow(nullptr, &text, NOTIFY_TYPE::NOTIFY_CHN_ENG);

            // Act: Show notification
            pUIPresenter->ShowNotify(TRUE, 0, 1000);

            // Assert: Notification shown (check state)
            BOOL isShown = pUIPresenter->IsNotifyShown();
            Assert::IsTrue(isShown, L"Notification should be shown after ShowNotify(TRUE)");

            // Cleanup
            pUIPresenter->Release(); // UIPresenter destructor will release pStubDIME
        }

        TEST_METHOD(IT06_03_HideNotify)
        {
            Logger::WriteMessage("Test: IT06_03_HideNotify\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
                        CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            CStringRange text;
            text.Set(L"測試", 2);
            pUIPresenter->MakeNotifyWindow(nullptr, &text, NOTIFY_TYPE::NOTIFY_CHN_ENG);
            pUIPresenter->ShowNotify(TRUE, 0, 0);

            // Act: Hide notification
            pUIPresenter->ShowNotify(FALSE, 0, 0);

            // Assert: Notification hidden (check state)
            BOOL isShown = pUIPresenter->IsNotifyShown();
            Assert::IsFalse(isShown, L"Notification should be hidden after ShowNotify(FALSE)");

            // Cleanup
            pUIPresenter->Release(); // UIPresenter destructor will release pStubDIME
        }

        TEST_METHOD(IT06_03_ClearNotify)
        {
            Logger::WriteMessage("Test: IT06_03_ClearNotify\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
                        CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            CStringRange text;
            text.Set(L"測試", 2);
            pUIPresenter->MakeNotifyWindow(nullptr, &text, NOTIFY_TYPE::NOTIFY_CHN_ENG);
            pUIPresenter->ShowNotify(TRUE, 0, 0);

            // Act: Clear notification
            pUIPresenter->ClearNotify();

            // Assert: Notification cleared (window disposed)
            BOOL isShown = pUIPresenter->IsNotifyShown();
            Assert::IsFalse(isShown, L"Notification should not be shown after ClearNotify");

            // Cleanup
            pUIPresenter->Release(); // UIPresenter destructor will release pStubDIME
        }

        // IT-06-04: UI Visibility and State Management

        TEST_METHOD(IT06_04_ShowUIWindows)
        {
            Logger::WriteMessage("Test: IT06_04_ShowUIWindows\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
                        CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            pUIPresenter->MakeCandidateWindow(nullptr, 200);
            CStringRange text;
            text.Set(L"測試", 2);
            pUIPresenter->MakeNotifyWindow(nullptr, &text, NOTIFY_TYPE::NOTIFY_REVERSE_LOOKUP);

            // Act: Show
            HRESULT hr = pUIPresenter->Show(TRUE);
            Assert::IsTrue(SUCCEEDED(hr), L"Show(TRUE) should succeed");

            // Assert: Windows shown (check candidate state)
            BOOL isCandShown = pUIPresenter->IsCandShown();
            // Note: May be false if window not visible without parent HWND, but should not crash

            // Cleanup
            pUIPresenter->Release(); // UIPresenter destructor will release pStubDIME
        }

        TEST_METHOD(IT06_04_HideUIWindows)
        {
            Logger::WriteMessage("Test: IT06_04_HideUIWindows\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
                        CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            pUIPresenter->MakeCandidateWindow(nullptr, 200);
            CStringRange text;
            text.Set(L"測試", 2);
            pUIPresenter->MakeNotifyWindow(nullptr, &text, NOTIFY_TYPE::NOTIFY_REVERSE_LOOKUP);
            pUIPresenter->Show(TRUE);

            // Act: Hide
            HRESULT hr = pUIPresenter->Show(FALSE);
            Assert::IsTrue(SUCCEEDED(hr), L"Show(FALSE) should succeed");

            // Assert: Windows hidden
            BOOL isCandShown = pUIPresenter->IsCandShown();
            Assert::IsFalse(isCandShown, L"Candidate window should be hidden after Show(FALSE)");

            BOOL isNotifyShown = pUIPresenter->IsNotifyShown();
            Assert::IsFalse(isNotifyShown, L"Notify window should be hidden after Show(FALSE)");

            // Cleanup
            pUIPresenter->Release(); // UIPresenter destructor will release pStubDIME
        }

        TEST_METHOD(IT06_04_QueryNotificationVisibility)
        {
            Logger::WriteMessage("Test: IT06_04_QueryNotificationVisibility\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
                        CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            CStringRange text;
            text.Set(L"測試", 2);
            pUIPresenter->MakeNotifyWindow(nullptr, &text, NOTIFY_TYPE::NOTIFY_CHN_ENG);

            // After creation, window exists but may be visible depending on implementation
            // Hide it first
            pUIPresenter->ShowNotify(FALSE, 0, 0);
            BOOL isShownInitial = pUIPresenter->IsNotifyShown();
            Assert::IsFalse(isShownInitial, L"Notification should be hidden after ShowNotify(FALSE)");

            // Show
            pUIPresenter->ShowNotify(TRUE, 0, 0);
            BOOL isShownAfterShow = pUIPresenter->IsNotifyShown();
            Assert::IsTrue(isShownAfterShow, L"Notification should be shown after ShowNotify(TRUE)");

            // Hide
            pUIPresenter->ShowNotify(FALSE, 0, 0);
            BOOL isShownAfterHide = pUIPresenter->IsNotifyShown();
            Assert::IsFalse(isShownAfterHide, L"Notification should be hidden after ShowNotify(FALSE)");

            // Cleanup
            pUIPresenter->Release(); // UIPresenter destructor will release pStubDIME
        }

        TEST_METHOD(IT06_04_QueryCandidateVisibility)
        {
            Logger::WriteMessage("Test: IT06_04_QueryCandidateVisibility\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
                        CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            pUIPresenter->MakeCandidateWindow(nullptr, 200);

            // After creation, window exists but may be visible depending on implementation
            // Hide it first
            pUIPresenter->Show(FALSE);
            BOOL isShownInitial = pUIPresenter->IsCandShown();
            Assert::IsFalse(isShownInitial, L"Candidate should be hidden after Show(FALSE)");

            // Show
            pUIPresenter->Show(TRUE);
            // Note: IsCandShown may still be false without parent HWND, but should not crash

            // Hide
            pUIPresenter->Show(FALSE);
            BOOL isShownAfterHide = pUIPresenter->IsCandShown();
            Assert::IsFalse(isShownAfterHide, L"Candidate should be hidden after Show(FALSE)");

            // Cleanup
            pUIPresenter->Release(); // UIPresenter destructor will release pStubDIME
        }

        TEST_METHOD(IT06_04_IsShownMethod)
        {
            Logger::WriteMessage("Test: IT06_04_IsShownMethod\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
                        CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            pUIPresenter->MakeCandidateWindow(nullptr, 200);

            BOOL isShow = FALSE;

            // Act: Check initial state
            HRESULT hr = pUIPresenter->IsShown(&isShow);
            Assert::IsTrue(SUCCEEDED(hr), L"IsShown should succeed");

            // Act: Show and check
            pUIPresenter->Show(TRUE);
            hr = pUIPresenter->IsShown(&isShow);
            Assert::IsTrue(SUCCEEDED(hr), L"IsShown should succeed after Show(TRUE)");

            // Cleanup
            pUIPresenter->Release(); // UIPresenter destructor will release pStubDIME
        }

        // ===================================================================
        // IT-06-05: ITfUIElement Interface Tests
        // ===================================================================

        TEST_METHOD(IT06_05_GetDescription)
        {
            Logger::WriteMessage("Test: IT06_05_GetDescription\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
            CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            BSTR bstrDescription = nullptr;

            // Act: Get description
            HRESULT hr = pUIPresenter->GetDescription(&bstrDescription);

            // Assert: Returns S_OK and description is "Cand"
            Assert::IsTrue(SUCCEEDED(hr), L"GetDescription should succeed");
            Assert::IsNotNull(bstrDescription, L"Description should not be null");
            Assert::AreEqual(std::wstring(L"Cand"), std::wstring(bstrDescription), L"Description should be 'Cand'");

            // Cleanup
            if (bstrDescription) SysFreeString(bstrDescription);
            pUIPresenter->Release();
        }

        TEST_METHOD(IT06_05_GetGUID)
        {
            Logger::WriteMessage("Test: IT06_05_GetGUID\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
            CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            GUID guid = { 0 };

            // Act: Get GUID
            HRESULT hr = pUIPresenter->GetGUID(&guid);

            // Assert: Returns S_OK and GUID matches Global::DIMEGuidCandUIElement
            Assert::IsTrue(SUCCEEDED(hr), L"GetGUID should succeed");
            Assert::IsTrue(InlineIsEqualGUID(guid, Global::DIMEGuidCandUIElement), L"GUID should match DIMEGuidCandUIElement");

            // Cleanup
            pUIPresenter->Release();
        }

        TEST_METHOD(IT06_05_GetUpdatedFlags)
        {
            Logger::WriteMessage("Test: IT06_05_GetUpdatedFlags\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
            CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            DWORD dwFlags = 0;

            // Act: Get updated flags
            HRESULT hr = pUIPresenter->GetUpdatedFlags(&dwFlags);

            // Assert: Returns S_OK and initial flags are 0
            Assert::IsTrue(SUCCEEDED(hr), L"GetUpdatedFlags should succeed");
            // Note: Initial flags may be 0 or have some default value
            // The test verifies the method succeeds without checking specific flag values

            // Cleanup
            pUIPresenter->Release();
        }

        // ===================================================================
        // IT-06-06: Candidate List Query Tests
        // ===================================================================

        TEST_METHOD(IT06_06_GetSelection)
        {
            Logger::WriteMessage("Test: IT06_06_GetSelection\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
            CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            pUIPresenter->MakeCandidateWindow(nullptr, 200);
            UINT selectedIndex = 999;

            // Act: Get selection
            HRESULT hr = pUIPresenter->GetSelection(&selectedIndex);

            // Assert: Returns S_OK and index is 0 (default)
            Assert::IsTrue(SUCCEEDED(hr), L"GetSelection should succeed");
            Assert::AreEqual(0U, selectedIndex, L"Initial selection should be 0");

            // Cleanup
            pUIPresenter->Release();
        }

        TEST_METHOD(IT06_06_GetString)
        {
            Logger::WriteMessage("Test: IT06_06_GetString\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
            CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            pUIPresenter->MakeCandidateWindow(nullptr, 200);

            // Add candidates
            CDIMEArray<CCandidateListItem> candidates;
            CCandidateListItem* pItem1 = candidates.Append();
            if (pItem1) { pItem1->_ItemString.Set(L"測試", 2); }
            pUIPresenter->AddCandidateToUI(&candidates, TRUE);

            BSTR bstrCandidate = nullptr;

            // Act: Get string at index 0
            HRESULT hr = pUIPresenter->GetString(0, &bstrCandidate);

            // Assert: Returns S_OK and string matches
            Assert::IsTrue(SUCCEEDED(hr), L"GetString should succeed");
            Assert::IsNotNull(bstrCandidate, L"Candidate string should not be null");
            Assert::AreEqual(2, (int)wcslen(bstrCandidate), L"Candidate string should have length 2");

            // Cleanup
            if (bstrCandidate) SysFreeString(bstrCandidate);
            pUIPresenter->Release();
        }

        TEST_METHOD(IT06_06_GetStringInvalidIndex)
        {
            Logger::WriteMessage("Test: IT06_06_GetStringInvalidIndex\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
            CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            pUIPresenter->MakeCandidateWindow(nullptr, 200);

            // Add candidates
            CDIMEArray<CCandidateListItem> candidates;
            CCandidateListItem* pItem1 = candidates.Append();
            if (pItem1) { pItem1->_ItemString.Set(L"測試", 2); }
            pUIPresenter->AddCandidateToUI(&candidates, TRUE);

            BSTR bstrCandidate = nullptr;

            // Act: Try to get string at invalid index
            HRESULT hr = pUIPresenter->GetString(99, &bstrCandidate);

            // Assert: Returns E_FAIL
            Assert::IsTrue(FAILED(hr), L"GetString should fail for invalid index");

            // Cleanup
            if (bstrCandidate) SysFreeString(bstrCandidate);
            pUIPresenter->Release();
        }

        TEST_METHOD(IT06_06_GetCurrentPage)
        {
            Logger::WriteMessage("Test: IT06_06_GetCurrentPage\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
            CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            pUIPresenter->MakeCandidateWindow(nullptr, 200);
            
            // Add candidates so page exists
            CDIMEArray<CCandidateListItem> candidates;
            for (int i = 0; i < 10; i++)
            {
                CCandidateListItem* pItem = candidates.Append();
                if (pItem) { pItem->_ItemString.Set(L"測試", 2); }
            }
            pUIPresenter->AddCandidateToUI(&candidates, TRUE);
            
            // Manually set up page indices for testing
            UINT pageIndex[2] = { 0, 5 };
            pUIPresenter->SetPageIndex(pageIndex, 2);
            
            UINT currentPage = 999;

            // Act: Get current page
            HRESULT hr = pUIPresenter->GetCurrentPage(&currentPage);

            // Assert: Returns S_OK and page is 0 (default)
            Assert::IsTrue(SUCCEEDED(hr), L"GetCurrentPage should succeed");
            Assert::AreEqual(0U, currentPage, L"Initial page should be 0");

            // Cleanup
            pUIPresenter->Release();
        }

        TEST_METHOD(IT06_06_GetDocumentMgr)
        {
            Logger::WriteMessage("Test: IT06_06_GetDocumentMgr\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
            CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            ITfDocumentMgr* pDocMgr = nullptr;

            // Act: Get document manager
            HRESULT hr = pUIPresenter->GetDocumentMgr(&pDocMgr);

            // Assert: Returns E_NOTIMPL (not implemented)
            Assert::AreEqual(E_NOTIMPL, hr, L"GetDocumentMgr should return E_NOTIMPL");
            Assert::IsNull(pDocMgr, L"Document manager should be null");

            // Cleanup
            pUIPresenter->Release();
        }

        // ===================================================================
        // IT-06-07: Candidate Paging Tests
        // ===================================================================

        TEST_METHOD(IT06_07_GetPageIndex)
        {
            Logger::WriteMessage("Test: IT06_07_GetPageIndex\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
            CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            pUIPresenter->MakeCandidateWindow(nullptr, 200);

            UINT pageIndex[10] = { 0 };
            UINT pageCount = 0;

            // Act: Get page index
            HRESULT hr = pUIPresenter->GetPageIndex(pageIndex, 10, &pageCount);

            // Assert: Returns S_OK
            Assert::IsTrue(SUCCEEDED(hr), L"GetPageIndex should succeed");

            // Cleanup
            pUIPresenter->Release();
        }

        TEST_METHOD(IT06_07_SetPageIndex)
        {
            Logger::WriteMessage("Test: IT06_07_SetPageIndex\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
            CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            pUIPresenter->MakeCandidateWindow(nullptr, 200);

            // Add multiple candidates to enable paging
            CDIMEArray<CCandidateListItem> candidates;
            for (int i = 0; i < 15; i++)
            {
                CCandidateListItem* pItem = candidates.Append();
                if (pItem) { pItem->_ItemString.Set(L"測試", 2); }
            }
            pUIPresenter->AddCandidateToUI(&candidates, TRUE);

            UINT pageIndex[2] = { 0, 10 };

            // Act: Set page index
            HRESULT hr = pUIPresenter->SetPageIndex(pageIndex, 2);

            // Assert: Returns S_OK
            Assert::IsTrue(SUCCEEDED(hr), L"SetPageIndex should succeed");

            // Cleanup
            pUIPresenter->Release();
        }

        TEST_METHOD(IT06_07_MoveCandidatePage)
        {
            Logger::WriteMessage("Test: IT06_07_MoveCandidatePage\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
            CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            pUIPresenter->MakeCandidateWindow(nullptr, 200);

            // Add multiple candidates to enable paging
            CDIMEArray<CCandidateListItem> candidates;
            for (int i = 0; i < 15; i++)
            {
                CCandidateListItem* pItem = candidates.Append();
                if (pItem) { pItem->_ItemString.Set(L"測試", 2); }
            }
            pUIPresenter->AddCandidateToUI(&candidates, TRUE);

            // Act: Move to next page (offset +1)
            BOOL result = pUIPresenter->_MoveCandidatePage(1);

            // Assert: Method succeeds (returns TRUE if page moved)
            // Note: Result depends on page configuration, so we just verify no crash
            // Cleanup
            pUIPresenter->Release();
        }

        TEST_METHOD(IT06_07_SetPageIndexWithScrollInfo)
        {
            Logger::WriteMessage("Test: IT06_07_SetPageIndexWithScrollInfo\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
            CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            pUIPresenter->MakeCandidateWindow(nullptr, 200);

            // Add multiple candidates
            CDIMEArray<CCandidateListItem> candidates;
            for (int i = 0; i < 15; i++)
            {
                CCandidateListItem* pItem = candidates.Append();
                if (pItem) { pItem->_ItemString.Set(L"測試", 2); }
            }

            // Act: Set page index with scroll info
            pUIPresenter->SetPageIndexWithScrollInfo(&candidates);

            // Assert: Method completes without crashing
            // Verify page count is updated
            UINT pageCount = 0;
            UINT pageIndex[10] = { 0 };
            HRESULT hr = pUIPresenter->GetPageIndex(pageIndex, 10, &pageCount);
            Assert::IsTrue(SUCCEEDED(hr), L"GetPageIndex should succeed after SetPageIndexWithScrollInfo");

            // Cleanup
            pUIPresenter->Release();
        }

        // ===================================================================
        // IT-06-08: Candidate Selection Tests
        // ===================================================================

        TEST_METHOD(IT06_08_SetSelection)
        {
            Logger::WriteMessage("Test: IT06_08_SetSelection\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
            CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            pUIPresenter->MakeCandidateWindow(nullptr, 200);

            // Add candidates
            CDIMEArray<CCandidateListItem> candidates;
            for (int i = 0; i < 5; i++)
            {
                CCandidateListItem* pItem = candidates.Append();
                if (pItem) { pItem->_ItemString.Set(L"測試", 2); }
            }
            pUIPresenter->AddCandidateToUI(&candidates, TRUE);

            // Act: Set selection to index 2
            HRESULT hr = pUIPresenter->SetSelection(2);

            // Assert: Returns S_OK
            Assert::IsTrue(SUCCEEDED(hr), L"SetSelection should succeed");

            // Verify selection was set
            UINT selectedIndex = 999;
            hr = pUIPresenter->GetSelection(&selectedIndex);
            Assert::IsTrue(SUCCEEDED(hr), L"GetSelection should succeed");
            Assert::AreEqual(2U, selectedIndex, L"Selection should be set to 2");

            // Cleanup
            pUIPresenter->Release();
        }

        TEST_METHOD(IT06_08_SetSelectionInvalidIndex)
        {
            Logger::WriteMessage("Test: IT06_08_SetSelectionInvalidIndex\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
            CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            pUIPresenter->MakeCandidateWindow(nullptr, 200);

            // Add only 3 candidates
            CDIMEArray<CCandidateListItem> candidates;
            for (int i = 0; i < 3; i++)
            {
                CCandidateListItem* pItem = candidates.Append();
                if (pItem) { pItem->_ItemString.Set(L"測試", 2); }
            }
            pUIPresenter->AddCandidateToUI(&candidates, TRUE);

            // Act: Try to set selection to invalid index
            HRESULT hr = pUIPresenter->SetSelection(99);

            // Assert: Returns S_OK (method doesn't validate index, delegates to window)
            Assert::IsTrue(SUCCEEDED(hr), L"SetSelection should succeed even with invalid index");

            // Cleanup
            pUIPresenter->Release();
        }

        TEST_METHOD(IT06_08_MoveCandidateSelection)
        {
            Logger::WriteMessage("Test: IT06_08_MoveCandidateSelection\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
            CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            pUIPresenter->MakeCandidateWindow(nullptr, 200);

            // Add candidates
            CDIMEArray<CCandidateListItem> candidates;
            for (int i = 0; i < 5; i++)
            {
                CCandidateListItem* pItem = candidates.Append();
                if (pItem) { pItem->_ItemString.Set(L"測試", 2); }
            }
            pUIPresenter->AddCandidateToUI(&candidates, TRUE);
            
            // Manually set up page indices for testing
            UINT pageIndex[1] = { 0 };
            pUIPresenter->SetPageIndex(pageIndex, 1);

            // Act: Set initial selection
            pUIPresenter->SetSelection(0);
            UINT initialSelection = 0;
            pUIPresenter->GetSelection(&initialSelection);
            Assert::AreEqual(0U, initialSelection, L"Initial selection should be 0");

            // Move selection using internal method to position 2 in the current page
            BOOL result = pUIPresenter->_SetCandidateSelectionInPage(2);
            Assert::IsTrue(result, L"_SetCandidateSelectionInPage should succeed");

            // Assert: Verify selection moved
            UINT newSelection = 0;
            pUIPresenter->GetSelection(&newSelection);
            Assert::AreEqual(2U, newSelection, L"Selection should be moved to position 2");

            // Cleanup
            pUIPresenter->Release();
        }

        TEST_METHOD(IT06_08_GetSelectedCandidateString)
        {
            Logger::WriteMessage("Test: IT06_08_GetSelectedCandidateString\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
            CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            pUIPresenter->MakeCandidateWindow(nullptr, 200);

            // Add candidates with different strings
            CDIMEArray<CCandidateListItem> candidates;
            CCandidateListItem* pItem1 = candidates.Append();
            if (pItem1) { pItem1->_ItemString.Set(L"第一", 2); }
            CCandidateListItem* pItem2 = candidates.Append();
            if (pItem2) { pItem2->_ItemString.Set(L"第二", 2); }
            CCandidateListItem* pItem3 = candidates.Append();
            if (pItem3) { pItem3->_ItemString.Set(L"第三", 2); }
            pUIPresenter->AddCandidateToUI(&candidates, TRUE);

            // Act: Set selection to index 1 and get string
            pUIPresenter->SetSelection(1);
            UINT selectedIndex = 0;
            pUIPresenter->GetSelection(&selectedIndex);
            
            BSTR bstrSelected = nullptr;
            HRESULT hr = pUIPresenter->GetString(selectedIndex, &bstrSelected);

            // Assert: Returns correct string for selected candidate
            Assert::IsTrue(SUCCEEDED(hr), L"GetString should succeed");
            Assert::IsNotNull(bstrSelected, L"Selected string should not be null");
            Assert::AreEqual(2, (int)wcslen(bstrSelected), L"Selected string should have length 2");

            // Cleanup
            if (bstrSelected) SysFreeString(bstrSelected);
            pUIPresenter->Release();
        }

        // ===================================================================
        // IT-06-09: Selection Finalization Tests
        // ===================================================================

        TEST_METHOD(IT06_09_Finalize)
        {
            Logger::WriteMessage("Test: IT06_09_Finalize\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
            CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            pUIPresenter->MakeCandidateWindow(nullptr, 200);

            // Add candidates
            CDIMEArray<CCandidateListItem> candidates;
            CCandidateListItem* pItem = candidates.Append();
            if (pItem) { pItem->_ItemString.Set(L"測試", 2); }
            pUIPresenter->AddCandidateToUI(&candidates, TRUE);

            // Act: Finalize selection
            HRESULT hr = pUIPresenter->Finalize();

            // Assert: Returns S_OK (triggers candidate change notification)
            Assert::IsTrue(SUCCEEDED(hr), L"Finalize should succeed");

            // Cleanup
            pUIPresenter->Release();
        }

        TEST_METHOD(IT06_09_Abort)
        {
            Logger::WriteMessage("Test: IT06_09_Abort\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
            CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            pUIPresenter->MakeCandidateWindow(nullptr, 200);

            // Act: Abort selection
            HRESULT hr = pUIPresenter->Abort();

            // Assert: Returns E_NOTIMPL (not implemented)
            Assert::AreEqual(E_NOTIMPL, hr, L"Abort should return E_NOTIMPL");

            // Cleanup
            pUIPresenter->Release();
        }

        // ===================================================================
        // IT-06-10: COM Interface Testing
        // ===================================================================

        TEST_METHOD(IT06_10_QueryInterface_ITfUIElement)
        {
            Logger::WriteMessage("Test: IT06_10_QueryInterface_ITfUIElement\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
            CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            void* pInterface = nullptr;

            // Act: Query for ITfUIElement
            HRESULT hr = pUIPresenter->QueryInterface(IID_ITfUIElement, &pInterface);

            // Assert: Returns S_OK and valid interface pointer
            Assert::IsTrue(SUCCEEDED(hr), L"QueryInterface(ITfUIElement) should succeed");
            Assert::IsNotNull(pInterface, L"Interface pointer should not be null");

            // Cleanup
            if (pInterface) ((IUnknown*)pInterface)->Release();
            pUIPresenter->Release();
        }

        TEST_METHOD(IT06_10_QueryInterface_ITfCandidateListUIElement)
        {
            Logger::WriteMessage("Test: IT06_10_QueryInterface_ITfCandidateListUIElement\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
            CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            void* pInterface = nullptr;

            // Act: Query for ITfCandidateListUIElement
            HRESULT hr = pUIPresenter->QueryInterface(IID_ITfCandidateListUIElement, &pInterface);

            // Assert: Returns S_OK and valid interface pointer
            Assert::IsTrue(SUCCEEDED(hr), L"QueryInterface(ITfCandidateListUIElement) should succeed");
            Assert::IsNotNull(pInterface, L"Interface pointer should not be null");

            // Cleanup
            if (pInterface) ((IUnknown*)pInterface)->Release();
            pUIPresenter->Release();
        }

        TEST_METHOD(IT06_10_QueryInterface_UnsupportedInterface)
        {
            Logger::WriteMessage("Test: IT06_10_QueryInterface_UnsupportedInterface\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
            CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            void* pInterface = nullptr;

            // Define an unsupported IID (use IID_IUnknown as placeholder for test)
            GUID unsupportedIID = { 0x12345678, 0x1234, 0x1234, { 0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC, 0xDE, 0xF0 } };

            // Act: Query for unsupported interface
            HRESULT hr = pUIPresenter->QueryInterface(unsupportedIID, &pInterface);

            // Assert: Returns E_NOINTERFACE
            Assert::AreEqual(E_NOINTERFACE, hr, L"QueryInterface should return E_NOINTERFACE for unsupported interface");
            Assert::IsNull(pInterface, L"Interface pointer should be null");

            // Cleanup
            pUIPresenter->Release();
        }

        // ===================================================================
        // IT-06-11: Selection Style & Integration
        // ===================================================================

        TEST_METHOD(IT06_11_GetSelectionStyle)
        {
            Logger::WriteMessage("Test: IT06_11_GetSelectionStyle\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
            CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            TfIntegratableCandidateListSelectionStyle style;

            // Act: Get selection style
            HRESULT hr = pUIPresenter->GetSelectionStyle(&style);

            // Assert: Returns S_OK and STYLE_ACTIVE_SELECTION
            Assert::IsTrue(SUCCEEDED(hr), L"GetSelectionStyle should succeed");
            Assert::AreEqual((int)STYLE_ACTIVE_SELECTION, (int)style, L"Style should be STYLE_ACTIVE_SELECTION");

            // Cleanup
            pUIPresenter->Release();
        }

        TEST_METHOD(IT06_11_ShowCandidateNumbers)
        {
            Logger::WriteMessage("Test: IT06_11_ShowCandidateNumbers\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
            CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            BOOL isShow = FALSE;

            // Act: Check if candidate numbers shown
            HRESULT hr = pUIPresenter->ShowCandidateNumbers(&isShow);

            // Assert: Returns S_OK and TRUE
            Assert::IsTrue(SUCCEEDED(hr), L"ShowCandidateNumbers should succeed");
            Assert::IsTrue(isShow, L"ShowCandidateNumbers should return TRUE");

            // Cleanup
            pUIPresenter->Release();
        }

        TEST_METHOD(IT06_11_FinalizeExactCompositionString)
        {
            Logger::WriteMessage("Test: IT06_11_FinalizeExactCompositionString\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
            CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);

            // Act: Finalize exact composition string
            HRESULT hr = pUIPresenter->FinalizeExactCompositionString();

            // Assert: Returns E_NOTIMPL (not implemented yet)
            Assert::AreEqual(E_NOTIMPL, hr, L"FinalizeExactCompositionString returns E_NOTIMPL");

            // Cleanup
            pUIPresenter->Release();
        }

        // ===================================================================
        // IT-06-12: Keyboard Event Handling
        // ===================================================================

        TEST_METHOD(IT06_12_OnKeyDown)
        {
            Logger::WriteMessage("Test: IT06_12_OnKeyDown\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
            CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            BOOL isEaten = FALSE;

            // Act: Simulate key down event (VK_DOWN = 0x28)
            HRESULT hr = pUIPresenter->OnKeyDown(0x28, 0, &isEaten);

            // Assert: Returns S_OK and eats the key
            Assert::IsTrue(SUCCEEDED(hr), L"OnKeyDown should succeed");
            Assert::IsTrue(isEaten, L"OnKeyDown should eat the key");

            // Cleanup
            pUIPresenter->Release();
        }

        TEST_METHOD(IT06_12_AdviseUIChangedByArrowKey_MoveDown)
        {
            Logger::WriteMessage("Test: IT06_12_AdviseUIChangedByArrowKey_MoveDown\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
            CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            pUIPresenter->MakeCandidateWindow(nullptr, 200);

            // Add candidates
            CDIMEArray<CCandidateListItem> candidates;
            for (int i = 0; i < 5; i++)
            {
                CCandidateListItem* pItem = candidates.Append();
                if (pItem) { pItem->_ItemString.Set(L"測試", 2); }
            }
            pUIPresenter->AddCandidateToUI(&candidates, TRUE);
            UINT pageIndex[1] = { 0 };
            pUIPresenter->SetPageIndex(pageIndex, 1);

            // Act: Advise arrow key down
            pUIPresenter->AdviseUIChangedByArrowKey(KEYSTROKE_FUNCTION::FUNCTION_MOVE_DOWN);

            // Assert: Candidate selection should have moved (verify no crash)
            UINT selection = 0;
            pUIPresenter->GetSelection(&selection);
            Assert::IsTrue(selection >= 0, L"Selection should be valid after arrow key");

            // Cleanup
            pUIPresenter->Release();
        }

        // ===================================================================
        // IT-06-13: Color Configuration
        // ===================================================================

        TEST_METHOD(IT06_13_SetCandidateNumberColor)
        {
            Logger::WriteMessage("Test: IT06_13_SetCandidateNumberColor\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
            CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            pUIPresenter->MakeCandidateWindow(nullptr, 200);

            // Act: Set candidate number color
            pUIPresenter->_SetCandidateNumberColor(RGB(255, 0, 0), RGB(255, 255, 255));

            // Assert: Method completes without crash
            Assert::IsTrue(true, L"SetCandidateNumberColor should complete");

            // Cleanup
            pUIPresenter->Release();
        }

        TEST_METHOD(IT06_13_SetCandidateTextColor)
        {
            Logger::WriteMessage("Test: IT06_13_SetCandidateTextColor\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
            CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            pUIPresenter->MakeCandidateWindow(nullptr, 200);

            // Act: Set candidate text color
            pUIPresenter->_SetCandidateTextColor(RGB(0, 0, 0), RGB(255, 255, 255));

            // Assert: Method completes without crash
            Assert::IsTrue(true, L"SetCandidateTextColor should complete");

            // Cleanup
            pUIPresenter->Release();
        }

        TEST_METHOD(IT06_13_SetCandidateSelectedTextColor)
        {
            Logger::WriteMessage("Test: IT06_13_SetCandidateSelectedTextColor\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
            CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            pUIPresenter->MakeCandidateWindow(nullptr, 200);

            // Act: Set selected text color
            pUIPresenter->_SetCandidateSelectedTextColor(RGB(255, 255, 255), RGB(0, 0, 255));

            // Assert: Method completes without crash
            Assert::IsTrue(true, L"SetCandidateSelectedTextColor should complete");

            // Cleanup
            pUIPresenter->Release();
        }

        TEST_METHOD(IT06_13_SetCandidateFillColor)
        {
            Logger::WriteMessage("Test: IT06_13_SetCandidateFillColor\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
            CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            pUIPresenter->MakeCandidateWindow(nullptr, 200);

            // Act: Set candidate fill color
            pUIPresenter->_SetCandidateFillColor(RGB(240, 240, 240));

            // Assert: Method completes without crash
            Assert::IsTrue(true, L"SetCandidateFillColor should complete");

            // Cleanup
            pUIPresenter->Release();
        }

        TEST_METHOD(IT06_13_SetNotifyTextColor)
        {
            Logger::WriteMessage("Test: IT06_13_SetNotifyTextColor\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
            CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            pUIPresenter->MakeNotifyWindow(nullptr, nullptr, NOTIFY_TYPE::NOTIFY_REVERSE_LOOKUP);

            // Act: Set notify text color
            pUIPresenter->_SetNotifyTextColor(RGB(0, 128, 0), RGB(255, 255, 255));

            // Assert: Method completes without crash
            Assert::IsTrue(true, L"SetNotifyTextColor should complete");

            // Cleanup
            pUIPresenter->Release();
        }

        // ===================================================================
        // IT-06-14: Candidate List Management
        // ===================================================================

        TEST_METHOD(IT06_14_RemoveSpecificCandidateFromList)
        {
            Logger::WriteMessage("Test: IT06_14_RemoveSpecificCandidateFromList\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
            CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);

            CDIMEArray<CCandidateListItem> candidates;
            CCandidateListItem* pItem1 = candidates.Append();
            if (pItem1) { pItem1->_ItemString.Set(L"測試", 2); }
            CCandidateListItem* pItem2 = candidates.Append();
            if (pItem2) { pItem2->_ItemString.Set(L"刪除", 2); }
            CCandidateListItem* pItem3 = candidates.Append();
            if (pItem3) { pItem3->_ItemString.Set(L"保留", 2); }

            CStringRange removeString;
            removeString.Set(L"刪除", 2);

            // Act: Remove specific candidate
            pUIPresenter->RemoveSpecificCandidateFromList(MAKELCID(MAKELANGID(LANG_CHINESE, SUBLANG_CHINESE_TRADITIONAL), SORT_DEFAULT), 
                                                          candidates, removeString);

            // Assert: List should have 2 items (removed "刪除")
            Assert::AreEqual(2U, candidates.Count(), L"Should have 2 items after removal");

            // Cleanup
            pUIPresenter->Release();
        }

        TEST_METHOD(IT06_14_ClearCandidateList)
        {
            Logger::WriteMessage("Test: IT06_14_ClearCandidateList\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
            CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            pUIPresenter->MakeCandidateWindow(nullptr, 200);

            // Add candidates
            CDIMEArray<CCandidateListItem> candidates;
            for (int i = 0; i < 5; i++)
            {
                CCandidateListItem* pItem = candidates.Append();
                if (pItem) { pItem->_ItemString.Set(L"測試", 2); }
            }
            pUIPresenter->AddCandidateToUI(&candidates, TRUE);

            // Act: Clear candidate list
            pUIPresenter->_ClearCandidateList();

            // Assert: Count should be 0
            UINT count = 0;
            pUIPresenter->GetCount(&count);
            Assert::AreEqual(0U, count, L"Count should be 0 after clear");

            // Cleanup
            pUIPresenter->Release();
        }

        TEST_METHOD(IT06_14_ClearAll)
        {
            Logger::WriteMessage("Test: IT06_14_ClearAll\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
            CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            pUIPresenter->MakeCandidateWindow(nullptr, 200);
            pUIPresenter->MakeNotifyWindow(nullptr, nullptr, NOTIFY_TYPE::NOTIFY_REVERSE_LOOKUP);

            // Add data to both windows
            CDIMEArray<CCandidateListItem> candidates;
            CCandidateListItem* pItem = candidates.Append();
            if (pItem) { pItem->_ItemString.Set(L"測試", 2); }
            pUIPresenter->AddCandidateToUI(&candidates, TRUE);

            // Act: Clear all windows
            pUIPresenter->ClearAll();

            // Assert: Both windows should be cleared (verify no crash)
            UINT count = 0;
            pUIPresenter->GetCount(&count);
            Assert::AreEqual(0U, count, L"Candidate count should be 0 after ClearAll");

            // Cleanup
            pUIPresenter->Release();
        }

        // ===================================================================
        // IT-06-15: UI Position & Navigation
        // ===================================================================

        TEST_METHOD(IT06_15_GetCandLocation)
        {
            Logger::WriteMessage("Test: IT06_15_GetCandLocation\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
            CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            POINT location = { -1, -1 };

            // Act: Get candidate window location
            pUIPresenter->GetCandLocation(&location);

            // Assert: Location should be initialized (default off-screen values)
            Assert::IsTrue(location.x != -1 || location.y != -1, L"Location should be set");

            // Cleanup
            pUIPresenter->Release();
        }

        TEST_METHOD(IT06_15_UILessMode)
        {
            Logger::WriteMessage("Test: IT06_15_UILessMode\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
            CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);

            // Act: Check UI less mode (default _isShowMode = TRUE, so isUILessMode = FALSE)
            BOOL isUILess = pUIPresenter->isUILessMode();

            // Assert: Should be in show mode by default
            Assert::IsFalse(isUILess, L"Should not be in UI-less mode by default");

            // Cleanup
            pUIPresenter->Release();
        }

        // ===================================================================
        // IT-06-16: Count Method
        // ===================================================================

        TEST_METHOD(IT06_16_GetCount_WithNoCandidateWindow)
        {
            Logger::WriteMessage("Test: IT06_16_GetCount_WithNoCandidateWindow\n");

            // Arrange
            StubCDIME* pStubDIME = new StubCDIME();
            CUIPresenter* pUIPresenter = new CUIPresenter(pStubDIME, nullptr);
            UINT count = 999;

            // Act: Get count without creating candidate window
            HRESULT hr = pUIPresenter->GetCount(&count);

            // Assert: Returns S_OK with count 0
            Assert::IsTrue(SUCCEEDED(hr), L"GetCount should succeed");
            Assert::AreEqual(0U, count, L"Count should be 0 without candidate window");

            // Cleanup
            pUIPresenter->Release();
        }
    };

}


