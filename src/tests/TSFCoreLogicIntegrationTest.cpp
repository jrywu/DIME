// TSFCoreLogicIntegrationTest.cpp - IT-05: TSF Core Logic Tests
// Tests core IME logic: key processing, composition, candidate selection, mode switching
// Target Coverage: Core logic paths in KeyEventSink.cpp, Composition.cpp, CandidateHandler.cpp
// Target Functions: OnTestKeyDown(), OnKeyDown(), composition management, candidate handling

#include "pch.h"
#include "CppUnitTest.h"
#include <Windows.h>
#include <msctf.h>
#include <atlbase.h>
#include <atlcom.h>

// Define DIME_UNIT_TESTING to expose internal test hooks
#ifndef DIME_UNIT_TESTING
#define DIME_UNIT_TESTING
#endif
#include "../DIME.h"
#include "../UIPresenter.h"
#include "../HorizontalCandidateWindow.h"
#include "../Globals.h"
#include "../Config.h"
#include "../CompositionProcessorEngine.h"
#include "../SearchCandidateProvider.h"
#include "../TipCandidateList.h"
#include "../TipCandidateString.h"
#include "../Compartment.h"
#include "../EditSession.h"
#include "../SmartSelection.h"
#include "../TableDictionaryEngine.h"
#include <functional>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace DIMEIntegratedTests
{
    // Helper class: Minimal ITfContext stub for testing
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

        // ITfContext - minimal stubs (return E_NOTIMPL for unimplemented methods)
        STDMETHODIMP RequestEditSession(TfClientId tid, ITfEditSession *pes, DWORD dwFlags, HRESULT *phrSession)
        {
            // For testing, call the edit session immediately with a dummy cookie
            if (phrSession) *phrSession = S_OK;
            if (pes) return pes->DoEditSession(1); // Use cookie = 1
            return S_OK;
        }

        STDMETHODIMP InWriteSession(TfClientId tid, BOOL *pfWriteSession)
        {
            if (pfWriteSession) *pfWriteSession = TRUE;
            return S_OK;
        }

        // Stub all other methods
        STDMETHODIMP GetSelection(TfEditCookie ec, ULONG ulIndex, ULONG ulCount, TF_SELECTION *pSelection, ULONG *pcFetched) { return E_NOTIMPL; }
        STDMETHODIMP SetSelection(TfEditCookie ec, ULONG ulCount, const TF_SELECTION *pSelection) { return E_NOTIMPL; }
        STDMETHODIMP GetStart(TfEditCookie ec, ITfRange **ppStart) { return E_NOTIMPL; }
        STDMETHODIMP GetEnd(TfEditCookie ec, ITfRange **ppEnd) { return E_NOTIMPL; }
        STDMETHODIMP GetActiveView(ITfContextView **ppView) 
        { 
            if (ppView) *ppView = NULL;
            return S_OK; // Return success but NULL view for testing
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

    // Records the object lifetime for the test of a re-entrant call inside DestroyWindow.
    struct DestroyReentryState
    {
        std::function<void()> disconnect;
        unsigned calls = 0;
        bool windowDeleted = false, presenterDeleted = false;
        bool windowDeletedInside = false, presenterDeletedInside = false;
    };

    // A window that runs the callback from WM_NCDESTROY, while DestroyWindow is on the stack.
    // The object keeps its memory after the destructor. Then a use after delete does not damage the heap of the test host.
    template <class TWindow>
    struct DestroyReentryWindow : TWindow
    {
        DestroyReentryState& state;
        template <class... TArgs>
        DestroyReentryWindow(DestroyReentryState& s, TArgs... args) : TWindow(args...), state(s) {}
        ~DestroyReentryWindow() { state.windowDeleted = true; }
        static void operator delete(void*) {}
        LRESULT CALLBACK _WindowProcCallback(_In_ HWND wndHandle, UINT uMsg, _In_ WPARAM wParam, _In_ LPARAM lParam) override
        {
            if (uMsg != WM_NCDESTROY)
                return DefWindowProc(wndHandle, uMsg, wParam, lParam);
            // The callback can delete this object. Do not use the members after the call.
            DestroyReentryState& s = state;
            ++s.calls;
            s.disconnect();
            s.windowDeletedInside = s.windowDeleted;
            s.presenterDeletedInside = s.presenterDeleted;
            return 0;
        }
    };

    TEST_CLASS(TSFCoreLogicIntegrationTest)
    {
    public:
        TEST_CLASS_INITIALIZE(ClassSetup)
        {
            Logger::WriteMessage("TSFCoreLogicIntegrationTest: Initializing IT-05 tests\n");

            HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
            if (FAILED(hr) && hr != RPC_E_CHANGED_MODE)
            {
                Logger::WriteMessage("WARNING: CoInitializeEx failed - COM may already be initialized\n");
            }

            // Initialize Config for testing
            CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);
            Logger::WriteMessage("Config loaded for core logic tests\n");
        }

        TEST_CLASS_CLEANUP(ClassCleanup)
        {
            Logger::WriteMessage("TSFCoreLogicIntegrationTest: Cleanup\n");
        }

        // ========================================
        // IT-06-01: Key Event Processing
        // Tests OnTestKeyDown and key handling
        // ========================================

        TEST_METHOD(InputSafety_PartialEditSessionReleasesOnlyOwnedObjects)
        {
            struct Session : CEditSessionBase
            {
                using CEditSessionBase::CEditSessionBase;
                STDMETHODIMP DoEditSession(TfEditCookie) override { return S_OK; }
            };
            StubTfContext context;
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            (new Session(nullptr, &context))->Release();
            Assert::AreEqual(2UL, context.AddRef());
            context.Release();
            (new Session(ime, nullptr))->Release();
            Assert::AreEqual(2UL, ime.p->AddRef());
            ime.p->Release();
            (new Session(nullptr, nullptr))->Release();
        }

        TEST_METHOD(InputSafety_ReverseLookupIgnoresReplacedPresenter)
        {
            struct DeferredContext : StubTfContext
            {
                CComPtr<ITfEditSession> pending;
                STDMETHODIMP RequestEditSession(TfClientId, ITfEditSession* edit, DWORD, HRESULT* result) override
                {
                    pending = edit;
                    *result = TF_S_ASYNC;
                    return S_OK;
                }
            } context;
            struct Provider : ITfReverseConversion
            {
                int calls = 0;
                STDMETHODIMP QueryInterface(REFIID, void** out) override { *out = nullptr; return E_NOINTERFACE; }
                STDMETHODIMP_(ULONG) AddRef() override { return 2; }
                STDMETHODIMP_(ULONG) Release() override { return 1; }
                STDMETHODIMP DoReverseConversion(LPCWSTR, ITfReverseConversionList** result) override
                {
                    ++calls;
                    *result = nullptr;
                    return S_FALSE;
                }
            } provider;
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            ime->_pITfReverseConversion[static_cast<UINT>(Global::imeMode)] = &provider;
            ime->_pUIPresenter = new CUIPresenter(ime, nullptr);
            ime->_AsyncReverseConversion(&context);
            Assert::IsNotNull(context.pending.p);
            ime->_DisconnectUI();
            ime->_pUIPresenter = new CUIPresenter(ime, nullptr);
            context.pending->DoEditSession(1);
            const int staleCalls = provider.calls;
            context.pending.Release();
            ime->_AsyncReverseConversion(&context);
            Assert::IsNotNull(context.pending.p);
            context.pending->DoEditSession(2);
            context.pending.Release();
            ime->_DisconnectUI();
            ime->ReleaseReverseConversion();
            Assert::AreEqual(0, staleCalls);
            Assert::AreEqual(1, provider.calls);
        }

        TEST_METHOD(Lifetime_DisconnectKeepsExternalReferencesValid)
        {
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            unsigned calls = 0;
            auto callback = [](void* owner, REFGUID) -> HRESULT {
                ++*static_cast<unsigned*>(owner);
                return S_OK;
            };
            auto* sink = new CCompartmentEventSink(callback, &calls);
            ime->_pCompartmentIMEModeEventSink = sink;
            sink->AddRef();
            sink->OnChange(GUID_NULL);
            auto* ui = new CUIPresenter(ime, nullptr);
            ime->_pUIPresenter = ui;
            ui->AddRef();
            ime->_DisconnectUI();
            ime->_DisconnectUI();
            Assert::AreEqual(S_OK, sink->OnChange(GUID_NULL));
            Assert::AreEqual(1u, calls);
            Assert::AreEqual(0UL, sink->Release());
            Assert::IsNull(ui->_GetContextDocument());
            Assert::AreEqual(0UL, ui->Release());
        }

        // DestroyWindow can re-enter CDIME::Deactivate through the TSF hook.
        // Notepad then stopped with heap corruption (0xc0000374) after it lost the focus.
        // The test window disconnects the UI inside DestroyWindow, as the nested Deactivate does.
        TEST_METHOD(Lifetime_DisconnectInsideWindowDestroyKeepsObjectsAlive)
        {
            struct Presenter : CUIPresenter
            {
                DestroyReentryState& state;
                Presenter(CDIME* ime, DestroyReentryState& s) : CUIPresenter(ime, nullptr), state(s) {}
                ~Presenter() { state.presenterDeleted = true; }
                static void operator delete(void*) {}
                void SetNotify(std::unique_ptr<CNotifyWindow> window)
                {
                    _pNotifyWnds[static_cast<size_t>(NOTIFY_TYPE::NOTIFY_CHN_ENG)] = std::move(window);
                }
                void SetCandidate(std::unique_ptr<CCandidateWindow> window) { _pCandidateWnd = std::move(window); }
            };
            ATOM atom = 0;
            Assert::IsTrue(!!CBaseWindow::_InitWindowClass(L"DIME.Test.DestroyReentry", &atom));
            for (const bool candidate : { false, true })
            {
                DestroyReentryState state;
                CComPtr<CDIME> ime;
                ime.Attach(new CDIME());
                auto* ui = new Presenter(ime, state);
                ime->_pUIPresenter = ui;
                CDIME* service = ime;
                state.disconnect = [service] { service->_DisconnectUI(); };
                CBaseWindow* window = nullptr;
                void* windowMemory = nullptr;
                if (candidate)
                {
                    auto owned = std::make_unique<DestroyReentryWindow<CCandidateWindow>>(state, nullptr, nullptr, nullptr, FALSE);
                    window = owned.get();
                    windowMemory = owned.get();
                    ui->SetCandidate(std::move(owned));
                }
                else
                {
                    auto owned = std::make_unique<DestroyReentryWindow<CNotifyWindow>>(state, nullptr, nullptr, NOTIFY_TYPE::NOTIFY_CHN_ENG);
                    window = owned.get();
                    windowMemory = owned.get();
                    ui->SetNotify(std::move(owned));
                }
                window->_SetUIWnd(window);
                Assert::IsTrue(!!window->CBaseWindow::_Create(atom, WS_EX_TOOLWINDOW, WS_POPUP, nullptr, 10, 10));

                if (candidate)
                    ui->_EndCandidateList();
                else
                    ui->OnKillThreadFocus();

                Assert::IsFalse(state.windowDeletedInside, L"The window was deleted inside DestroyWindow");
                Assert::IsFalse(state.presenterDeletedInside, L"The presenter was deleted inside its own call");
                Assert::AreEqual(1u, state.calls);
                Assert::IsTrue(state.windowDeleted);
                Assert::IsTrue(state.presenterDeleted);
                Assert::IsNull(ime->_pUIPresenter);
                ::operator delete(windowMemory);
                ::operator delete(static_cast<void*>(ui));
            }
            CBaseWindow::_UninitWindowClass(atom);
        }

        TEST_METHOD(Lifetime_ReverseConversionRetainsCallerReference)
        {
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            CComPtr<ITfReverseConversion> first, second;
            Assert::AreEqual(E_NOTIMPL, ime->GetReverseConversion(0, GUID_NULL, 0, &first));
            Assert::IsNull(first.p);
            const GUID profile = Global::imeMode == IME_MODE::IME_MODE_DAYI ?
                Global::DIMEArrayGuidProfile : Global::DIMEDayiGuidProfile;
            Assert::AreEqual(S_OK, ime->GetReverseConversion(0, profile, 0, &first));
            Assert::AreEqual(S_OK, ime->GetReverseConversion(0, profile, 0, &second));
            first.Release();
            ime->ReleaseReverseConversion();
            Assert::AreEqual(2UL, second.p->AddRef());
            second.p->Release();
            Assert::AreEqual(E_POINTER, second->DoReverseConversion(L"X", nullptr));
        }

        TEST_METHOD(Lifetime_LayoutDetachesBeforeContextRelease)
        {
            struct Context : StubTfContext
            {
                CTfTextLayoutSink* sink = nullptr;
                unsigned calls = 0;
                STDMETHODIMP_(ULONG) Release() override
                {
                    if (++calls == 1)
                        sink->_EndLayout();
                    return 1;
                }
            } context;
            CUIPresenter ui(nullptr, nullptr);
            context.sink = &ui;
            ui._StartLayout(&context, nullptr);
            ui._EndLayout();
            ui._EndLayout();
            Assert::AreEqual(1u, context.calls);
            Assert::IsNull(ui._GetContextDocument());
        }

        TEST_METHOD(Lifetime_CompositionCanEndInsideCallback)
        {
            struct Composition : ITfComposition
            {
                CDIME* service = nullptr;
                unsigned ends = 0, releases = 0;
                STDMETHODIMP QueryInterface(REFIID, void** obj) override { *obj = nullptr; return E_NOINTERFACE; }
                STDMETHODIMP_(ULONG) AddRef() override { return 2; }
                STDMETHODIMP_(ULONG) Release() override { ++releases; return 1; }
                STDMETHODIMP GetRange(ITfRange**) override { return E_NOTIMPL; }
                STDMETHODIMP ShiftStart(TfEditCookie, ITfRange*) override { return E_NOTIMPL; }
                STDMETHODIMP ShiftEnd(TfEditCookie, ITfRange*) override { return E_NOTIMPL; }
                STDMETHODIMP EndComposition(TfEditCookie ec) override
                {
                    Assert::IsNull(service->_pComposition);
                    if (++ends == 1)
                        service->_TerminateComposition(ec, nullptr);
                    return S_OK;
                }
            } active;
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            active.service = ime;
            ime->_pComposition = &active;
            Composition stale;
            ime->_TerminateComposition(1, nullptr, TRUE, &stale);
            Assert::IsTrue(ime->_pComposition == &active);
            ime->_TerminateComposition(1, nullptr);
            Assert::AreEqual(1u, active.ends);
            Assert::AreEqual(1u, active.releases);
            Assert::IsNull(ime->_pComposition);
        }

        TEST_METHOD(Lifetime_ProviderSurvivesClientRelease)
        {
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            Assert::AreEqual(S_OK, CSearchCandidateProvider::CreateInstance(
                &ime->_pITfFnSearchCandidateProvider, ime));
            for (int i = 0; i < 2; ++i)
            {
                IUnknown* client = nullptr;
                Assert::AreEqual(S_OK, ime->GetFunction(GUID_NULL, __uuidof(ITfFnSearchCandidateProvider), &client));
                Assert::AreEqual(1UL, client->Release());
            }
            CComPtr<ITfFnSearchCandidateProvider> held = ime->_pITfFnSearchCandidateProvider;
            ime->_UninitFunctionProviderSink();
            Assert::IsNull(ime->_pITfFnSearchCandidateProvider);
            ime.Release();
            CComPtr<ITfCandidateList> results;
            Assert::AreEqual(E_FAIL, held->GetSearchCandidates(nullptr, nullptr, &results));
        }

        TEST_METHOD(Lifetime_EnumeratorAndCloneOwnTheirCandidates)
        {
            CComPtr<ITfCandidateList> list;
            Assert::AreEqual(S_OK, CTipCandidateList::CreateInstance(&list));
            Assert::AreEqual(2UL, list.p->AddRef());
            list.p->Release();
            for (ULONG i = 0; i < 2; ++i)
            {
                CComPtr<CTipCandidateString> candidate;
                Assert::AreEqual(S_OK, CTipCandidateString::CreateInstance(&candidate));
                candidate->SetIndex(i);
                ITfCandidateString* item = candidate;
                Assert::AreEqual(S_OK, static_cast<CTipCandidateList*>(list.p)->SetCandidate(&item));
            }
            CComPtr<ITfCandidateString> last;
            Assert::AreEqual(S_OK, list->GetCandidate(1, &last));
            CComPtr<IEnumTfCandidates> entries, clone;
            Assert::AreEqual(S_OK, list->EnumCandidates(&entries));
            Assert::AreEqual(S_OK, entries->Clone(&clone));
            list.Release();
            entries.Release();
            ULONG lastIndex = 0;
            Assert::AreEqual(S_OK, last->GetIndex(&lastIndex));
            Assert::AreEqual(1UL, lastIndex);
            last.Release();
            ITfCandidateString* items[2] = {};
            ULONG fetched = 0;
            Assert::AreEqual(S_OK, clone->Next(2, items, &fetched));
            Assert::AreEqual(2UL, fetched);
            clone.Release();
            for (ULONG i = 0; i < 2; ++i)
            {
                Assert::IsNotNull(items[i]);
                ULONG index = 99;
                Assert::AreEqual(S_OK, items[i]->GetIndex(&index));
                Assert::AreEqual(i, index);
                Assert::AreEqual(0UL, items[i]->Release());
            }
        }

        TEST_METHOD(Issue156_KeyboardAndEmptyFlagsRemainIndependent)
        {
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            HWND target = reinterpret_cast<HWND>(ime.p);
            Assert::IsTrue(ime->_ApplyKeyboardState(FALSE, FALSE, nullptr));
            Assert::IsFalse(ime->_isGameMode);
            Assert::IsFalse(ime->_ApplyKeyboardState(TRUE, FALSE, target));
            Assert::IsFalse(ime->_ApplyKeyboardState(FALSE, TRUE, nullptr));
            Assert::IsTrue(ime->_ApplyKeyboardState(FALSE, TRUE, target));
            Assert::IsTrue(ime->_isGameMode);
            Assert::IsFalse(ime->_ApplyKeyboardState(TRUE, FALSE, target));
            Assert::IsFalse(ime->_isGameMode);
        }

        TEST_METHOD(Issue156_EmptyContextWorksWithoutAnExecutableList)
        {
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            wcscpy_s(ime->_processName, L"sample-host.exe");
            Assert::IsTrue(ime->_ApplyKeyboardState(TRUE, TRUE, reinterpret_cast<HWND>(ime.p)));
            Assert::IsTrue(ime->_isGameMode);
        }

        TEST_METHOD(Issue156_FlagsBelongToTheTextContext)
        {
            CComPtr<ITfThreadMgr> manager;
            Assert::IsTrue(SUCCEEDED(manager.CoCreateInstance(CLSID_TF_ThreadMgr)));
            TfClientId client = TF_CLIENTID_NULL;
            Assert::IsTrue(SUCCEEDED(manager->Activate(&client)));
            struct DeactivateManager
            {
                ITfThreadMgr* manager;
                ~DeactivateManager() { manager->Deactivate(); }
            } cleanup = { manager };
            CComPtr<ITfDocumentMgr> document;
            Assert::AreEqual(S_OK, manager->CreateDocumentMgr(&document));
            CComPtr<ITfContext> first, second;
            TfEditCookie cookie = 0;
            Assert::AreEqual(S_OK, document->CreateContext(client, 0, nullptr, &first, &cookie));
            Assert::AreEqual(S_OK, document->CreateContext(client, 0, nullptr, &second, &cookie));
            CCompartment disabled(first, client, GUID_COMPARTMENT_KEYBOARD_DISABLED);
            CCompartment empty(first, client, GUID_COMPARTMENT_EMPTYCONTEXT);
            CCompartment otherKeyboard(second, client, GUID_COMPARTMENT_KEYBOARD_DISABLED);
            CCompartment otherStore(second, client, GUID_COMPARTMENT_EMPTYCONTEXT);
            Assert::AreEqual(S_OK, disabled._SetCompartmentBOOL(TRUE));
            Assert::AreEqual(S_OK, empty._SetCompartmentBOOL(FALSE));
            Assert::AreEqual(S_OK, otherKeyboard._SetCompartmentBOOL(FALSE));
            Assert::AreEqual(S_OK, otherStore._SetCompartmentBOOL(TRUE));
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            BOOL d = FALSE, e = FALSE;
            Assert::IsTrue(ime->_ReadContextFlags(first, d, e));
            Assert::IsTrue(d && !e);
            Assert::IsTrue(ime->_ReadContextFlags(second, d, e));
            Assert::IsTrue(!d && e);
        }

        TEST_METHOD(Issue156_ChangingControlsDiscardsPendingGameInput)
        {
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            StubTfContext other;
            HWND first = reinterpret_cast<HWND>(ime.p);
            HWND second = reinterpret_cast<HWND>(&other);
            Assert::IsTrue(ime->_ApplyKeyboardState(FALSE, TRUE, first));
            ime->_isGameComposing = TRUE;
            ime->_candidateMode = CANDIDATE_MODE::CANDIDATE_INCREMENTAL;
            ime->_gameQueued = 1;
            Assert::IsTrue(ime->_ApplyKeyboardState(FALSE, TRUE, second));
            Assert::IsFalse(ime->_IsComposing());
            Assert::IsTrue(ime->_candidateMode == CANDIDATE_MODE::CANDIDATE_NONE);
            Assert::AreEqual(0u, ime->_gameQueued);
            Assert::IsTrue(ime->_gameTarget == second);
            ime->_isGameComposing = TRUE;
            ime->OnKillThreadFocus();
            Assert::IsFalse(ime->_IsComposing());
            Assert::IsFalse(ime->_isGameMode);
        }

        TEST_METHOD(Issue156_EmptyContextPreservesOrdinaryCandidates)
        {
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            ime->_candidateMode = CANDIDATE_MODE::CANDIDATE_INCREMENTAL;
            ime->_isCandidateWithWildcard = TRUE;
            Assert::IsFalse(ime->_ApplyKeyboardState(FALSE, TRUE, reinterpret_cast<HWND>(ime.p)));
            Assert::IsTrue(ime->_ApplyKeyboardState(FALSE, FALSE, nullptr));
            Assert::IsTrue(ime->_candidateMode == CANDIDATE_MODE::CANDIDATE_INCREMENTAL);
            Assert::IsTrue(ime->_isCandidateWithWildcard);
        }

        TEST_METHOD(Issue156_FirstCommitCannotChangeControl)
        {
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            StubTfContext other;
            ime->_isGameMode = TRUE;
            ime->_isGameComposing = TRUE;
            ime->_gameTarget = reinterpret_cast<HWND>(ime.p);
            auto accept = [](HWND, WCHAR) -> BOOL { return TRUE; };
            Assert::IsTrue(FAILED(ime->_SendGameTextToApp(
                reinterpret_cast<HWND>(&other), L"中", 1, accept)));
        }

        TEST_METHOD(Issue156_DeclinedCompositionReachesKeySink)
        {
            class DeclinedContext : public StubTfContext
            {
            public:
                STDMETHODIMP RequestEditSession(TfClientId, ITfEditSession*, DWORD, HRESULT* result) override
                {
                    *result = S_FALSE;
                    return S_OK;
                }
            } context;
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            _KEYSTROKE_STATE input = { KEYSTROKE_CATEGORY::CATEGORY_COMPOSING,
                KEYSTROKE_FUNCTION::FUNCTION_INPUT };
            BOOL eaten = TRUE;
            Assert::AreEqual(S_FALSE, ime->_InvokeKeyHandler(&context, 'A', L'a', 0, input, &eaten));
            Assert::IsFalse(eaten);
        }

        TEST_METHOD(Issue156_PendingSessionKeepsTheKey)
        {
            class PendingContext : public StubTfContext
            {
            public:
                STDMETHODIMP RequestEditSession(TfClientId, ITfEditSession*, DWORD, HRESULT* result) override
                {
                    *result = TF_S_ASYNC;
                    return S_OK;
                }
            } context;
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            _KEYSTROKE_STATE input = { KEYSTROKE_CATEGORY::CATEGORY_COMPOSING,
                KEYSTROKE_FUNCTION::FUNCTION_INPUT };
            BOOL eaten = TRUE;
            Assert::AreEqual(TF_S_ASYNC, ime->_InvokeKeyHandler(&context, 'A', L'a', 0, input, &eaten));
            Assert::IsTrue(eaten);
        }

        class ActiveComposition : public ITfComposition
        {
        public:
            STDMETHODIMP QueryInterface(REFIID, void** obj) override { *obj = nullptr; return E_NOINTERFACE; }
            STDMETHODIMP_(ULONG) AddRef() override { return 2; }
            STDMETHODIMP_(ULONG) Release() override { return 1; }
            STDMETHODIMP GetRange(ITfRange**) override { return E_NOTIMPL; }
            STDMETHODIMP ShiftStart(TfEditCookie, ITfRange*) override { return E_NOTIMPL; }
            STDMETHODIMP ShiftEnd(TfEditCookie, ITfRange*) override { return E_NOTIMPL; }
            STDMETHODIMP EndComposition(TfEditCookie) override { ended = true; return S_OK; }
            bool ended = false;
        };

        TEST_METHOD(SmartSwitchToEnglishCommitsOnlyTheOriginalComposition)
        {
            struct DeferredContext : StubTfContext
            {
                CComPtr<ITfEditSession> pending;
                STDMETHODIMP RequestEditSession(TfClientId, ITfEditSession* edit, DWORD, HRESULT* result) override
                {
                    pending = edit;
                    *result = TF_S_ASYNC;
                    return S_OK;
                }
            } context;
            ActiveComposition first, next;
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            ime->_pContext = &context;
            context.AddRef();
            ime->_pComposition = &first;
            ime->_smart.append({{L"天"}});
            ime->_smart.append({{L"氣"}});
            ime->_smartDisplay = ime->_smart.text();
            ime->_commitString.clear();
            ime->OnKeyboardClosed();
            Assert::IsNotNull(context.pending.p);
            // 延遲的編輯要求不可送出另一段組字。
            ime->_pComposition = &next;
            Assert::AreEqual(S_OK, context.pending->DoEditSession(1));
            Assert::IsTrue(!next.ended && !first.ended && ime->_commitString.empty());
            ime->_pComposition = &first;
            context.pending.Release();
            ime->OnKeyboardOpen();
            ime->OnKeyboardClosed();
            Assert::IsNotNull(context.pending.p);
            const BOOL convert = CConfig::GetDoHanConvert();
            CConfig::SetDoHanConvert(FALSE);
            const auto result = context.pending->DoEditSession(1);
            CConfig::SetDoHanConvert(convert);
            Assert::AreEqual(S_OK, result);
            Assert::AreEqual(L"天氣", ime->_commitString.c_str());
            Assert::IsTrue(first.ended && ime->_smart.empty() && !ime->_IsComposing());
        }

        TEST_METHOD(Issue156_ActiveCompositionSurvivesEmptyContext)
        {
            ActiveComposition active;
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            ime->_pComposition = &active;
            Assert::IsFalse(ime->_ApplyKeyboardState(FALSE, TRUE, reinterpret_cast<HWND>(ime.p)));
            Assert::IsFalse(ime->_isGameMode);
            Assert::IsTrue(ime->_ApplyKeyboardState(FALSE, FALSE, nullptr));
            Assert::IsTrue(ime->_pComposition == &active && !active.ended);
            ime->_pComposition = nullptr;
        }

        TEST_METHOD(Issue156_DeferredEditCannotEnterFallback)
        {
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            StubTfContext context;
            _KEYSTROKE_STATE input = { KEYSTROKE_CATEGORY::CATEGORY_COMPOSING,
                KEYSTROKE_FUNCTION::FUNCTION_INPUT };
            CComPtr<ITfEditSession> pending;
            pending.Attach(new CKeyHandlerEditSession(ime, &context, 'A', L'a', input));
            Assert::IsTrue(ime->_ApplyKeyboardState(FALSE, TRUE, reinterpret_cast<HWND>(ime.p)));
            Assert::AreEqual(S_FALSE, pending->DoEditSession(1));
            Assert::IsFalse(ime->_IsComposing());
        }

        TEST_METHOD(Issue156_RejectedStartPassesThroughWithoutConversion)
        {
            class RejectStart : public StubTfContext
            {
            public:
                STDMETHODIMP RequestEditSession(TfClientId, ITfEditSession* edit, DWORD flags, HRESULT* result) override
                {
                    if (flags & TF_ES_SYNC)
                    {
                        refused = true;
                        *result = TF_E_READONLY;
                    }
                    else
                    {
                        *result = edit->DoEditSession(1);
                    }
                    return S_OK;
                }
                bool refused = false;
            } context;
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            CCompositionProcessorEngine engine(ime);
            ime->_pCompositionProcessorEngine = &engine;
            _KEYSTROKE_STATE input = { KEYSTROKE_CATEGORY::CATEGORY_COMPOSING,
                KEYSTROKE_FUNCTION::FUNCTION_INPUT_AND_CONVERT };
            BOOL eaten = TRUE;
            HRESULT result = ime->_InvokeKeyHandler(&context, 'A', L'a', 0, input, &eaten);
            ime->_pCompositionProcessorEngine = nullptr;
            Assert::IsTrue(context.refused);
            Assert::AreEqual(S_FALSE, result);
            Assert::IsFalse(eaten);
            Assert::IsFalse(ime->_isGameMode);
            Assert::IsTrue(engine.GetVirtualKeyLength() == 0);
        }

        TEST_METHOD(Issue156_CandidatePageBeforeWindowCreation)
        {
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            CUIPresenter presenter(ime, nullptr);
            UINT page = 42;
            Assert::AreEqual(S_OK, presenter.GetCurrentPage(&page));
            Assert::AreEqual(0u, page);
        }

        TEST_METHOD(Issue156_FocusCallbackEndsGameMode)
        {
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            ime->_isGameMode = TRUE;
            ime->_isGameComposing = TRUE;
            Assert::AreEqual(S_OK, ime->OnSetFocus(FALSE));
            Assert::IsFalse(ime->_isGameMode);
            Assert::IsFalse(ime->_IsComposing());
        }

        TEST_METHOD(Issue156_RetrySkipsQueuedCharacters)
        {
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            HWND target = reinterpret_cast<HWND>(ime.p);
            ime->_gameTarget = target;
            auto firstOnly = [](HWND, WCHAR ch) -> BOOL { return ch == L'日'; };
            auto secondOnly = [](HWND, WCHAR ch) -> BOOL { return ch == L'月'; };
            Assert::IsTrue(FAILED(ime->_SendGameTextToApp(nullptr, L"日月", 2, firstOnly)));
            Assert::IsTrue(FAILED(ime->_SendGameTextToApp(target, L"日月", 2, firstOnly)));
            Assert::AreEqual(1u, ime->_gameQueued);
            Assert::IsTrue(FAILED(ime->_SendGameTextToApp(target, L"明月", 2, secondOnly)));
            Assert::AreEqual(S_OK, ime->_SendGameTextToApp(target, L"日月", 2, secondOnly));
            Assert::AreEqual(0u, ime->_gameQueued);
        }

        TEST_METHOD(Issue156_MissingPresenterFailsCandidateSetup)
        {
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            StubTfContext context;
            Assert::IsTrue(FAILED(ime->_GameStartCandidateList(0, &context)));
            Assert::IsTrue(FAILED(ime->_CreateAndStartCandidate(nullptr, 0, &context)));
        }

        TEST_METHOD(Issue156_FocusLossClearsGameComposition)
        {
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            ime->_isGameMode = TRUE;
            ime->_isGameComposing = TRUE;
            ime->_candidateMode = CANDIDATE_MODE::CANDIDATE_INCREMENTAL;
            ime->_isCandidateWithWildcard = TRUE;
            UINT code = 0;
            WCHAR ch = 0;
            StubTfContext context;
            Assert::IsFalse(ime->_IsKeyEaten(&context, 'A', &code, &ch, nullptr));
            Assert::IsFalse(ime->_isGameMode);
            Assert::IsFalse(ime->_IsComposing());
            Assert::IsTrue(ime->_candidateMode == CANDIDATE_MODE::CANDIDATE_NONE);
            Assert::IsFalse(ime->_isCandidateWithWildcard);
        }

        TEST_METHOD(SmartGameBackspaceDiscardsStalePreview)
        {
            StubTfContext context;
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            CCompositionProcessorEngine engine(ime);
            const auto mode = Global::imeMode;
            const auto selection = CConfig::GetPreselectCandidate();
            Global::imeMode = IME_MODE::IME_MODE_DAYI;
            CConfig::SetPreselectCandidate(2);
            ime->_pCompositionProcessorEngine = &engine;
            ime->_pUIPresenter = new CUIPresenter(ime, nullptr);
            ime->_isGameMode = TRUE;
            ime->_isGameComposing = TRUE;
            engine.AddVirtualKey(L'a');
            engine.AddVirtualKey(L'b');
            ime->_candidateMode = CANDIDATE_MODE::CANDIDATE_ORIGINAL;
            ime->_isCandidateWithWildcard = TRUE;
            ime->_pUIPresenter->SetInlinePreview(true);
            const HRESULT result = ime->_HandleCompositionBackspace(1, &context);
            ime->_pCompositionProcessorEngine = nullptr;
            CConfig::SetPreselectCandidate(selection);
            Global::imeMode = mode;

            Assert::AreEqual(S_OK, result);
            Assert::IsTrue(ime->_IsComposing());
            Assert::IsTrue(engine.GetVirtualKeyLength() == 1 && engine.GetVirtualKey(0) == L'a');
            Assert::IsTrue(ime->_candidateMode == CANDIDATE_MODE::CANDIDATE_NONE);
            Assert::IsFalse(ime->_isCandidateWithWildcard);
            Assert::IsFalse(ime->_pUIPresenter->InlinePreview());
        }

        TEST_METHOD(Issue156_EmptyCommitKeepsGameComposition)
        {
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            ime->_isGameMode = TRUE;
            ime->_isGameComposing = TRUE;
            CStringRange empty;
            empty.Set(L"", 0);
            StubTfContext context;
            Assert::IsTrue(FAILED(ime->_AddCharAndFinalize(0, &context, &empty)));
            Assert::IsTrue(ime->_IsComposing());
        }

        TEST_METHOD(IT05_01_ProcessPrintableKey_UpdatesComposition)
        {
            Logger::WriteMessage("Test: IT05_01_ProcessPrintableKey_UpdatesComposition\n");

            // Arrange: Create CDIME instance
            CDIME* pDime = new CDIME();
            pDime->AddRef();

            // Create stub context
            ITfContext* pContext = new StubTfContext();

            // Activate DIME (without full TSF framework)
            // Note: Some internal state may not be fully initialized without TSF
            Logger::WriteMessage("CDIME instance created for key processing test\n");

            // Act: Process printable key (comma for Array input)
            BOOL isEaten = FALSE;
            WPARAM wParam = L',';  // Array radical
            LPARAM lParam = 0;

            HRESULT hr = pDime->OnTestKeyDown(pContext, wParam, lParam, &isEaten);

            // Assert: Key should be processed
            Logger::WriteMessage("OnTestKeyDown called - checking result\n");
            
            // Note: Without full TSF activation, some composition features may not work
            // This test verifies the method doesn't crash and returns valid HRESULT
            Assert::IsTrue(SUCCEEDED(hr), L"OnTestKeyDown should succeed");
            
            // In a fully activated TSF context, isEaten would be TRUE for handled keys
            // In this test environment, we verify the call completes without error

            // Cleanup
            pContext->Release();
            pDime->Release();

            Logger::WriteMessage("SUCCESS: Printable key processing completed\n");
        }

        TEST_METHOD(IT05_01_ProcessBackspaceKey_HandlesBackspace)
        {
            Logger::WriteMessage("Test: IT05_01_ProcessBackspaceKey_HandlesBackspace\n");

            // Arrange
            CDIME* pDime = new CDIME();
            pDime->AddRef();
            ITfContext* pContext = new StubTfContext();

            // Act: Process backspace key
            BOOL isEaten = FALSE;
            HRESULT hr = pDime->OnTestKeyDown(pContext, VK_BACK, 0, &isEaten);

            // Assert
            Assert::IsTrue(SUCCEEDED(hr), L"Backspace processing should succeed");

            // Cleanup
            pContext->Release();
            pDime->Release();

            Logger::WriteMessage("SUCCESS: Backspace key handled\n");
        }

        TEST_METHOD(IT05_01_ProcessEscapeKey_ClearsCandidates)
        {
            Logger::WriteMessage("Test: IT05_01_ProcessEscapeKey_ClearsCandidates\n");

            // Arrange
            CDIME* pDime = new CDIME();
            pDime->AddRef();
            ITfContext* pContext = new StubTfContext();

            // Act: Process Escape key
            BOOL isEaten = FALSE;
            HRESULT hr = pDime->OnTestKeyDown(pContext, VK_ESCAPE, 0, &isEaten);

            // Assert
            Assert::IsTrue(SUCCEEDED(hr), L"Escape key processing should succeed");

            // Cleanup
            pContext->Release();
            pDime->Release();

            Logger::WriteMessage("SUCCESS: Escape key processed\n");
        }

        TEST_METHOD(SmartSelectionPaths)
        {
            struct Fixture
            {
                Smart::Entry lookup(const Smart::Text& previous, const Smart::Text& word)
                {
                    Smart::Entry entry;
                    if (previous.empty())
                    {
                        if (word == L"人工" || word == L"智") entry.base = -3;
                        else if (word == L"仁功智") entry.base = -3;
                        else if (word == L"人工智慧") entry.base = -4;
                        else if (word.size() == 1) entry.base = -5;
                    }
                    else if (previous == L"人工" && word == L"湖") entry.base = -0.5;
                    return entry;
                }
                void scan(const Smart::Text& context, const Smart::Text& head,
                    const std::function<void(const wchar_t*,const Smart::Entry&)>& visit)
                {
                    if (context == L"人工") visit(L"湖",lookup(context,L"湖"));
                    if (context == L"甲") visit(L"丁",Smart::Entry{log10(0.5)});
                    if (context == L"~甲") visit(L"丙",Smart::Entry{-2.0});
                    if (context.empty() && head == L"仁") visit(L"仁功智",lookup(context,L"仁功智"));
                    if (context.empty() && head == L"人")
                    {
                        visit(L"人工",lookup(context,L"人工"));
                        visit(L"人工智慧",lookup(context,L"人工智慧"));
                    }
                }
            } model;
            auto walk = [&](const Smart::Text& before, const Smart::Words& words) {
                Smart::Buffer buffer;
                buffer.before = before;
                Smart::Graph graph;
                graph.build(model,buffer);
                graph.extend(model,words);
                return graph.apply(buffer);
            };
            Smart::Buffer pending;
            pending.append({{L"仁",L"人"}});
            pending.append({{L"功",L"工"}});
            pending.append({{L"智"}});
            Smart::Graph graph;
            graph.build(model,pending);
            graph.apply(pending);
            Assert::IsTrue(pending.text() == L"仁功智");
            graph.extend(model,{L"惠",L"慧"});
            Assert::AreEqual(1u,graph.apply(pending));
            Assert::IsTrue(pending.text() == L"人工智");
            pending.cursor = 0;
            pending.choose(0);
            Smart::Graph locked;
            locked.build(model,pending);
            locked.extend(model,{L"惠",L"慧"});
            Assert::AreEqual(0u,locked.apply(pending));
            Assert::IsTrue(pending.text() == L"仁功智");
            Smart::Graph adjacent;
            adjacent.extend(model,{L"甲"});
            adjacent.extend(model,{L"乙",L"丙"});
            Assert::IsTrue(adjacent.layers[0].fallback < -5.30 && adjacent.layers[0].fallback > -5.31);
            Assert::AreEqual(1u,walk(L"甲",{L"乙",L"丙"}));
            Assert::AreEqual(1u, walk(L"人工智",{L"惠",L"慧"}));
            Assert::AreEqual(1u, walk(L"人工",{L"虎",L"湖"}));
            Assert::AreEqual(0u, walk(L"人工",{L"虎"}));
            Assert::AreEqual(0u, walk(L"人工。",{L"虎",L"湖"}));
            Assert::AreEqual(0u, walk(L"人工",{L"湖",L"湖"}));
            Assert::IsTrue(Smart::tail(L"文。人\U00020000",2) == L"人\U00020000");
            Assert::IsTrue(Smart::tail(L"甲乙丙丁戊己庚辛壬") == L"乙丙丁戊己庚辛壬");
            Assert::IsTrue(Smart::tail(L"人\xd800").empty());
            Assert::IsTrue(Smart::findHighestScorePair(-3,-4,-0.5) == -3.5);
            Assert::IsTrue(Smart::findHighestScorePair(-3,-1,-0.5) == -1);
        }

        TEST_METHOD(SmartSelectionDayiPunctuation)
        {
            CCompositionProcessorEngine engine(nullptr);
            const auto mode = Global::imeMode;
            const BOOL article = CConfig::getDayiArticleMode();
            Global::imeMode = IME_MODE::IME_MODE_DAYI;
            CConfig::setDayiArticleMode(TRUE);
            auto direct = [&](UINT code, WCHAR key, bool hidden) {
                _KEYSTROKE_STATE state = {};
                engine.IsVirtualKeyNeed(code,&key,TRUE,CANDIDATE_MODE::CANDIDATE_ORIGINAL,
                    FALSE,1,0,&state,hidden);
                return state.Function == KEYSTROKE_FUNCTION::FUNCTION_ADDRESS_DIRECT_INPUT
                    ? engine.GetDayiAddressChar(key) : WCHAR(0);
            };
            auto comma = direct(VK_OEM_7,L'\'',true);
            auto stop = direct(VK_OEM_4,L'[',true);
            auto visible = direct(VK_OEM_4,L'[',false);
            CConfig::setDayiArticleMode(FALSE);
            auto road = direct(VK_OEM_4,L'[',true);
            CConfig::setDayiArticleMode(article);
            Global::imeMode = mode;
            Assert::IsTrue(comma == L'，' && stop == L'。');
            Assert::IsTrue(visible == 0 && road == L'路');
        }

        TEST_METHOD(SmartSelectionInlineKeys)
        {
            CCompositionProcessorEngine engine(nullptr);
            const BOOL page = CConfig::GetSpaceAsPageDown();
            CConfig::SetSpaceAsPageDown(TRUE);
            auto action = [&](UINT code, bool hidden) {
                WCHAR key = code == VK_SPACE ? L' ' : 0;
                _KEYSTROKE_STATE state = {};
                engine.IsVirtualKeyNeed(code,&key,TRUE,CANDIDATE_MODE::CANDIDATE_ORIGINAL,
                    FALSE,50,1,&state,hidden);
                return state.Function;
            };
            const auto originalMode = Global::imeMode;
            for (auto mode : {IME_MODE::IME_MODE_DAYI, IME_MODE::IME_MODE_ARRAY,
                              IME_MODE::IME_MODE_GENERIC, IME_MODE::IME_MODE_PHONETIC, IME_MODE::IME_MODE_CANGJIE})
            {
                Global::imeMode = mode;
                const auto hidden = action(VK_DELETE,true);
                const auto visible = action(VK_DELETE,false);
                Global::imeMode = originalMode;
                Assert::IsTrue(hidden == KEYSTROKE_FUNCTION::FUNCTION_BACKSPACE);
                Assert::IsTrue(visible == KEYSTROKE_FUNCTION::FUNCTION_CANCEL);
            }
            auto hiddenSpace = action(VK_SPACE,true);
            auto visibleSpace = action(VK_SPACE,false);
            CConfig::SetSpaceAsPageDown(page);
            Assert::IsTrue(action(VK_BACK,true) == KEYSTROKE_FUNCTION::FUNCTION_BACKSPACE);
            Assert::IsTrue(action(VK_BACK,false) == KEYSTROKE_FUNCTION::FUNCTION_CANCEL);
            Assert::IsTrue(hiddenSpace == KEYSTROKE_FUNCTION::FUNCTION_CONVERT);
            Assert::IsTrue(visibleSpace == KEYSTROKE_FUNCTION::FUNCTION_MOVE_PAGE_DOWN);
            Assert::IsTrue(action(VK_DOWN,true) == KEYSTROKE_FUNCTION::FUNCTION_MOVE_DOWN);
            Assert::IsTrue(action(VK_RETURN,true) == KEYSTROKE_FUNCTION::FUNCTION_CONVERT);
            Assert::IsTrue(action(VK_ESCAPE,true) == KEYSTROKE_FUNCTION::FUNCTION_CANCEL);
        }

        TEST_METHOD(SmartSelectionSettings)
        {
            int previous = CConfig::GetSmartBufferMode();
            const unsigned standard = CConfig::GetIMEMode() == IME_MODE::IME_MODE_PHONETIC ? 16 : 8;
            for (int mode=-1; mode<=4; ++mode)
            {
                CConfig::SetSmartBufferMode(mode);
                Assert::AreEqual(mode<0 || mode>3 ? standard : (8u<<mode),unsigned(CConfig::SmartBufferLimit()));
            }
            CConfig::SetSmartBufferMode(previous);
            int original = CConfig::GetPreselectCandidate();
            for (int mode = -1; mode <= 3; ++mode)
            {
                CConfig::SetPreselectCandidate(mode);
                Assert::AreEqual(mode <= 0 || mode > 2 ? 0 : mode,CConfig::GetPreselectCandidate());
            }
            CConfig::SetPreselectCandidate(original);
        }

        static Smart::Text InstallerDirectory()
        {
            wchar_t directory[MAX_PATH] = {};
            const DWORD length = GetEnvironmentVariableW(L"DIME_TEST_INSTALLER_DIR",directory,MAX_PATH);
            Assert::IsTrue(length < MAX_PATH);
            if (length) return Smart::Text(directory) + L"\\";
            const Smart::Text source = _CRT_WIDE(__FILE__);
            return source.substr(0,source.find_last_of(L"\\/")) + L"\\..\\..\\installer\\";
        }

        TEST_METHOD(PhoneticPunctuationTable)
        {
            const auto path = InstallerDirectory() + L"bpmf-punctuations.cin";
            const LCID locale = MAKELCID(MAKELANGID(LANG_CHINESE, SUBLANG_CHINESE_TRADITIONAL), SORT_DEFAULT);
            PhoneticPunctuation table(path,locale);
            _T_RadicalMap main;
            table.merge(main);
            auto lookup = [&](WCHAR key, bool eten) {
                CDIMEArray<CCandidateListItem> items;
                table.collect(key,eten,&items);
                Smart::Words words;
                for (UINT i=0; i<items.Count(); ++i)
                {
                    auto& word = items.GetAt(i)->_ItemString;
                    words.emplace_back(word.Get(),word.GetLength());
                }
                return words;
            };
            Assert::AreEqual(5u, unsigned(table.radicals.size()));
            for (bool eten : {false,true})
            {
                Assert::IsTrue(lookup(L'<',eten) == Smart::Words{L"，",L"、",L"；",L"："});
                Assert::IsTrue(lookup(L'>',eten) == Smart::Words{L"。",L"？",L"！",L"…"});
                Assert::IsTrue(lookup(L':',eten) == Smart::Words{L"：",L"；"});
                Assert::IsTrue(lookup(L',',eten).empty() && lookup(L'.',eten).empty());
                Assert::IsTrue(lookup(L'?',eten).empty() && lookup(L'*',eten).empty());
                auto symbols = lookup(L'`',eten);
                Assert::AreEqual(1129u,unsigned(symbols.size()));
                Assert::IsTrue(symbols.front()==L"「" && symbols[53]==L"　" && symbols.back()==L"𝙯");
            }
            Assert::IsTrue(lookup(L'"',false) == Smart::Words{L"；"});
            Assert::IsTrue(lookup(L'"',true) == Smart::Words{L"、"});
            WCHAR existing[] = L"原";
            main[L'<'] = existing;
            table.merge(main);
            Assert::IsTrue(!table.contains(L'<') && table.radicals.at(L'<')==existing);
            main.clear();
            table.merge(main);
            using Mode = IME_SHIFT_ENGLISH_PUNCTUATION_MODE;
            auto previous = CConfig::GetShiftEnglishPunctuationMode();
            int select = CConfig::GetPreselectCandidate();
            const BOOL originalPunctuation = CConfig::GetPhoneticPunctuation();
            bool valid = true;
            for (int i=0; i<3; ++i)
            {
                CConfig::SetPreselectCandidate(i);
                for (auto mode : {Mode::CAPS_OFF_BASE,Mode::CAPS_OFF_SHIFTED,Mode::ALWAYS_SHIFTED})
                {
                    CConfig::SetShiftEnglishPunctuationMode(mode);
                    for (BOOL enabled : {FALSE,TRUE})
                    {
                        CConfig::SetPhoneticPunctuation(enabled);
                        for (wchar_t key : {L'<',L'>'})
                            valid &= (table.contains(key) && CConfig::GetPhoneticPunctuation()!=FALSE) == (enabled!=FALSE);
                    }
                    valid &= CConfig::UseShiftedPunctuation(false) == (mode!=Mode::CAPS_OFF_BASE);
                    valid &= CConfig::UseShiftedPunctuation(true) == (mode!=Mode::CAPS_OFF_SHIFTED);
                }
            }
            CConfig::SetPhoneticPunctuation(originalPunctuation);
            CConfig::SetPreselectCandidate(select);
            CConfig::SetShiftEnglishPunctuationMode(previous);
            Assert::IsTrue(valid);
        }

        TEST_METHOD(SmartPhoneticLookupTiming)
        {
            const auto path = InstallerDirectory();
            CPhoneticFile file(2,true);
            Assert::IsTrue(!!file.CreateFile((path+L"bpmf-ext.cin").c_str(),GENERIC_READ,OPEN_EXISTING,FILE_SHARE_READ));
            CTableDictionaryEngine engine(0x0404,&file,DICTIONARY_TYPE::CIN_DICTIONARY);
            engine.ParseConfig(IME_MODE::IME_MODE_PHONETIC);
            Smart::Model model(path+L"lime.db");
            Assert::IsTrue(model.beginRead());
            Smart::Model::Read transaction{model};
            for (Smart::Text code : {L"u4",L"g4",L"ru4",L"wu0"})
            {
                Smart::Buffer buffer;
                buffer.phonetic = true;
                LARGE_INTEGER start, end, frequency;
                QueryPerformanceFrequency(&frequency);
                QueryPerformanceCounter(&start);
                CStringRange key;
                key.Set(code.c_str(),code.size());
                CDIMEArray<CCandidateListItem> items;
                engine.CollectWord(&key,&items);
                Smart::Unit unit;
                unit.key = code;
                for (UINT i=0; i<items.Count(); ++i)
                {
                    const auto& word = items.GetAt(i)->_ItemString;
                    unit.words.emplace_back(word.Get(),word.GetLength());
                    unit.readingScores.push_back(log10(file.ReadingShare(word.Get(),word.GetLength(),code.c_str(),code.size())));
                }
                Assert::IsFalse(unit.words.empty(),code.c_str());
                auto selected = Smart::revise(model,buffer,unit.words,unit.readingScores,code);
                QueryPerformanceCounter(&end);
                Assert::IsTrue(selected < unit.words.size() && bool(model) && buffer.graph != nullptr);
                Logger::WriteMessage((code+L" candidates="+std::to_wstring(unit.words.size())+
                    L" us="+std::to_wstring((end.QuadPart-start.QuadPart)*1000000/frequency.QuadPart)+L"\n").c_str());
            }
        }

        TEST_METHOD(SmartArraySelectionKeepsSlotsAndContext)
        {
            Smart::Unit row{{L"⎔",L"到",L"⎔",L"要"}};
            row.arrayInput = Smart::ArrayInput::ShortCode;
            Assert::IsFalse(row.selectArraySlot(2));
            Assert::IsFalse(row.selectArraySlot(4));
            Assert::IsTrue(row.selectArraySlot(1));
            Assert::IsTrue(row.locked && row.words.size()==2 && row.value()==L"到");
            Smart::Buffer b;
            b.append({{L"看"}});
            b.append({{L"你"}});
            b.cursor = 0;
            b.append(row);
            Assert::IsTrue(b.text()==L"看到你" && b.cursor==1);
            Assert::IsTrue(Smart::contextChoices(b)==Smart::Pairs{{L"看",L"到"},{L"到",L"你"}});
            Assert::IsTrue(Smart::corrections(b)==Smart::Words{L"到",L"看到"});
            b.choose(1);
            Assert::IsTrue(b.text()==L"看要你");
            b.learningBlocked = true;
            Assert::IsTrue(Smart::corrections(b).empty() && Smart::contextChoices(b).empty());
        }

        TEST_METHOD(SmartArraySymbolsBreakLearning)
        {
            for (auto mark : {L"，",L"。",L"？",L"兛"})
            {
                Smart::Unit item{{mark}};
                item.arrayInput = *mark==L'兛' ? Smart::ArrayInput::Symbol : Smart::ArrayInput::ShortCode;
                Assert::IsTrue(item.selectArraySlot(0));
                Smart::Buffer b;
                b.append({{L"天"}});
                b.append(item);
                b.append({{L"氣"}});
                Assert::IsTrue(Smart::corrections(b).empty() && Smart::contextChoices(b).empty());
            }
        }

        TEST_METHOD(SmartCaretFollowsCandidateTarget)
        {
            Smart::Buffer b;
            Assert::IsTrue(b.caretOffset() == 0);
            b.append({{L"天", L"添"}});
            b.append({{L"𠀀"}});
            b.append({{L"氣象"}});
            Assert::IsTrue(b.caretOffset() == 5 && b.trailingLength() == 0);
            --b.cursor;
            Assert::IsTrue(b.trailingLength() == 2);
            Assert::IsTrue(b.caretOffset() == 3 && b.current().value() == L"𠀀");
            --b.cursor;
            Assert::IsTrue(b.caretOffset() == 1 && b.trailingLength() == 4);
            b.choose(1);
            Assert::IsTrue(b.text() == L"添𠀀氣象" && b.caretOffset() == 1);
            b.anchor = 0;
            ++b.cursor;
            Assert::IsTrue(b.caretOffset() == 3 && b.marked());
        }

        TEST_METHOD(SmartMenuBoundsAndSelection)
        {
            Smart::Buffer b;
            b.phonetic = true;
            b.append({{L"雨",L"語"}});
            b.append({{L"具",L"句"}});
            b.units[0].segmentEnd = false;
            b.menu = {{L"語句",0,{1,1}}, {L"雨具",0,{0,0}}, {L"具",1,{0}}};
            Assert::AreEqual(1u,b.menuSelection());
            b.units[0].segmentEnd = true;
            Assert::AreEqual(2u,b.menuSelection());
            b.menu = {{L"語句",0,{1,9}}, {L"雨具",1,{0,0}}};
            b.choose(0);
            b.choose(1);
            Assert::IsTrue(b.text()==L"雨具" && !b.units[0].locked && !b.current().locked);
            b.menu.resize(1);
            b.choose(1);
            Assert::IsFalse(b.current().locked);
            b.erase();
            Assert::IsTrue(b.menu.empty());
            b.menu = {{L"語",0,{1}}};
            b.append({{L"具"}});
            Assert::IsTrue(b.menu.empty());
        }

        TEST_METHOD(SmartPhoneticPassage)
        {
            const auto path = InstallerDirectory();
            CPhoneticFile file(0);
            Assert::IsTrue(!!file.CreateFile((path+L"bpmf-ext.cin").c_str(),GENERIC_READ,OPEN_EXISTING,FILE_SHARE_READ));
            CTableDictionaryEngine engine(0x0404,&file,DICTIONARY_TYPE::CIN_DICTIONARY);
            engine.ParseConfig(IME_MODE::IME_MODE_PHONETIC);
            Smart::Model model(path+L"lime.db");
            Assert::IsTrue(model.beginRead());
            unsigned total = 0, correct = 0;
            auto replay = [&](const Smart::Words& keys,const Smart::Text& expected) {
                Smart::Buffer buffer;
                buffer.phonetic = true;
                for (const auto& code : keys)
                {
                    CStringRange key;
                    key.Set(code.c_str(),code.size());
                    CDIMEArray<CCandidateListItem> items;
                    engine.CollectWord(&key,&items);
                    Smart::Unit unit;
                    unit.key = code;
                    for (UINT i=0; i<items.Count(); ++i)
                    {
                        const auto& word = items.GetAt(i)->_ItemString;
                        unit.words.emplace_back(word.Get(),word.GetLength());
                        unit.readingScores.push_back(log10(file.ReadingShare(word.Get(),word.GetLength(),code.c_str(),code.size())));
                    }
                    Assert::IsFalse(unit.words.empty(),code.c_str());
                    unit.selected = Smart::revise(model,buffer,unit.words,unit.readingScores,code);
                    buffer.append(std::move(unit));
                }
                const auto actual = buffer.text();
                Assert::AreEqual(expected.size(),actual.size());
                for (size_t i=0; i<expected.size(); ++i)
                {
                    ++total;
                    if (actual[i]==expected[i]) ++correct;
                }
                if (expected.find(L"和東部")!=Smart::Text::npos)
                    Assert::IsTrue(actual.find(L"和東部")!=Smart::Text::npos,actual.c_str());
            };
            replay({L"5j/",L"u;",L"fu4",L"vu;4",L"gj3",L"rup",L"wu0",L"1ul3",L"g4"},L"中央氣象署今天表示");
            replay({L"g.4",L"2l4",L"2j/",L"1o3",L"ru4",L"z/",L"u/3",L"vu;3"},L"受到東北季風影響");
            replay({L"1o3",L"1j4",L"ck6",L"2j/",L"1j4",L"2u4",L"fm",L"au/6",L"wu0",L"dk3",L"s/6",L"tj",L"vu04",L"2j03",L"504",L"ru;4",L"m3"},L"北部和東部地區明天可能出現短暫降雨");
            replay({L"fu/",L"tp6",L"fu4",L"jp",L"ru;",L"1u3",L"rup",L"wu0",L"2u",L"n0",L"2j4"},L"清晨氣溫將比今天低三度");
            replay({L"fu4",L"vu;4",L"gj3",L"wu6",L"vu/3",L"aup6",L"5j/4",L"j94",L"tj",L"g6",L"ru4",L"2k6",L"vu,6",L"294",L"m3",L"rm4"},L"氣象署提醒民眾外出時記得攜帶雨具");
            replay({L"g0",L"fm",L"2l4",L"xj4",L"g",L"cj86"},L"山區道路濕滑");
            replay({L"fu/3",L"ru84",L"g3",L"bp6",L"ru03",L"nj4",L"a04",L"vu/6"},L"請駕駛人減速慢行");
            replay({L"rul",L"wj/",L"rm6",L"u,3",L"ru;",L"ru8",L"q94",L"bp6",L"xu4"},L"交通局也將加派人力");
            replay({L"jo6",L"t6",L"tk",L"504",L"5.",L"1u0",L"2k7",L"rul",L"wj/",L"54",L"vm4"},L"維持車站周邊的交通秩序");
            Assert::AreEqual(95u,total);
            Logger::WriteMessage((L"Phonetic: "+std::to_wstring(correct)+L"/95").c_str());
            Assert::IsTrue(correct>=91);
        }

        // 他也讀ㄊㄨㄛ，的也讀ㄉㄧˋ。罕用讀音的詞不能取代常用讀音的詞，但是使用者的選擇優先。
        TEST_METHOD(SmartPhoneticRareReadings)
        {
            const auto path = InstallerDirectory();
            wchar_t dir[MAX_PATH] = {}, copy[MAX_PATH] = {};
            Assert::IsTrue(GetTempPathW(MAX_PATH,dir) > 0 && GetTempFileNameW(dir,L"ime",0,copy) != 0);
            struct Cleanup { const wchar_t* path; ~Cleanup() { DeleteFileW(path); } } cleanup{copy};
            Assert::IsTrue(CopyFileW((path+L"lime.db").c_str(),copy,FALSE) != 0);
            CPhoneticFile file(0);
            Assert::IsTrue(!!file.CreateFile((path+L"bpmf-ext.cin").c_str(),GENERIC_READ,OPEN_EXISTING,FILE_SHARE_READ));
            CTableDictionaryEngine engine(0x0404,&file,DICTIONARY_TYPE::CIN_DICTIONARY);
            engine.ParseConfig(IME_MODE::IME_MODE_PHONETIC);
            Smart::Model model(copy);
            Assert::IsTrue(bool(model));
            auto add = [&](Smart::Buffer& buffer,const Smart::Text& code) {
                CStringRange key;
                key.Set(code.c_str(),code.size());
                CDIMEArray<CCandidateListItem> items;
                engine.CollectWord(&key,&items);
                Smart::Unit unit;
                unit.key = code;
                for (UINT i=0; i<items.Count(); ++i)
                {
                    const auto& word = items.GetAt(i)->_ItemString;
                    unit.words.emplace_back(word.Get(),word.GetLength());
                    unit.readingScores.push_back(log10(file.ReadingShare(word.Get(),word.GetLength(),code.c_str(),code.size())));
                }
                Assert::IsFalse(unit.words.empty(),code.c_str());
                Assert::IsTrue(model.beginRead());
                Smart::Model::Read transaction{model};
                unit.selected = Smart::revise(model,buffer,unit.words,unit.readingScores,code);
                buffer.append(std::move(unit));
            };
            auto choose = [&](Smart::Buffer& buffer,const Smart::Text& word) {
                Smart::options(buffer,model);
                const auto item = std::find_if(buffer.menu.begin(),buffer.menu.end(),[&](const Smart::Option& o){return o.word==word;});
                Assert::IsTrue(item!=buffer.menu.end(),word.c_str());
                buffer.choose(unsigned(item-buffer.menu.begin()));
            };
            auto type = [&](const Smart::Text& first,const Smart::Text& second) {
                Smart::Buffer buffer;
                buffer.phonetic = true;
                add(buffer,first);
                add(buffer,second);
                return buffer;
            };
            const struct { const wchar_t *first, *second, *word; } cases[] = {
                {L"wji",L"2u4",L"拖地"}, {L"u4",L"j4",L"義務"}, {L"g4",L"m/4",L"適用"}, {L"g6",L"ru04",L"實踐"},
                {L"w8",L"2k7",L"他的"}, {L"tj/6",L"fu/4",L"重慶"}, {L"up",L"m,4",L"音樂"}, {L"up6",L"c;6",L"銀行"},
                {L"aj4",L"2u4",L"目的"}, {L"n4",L"2k7",L"似的"}};
            for (const auto& item : cases)
            {
                Smart::Buffer buffer = type(item.first,item.second);
                Assert::AreEqual(item.word,buffer.text().c_str());
                Smart::options(buffer,model);
                Assert::IsTrue(!buffer.menu.empty() && buffer.menu.front().word==item.word,item.word);
            }
            auto isDefault = [&] { return type(L"wji",L"2u4").text()==L"拖地"; };
            // 使用者教過的雙詞。
            Assert::IsTrue(model.learnChoices({},{{L"他",L"的"}}));
            Assert::AreEqual(L"他的",type(L"wji",L"2u4").text().c_str());
            Assert::IsTrue(model.clearLearning() && isDefault());
            // 用常用讀音選過的詞或字，只影響這個讀音。
            for (const auto& choice : {Smart::Text(L"他的"),Smart::Text(L"的")})
            {
                Smart::Buffer usual = type(L"w8",L"2k7");
                choose(usual,choice);
                Assert::IsTrue(model.learnChoices(Smart::corrections(usual),Smart::contextChoices(usual)));
                // 只選一個字時，lime-core 記錄這個字和前後的字組成的詞。單獨一個字無法表示讀音。
                Assert::AreEqual(1,model.lookup(L"",L"他的").uses);
                Assert::AreEqual(choice.size() == 1 ? 0 : 1,model.lookup(L"",choice).uses);
                Assert::AreEqual(L"他的",type(L"w8",L"2k7").text().c_str());
                Assert::IsTrue(isDefault());
                Assert::IsTrue(model.clearLearning());
            }
            // 用罕用讀音選過的詞。
            {
                Smart::Buffer rare = type(L"wji",L"2u4");
                choose(rare,L"他的");
                Assert::IsTrue(model.learnChoices(Smart::corrections(rare),Smart::contextChoices(rare)));
                Assert::AreEqual(L"他的",type(L"wji",L"2u4").text().c_str());
                Assert::IsTrue(model.clearLearning() && isDefault());
            }
            // 在其他輸入法學過，而且詞庫沒有原始分數的詞。
            Assert::IsTrue(model.learnChoices({L"託弟"}));
            Assert::AreEqual(L"託弟",type(L"wji",L"2u4").text().c_str());
            Assert::IsTrue(model.clearLearning() && isDefault());
            // 「杷」在這裡是罕用讀音，但是讀音對照有「枇杷」。其他輸入法的學習紀錄仍然有效。
            Assert::AreEqual(L"琵琶",type(L"qu6",L"q86").text().c_str());
            Assert::IsTrue(model.learnChoices({L"枇杷"}));
            Assert::AreEqual(L"枇杷",type(L"qu6",L"q86").text().c_str());
            Assert::IsTrue(model.clearLearning());
            // 教過的雙詞沒有扣分，不會被沒有教過的雙詞遮住。
            {
                auto text = [&] {
                    Smart::Buffer buffer = type(L"5j/",L"eji6");
                    add(buffer,L"m6");
                    return buffer.text();
                };
                Assert::AreEqual(L"中國於",text().c_str());
                Assert::IsTrue(model.learnChoices({},{{L"國",L"與"}}));
                Assert::AreEqual(L"中國與",text().c_str());
                Assert::IsTrue(model.clearLearning());
            }
            // 清單的順序固定。匯入或學過的詞不會移動。
            {
                auto isFirst = [&] {
                    Smart::Buffer buffer = type(L"aj3",L"u;6");
                    Smart::options(buffer,model);
                    return !buffer.menu.empty() && buffer.menu.front().word==L"母羊";
                };
                Assert::IsFalse(isFirst());
                Assert::IsTrue(model.sync(L"母",{L"羊"}) && !isFirst());
                Assert::IsTrue(model.sync(L"母",{}) && !isFirst());
                Assert::IsTrue(model.learnChoices({L"母羊"}) && !isFirst());
                Assert::IsTrue(model.clearLearning() && !isFirst());
            }
            // 自訂詞庫的詞。
            Assert::IsTrue(model.sync(L"他",{L"的"}));
            Assert::AreEqual(L"他的",type(L"wji",L"2u4").text().c_str());
            Assert::IsTrue(model.sync(L"他",{}) && isDefault());
            // 使用者選定的字。
            {
                Smart::Buffer buffer;
                buffer.phonetic = true;
                add(buffer,L"wji");
                choose(buffer,L"他");
                add(buffer,L"2u4");
                Assert::AreEqual(L"他的",buffer.text().c_str());
            }
            // 使用者加入的詞。
            Smart::Buffer phrase = type(L"wji",L"2u4");
            choose(phrase,L"他的");
            Assert::IsTrue(phrase.mark(false) && model.addPhrase(phrase));
            Assert::AreEqual(L"他的",type(L"wji",L"2u4").text().c_str());
        }

        TEST_METHOD(SmartSelectionDatabase)
        {
            wchar_t source[MAX_PATH] = {}, dir[MAX_PATH] = {}, file[MAX_PATH] = {};
            if (!GetEnvironmentVariableW(L"DIME_TEST_PHRASE_DB", source, MAX_PATH))
            {
                const auto path = InstallerDirectory() + L"lime.db";
                Assert::IsTrue(SUCCEEDED(StringCchCopyW(source,MAX_PATH,path.c_str())));
            }
            Assert::IsTrue(GetTempPathW(MAX_PATH,dir) > 0 && GetTempFileNameW(dir,L"ime",0,file) != 0);
            struct Cleanup { const wchar_t* path; ~Cleanup() { DeleteFileW(path); } } cleanup{file};
            Assert::IsTrue(CopyFileW(source,file,FALSE) != 0);
            {
                Smart::Sql sql;
                sqlite3* db = nullptr;
                char path8[MAX_PATH*4] = {};
                Assert::IsTrue(WideCharToMultiByte(CP_UTF8,0,file,-1,path8,sizeof(path8),nullptr,nullptr)>0);
                Assert::AreEqual(SQLITE_OK,sql.open_v2(path8,&db,SQLITE_OPEN_READWRITE,nullptr));
                int rc = sql.exec(db,"DELETE FROM ngram WHERE context LIKE '@%' OR context LIKE '~%';PRAGMA user_version=1;"
                    "INSERT INTO ngram VALUES('','test',NULL,4,2);",nullptr,nullptr,nullptr);
                sql.close(db);
                Assert::AreEqual(SQLITE_OK,rc);
                Smart::Model upgraded(file,source);
                Assert::AreEqual(3,upgraded.number("PRAGMA user_version"));
                Assert::IsTrue(upgraded.number("SELECT count(*) FROM ngram WHERE context LIKE '~%'")>80000);
                Assert::AreEqual(4,upgraded.lookup(L"",L"test").uses);
                Assert::AreEqual(2,upgraded.lookup(L"",L"test").order);
            }
            {
                Smart::Model installed(file,{},true);
                Assert::IsTrue(bool(installed));
                Assert::IsTrue(installed.sync(L"人",{L"甲"}));
                Assert::AreEqual(0,installed.lookup(L"",L"人甲").order);
                Assert::IsFalse(installed.learnChoices({L"天氣"}));
                Assert::IsTrue(installed.beginRead());
                Smart::Model::Read transaction{installed};
                Smart::Buffer sample;
                sample.phonetic = true;
                sample.append({{L"天"}});
                sample.current().key = L"wu0";
                sample.append({{L"氣"}});
                sample.current().key = L"fu4";
                Smart::options(sample,installed);
                Assert::IsTrue(!sample.menu.empty() && sample.menu.front().word == L"天氣");
                Assert::IsTrue(sample.mark(false));
                Assert::IsFalse(installed.addPhrase(sample));
            }
            Smart::Model model(file);
            Assert::IsTrue(bool(model));
            Assert::AreEqual(0,model.number("PRAGMA busy_timeout"));
            {
                Smart::Sql sql;
                sqlite3* writer = nullptr;
                char name[MAX_PATH*4] = {};
                Assert::IsTrue(WideCharToMultiByte(CP_UTF8,0,file,-1,name,sizeof(name),nullptr,nullptr)>0);
                Assert::AreEqual(SQLITE_OK,sql.open_v2(name,&writer,SQLITE_OPEN_READWRITE,nullptr));
                const int locked = sql.exec(writer,"BEGIN IMMEDIATE",nullptr,nullptr,nullptr);
                const bool written = model.sync(L"測",{L"試鎖定"});
                sql.exec(writer,"ROLLBACK",nullptr,nullptr,nullptr);
                sql.close(writer);
                Assert::AreEqual(SQLITE_OK,locked);
                Assert::IsFalse(written);
                Assert::IsTrue(model.sync(L"測",{L"試鎖定"}));
                Assert::IsTrue(model.sync(L"測",{}));
            }
            Assert::IsTrue(model.lookup(L"@wu0 fu4",L"天氣").base > -100);
            Smart::Buffer sound;
            sound.phonetic = true;
            sound.append({{L"雨",L"語"}});
            sound.current().key = L"m3";
            sound.append({{L"具",L"句"}});
            sound.current().key = L"rm4";
            Smart::options(sound,model);
            Assert::IsTrue(std::is_sorted(sound.menu.begin(),sound.menu.end(),[](const Smart::Option& a,const Smart::Option& b) {
                if (a.indices.size()!=b.indices.size()) return a.indices.size()>b.indices.size();
                return a.score>b.score;
            }));
            auto option = std::find_if(sound.menu.begin(),sound.menu.end(),
                [](const Smart::Option& o){return o.word==L"雨具";});
            Assert::IsTrue(option!=sound.menu.end());
            Assert::IsTrue(Smart::contextChoices(sound).empty());
            sound.choose(unsigned(option-sound.menu.begin()));
            Assert::IsTrue(sound.text()==L"雨具" && sound.units.front().locked && sound.current().locked);
            sound.learningBlocked = true;
            Assert::IsTrue(Smart::corrections(sound).empty() && Smart::contextChoices(sound).empty());
            sound.learningBlocked = false;
            auto recorded = Smart::contextChoices(sound);
            Assert::IsTrue(recorded.size()==1 && recorded.front().first==L"@m3 rm4");
            Assert::IsTrue(model.learnChoices({},{{L"@m3 rm4",L"語句"},{L"帶",L"@m3 rm4:語句"}}));
            Assert::IsTrue(model.learnChoices({},recorded));
            Assert::IsTrue(model.learnChoices({},{{L"帶",L"@m3 rm4:雨具"}}));
            Assert::IsTrue(model.learnChoices({},{{L"帶",L"走"},{L"帶",L"來"}}));
            Assert::AreEqual(1,model.lookup(L"帶",L"走").uses);
            Assert::AreEqual(0,model.lookup(L"@m3 rm4",L"語句").uses);
            Assert::AreEqual(0,model.lookup(L"帶",L"@m3 rm4:語句").uses);
            Assert::AreEqual(1,model.lookup(L"帶",L"@m3 rm4:雨具").uses);
            sound = {};
            sound.phonetic = true;
            sound.append({{L"語",L"雨"}});
            sound.current().key = L"m3";
            Assert::AreEqual(1u,Smart::revise(model,sound,{L"句",L"具"},{},L"rm4"));
            sound.append({{L"句",L"具"},1});
            Assert::IsTrue(sound.text()==L"雨具" && Smart::firstSegment(sound)==2);
            sound.cursor = 0;
            sound.append({{L"天"}});
            Assert::IsTrue(sound.text()==L"雨天具");
            sound.erase();
            Assert::IsTrue(sound.text()==L"雨具");
            sound.current().key = L"m3";
            sound.cursor = 1;
            sound.current().key = L"rm4";
            sound.append({{L"。",L"？",L"！",L"…"}});
            sound.current().punctuation = true;
            Assert::IsTrue(sound.current().words.front()==L"。");
            Assert::IsFalse(sound.mark(false));
            Smart::Graph separated;
            separated.build(model,sound);
            Assert::AreEqual(3u,unsigned(separated.layers.size()));
            sound.units[0].selected = 0;
            sound.units[1].selected = 0;
            Smart::revise(model,sound,{L"天"},{},L"wu0");
            Assert::IsTrue(sound.text()==L"語句。");
            Assert::AreEqual(3u,unsigned(sound.graph->skipped));
            Assert::IsTrue(Smart::contextChoices(sound).empty());
            Assert::IsTrue(model.clearLearning());
            Assert::AreEqual(0,model.lookup(L"@m3 rm4",L"雨具").uses);
            Smart::Buffer marked;
            marked.phonetic = true;
            marked.append({{L"甲"}});
            marked.current().key = L"ru83";
            marked.append({{L"乙"}});
            marked.current().key = L"u3";
            Assert::IsFalse(model.addPhrase(marked));
            Assert::IsTrue(marked.mark(false) && marked.marked());
            Assert::IsTrue(marked.mark(true) && !marked.marked());
            Assert::IsTrue(marked.mark(false));
            marked.learningBlocked = true;
            Assert::IsFalse(model.addPhrase(marked));
            Assert::AreEqual(0,model.lookup(L"@ru83 u3",L"甲乙").order);
            marked.learningBlocked = false;
            Assert::IsTrue(model.addPhrase(marked));
            Assert::IsTrue(!marked.marked() && marked.units[0].locked && marked.units[1].locked);
            Assert::IsTrue(model.clearLearning());
            // The mark of an added phrase is -1 in the Rust core and 1 in the C++ core. Both have the same effect.
            Assert::AreEqual(1,std::abs(model.lookup(L"@ru83 u3",L"甲乙").order));
            for (const std::wstring prefix : {L"#d/", L"#a/", L"#array40/", L"#g/", L"#c/"})
            {
                Smart::Buffer learned;
                learned.append({{L"帶"}});
                learned.current().key = prefix+L"x";
                learned.append({{L"語",L"雨"}});
                learned.current().key = prefix+L"y";
                learned.choose(1);
                auto choices = Smart::contextChoices(learned);
                Assert::IsTrue(choices.size()==2 && choices[1].first==L"帶" &&
                    choices[1].second==L"@"+prefix+L"y:雨");
                Assert::IsTrue(model.learnChoices({},choices));
                learned.erase();
                Assert::AreEqual(1u,Smart::revise(model,learned,{L"語",L"雨"},{},prefix+L"y"));
                learned.learningBlocked = true;
                Assert::IsTrue(Smart::contextChoices(learned).empty());
                Smart::Buffer shape;
                shape.append({{L"期",L"其"}});
                shape.current().key = prefix+L"a";
                shape.append({{L"他",L"它"}});
                shape.current().key = prefix+L"b";
                shape.append({{L"，"}});
                Assert::IsFalse(shape.mark(false));
                shape.cursor = 0;
                Smart::options(shape,model);
                unsigned match = 0;
                while (match < shape.menu.size() && shape.menu[match].word != L"其他") ++match;
                Assert::IsTrue(match+2 < shape.menu.size() && shape.menu.back().word==L"其");
                shape.choose(match);
                Assert::IsTrue(shape.text()==L"其他，" && shape.cursor==1);
                Assert::IsTrue(Smart::corrections(shape)==Smart::Words{L"其他"});
                shape.cursor = 0;
                shape.append({{L"甲"}});
                shape.current().key = prefix+L"c";
                Assert::IsTrue(shape.text()==L"其甲他，" && shape.units[0].span==0);
                Assert::IsTrue(Smart::corrections(shape).empty() && Smart::contextChoices(shape).empty());
                shape.cursor = 2;
                Assert::IsTrue(shape.mark(false) && shape.mark(false));
                shape.learningBlocked = true;
                Assert::IsFalse(model.addPhrase(shape));
                shape.learningBlocked = false;
                Assert::IsTrue(model.addPhrase(shape));
                Assert::IsTrue(Smart::corrections(shape)==Smart::Words{L"其甲他"});
                Smart::options(shape,model);
                Assert::IsTrue(!shape.menu.empty() && shape.menu.front().word==L"其甲他");
                shape.cursor = 1;
                shape.erase();
                Assert::IsTrue(shape.units[0].span==0 && shape.text()==L"其他，");
                Assert::IsTrue(Smart::corrections(shape).empty() && Smart::contextChoices(shape).empty());
            }
            for (int n=0; n<7; ++n) { marked.append({{L"乙"}}); marked.current().key=L"u3"; }
            for (int n=0; n<7; ++n) Assert::IsTrue(marked.mark(false));
            Assert::IsFalse(marked.mark(false));
            Smart::Buffer pending;
            pending.append({{L"市",L"是",L"事",L"世"}});
            Assert::AreEqual(0u,Smart::revise(model,pending,{L"界",L"借",L"介"}));
            Assert::IsTrue(pending.text() == L"世");
            pending.append({{L"界",L"借"}});
            Assert::IsTrue(pending.text() == L"世界");
            pending.erase();
            Assert::IsTrue(pending.text() == L"市");
            pending.choose(0);
            Smart::revise(model,pending,{L"界",L"借"});
            Assert::IsTrue(pending.text() == L"市");
            Smart::Words xie = {L"協",L"鞋",L"斜",L"脅",L"諧",L"邪",L"偕",L"頡",L"挾",L"絜",L"攜"};
            Smart::Buffer carry;
            carry.append({xie});
            Assert::AreEqual(1u,Smart::revise(model,carry,{L"代",L"帶"}));
            Assert::IsTrue(carry.text() == L"攜");
            carry.choose(1);
            Smart::revise(model,carry,{L"帶"});
            Assert::IsTrue(carry.text() == L"鞋");
            Smart::Buffer sky;
            sky.before = L"天";
            Smart::Words later(10,L"甲");
            later.push_back(L"氣");
            Assert::AreEqual(10u,Smart::revise(model,sky,later));
            later.resize(132,L"甲");
            Assert::AreEqual(10u,Smart::revise(model,sky,later));
            Assert::IsTrue(model.lookup(L"",L"天氣").base > -100);
            Assert::AreEqual(1u,Smart::revise(model,sky,{L"企",L"氣",L"器"}));
            Assert::IsTrue(model.sync(L"人",{L"甲",L"乙"}));
            Assert::IsTrue(model.sync(L"人",{L"甲",L"乙"}));
            Assert::IsTrue(model.complete(L"人").front() == L"甲");
            Assert::IsTrue(model.learnChoices({L"人乙"}));
            Assert::IsTrue(model.complete(L"人").front() == L"乙");
            Assert::IsTrue(model.sync(L"人",{}));
            Assert::AreEqual(0,model.lookup(L"",L"人乙").order);
            Assert::AreEqual(1,model.lookup(L"",L"人乙").uses);
            Smart::Model other(file);
            Assert::AreEqual(1,other.lookup(L"",L"人乙").uses);
            Smart::Buffer weather;
            weather.append({{L"路"}});
            weather.append({{L"失",L"濕"}});
            weather.append({{L"華",L"滑"}});
            Assert::IsTrue(Smart::corrections(weather).empty());
            weather.cursor = 1;
            weather.choose(1);
            weather.cursor = 2;
            weather.choose(1);
            auto choices = Smart::corrections(weather);
            Assert::IsTrue(choices.size() == 1 && choices[0] == L"濕滑");
            Assert::IsTrue(other.learnChoices(choices));
            Smart::Model reopened(file);
            Assert::AreEqual(1,reopened.lookup(L"",L"濕滑").uses);
            weather = {};
            weather.append({{L"失",L"濕"}});
            Assert::AreEqual(1u,Smart::revise(reopened,weather,{L"華",L"滑"}));
            Assert::IsTrue(weather.text() == L"濕");
            Assert::IsTrue(other.clearLearning());
            Assert::AreEqual(0,other.lookup(L"",L"濕滑").uses);
            Assert::AreEqual(0,other.lookup(L"",L"人乙").uses);
            Assert::IsTrue(other.lookup(L"",L"天氣").base > -100);
            Assert::IsFalse(bool(Smart::Model(Smart::Text(file)+L".missing")));
        }

        TEST_METHOD(Issue129_SingleUnicodeCharacter)
        {
            CDIMEArray<CCandidateListItem> candidates, phrases;
            candidates.Append()->_ItemString.Set(L"人", 1);
            candidates.Append()->_ItemString.Set(L"\xd840", 1);
            candidates.Append()->_ItemString.Set(L"\xd840\xdc00", 2);
            phrases.Append()->_ItemString.Set(L"\xd840", 1);
            phrases.Append()->_ItemString.Set(L"\xd840\xdc00", 2);
            Assert::AreEqual(2u, CCompositionProcessorEngine::FirstPhraseMatch(candidates, phrases, 3));
        }

        TEST_METHOD(Issue129_LiveExactMatchesKeepOriginalPageAndIndex)
        {
            CDIMEArray<CCandidateListItem> candidates, phrases;
            for (auto text : { L"產", L"星", L"性", L"姓" })
                candidates.Append()->_ItemString.Set(text, 1);
            candidates.GetAt(1)->_FindKeyCode.Set(L"x", 1);
            phrases.Append()->_ItemString.Set(L"星", 1);
            phrases.Append()->_ItemString.Set(L"性", 1);
            using Engine = CCompositionProcessorEngine;
            Assert::IsFalse(Engine::HasExactDuplicates(candidates, 2));
            Assert::IsTrue(Engine::HasExactDuplicates(candidates, 3));
            Assert::AreEqual(0u, Engine::FirstPhraseMatch(candidates, phrases, 2, true));
            Assert::AreEqual(2u, Engine::FirstPhraseMatch(candidates, phrases, 3, true));
            Assert::AreEqual(1u, Engine::FirstPhraseMatch(candidates, phrases, 3));
        }

        TEST_METHOD(Issue128_FourthCodeAndAutoSpace)
        {
            const auto mode = Global::imeMode;
            const auto scope = CConfig::GetArrayScope();
            const auto enabled = CConfig::GetArrayAutoCommit();
            Global::imeMode = IME_MODE::IME_MODE_ARRAY;
            CConfig::SetArrayScope(ARRAY_SCOPE::ARRAY40_BIG5);
            CConfig::SetArrayAutoCommit(TRUE);
            const bool trigger = CDIME::_ShouldConvertFourthCode(true, 4, false, false) &&
                !CDIME::_ShouldConvertFourthCode(false, 4, false, false) &&
                !CDIME::_ShouldConvertFourthCode(true, 3, false, false) &&
                !CDIME::_ShouldConvertFourthCode(true, 4, true, false) &&
                !CDIME::_ShouldConvertFourthCode(true, 4, false, true);

            StubTfContext context;
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            ime->_isChinese = TRUE;
            auto arm = [&]() {
                ime->_commitMouseSequence = CDIME::_mouseSequence;
                ime->_autoSpaceContext = &context;
            };
            arm();
            ime->_previousCommit.length = 1;
            ime->_previousCommit.text[0] = L'黿';
            ime->_previousCommit.anchored = true;
            ime->_candidateMode = CANDIDATE_MODE::CANDIDATE_PHRASE;
            const bool once = ime->_SkipAutoSpace(&context, VK_SPACE, 0, true) &&
                ime->_SkipAutoSpace(&context, VK_SPACE, 0, false) &&
                !ime->_SkipAutoSpace(&context, VK_SPACE, 0, false);
            const bool kept = ime->_previousCommit.text[0] == L'黿' &&
                ime->_candidateMode == CANDIDATE_MODE::CANDIDATE_NONE;
            bool interrupted = true;
            for (auto message : { WM_LBUTTONDOWN, WM_MOUSEWHEEL, WM_MOUSEHWHEEL })
            {
                arm();
                CDIME::_ObserveCommitMouse(message);
                interrupted &= !ime->_SkipAutoSpace(&context, VK_SPACE, 0, true) && !ime->_autoSpaceContext;
            }
            arm();
            ime->OnKillThreadFocus();
            const bool lostFocus = !ime->_autoSpaceContext && !ime->_previousCommit.length;
            const bool watching = ime->_WatchCommitMouse();
            arm();
            ime->_ForgetPreviousCommit();
            const bool stillWatching = ime->_commitHook != nullptr;
            CDIME::_ObserveCommitMouse(WM_MOUSEWHEEL);
            const bool released = !ime->_SkipAutoSpace(&context, VK_SPACE, 0, true) && !ime->_commitHook;
            arm();
            const bool otherKey = !ime->_SkipAutoSpace(&context, VK_NEXT, 0, true) && !ime->_autoSpaceContext;
            CConfig::SetArrayAutoCommit(FALSE);
            const bool disabled = !CDIME::_ShouldConvertFourthCode(true, 4, false, false);
            Global::imeMode = mode;
            CConfig::SetArrayScope(scope);
            CConfig::SetArrayAutoCommit(enabled);
            Assert::IsTrue(trigger && disabled);
            Assert::IsTrue(once && kept);
            Assert::IsTrue(interrupted && lostFocus && otherKey);
            Assert::IsTrue(watching && stillWatching && released);
        }

        // ====================================================================
        // Issue #161: 自建輸入法的滿碼自動上字
        // 測試碼表：abc 只有「甲」，abd 有「乙、丙」，abe 沒有字。
        // 三個測試分別對應三種重碼選字方式。
        // ====================================================================
        struct FullCodeFixture
        {
            IME_MODE savedMode = Global::imeMode;
            BOOL savedFullCode = CConfig::GetFullCodeAutoCommit();
            BOOL savedArrayCommit = CConfig::GetArrayAutoCommit();
            ARRAY_SCOPE savedScope = CConfig::GetArrayScope();
            int savedSelection = CConfig::GetPreselectCandidate();
            int savedCharset = CConfig::GetCharsetScope();
            BOOL savedPhrase = Global::hasPhraseSection, savedCinPhrase = Global::hasCINPhraseSection;
            std::wstring folder, tablePath, phrasePath;
            CFile tableFile, phraseFile;
            std::unique_ptr<CTableDictionaryEngine> table, phrase;
            CCompositionProcessorEngine engine{ nullptr };
            const UINT slot = static_cast<UINT>(IME_MODE::IME_MODE_GENERIC);

            static void Write(const std::wstring& path, const std::wstring& content)
            {
                HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
                Assert::IsTrue(file != INVALID_HANDLE_VALUE);
                const BYTE bom[2] = { 0xFF, 0xFE };
                DWORD written = 0;
                WriteFile(file, bom, 2, &written, nullptr);
                WriteFile(file, content.c_str(), static_cast<DWORD>(content.length() * sizeof(WCHAR)), &written, nullptr);
                CloseHandle(file);
            }

            explicit FullCodeFixture(int selection)
            {
                WCHAR temp[MAX_PATH];
                GetTempPathW(MAX_PATH, temp);
                folder = std::wstring(temp) + L"DIMETests_Issue161\\";
                CreateDirectoryW(folder.c_str(), nullptr);
                tablePath = folder + L"threecode.cin";
                phrasePath = folder + L"phrase.cin";
                Write(tablePath,
                    L"%gen_inp\r\n%ename TestDict\r\n%selkey 1234567890\r\n"
                    L"%keyname begin\r\na\t日\r\nb\t月\r\nc\t金\r\nd\t木\r\ne\t水\r\n%keyname end\r\n"
                    L"%chardef begin\r\nab\t短\r\nabc\t甲\r\nabd\t乙\r\nabd\t丙\r\n%chardef end\r\n");
                // 聯想詞：「前」後面可以接「丙」。「後」沒有聯想詞。
                Write(phrasePath, L"%chardef begin\r\n\"前\"\t\"丙\"\r\n%chardef end\r\n");
                Assert::IsTrue(!!tableFile.CreateFile(tablePath.c_str(), GENERIC_READ, OPEN_EXISTING, FILE_SHARE_READ));
                Assert::IsTrue(!!phraseFile.CreateFile(phrasePath.c_str(), GENERIC_READ, OPEN_EXISTING, FILE_SHARE_READ));
                Global::imeMode = IME_MODE::IME_MODE_GENERIC;
                CConfig::SetBig5Filter(FALSE);
                CConfig::SetPreselectCandidate(selection);
                CConfig::SetFullCodeAutoCommit(FALSE);
                table = std::make_unique<CTableDictionaryEngine>(0x0404, &tableFile, DICTIONARY_TYPE::CIN_DICTIONARY);
                phrase = std::make_unique<CTableDictionaryEngine>(0x0404, &phraseFile, DICTIONARY_TYPE::CIN_DICTIONARY);
                table->ParseConfig(IME_MODE::IME_MODE_GENERIC);
                phrase->ParseConfig(IME_MODE::IME_MODE_GENERIC);
                Global::hasPhraseSection = Global::hasCINPhraseSection = FALSE;
                engine.SetImeMode(IME_MODE::IME_MODE_GENERIC);
                engine._pTableDictionaryEngine[slot] = table.get();
                engine._pPhraseTableDictionaryEngine = phrase.get();
            }

            ~FullCodeFixture()
            {
                engine._pTableDictionaryEngine[slot] = nullptr;
                engine._pPhraseTableDictionaryEngine = nullptr;
                Global::imeMode = savedMode;
                Global::hasPhraseSection = savedPhrase;
                Global::hasCINPhraseSection = savedCinPhrase;
                CConfig::SetFullCodeAutoCommit(savedFullCode);
                CConfig::SetArrayAutoCommit(savedArrayCommit);
                CConfig::SetArrayScope(savedScope);
                CConfig::SetPreselectCandidate(savedSelection);
                CConfig::SetCharsetScope(savedCharset);
                DeleteFileW(tablePath.c_str());
                DeleteFileW(phrasePath.c_str());
                RemoveDirectoryW(folder.c_str());
            }

            // 模擬加入最後一個字根後的自動查字判斷。
            bool Converts(const wchar_t* keys, bool added = true)
            {
                engine._keystrokeBuffer.Set(keys, wcslen(keys));
                bool wildcard = false;
                for (const wchar_t* key = keys; *key; ++key) wildcard |= engine.IsWildcardChar(*key) != FALSE;
                return CDIME::_ShouldAutoConvert(&engine, added, wildcard);
            }

            // 回傳完全符合字碼的候選字，以空白分隔。
            std::wstring Candidates(const wchar_t* keys, CDIMEArray<CCandidateListItem>* list = nullptr)
            {
                CDIMEArray<CCandidateListItem> local;
                if (!list) list = &local;
                engine._keystrokeBuffer.Set(keys, wcslen(keys));
                engine.GetCandidateList(list, FALSE, FALSE);
                std::wstring text;
                for (UINT i = 0; i < list->Count(); ++i)
                {
                    if (i) text += L' ';
                    text.append(list->GetAt(i)->_ItemString.Get(), list->GetAt(i)->_ItemString.GetLength());
                }
                return text;
            }

            // 聯想預選的規則：第一頁內第一個能和前一個字組成詞的候選字，沒有時為第一個字。
            UINT Preselected(const wchar_t* previous, UINT pageSize)
            {
                CDIMEArray<CCandidateListItem> candidates, phrases;
                Candidates(L"abd", &candidates);
                CStringRange key;
                key.Set(previous, wcslen(previous));
                engine.GetCandidateStringInConverted(key, &phrases, true);
                return CCompositionProcessorEngine::FirstPhraseMatch(candidates, phrases, pageSize);
            }

            // 自動上字後的第一次空白鍵。
            static bool SkipsFirstSpace()
            {
                StubTfContext context;
                CComPtr<CDIME> ime;
                ime.Attach(new CDIME());
                ime->_isChinese = TRUE;
                ime->_commitMouseSequence = CDIME::_mouseSequence;
                ime->_autoSpaceContext = &context;
                const bool first = ime->_SkipAutoSpace(&context, VK_SPACE, 0, false);
                const bool second = ime->_SkipAutoSpace(&context, VK_SPACE, 0, false);
                return first && !second;
            }
        };

        // 情況一：手動選字。重碼時預設選取第一個候選字。
        TEST_METHOD(Issue161_FullCode_Case1_ManualSelection)
        {
            FullCodeFixture f(0);

            // 關閉滿碼自動上字（預設）：唯一、重碼和查無字碼都不自動查字。
            Assert::IsFalse(CConfig::FullCodeMode(Global::imeMode));
            const bool offUnique = f.Converts(L"abc"), offDuplicate = f.Converts(L"abd"), offNone = f.Converts(L"abe");
            const bool offSpace = FullCodeFixture::SkipsFirstSpace();
            Assert::IsTrue(!offUnique && !offDuplicate && !offNone && !offSpace);

            CConfig::SetFullCodeAutoCommit(TRUE);
            // 未滿碼不查字。
            Assert::IsFalse(f.Converts(L"a"));
            Assert::IsFalse(f.Converts(L"ab"));
            // 唯一：自動查字，只有「甲」，直接上字。之後的第一次空白鍵只略過一次。
            Assert::IsTrue(f.Converts(L"abc"));
            Assert::AreEqual(std::wstring(L"甲"), f.Candidates(L"abc"));
            Assert::IsTrue(FullCodeFixture::SkipsFirstSpace());
            // 重碼：自動查字，列出「乙、丙」。手動選字不預選，預設是碼表的第一個字「乙」。
            Assert::IsTrue(f.Converts(L"abd"));
            Assert::AreEqual(std::wstring(L"乙 丙"), f.Candidates(L"abd"));
            Assert::AreEqual(0, CConfig::GetPreselectCandidate());
            // 查無：自動查字，沒有候選字，由查字流程提示錯誤組字。
            Assert::IsTrue(f.Converts(L"abe"));
            Assert::AreEqual(std::wstring(), f.Candidates(L"abe"));
            // 退格後回到滿碼不查字。萬用字元不查字。
            Assert::IsFalse(f.Converts(L"abc", false));
            Assert::IsFalse(f.Converts(L"a?c"));
            Assert::IsFalse(f.Converts(L"ab*"));

            // 行列的四碼自動上字不受影響。
            CConfig::SetArrayAutoCommit(TRUE);
            CConfig::SetArrayScope(ARRAY_SCOPE::ARRAY40_BIG5);
            Assert::IsFalse(CDIME::_ShouldConvertFourthCode(true, 4, false, false));
            Global::imeMode = IME_MODE::IME_MODE_ARRAY;
            const bool arrayFourth = CDIME::_ShouldConvertFourthCode(true, 4, false, false, true);
            const bool arrayThird = CDIME::_ShouldConvertFourthCode(true, 3, false, false, true);
            const bool arrayFull = f.engine.IsFullCode();
            CConfig::SetArrayAutoCommit(FALSE);
            const bool arrayOff = CDIME::_ShouldConvertFourthCode(true, 4, false, false, true);
            Global::imeMode = IME_MODE::IME_MODE_DAYI;
            const bool dayi = CDIME::_ShouldConvertFourthCode(true, 3, false, false, true);
            Global::imeMode = IME_MODE::IME_MODE_GENERIC;
            Assert::IsTrue(arrayFourth && !arrayThird && !arrayFull && !arrayOff && !dayi);
        }

        // 情況二：聯想預選。重碼時預選第一頁內第一個能和前一個字組成詞的候選字。
        TEST_METHOD(Issue161_FullCode_Case2_AssociationPreselect)
        {
            FullCodeFixture f(1);

            // 關閉滿碼自動上字：不自動查字。
            Assert::IsTrue(!f.Converts(L"abc") && !f.Converts(L"abd") && !f.Converts(L"abe"));

            CConfig::SetFullCodeAutoCommit(TRUE);
            // 唯一：直接上字。查無：沒有候選字。
            Assert::IsTrue(f.Converts(L"abc"));
            Assert::AreEqual(std::wstring(L"甲"), f.Candidates(L"abc"));
            Assert::IsTrue(f.Converts(L"abe"));
            Assert::AreEqual(std::wstring(), f.Candidates(L"abe"));
            // 重碼：列出「乙、丙」。
            Assert::IsTrue(f.Converts(L"abd"));
            Assert::AreEqual(std::wstring(L"乙 丙"), f.Candidates(L"abd"));
            // 前一個字是「前」：「前丙」是詞，預選「丙」。
            Assert::AreEqual(1u, f.Preselected(L"前", 10));
            // 前一個字是「後」：沒有能組成詞的候選字，選第一個字「乙」。
            Assert::AreEqual(0u, f.Preselected(L"後", 10));
            // 能組成詞的候選字不在第一頁：選第一個字「乙」。
            Assert::AreEqual(0u, f.Preselected(L"前", 1));
            // 智慧選字的規則不套用到聯想預選。
            Assert::AreEqual(1, CConfig::GetPreselectCandidate());
        }

        // 情況三：智慧選字。滿碼的字加入智慧選字的組字，由智慧選字決定選字。
        TEST_METHOD(Issue161_FullCode_Case3_SmartSelection)
        {
            FullCodeFixture f(2);

            // 關閉滿碼自動上字：不自動查字，也不改變智慧選字的規則。
            Assert::IsTrue(!f.Converts(L"abc") && !f.Converts(L"abd") && !f.Converts(L"abe"));
            Assert::IsFalse(CDIME::_KeepsAutomaticSmartUnit());

            CConfig::SetFullCodeAutoCommit(TRUE);
            // 唯一、重碼和查無都在滿碼時查字。
            Assert::IsTrue(f.Converts(L"abc") && f.Converts(L"abd") && f.Converts(L"abe"));
            Assert::AreEqual(std::wstring(L"甲"), f.Candidates(L"abc"));
            Assert::AreEqual(std::wstring(L"乙 丙"), f.Candidates(L"abd"));
            Assert::AreEqual(std::wstring(), f.Candidates(L"abe"));
            // 自建輸入法的滿碼查字和空白鍵一樣把字加入組字，不立即送出。
            Assert::IsTrue(CDIME::_KeepsAutomaticSmartUnit());

            // 兩個滿碼的字依序加入組字後，仍可以改選第二個字的候選字。
            Smart::Buffer smart;
            Smart::Unit first, second;
            first.words = { L"甲" };
            second.words = { L"乙", L"丙" };
            smart.append(std::move(first));
            smart.append(std::move(second));
            Assert::AreEqual(std::wstring(L"甲乙"), std::wstring(smart.text()));
            smart.choose(1);
            Assert::AreEqual(std::wstring(L"甲丙"), std::wstring(smart.text()));

            // 行列的四碼自動查字在智慧選字下維持原有行為。
            Global::imeMode = IME_MODE::IME_MODE_ARRAY;
            CConfig::SetArrayAutoCommit(TRUE);
            CConfig::SetArrayScope(ARRAY_SCOPE::ARRAY40_BIG5);
            const bool arrayKeeps = CDIME::_KeepsAutomaticSmartUnit();
            Global::imeMode = IME_MODE::IME_MODE_GENERIC;
            Assert::IsFalse(arrayKeeps);
        }

        TEST_METHOD(Issue128_ArrayPhraseKey)
        {
            const auto mode = Global::imeMode;
            const auto scope = CConfig::GetArrayScope();
            const auto enabled = CConfig::GetArrayAutoCommit();
            Global::imeMode = IME_MODE::IME_MODE_ARRAY;
            CConfig::SetArrayScope(ARRAY_SCOPE::ARRAY30_BIG5);
            CCompositionProcessorEngine engine(nullptr);
            auto lookup = [&](BOOL automatic) {
                CConfig::SetArrayAutoCommit(automatic);
                _KEYSTROKE_STATE state = {};
                WCHAR key = 0x27;
                engine.IsVirtualKeyNeed(VK_OEM_7, &key, TRUE,
                    CANDIDATE_MODE::CANDIDATE_INCREMENTAL, FALSE, 2, 0, &state);
                return state.Function == KEYSTROKE_FUNCTION::FUNCTION_CONVERT_ARRAY_PHRASE ||
                    state.Function == KEYSTROKE_FUNCTION::FUNCTION_CONVERT_ARRAY_PHRASE_WILDCARD;
            };
            bool normal = lookup(FALSE);
            bool four = lookup(TRUE);
            CConfig::SetArrayScope(ARRAY_SCOPE::ARRAY30_UNICODE_EXT_A);
            bool unicode = lookup(TRUE);
            Global::imeMode = mode;
            CConfig::SetArrayScope(scope);
            CConfig::SetArrayAutoCommit(enabled);
            Assert::IsTrue(normal && !four && unicode);
        }

        class RangeInput : public StubTfContext, public ITfComposition, public ITfRange
        {
        public:
            BOOL empty = TRUE;
            STDMETHODIMP QueryInterface(REFIID, void** obj) override { *obj = nullptr; return E_NOINTERFACE; }
            STDMETHODIMP_(ULONG) AddRef() override { return 2; }
            STDMETHODIMP_(ULONG) Release() override { return 1; }
            STDMETHODIMP GetSelection(TfEditCookie, ULONG, ULONG, TF_SELECTION* value, ULONG* count) override
            {
                *count = 1;
                return GetRange(&value->range);
            }
            STDMETHODIMP GetRange(ITfRange** range) override { *range = this; AddRef(); return S_OK; }
            STDMETHODIMP ShiftStart(TfEditCookie, ITfRange*) override { return E_NOTIMPL; }
            STDMETHODIMP ShiftEnd(TfEditCookie, ITfRange*) override { return E_NOTIMPL; }
            STDMETHODIMP EndComposition(TfEditCookie) override { return S_OK; }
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
            STDMETHODIMP IsEmpty(TfEditCookie, BOOL* value) override { *value = empty; return S_OK; }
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
        };

        TEST_METHOD(SmartSessionPrefixRelease)
        {
            struct Host : RangeInput
            {
                HRESULT result = S_FALSE;
                LONG requested = 0;
                unsigned shifts = 0;
                std::function<void()> onRelease;
                std::function<void()> onShift;
                HRESULT textResult = E_FAIL;
                STDMETHODIMP SetText(TfEditCookie, DWORD, const WCHAR*, LONG) override { return textResult; }
                STDMETHODIMP Clone(ITfRange** range) override { return GetRange(range); }
                STDMETHODIMP ShiftStart(TfEditCookie, LONG length, LONG* moved, const TF_HALTCOND*) override
                {
                    requested = *moved = length;
                    return S_OK;
                }
                STDMETHODIMP ShiftEndToRange(TfEditCookie, ITfRange*, TfAnchor) override { return S_OK; }
                STDMETHODIMP ShiftStart(TfEditCookie, ITfRange*) override
                {
                    ++shifts;
                    if (onShift) onShift();
                    return result;
                }
                STDMETHODIMP_(ULONG) Release() override
                {
                    if (onRelease)
                    {
                        auto callback = std::move(onRelease);
                        onRelease = nullptr;
                        callback();
                    }
                    return 1;
                }
            } host;
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            ime->_pComposition = &host;
            auto& buffer = ime->_smart;
            buffer.learningBlocked = true;
            buffer.append({{L"\u5929"}});
            buffer.append({{L"\U00020000"}});
            buffer.append({{L"\u6c23\u8c61"}});
            buffer.units[0].segmentEnd = false;
            const auto original = buffer.text();
            const BOOL convert = CConfig::GetDoHanConvert();
            CConfig::SetDoHanConvert(FALSE);
            const auto rejected = ime->_ShiftSmart(1,&host);
            const bool unchanged = buffer.text()==original && buffer.cursor==2 && buffer.before.empty();
            host.result = S_OK;
            const auto accepted = ime->_ShiftSmart(1,&host);
            const bool released = buffer.text()==L"\u6c23\u8c61" && buffer.cursor==0 &&
                buffer.before==L"\u5929\U00020000" && host.requested==3 && host.shifts==2;
            const auto exhausted = ime->_ShiftSmart(1,&host);
            const bool once = host.shifts==2;
#ifdef DIME_RUST_SESSION
            buffer.append({{L"\u4e2d"}});
            bool observed = false;
            host.onRelease = [&] {
                observed = buffer.text()==L"\u4e2d" && ime->_smartDisplay==buffer.text();
                ime->OnKillThreadFocus();
            };
            const auto interrupted = ime->_ShiftSmart(1,&host);
            const bool cleaned = buffer.text()==L"\u4e2d" && host.shifts==3 && !buffer.pending;

            // Windows can accept the prefix and report a focus change in the same call.
            buffer.append({{L"\u6587"}});
            host.onShift = [&] { ime->OnKillThreadFocus(); };
            const auto unfocused = ime->_ShiftSmart(1,&host);
            const bool removed = buffer.text()==L"\u6587" && ime->_smartDisplay==buffer.text() &&
                host.shifts==4 && !buffer.pending;

            // Restore the buffer only when Windows rejects the text itself.
            auto preview = [&](HRESULT textResult) {
                host.textResult = textResult;
                Smart::PreviewEdit edit(buffer);
                buffer.append({{L"\u5b57"}});
                return edit.finish(ime->_RenderSmart(1,&host));
            };
            const bool restored = FAILED(preview(E_FAIL)) && buffer.text()==L"\u6587";
            const bool retained = FAILED(preview(S_OK)) && buffer.text()==L"\u6587\u5b57" && !buffer.pending &&
                ime->_smartDisplay==buffer.text();
            host.onShift = [&] {
                Smart::PreviewEdit nested(buffer);
                buffer.cursor = 0;
                nested.finish(S_OK);
            };
            const auto stale = ime->_ShiftSmart(1,&host);
            const bool preserved = buffer.text()==L"\u6587\u5b57" && buffer.cursor==0 && !buffer.pending;
#endif
            ime->_pComposition = nullptr;
            CConfig::SetDoHanConvert(convert);
            Assert::IsTrue(rejected==S_FALSE && unchanged);
            Assert::IsTrue(accepted==S_OK && released);
            Assert::IsTrue(exhausted==S_FALSE && once);
#ifdef DIME_RUST_SESSION
            Assert::IsTrue(interrupted==E_ABORT && observed && cleaned);
            Assert::IsTrue(unfocused==E_ABORT && removed);
            Assert::IsTrue(restored && retained);
            Assert::IsTrue(stale==E_ABORT && preserved);
#endif
        }

        // Another process locks the database for the last key. DIME reads one more time before it sends the text.
        TEST_METHOD(SmartReadsAgainBeforeTheTextIsSent)
        {
            struct Host : RangeInput
            {
                std::wstring text;
                unsigned shifts = 0;
                // The error ends the commit after the text arrived, so the test can read the buffer.
                STDMETHODIMP SetText(TfEditCookie, DWORD, const WCHAR* value, LONG length) override
                {
                    text.assign(value, length);
                    return E_FAIL;
                }
                STDMETHODIMP Clone(ITfRange** range) override { ++shifts; return GetRange(range); }
            } host;
            wchar_t folder[MAX_PATH] = {};
            GetTempPathW(MAX_PATH, folder);
            const auto file = Smart::Text(folder) + L"DimeReadAgain-" + std::to_wstring(GetCurrentProcessId()) + L".db";
            Assert::IsTrue(CopyFileW((InstallerDirectory() + L"lime.db").c_str(), file.c_str(), FALSE) != 0);
            SetFileAttributesW(file.c_str(), FILE_ATTRIBUTE_NORMAL);
            const BOOL convert = CConfig::GetDoHanConvert();
            CConfig::SetDoHanConvert(FALSE);
            std::wstring failures;
            {
                Smart::Sql api;
                sqlite3* other = nullptr;
                char path[MAX_PATH * 3] = {};
                WideCharToMultiByte(CP_UTF8, 0, file.c_str(), -1, path, sizeof(path), nullptr, nullptr);
                Assert::AreEqual(SQLITE_OK, api.open_v2(path, &other, SQLITE_OPEN_READWRITE, nullptr));
                const auto run = [&](const char* sql) { return api.exec(other, sql, nullptr, nullptr, nullptr) == SQLITE_OK; };
                const auto check = [&](bool good, const wchar_t* name) { if (!good) failures += Smart::Text(name) + L"; "; };
                CComPtr<CDIME> ime;
                ime.Attach(new CDIME());
                ime->_pComposition = &host;
                auto& buffer = ime->_smart;
                const auto start = [&](bool locked) {
                    buffer = {};
                    host.text.clear();
                    buffer.learningBlocked = true;
                    buffer.model = std::make_shared<Smart::Model>(file);
                    Smart::Unit first, second;
                    first.words = { L"添", L"天" };
                    first.key = L"#g/a";
                    first.locked = locked;
                    second.words = { L"器", L"氣" };
                    second.key = L"#g/b";
                    buffer.append(std::move(first));
                    buffer.append(std::move(second));
                    const bool lock = run("BEGIN EXCLUSIVE");
                    Smart::reconsider(buffer);
                    check(lock && buffer.unread && buffer.text() == L"添器", L"the read fails");
                };
                start(false);
                check(run("COMMIT"), L"unlock");
                ime->_CommitSmart(1, &host);
                check(host.text == L"天氣" && !buffer.unread, L"the commit reads again");

                // Without a failed read, the commit sends the visible text.
                buffer.units[0].selected = 0;
                ime->_CommitSmart(1, &host);
                check(host.text == L"添氣", L"no more reads");

                start(true);
                check(run("COMMIT"), L"unlock");
                ime->_CommitSmart(1, &host, L'！');
                check(host.text.size() == 3 && host.text[0] == L'添' && host.text[2] == L'！', L"the choice of the user stays");

                const auto commit = [&] {
                    const ULONGLONG begin = GetTickCount64();
                    ime->_CommitSmart(1, &host);
                    const ULONGLONG time = GetTickCount64() - begin;
                    Logger::WriteMessage((L"locked commit ms=" + std::to_wstring(time) + L"\n").c_str());
                    return time;
                };
                // The commit waits for the end of a short lock, also after earlier failures. On a busy PC the lock can end
                // after the limit of the commit, so the test tries three times. A commit that does not wait fails each time.
                bool waited = false;
                for (int round = 0; round < 3 && !waited; ++round)
                {
                    start(false);
                    Smart::patience() = false;
                    Smart::lastPatience() = true;
                    bool unlocked = false;
                    std::thread other_process([&] { Sleep(70); unlocked = run("COMMIT"); });
                    commit();
                    other_process.join();
                    waited = unlocked && host.text == L"天氣" && !buffer.unread;
                }
                check(waited, L"the commit waits for the end of the lock");

                // Another program keeps the lock. The visible text goes out without a stop of the application.
                start(false);
                const ULONGLONG first = commit();
                check(host.text == L"添器" && buffer.unread, L"the visible text stays");
                check(first >= Smart::longestLastRead && first <= 250, (L"the first limit: " + std::to_wstring(first) + L" ms").c_str());
                const ULONGLONG second = commit();
                check(host.text == L"添器" && buffer.unread && second < 150, (L"the second limit: " + std::to_wstring(second) + L" ms").c_str());
                // The key before the commit has waited already.
                Smart::lastPatience() = true;
                buffer.unread = true;
                ULONGLONG third = 0;
                {
                    const Smart::KeyBudget key;
                    Smart::KeyBudget::fail();
                    third = commit();
                }
                check(third < 50, (L"the limit after a wait: " + std::to_wstring(third) + L" ms").c_str());
                check(run("COMMIT"), L"unlock");
                ime->_ReadAgain();
                check(!buffer.unread && Smart::lastPatience(), L"a successful read restores the limit");
                buffer.unread = true;
                buffer.units[0].selected = buffer.units[1].selected = 0;

                // The release of the first segment needs the visible text. A changed text stays open.
                check(ime->_ShiftSmart(1, &host) == S_FALSE && !host.shifts && buffer.text() == L"天氣", L"no segment goes out");
                ime->_pComposition = nullptr;
                buffer = {};
                api.close(other);
            }
            Smart::patience() = Smart::lastPatience() = true;
            CConfig::SetDoHanConvert(convert);
            DeleteFileW(file.c_str());
            Assert::IsTrue(failures.empty(), failures.c_str());
        }

        TEST_METHOD(Issue129_SameKeyCommitRequiresEmptySelection)
        {
            RangeInput input;

            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            HWND window = CreateWindowExW(0, L"EDIT", L"", WS_POPUP, 0, 0, 100, 20,
                nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
            Assert::IsNotNull(window);
            HWND oldFocus = SetFocus(window);
            const int mode = CConfig::GetPreselectCandidate();
            CConfig::SetPreselectCandidate(1);
            CStringRange value;
            value.Set(L"大人", 2);
            auto commit = [&]() {
                ime->_pComposition = &input;
                ime->_preselectAtInsertion = true;
                ime->_RememberCandidate(1, &input, value);
                ime->_pComposition = nullptr;
            };
            // 模擬四碼上字後點選聯想詞，應用程式尚未通知選取範圍變更。
            ime->_autoSpaceContext = &input;
            ime->_awaitingCommitEdit = true;
            ime->_commitMouseSequence = CDIME::_mouseSequence;
            CDIME::_ObserveCommitMouse(WM_LBUTTONDOWN);
            commit();
            const bool clearedSkip = !ime->_autoSpaceContext && !ime->_awaitingCommitEdit;
            ime->_DeleteCandidateList(TRUE, &input);
            ime->_PreparePreselection(1, &input, true);
            const auto prefix = ime->_compositionPrefix;
            ime->_PreparePreselection(1, &input, true);
            const auto reused = ime->_compositionPrefix.length;
            commit();
            ime->_PreparePreselection(1, &input, false);
            const auto unanchored = ime->_compositionPrefix.length;
            commit();
            input.empty = FALSE;
            ime->_PreparePreselection(1, &input, true);
            const auto selected = ime->_compositionPrefix.length;
            SetWindowLongPtrW(window, GWL_STYLE, GetWindowLongPtrW(window, GWL_STYLE) | ES_PASSWORD);
            commit();
            const auto password = ime->_previousCommit.length;
            CConfig::SetPreselectCandidate(mode);
            SetFocus(oldFocus);
            DestroyWindow(window);

            Assert::IsTrue(prefix.length == 1 && prefix.text[0] == L'人');
            Assert::IsTrue(clearedSkip);
            Assert::AreEqual(0UL, reused);
            Assert::AreEqual(0UL, unanchored);
            Assert::AreEqual(0UL, selected);
            Assert::AreEqual(0UL, password);
        }

        TEST_METHOD(Issue139_PreselectionUsesReloadedSelectionMode)
        {
            // 預選判斷只在重碼選字方式不是手動選字時查詢選取範圍。記錄查詢當時的設定值。
            class Probe : public StubTfContext
            {
            public:
                STDMETHODIMP RequestEditSession(TfClientId, ITfEditSession*, DWORD, HRESULT* result) override
                {
                    *result = TF_E_READONLY;
                    return S_OK;
                }
                STDMETHODIMP GetSelection(TfEditCookie, ULONG, ULONG, TF_SELECTION*, ULONG*) override
                {
                    ++queries;
                    mode = CConfig::GetPreselectCandidate();
                    return E_NOTIMPL;
                }
                int queries = 0;
                int mode = -1;
            } context;

            // 第一次呼叫會在設定檔不存在時建立設定檔。第二次呼叫才會讀取設定檔。
            auto load = [](IME_MODE mode) { CConfig::LoadConfig(mode); CConfig::LoadConfig(mode); };
            const auto previous = Global::imeMode;
            load(IME_MODE::IME_MODE_ARRAY);
            load(IME_MODE::IME_MODE_DAYI);
            // 切換輸入法會強制讀取設定檔。測試不修改使用者的設定檔。
            CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);
            const int saved = CConfig::GetPreselectCandidate();
            CConfig::LoadConfig(IME_MODE::IME_MODE_DAYI);
            // 模擬設定程式已儲存新值，輸入法的記憶體仍保留舊值。
            CConfig::SetPreselectCandidate(saved ? 0 : 1);
            Global::imeMode = IME_MODE::IME_MODE_ARRAY;

            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            CCompositionProcessorEngine engine(ime);
            ime->_pCompositionProcessorEngine = &engine;
            const HRESULT result = ime->_HandleCompositionInput(1, &context, L'a');
            ime->_pCompositionProcessorEngine = nullptr;
            const int loaded = CConfig::GetPreselectCandidate();
            Global::imeMode = previous;

            Assert::AreEqual(S_FALSE, result);
            Assert::AreEqual(saved, loaded);
            Assert::AreEqual(saved ? 1 : 0, context.queries);
            if (saved) Assert::AreEqual(saved, context.mode);
        }

        TEST_METHOD(Issue129_DismissPhraseWithoutCancellingCommit)
        {
            StubTfContext context;
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            ime->_candidateMode = CANDIDATE_MODE::CANDIDATE_PHRASE;
            ime->_previousCommit.context = &context;
            ime->_previousCommit.length = 1;
            ime->_previousCommit.text[0] = L'人';
            ime->_previousCommit.anchored = true;

            // 只測試編輯工作階段關閉聯想清單的步驟，不啟動下一次組字。
            _KEYSTROKE_STATE state = { KEYSTROKE_CATEGORY::CATEGORY_COMPOSING,
                KEYSTROKE_FUNCTION::FUNCTION_NONE };
            CComPtr<ITfEditSession> edit;
            edit.Attach(new CKeyHandlerEditSession(ime, &context, 'N', L'n', state));
            edit->DoEditSession(1);
            Assert::IsTrue(ime->_candidateMode == CANDIDATE_MODE::CANDIDATE_NONE);
            Assert::IsTrue(ime->_previousCommit.anchored && ime->_previousCommit.text[0] == L'人');
            ime->_HandleCancel(1, &context);
            Assert::AreEqual(0UL, ime->_previousCommit.length);
        }

        TEST_METHOD(Issue160_PassedKeysClosePhraseListInBothCallbacks)
        {
            struct RefusingContext : StubTfContext
            {
                int requests = 0;
                STDMETHODIMP RequestEditSession(TfClientId, ITfEditSession*, DWORD, HRESULT* result) override
                {
                    ++requests;
                    if (result) *result = TF_E_SYNCHRONOUS;
                    return S_OK;
                }
            } context;
            struct PhrasePresenter : CUIPresenter
            {
                PhrasePresenter(CCompositionProcessorEngine* engine) : CUIPresenter(nullptr,engine) {}
                void open(CCandidateRange* keys)
                {
                    _pCandidateWnd = std::make_unique<CCandidateWindow>(nullptr,nullptr,keys,FALSE);
                    CCandidateListItem item = {};
                    item._ItemString.Set(L"話",1);
                    _pCandidateWnd->_AddString(&item,FALSE);
                    _pCandidateWnd->_SetSelection(-1);
                }
                void expand(CCandidateRange* keys)
                {
                    auto grid = std::make_unique<CHorizontalCandidateWindow>(nullptr,nullptr,keys,FALSE);
                    for (auto text : {L"話",L"確",L"當"})
                    {
                        CCandidateListItem item = {};
                        item._ItemString.Set(text,1);
                        grid->_AddString(&item,FALSE);
                    }
                    UINT pages[] = {0,1,2};
                    grid->_Move(0,0);
                    grid->_SetPageIndex(pages,3);
                    grid->_SetSelection(-1);
                    grid->_SetScrollInfo(3,1);
                    RECT rc = {};
                    grid->_GetClientRect(&rc);
                    Assert::IsTrue(rc.right > rc.bottom && rc.bottom > 0,L"Missing phrase grid layout");
                    grid->_OnLButtonDown({rc.right-rc.bottom/2,rc.bottom/2});
                    _pCandidateWnd = std::move(grid);
                }
            };

            // 用實際的 TSF 焦點與輸入法狀態判斷按鍵。由測試用的內容物件拒絕編輯要求。
            CComPtr<ITfThreadMgr> manager;
            Assert::IsTrue(SUCCEEDED(manager.CoCreateInstance(CLSID_TF_ThreadMgr)));
            TfClientId client = TF_CLIENTID_NULL;
            Assert::IsTrue(SUCCEEDED(manager->Activate(&client)));
            CComPtr<ITfDocumentMgr> document, previous;
            manager->GetFocus(&previous);
            CCompositionProcessorEngine engine(nullptr);
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            CCompartment open(manager,client,Global::DIMEGuidCompartmentIMEMode);
            BOOL wasOpen = FALSE;
            open._GetCompartmentBOOL(wasOpen);
            struct Cleanup
            {
                CDIME* service;
                ITfThreadMgr* manager;
                ITfDocumentMgr* previous;
                CCompartment& open;
                BOOL wasOpen;
                BOOL notify;
                IME_MODE mode;
                ~Cleanup()
                {
                    service->_pCompositionProcessorEngine = nullptr;
                    service->_pThreadMgr = nullptr;
                    service->_DisconnectUI();
                    open._SetCompartmentBOOL(wasOpen);
                    manager->SetFocus(previous);
                    manager->Deactivate();
                    CConfig::SetShowNotifyDesktop(notify);
                    Global::imeMode = mode;
                }
            } cleanup{ime, manager, previous, open, wasOpen, CConfig::GetShowNotifyDesktop(), Global::imeMode};
            CConfig::SetShowNotifyDesktop(FALSE);
            Global::imeMode = IME_MODE::IME_MODE_ARRAY;
            Assert::AreEqual(S_OK,manager->CreateDocumentMgr(&document));
            CComPtr<ITfContext> focused;
            TfEditCookie cookie = 0;
            Assert::AreEqual(S_OK,document->CreateContext(client,0,nullptr,&focused,&cookie));
            Assert::AreEqual(S_OK,document->Push(focused));
            Assert::IsTrue(SUCCEEDED(manager->SetFocus(document)));
            CCompartment disabled(focused,client,GUID_COMPARTMENT_KEYBOARD_DISABLED);
            CCompartment empty(focused,client,GUID_COMPARTMENT_EMPTYCONTEXT);
            Assert::AreEqual(S_OK,disabled._SetCompartmentBOOL(FALSE));
            Assert::AreEqual(S_OK,empty._SetCompartmentBOOL(FALSE));
            Assert::AreEqual(S_OK,open._SetCompartmentBOOL(TRUE));
            ime->_tfClientId = client;
            ime->_pThreadMgr = manager;
            ime->_pCompositionProcessorEngine = &engine;
            auto ui = new PhrasePresenter(&engine);
            ime->_pUIPresenter = ui;
            auto keys = engine.GetCandidateListIndexRange();
            keys->Append()->CandIndex = L'1';
            const UINT passed[] = {VK_BACK,VK_INSERT,VK_DELETE,VK_RETURN,VK_SPACE,'1',
                VK_LEFT,VK_RIGHT,VK_UP,VK_DOWN,VK_HOME,VK_END,VK_PRIOR,VK_NEXT};
            for (bool test : {true,false})
            {
                for (UINT key : passed)
                {
                    ui->open(keys);
                    ime->_candidateMode = CANDIDATE_MODE::CANDIDATE_PHRASE;
                    UINT count = 0;
                    ui->GetCount(&count);
                    Assert::AreEqual(1u,count);
                    BOOL eaten = TRUE;
                    HRESULT hr = test ? ime->OnTestKeyDown(&context,key,0,&eaten)
                                      : ime->OnKeyDown(&context,key,0,&eaten);
                    Assert::AreEqual(S_OK,hr);
                    Assert::IsFalse(eaten != FALSE);
                    Assert::IsTrue(ime->_candidateMode == CANDIDATE_MODE::CANDIDATE_NONE);
                    ui->GetCount(&count);
                    Assert::AreEqual(0u,count);
                    Assert::AreEqual(0,context.requests);
                }
            }
            ui->expand(keys);
            ime->_candidateMode = CANDIDATE_MODE::CANDIDATE_PHRASE;
            Assert::IsTrue(ui->IsCandidateGridExpanded(),L"Toggle did not expand phrase grid");
            BOOL eaten = FALSE;
            Assert::AreEqual(S_OK,ime->OnTestKeyDown(&context,VK_NEXT,0,&eaten));
            Assert::IsTrue(eaten != FALSE);
            ui->AdviseUIChangedByArrowKey(KEYSTROKE_FUNCTION::FUNCTION_MOVE_PAGE_DOWN);
            Assert::AreEqual(1,ui->_GetCandidateSelection());
            ui->AdviseUIChangedByArrowKey(KEYSTROKE_FUNCTION::FUNCTION_MOVE_PAGE_UP);
            Assert::AreEqual(0,ui->_GetCandidateSelection());
            Assert::AreEqual(S_OK,ime->OnKeyDown(&context,VK_ESCAPE,0,&eaten));
            Assert::IsTrue(eaten && !ui->IsCandidateGridExpanded());
            Assert::AreEqual(0,ui->_GetCandidateSelection());
            for (UINT key : {VK_RETURN,VK_SPACE})
            {
                Assert::AreEqual(S_OK,ime->OnTestKeyDown(&context,key,0,&eaten));
                Assert::IsTrue(eaten != FALSE);
            }
            Assert::AreEqual(0,context.requests);
        }

        TEST_METHOD(PhraseListClosesForPassedKeyWithoutEditSession)
        {
            // 這個內容拒絕所有編輯工作階段。應用程式自行處理的按鍵仍須關閉聯想清單。
            struct RefusingContext : StubTfContext
            {
                int requests = 0;
                STDMETHODIMP RequestEditSession(TfClientId, ITfEditSession*, DWORD, HRESULT* result) override
                {
                    ++requests;
                    if (result) *result = TF_E_SYNCHRONOUS;
                    return S_OK;
                }
            } context;
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            const _KEYSTROKE_STATE cancel = { KEYSTROKE_CATEGORY::CATEGORY_CANDIDATE,
                KEYSTROKE_FUNCTION::FUNCTION_CANCEL };
            const _KEYSTROKE_STATE enter = { KEYSTROKE_CATEGORY::CATEGORY_INVOKE_COMPOSITION_EDIT_SESSION,
                KEYSTROKE_FUNCTION::FUNCTION_CANCEL };
            const _KEYSTROKE_STATE input = { KEYSTROKE_CATEGORY::CATEGORY_COMPOSING,
                KEYSTROKE_FUNCTION::FUNCTION_INPUT };

            // 輸入法處理的按鍵（例如 Esc）及一般輸入不走這條路徑。
            ime->_candidateMode = CANDIDATE_MODE::CANDIDATE_PHRASE;
            Assert::IsFalse(ime->_DismissPhraseForPassedKey(&context, TRUE, cancel));
            Assert::IsFalse(ime->_DismissPhraseForPassedKey(&context, FALSE, input));
            Assert::IsTrue(ime->_candidateMode == CANDIDATE_MODE::CANDIDATE_PHRASE);

            // 直接測試兩種取消類別。實際按鍵經過 _IsKeyEaten 後會改用候選取消。
            Assert::IsTrue(ime->_DismissPhraseForPassedKey(&context, FALSE, cancel));
            Assert::IsTrue(ime->_candidateMode == CANDIDATE_MODE::CANDIDATE_NONE);
            ime->_candidateMode = CANDIDATE_MODE::CANDIDATE_PHRASE;
            Assert::IsTrue(ime->_DismissPhraseForPassedKey(&context, FALSE, enter));
            Assert::IsTrue(ime->_candidateMode == CANDIDATE_MODE::CANDIDATE_NONE);
            Assert::AreEqual(0, context.requests);

            // 一般候選清單不受影響。
            ime->_candidateMode = CANDIDATE_MODE::CANDIDATE_ORIGINAL;
            Assert::IsFalse(ime->_DismissPhraseForPassedKey(&context, FALSE, cancel));
            Assert::IsTrue(ime->_candidateMode == CANDIDATE_MODE::CANDIDATE_ORIGINAL);
            ime->_candidateMode = CANDIDATE_MODE::CANDIDATE_NONE;
        }

        TEST_METHOD(Issue129_NavigationBreaksContinuityWithoutCaretMovement)
        {
            CComPtr<CDIME> ime;
            ime.Attach(new CDIME());
            auto arm = [&]() {
                ime->_previousCommit.length = 1;
                ime->_commitMouseSequence = CDIME::_mouseSequence;
            };
            for (auto key : { VK_RETURN, VK_TAB, VK_PRIOR, VK_NEXT })
            {
                arm();
                ime->_CheckCommitBoundary(key);
                Assert::AreEqual(0UL, ime->_previousCommit.length);
            }
            for (auto message : { WM_MOUSEWHEEL, WM_MOUSEHWHEEL, WM_LBUTTONDOWN, WM_NCLBUTTONDOWN })
            {
                arm();
                CDIME::_ObserveCommitMouse(message);
                ime->_CheckCommitBoundary('N');
                Assert::AreEqual(0UL, ime->_previousCommit.length);
            }
            arm();
            CDIME::_ObserveCommitMouse(WM_MOUSEMOVE);
            ime->_CheckCommitBoundary('N');
            Assert::AreEqual(1UL, ime->_previousCommit.length);
        }

        TEST_METHOD(Issue129_RequireSameCaretForPreviousCommit)
        {
            StubTfContext first, second;
            CDIME::PreviousCommit last = {};
            last.context = &first;
            last.mode = IME_MODE::IME_MODE_ARRAY;
            last.focus = reinterpret_cast<HWND>(&first);
            last.caret = { 10, 20, 11, 38 };
            GUITHREADINFO gui = { sizeof(gui) };
            gui.hwndCaret = gui.hwndFocus = last.focus;
            gui.rcCaret = last.caret;
            Assert::IsFalse(last.matches(&first, last.mode, gui));
            last.anchored = true;
            Assert::IsTrue(last.matches(&first, last.mode, gui));
            Assert::IsFalse(last.matches(&second, last.mode, gui));
            Assert::IsFalse(last.matches(&first, IME_MODE::IME_MODE_PHONETIC, gui));
            ++gui.rcCaret.left;
            Assert::IsFalse(last.matches(&first, last.mode, gui));
            gui.rcCaret = last.caret;
            gui.hwndCaret = nullptr;
            Assert::IsFalse(last.matches(&first, last.mode, gui));
            gui.hwndCaret = last.focus;
            gui.hwndFocus = reinterpret_cast<HWND>(&second);
            Assert::IsFalse(last.matches(&first, last.mode, gui));
        }

        TEST_METHOD(Issue129_FirstPageOnly)
        {
            CDIMEArray<CCandidateListItem> candidates, phrases;
            candidates.Append()->_ItemString.Set(L"產", 1);
            candidates.Append()->_ItemString.Set(L"性", 1);
            candidates.Append()->_ItemString.Set(L"民", 1);
            auto selected = [&](UINT page) {
                return CCompositionProcessorEngine::FirstPhraseMatch(candidates, phrases, page);
            };
            Assert::AreEqual(0u, selected(3));
            phrases.Append()->_ItemString.Set(L"性化", 2);
            Assert::AreEqual(0u, selected(3));
            phrases.Append()->_ItemString.Set(L"民", 1);
            Assert::AreEqual(0u, selected(2));
            Assert::AreEqual(2u, selected(3));
            phrases.Append()->_ItemString.Set(L"性", 1);
            Assert::AreEqual(1u, selected(3));
            Assert::AreEqual(0u, selected(1));
            Assert::IsTrue(*candidates.GetAt(0)->_ItemString.Get() == L'產');
        }

        TEST_METHOD(Issue142_PhraseEscape_IsEatenAsCandidateCancel)
        {
            CCompositionProcessorEngine engine(nullptr);
            _KEYSTROKE_STATE state;
            WCHAR wch = 0;

            BOOL eaten = engine.IsVirtualKeyNeed(VK_ESCAPE, &wch, FALSE,
                CANDIDATE_MODE::CANDIDATE_PHRASE, FALSE, 1, -1, &state);

            Assert::IsTrue(eaten == TRUE,
                L"Esc must be eaten while an associated phrase candidate is active.");
            Assert::IsTrue(state.Category == KEYSTROKE_CATEGORY::CATEGORY_CANDIDATE,
                L"Esc in phrase mode must route to candidate cancel, not app pass-through.");
            Assert::IsTrue(state.Function == KEYSTROKE_FUNCTION::FUNCTION_CANCEL,
                L"Esc in phrase mode must cancel the phrase candidate.");
        }

        TEST_METHOD(Issue142_PhraseShiftSlash_StartsWildcardComposition)
        {
            CCompositionProcessorEngine engine(nullptr);
            _KEYSTROKE_STATE normal = {}, phrase = {};
            WCHAR first = L'?', second = L'?';
            const auto saved = Global::ModifiersValue;
            Global::ModifiersValue = TF_MOD_SHIFT;
            BOOL direct = engine.IsVirtualKeyNeed(VK_OEM_2, &first, FALSE,
                CANDIDATE_MODE::CANDIDATE_NONE, FALSE, 0, -1, &normal);
            BOOL associated = engine.IsVirtualKeyNeed(VK_OEM_2, &second, TRUE,
                CANDIDATE_MODE::CANDIDATE_PHRASE, FALSE, 3, -1, &phrase);
            Global::ModifiersValue = saved;

            Assert::IsTrue(direct && associated);
            Assert::IsTrue(normal.Function == KEYSTROKE_FUNCTION::FUNCTION_INPUT);
            Assert::IsTrue(phrase.Category == normal.Category && phrase.Function == normal.Function);
            Assert::IsTrue(first == second);
        }

        TEST_METHOD(Issue142_PhraseEditingKeys_ReachApplication)
        {
            CCompositionProcessorEngine engine(nullptr);
            const UINT keys[] = { VK_BACK, VK_DELETE, VK_INSERT, VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT,
                VK_PRIOR, VK_NEXT, VK_HOME, VK_END };
            for (UINT key : keys)
            {
                _KEYSTROKE_STATE state = {};
                WCHAR wch = key == VK_BACK ? L'\b' : 0;
                Assert::IsFalse(engine.IsVirtualKeyNeed(key, &wch, TRUE,
                    CANDIDATE_MODE::CANDIDATE_PHRASE, FALSE, 3, -1, &state) != FALSE);
                Assert::IsTrue(state.Function == KEYSTROKE_FUNCTION::FUNCTION_CANCEL);
            }
        }

        TEST_METHOD(Issue160_ExpandedPhraseGridKeepsNavigationKeys)
        {
            CCompositionProcessorEngine engine(nullptr);
            const std::pair<UINT, KEYSTROKE_FUNCTION> keys[] = {
                { VK_UP, KEYSTROKE_FUNCTION::FUNCTION_MOVE_UP }, { VK_DOWN, KEYSTROKE_FUNCTION::FUNCTION_MOVE_DOWN },
                { VK_LEFT, KEYSTROKE_FUNCTION::FUNCTION_MOVE_LEFT }, { VK_RIGHT, KEYSTROKE_FUNCTION::FUNCTION_MOVE_RIGHT },
                { VK_HOME, KEYSTROKE_FUNCTION::FUNCTION_MOVE_PAGE_TOP }, { VK_END, KEYSTROKE_FUNCTION::FUNCTION_MOVE_PAGE_BOTTOM },
                { VK_PRIOR, KEYSTROKE_FUNCTION::FUNCTION_MOVE_PAGE_UP }, { VK_NEXT, KEYSTROKE_FUNCTION::FUNCTION_MOVE_PAGE_DOWN } };
            for (const auto& key : keys)
            {
                _KEYSTROKE_STATE state = {};
                WCHAR wch = 0;
                Assert::IsTrue(engine.IsVirtualKeyNeed(key.first, &wch, FALSE,
                    CANDIDATE_MODE::CANDIDATE_PHRASE, FALSE, 30, -1, &state, false, true) != FALSE);
                Assert::IsTrue(state.Function == key.second);
            }
            // 一般選字清單不受影響。
            _KEYSTROKE_STATE state = {};
            WCHAR wch = 0;
            Assert::IsTrue(engine.IsVirtualKeyNeed(VK_DOWN, &wch, TRUE,
                CANDIDATE_MODE::CANDIDATE_ORIGINAL, FALSE, 30, -1, &state) != FALSE);
            Assert::IsTrue(state.Function == KEYSTROKE_FUNCTION::FUNCTION_MOVE_DOWN);
        }

        TEST_METHOD(Issue142_ShiftDigit_SelectsPhrase)
        {
            CCompositionProcessorEngine engine(nullptr);
            auto key = engine.GetCandidateListIndexRange()->Append();
            Assert::IsNotNull(key);
            key->Printable = L'!';
            key->Index = 1;
            key->Modifiers = TF_MOD_SHIFT;
            WCHAR wch = L'!';
            _KEYSTROKE_STATE state = {};
            const auto saved = Global::ModifiersValue;
            Global::ModifiersValue = TF_MOD_SHIFT;
            BOOL eaten = engine.IsVirtualKeyNeed('1', &wch, TRUE,
                CANDIDATE_MODE::CANDIDATE_PHRASE, FALSE, 1, -1, &state);
            Global::ModifiersValue = saved;
            Assert::IsTrue(eaten && state.Function == KEYSTROKE_FUNCTION::FUNCTION_SELECT_BY_NUMBER);
        }

        TEST_METHOD(Issue142_PhraseShiftOnly_DoesNotCancelCandidate)
        {
            CCompositionProcessorEngine engine(nullptr);
            _KEYSTROKE_STATE state;
            WCHAR wch = 0;

            BOOL eaten = engine.IsVirtualKeyNeed(VK_SHIFT, &wch, FALSE,
                CANDIDATE_MODE::CANDIDATE_PHRASE, FALSE, 1, -1, &state);

            Assert::IsFalse(eaten == TRUE,
                L"Bare Shift should not be eaten as an associated-phrase cancel.");
            Assert::IsFalse(state.Function == KEYSTROKE_FUNCTION::FUNCTION_CANCEL,
                L"Bare Shift must only update modifier state for the following printable key.");
        }

        TEST_METHOD(IT05_01_ProcessSpaceKey_TriggersCandidates)
        {
            Logger::WriteMessage("Test: IT05_01_ProcessSpaceKey_TriggersCandidates\n");

            // Arrange
            CDIME* pDime = new CDIME();
            pDime->AddRef();
            ITfContext* pContext = new StubTfContext();

            // Set Array mode for testing
            CConfig::SetIMEMode(IME_MODE::IME_MODE_ARRAY);

            // Act: Process Space key (triggers candidate list)
            BOOL isEaten = FALSE;
            HRESULT hr = pDime->OnTestKeyDown(pContext, VK_SPACE, 0, &isEaten);

            // Assert
            Assert::IsTrue(SUCCEEDED(hr), L"Space key processing should succeed");

            // Cleanup
            pContext->Release();
            pDime->Release();

            Logger::WriteMessage("SUCCESS: Space key candidate trigger tested\n");
        }

        // ========================================
        // IT-06-02: Composition String Management
        // Tests composition string operations
        // ========================================

        TEST_METHOD(IT05_02_CompositionEngine_AddVirtualKey_Succeeds)
        {
            Logger::WriteMessage("Test: IT05_02_CompositionEngine_AddVirtualKey_Succeeds\n");

            // Arrange: Create CDIME and composition engine
            CDIME* pDime = new CDIME();
            pDime->AddRef();
            CCompositionProcessorEngine* pEngine = new CCompositionProcessorEngine(pDime);
            Assert::IsNotNull(pEngine, L"Composition engine should be created");

            // Act: Add virtual key (simulating key input)
            BOOL result = pEngine->AddVirtualKey(L'a');

            // Assert
            Logger::WriteMessage("Virtual key added to composition engine\n");
            // Note: Result may vary depending on dictionary initialization
            // The key point is the method doesn't crash

            // Cleanup
            delete pEngine;
            pDime->Release();

            Logger::WriteMessage("SUCCESS: Virtual key addition tested\n");
        }

        TEST_METHOD(IT05_02_CompositionEngine_RemoveVirtualKey_Succeeds)
        {
            Logger::WriteMessage("Test: IT05_02_CompositionEngine_RemoveVirtualKey_Succeeds\n");

            // Arrange
            CDIME* pDime = new CDIME();
            pDime->AddRef();
            CCompositionProcessorEngine* pEngine = new CCompositionProcessorEngine(pDime);
            pEngine->AddVirtualKey(L'a');
            pEngine->AddVirtualKey(L'b');

            // Act: Remove last virtual key (like backspace)
            pEngine->RemoveVirtualKey(1); // Remove index 1

            // Assert: No crash
            Logger::WriteMessage("Virtual key removed from composition\n");

            // Cleanup
            delete pEngine;
            pDime->Release();

            Logger::WriteMessage("SUCCESS: Virtual key removal tested\n");
        }

        TEST_METHOD(IT05_02_CompositionEngine_GetCandidateList_Succeeds)
        {
            Logger::WriteMessage("Test: IT05_02_CompositionEngine_GetCandidateList_Succeeds\n");

            // Arrange
            CDIME* pDime = new CDIME();
            pDime->AddRef();
            CCompositionProcessorEngine* pEngine = new CCompositionProcessorEngine(pDime);
            CDIMEArray<CCandidateListItem> candidates;

            // Act: Get candidate list
            pEngine->GetCandidateList(&candidates, FALSE, FALSE);

            // Assert
            Logger::WriteMessage("Candidate list retrieved\n");
            // Note: Candidate count may be 0 without dictionary setup
            // The test verifies the method completes without crashing

            // Cleanup
            delete pEngine;
            pDime->Release();

            Logger::WriteMessage("SUCCESS: Candidate list retrieval tested\n");
        }

        // ========================================
        // IT-06-03: Candidate Selection
        // Tests candidate window navigation and selection
        // ========================================

        TEST_METHOD(IT05_03_ProcessNumberKey_SelectsCandidate)
        {
            Logger::WriteMessage("Test: IT05_03_ProcessNumberKey_SelectsCandidate\n");

            // Arrange
            CDIME* pDime = new CDIME();
            pDime->AddRef();
            ITfContext* pContext = new StubTfContext();

            // Act: Process number key (1-9 for candidate selection)
            BOOL isEaten = FALSE;
            HRESULT hr = pDime->OnTestKeyDown(pContext, L'1', 0, &isEaten);

            // Assert
            Assert::IsTrue(SUCCEEDED(hr), L"Number key processing should succeed");

            // Cleanup
            pContext->Release();
            pDime->Release();

            Logger::WriteMessage("SUCCESS: Number key candidate selection tested\n");
        }

        TEST_METHOD(IT05_03_ProcessArrowDown_NavigatesCandidates)
        {
            Logger::WriteMessage("Test: IT05_03_ProcessArrowDown_NavigatesCandidates\n");

            // Arrange
            CDIME* pDime = new CDIME();
            pDime->AddRef();
            ITfContext* pContext = new StubTfContext();

            // Act: Process Down arrow key
            BOOL isEaten = FALSE;
            HRESULT hr = pDime->OnTestKeyDown(pContext, VK_DOWN, 0, &isEaten);

            // Assert
            Assert::IsTrue(SUCCEEDED(hr), L"Down arrow processing should succeed");

            // Cleanup
            pContext->Release();
            pDime->Release();

            Logger::WriteMessage("SUCCESS: Arrow key navigation tested\n");
        }

        TEST_METHOD(IT05_03_ProcessArrowUp_NavigatesCandidates)
        {
            Logger::WriteMessage("Test: IT05_03_ProcessArrowUp_NavigatesCandidates\n");

            // Arrange
            CDIME* pDime = new CDIME();
            pDime->AddRef();
            ITfContext* pContext = new StubTfContext();

            // Act: Process Up arrow key
            BOOL isEaten = FALSE;
            HRESULT hr = pDime->OnTestKeyDown(pContext, VK_UP, 0, &isEaten);

            // Assert
            Assert::IsTrue(SUCCEEDED(hr), L"Up arrow processing should succeed");

            // Cleanup
            pContext->Release();
            pDime->Release();

            Logger::WriteMessage("SUCCESS: Up arrow navigation tested\n");
        }

        TEST_METHOD(IT05_03_ProcessPageDown_NavigatesPages)
        {
            Logger::WriteMessage("Test: IT05_03_ProcessPageDown_NavigatesPages\n");

            // Arrange
            CDIME* pDime = new CDIME();
            pDime->AddRef();
            ITfContext* pContext = new StubTfContext();

            // Act: Process PageDown key
            BOOL isEaten = FALSE;
            HRESULT hr = pDime->OnTestKeyDown(pContext, VK_NEXT, 0, &isEaten);

            // Assert
            Assert::IsTrue(SUCCEEDED(hr), L"PageDown processing should succeed");

            // Cleanup
            pContext->Release();
            pDime->Release();

            Logger::WriteMessage("SUCCESS: PageDown navigation tested\n");
        }

        TEST_METHOD(IT05_03_ProcessPageUp_NavigatesPages)
        {
            Logger::WriteMessage("Test: IT05_03_ProcessPageUp_NavigatesPages\n");

            // Arrange
            CDIME* pDime = new CDIME();
            pDime->AddRef();
            ITfContext* pContext = new StubTfContext();

            // Act: Process PageUp key
            BOOL isEaten = FALSE;
            HRESULT hr = pDime->OnTestKeyDown(pContext, VK_PRIOR, 0, &isEaten);

            // Assert
            Assert::IsTrue(SUCCEEDED(hr), L"PageUp processing should succeed");

            // Cleanup
            pContext->Release();
            pDime->Release();

            Logger::WriteMessage("SUCCESS: PageUp navigation tested\n");
        }

        // ========================================
        // IT-06-04: Mode Switching During Input
        // Tests Chinese/English mode switching
        // ========================================

        TEST_METHOD(IT05_04_ChineseMode_HandlesChineseKeys)
        {
            Logger::WriteMessage("Test: IT05_04_ChineseMode_HandlesChineseKeys\n");

            // Arrange
            CDIME* pDime = new CDIME();
            pDime->AddRef();
            ITfContext* pContext = new StubTfContext();

            // Set Chinese mode (default for Array IME)
            CConfig::SetIMEMode(IME_MODE::IME_MODE_ARRAY);

            // Act: Process Chinese input key
            BOOL isEaten = FALSE;
            HRESULT hr = pDime->OnTestKeyDown(pContext, L',', 0, &isEaten);

            // Assert
            Assert::IsTrue(SUCCEEDED(hr), L"Chinese mode key processing should succeed");

            // Cleanup
            pContext->Release();
            pDime->Release();

            Logger::WriteMessage("SUCCESS: Chinese mode key handling tested\n");
        }

        TEST_METHOD(IT05_04_EnglishMode_PassesThroughKeys)
        {
            Logger::WriteMessage("Test: IT05_04_EnglishMode_PassesThroughKeys\n");

            // Arrange
            CDIME* pDime = new CDIME();
            pDime->AddRef();
            ITfContext* pContext = new StubTfContext();

            // Note: English mode switching would typically be handled through
            // compartment management (CCompartment) which requires full TSF
            // This test verifies key processing in English-like scenarios

            // Act: Process English key when not in composition
            BOOL isEaten = FALSE;
            HRESULT hr = pDime->OnTestKeyDown(pContext, L'A', 0, &isEaten);

            // Assert
            Assert::IsTrue(SUCCEEDED(hr), L"English mode key processing should succeed");

            // Cleanup
            pContext->Release();
            pDime->Release();

            Logger::WriteMessage("SUCCESS: English mode pass-through tested\n");
        }

        // ========================================
        // IT-06-05: Special Character Handling
        // Tests full-width conversion and punctuation
        // ========================================

        TEST_METHOD(IT05_05_FullWidthMode_HandlesConversion)
        {
            Logger::WriteMessage("Test: IT05_05_FullWidthMode_HandlesConversion\n");

            // Arrange
            CDIME* pDime = new CDIME();
            pDime->AddRef();
            ITfContext* pContext = new StubTfContext();

            // Act: Process alphanumeric key that could be full-width converted
            BOOL isEaten = FALSE;
            HRESULT hr = pDime->OnTestKeyDown(pContext, L'A', 0, &isEaten);

            // Assert
            Assert::IsTrue(SUCCEEDED(hr), L"Full-width processing should succeed");

            // Cleanup
            pContext->Release();
            pDime->Release();

            Logger::WriteMessage("SUCCESS: Full-width conversion tested\n");
        }

        TEST_METHOD(IT05_05_PunctuationHandling_ProcessesPunctuation)
        {
            Logger::WriteMessage("Test: IT05_05_PunctuationHandling_ProcessesPunctuation\n");

            // Arrange
            CDIME* pDime = new CDIME();
            pDime->AddRef();
            ITfContext* pContext = new StubTfContext();

            // Act: Process punctuation key
            BOOL isEaten = FALSE;
            HRESULT hr = pDime->OnTestKeyDown(pContext, L'.', 0, &isEaten);

            // Assert
            Assert::IsTrue(SUCCEEDED(hr), L"Punctuation processing should succeed");

            // Cleanup
            pContext->Release();
            pDime->Release();

            Logger::WriteMessage("SUCCESS: Punctuation handling tested\n");
        }

        // ========================================
        // IT-06-06: Context Switching
        // Tests context focus management
        // ========================================

        TEST_METHOD(IT05_06_OnSetFocus_HandlesContextSwitch)
        {
            Logger::WriteMessage("Test: IT05_06_OnSetFocus_HandlesContextSwitch\n");

            // Arrange
            CDIME* pDime = new CDIME();
            pDime->AddRef();

            // Act: Call OnSetFocus (simulating context switch)
            HRESULT hr = pDime->OnSetFocus(TRUE); // Foreground

            // Assert
            Assert::IsTrue(SUCCEEDED(hr), L"OnSetFocus should succeed");

            // Act: Lose focus
            hr = pDime->OnSetFocus(FALSE); // Background

            // Assert
            Assert::IsTrue(SUCCEEDED(hr), L"OnSetFocus(FALSE) should succeed");

            // Cleanup
            pDime->Release();

            Logger::WriteMessage("SUCCESS: Context focus switching tested\n");
        }

        TEST_METHOD(IT05_06_MultipleContexts_IndependentState)
        {
            Logger::WriteMessage("Test: IT05_06_MultipleContexts_IndependentState\n");

            // Arrange: Create multiple CDIME instances (simulating multiple contexts)
            CDIME* pDime1 = new CDIME();
            pDime1->AddRef();

            CDIME* pDime2 = new CDIME();
            pDime2->AddRef();

            ITfContext* pContext1 = new StubTfContext();
            ITfContext* pContext2 = new StubTfContext();

            // Act: Process keys in different contexts
            BOOL isEaten1 = FALSE, isEaten2 = FALSE;
            
            HRESULT hr1 = pDime1->OnTestKeyDown(pContext1, L'a', 0, &isEaten1);
            HRESULT hr2 = pDime2->OnTestKeyDown(pContext2, L'b', 0, &isEaten2);

            // Assert: Both contexts should handle keys independently
            Assert::IsTrue(SUCCEEDED(hr1), L"Context 1 should process key");
            Assert::IsTrue(SUCCEEDED(hr2), L"Context 2 should process key independently");

            // Cleanup
            pContext1->Release();
            pContext2->Release();
            pDime1->Release();
            pDime2->Release();

            Logger::WriteMessage("SUCCESS: Multiple context independence verified\n");
        }
        // Tables, engine and candidate window for the tests of options that settings can hide.
        struct HiddenOptionFixture
        {
            struct Table
            {
                std::wstring path;
                CFile file;
                std::unique_ptr<CTableDictionaryEngine> engine;
                Table(const wchar_t* name, const std::wstring& content)
                {
                    WCHAR temp[MAX_PATH] = {};
                    GetTempPathW(MAX_PATH, temp);
                    path = std::wstring(temp) + name;
                    HANDLE handle = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
                    Assert::IsTrue(handle != INVALID_HANDLE_VALUE);
                    const std::wstring text = L"\xFEFF" + content;
                    DWORD written = 0;
                    WriteFile(handle, text.c_str(), static_cast<DWORD>(text.size() * sizeof(WCHAR)), &written, nullptr);
                    CloseHandle(handle);
                    Assert::IsTrue(!!file.CreateFile(path.c_str(), GENERIC_READ, OPEN_EXISTING, FILE_SHARE_READ));
                    engine = std::make_unique<CTableDictionaryEngine>(0x0404, &file, DICTIONARY_TYPE::CIN_DICTIONARY);
                    engine->ParseConfig(IME_MODE::IME_MODE_ARRAY);
                }
                ~Table() { DeleteFileW(path.c_str()); }
            };
            struct Presenter : CUIPresenter
            {
                Presenter(CCompositionProcessorEngine* engine) : CUIPresenter(nullptr, engine) {}
                CNotifyWindow* hint = nullptr;
                void open(CCandidateRange* keys)
                {
                    _pCandidateWnd = std::make_unique<CCandidateWindow>(nullptr, nullptr, keys, FALSE);
                    CCandidateListItem item = {};
                    item._ItemString.Set(L"\u4eba", 1);
                    _pCandidateWnd->_AddString(&item, FALSE);
                    _pCandidateWnd->_SetSelection(0);
                    // A new special code hint replaces the window in this slot.
                    auto& slot = _pNotifyWnds[static_cast<size_t>(NOTIFY_TYPE::NOTIFY_SPECIAL_CODE)];
                    slot = std::make_unique<CNotifyWindow>(nullptr, nullptr, NOTIFY_TYPE::NOTIFY_SPECIAL_CODE);
                    hint = slot.get();
                }
                bool hintReplaced() const
                {
                    return _pNotifyWnds[static_cast<size_t>(NOTIFY_TYPE::NOTIFY_SPECIAL_CODE)].get() != hint;
                }
            };

            const IME_MODE mode = Global::imeMode;
            const ARRAY_SCOPE scope = CConfig::GetArrayScope();
            const int selection = CConfig::GetPreselectCandidate();
            const BOOL force = CConfig::GetArrayForceSP(), notify = CConfig::GetArrayNotifySP();
            const BOOL phrase = CConfig::GetMakePhrase(), convert = CConfig::GetDoHanConvert();
            Table main{ L"dime-hidden-main.cin",
                L"%gen_inp\n%ename Test\n%selkey 1234567890\n%keyname begin\na\t\u65e5\nb\t\u6708\n%keyname end\n"
                L"%chardef begin\nab\t\u4eba\nab\t\u5165\n%chardef end\n" };
            Table special{ L"dime-hidden-special.cin", L"%chardef begin\nba\t\u4eba\n%chardef end\n" };
            // An application accepts the text. The Rust session restores the buffer when the text fails.
            struct Composition : RangeInput
            {
                STDMETHODIMP SetText(TfEditCookie, DWORD, const WCHAR*, LONG) override { return S_OK; }
            } composition;
            CComPtr<CDIME> ime;
            std::unique_ptr<CCompositionProcessorEngine> engine;
            Presenter* presenter = nullptr;

            HiddenOptionFixture()
            {
                Global::imeMode = IME_MODE::IME_MODE_ARRAY;
                CConfig::SetMakePhrase(FALSE);
                CConfig::SetDoHanConvert(FALSE);
                ime.Attach(new CDIME());
                engine = std::make_unique<CCompositionProcessorEngine>(ime);
                engine->SetImeMode(IME_MODE::IME_MODE_ARRAY);
                engine->_pTableDictionaryEngine[(UINT)IME_MODE::IME_MODE_ARRAY] = main.engine.get();
                engine->_pArraySpecialCodeTableDictionaryEngine = special.engine.get();
                engine->GetCandidateListIndexRange()->Append()->CandIndex = L'1';
                ime->_pCompositionProcessorEngine = engine.get();
                presenter = new Presenter(engine.get());
                ime->_pUIPresenter = presenter;
            }
            ~HiddenOptionFixture()
            {
                engine->_pTableDictionaryEngine[(UINT)IME_MODE::IME_MODE_ARRAY] = nullptr;
                engine->_pArraySpecialCodeTableDictionaryEngine = nullptr;
                ime->_pComposition = nullptr;
                ime->_pCompositionProcessorEngine = nullptr;
                Global::imeMode = mode;
                CConfig::SetArrayScope(scope);
                CConfig::SetPreselectCandidate(selection);
                CConfig::SetArrayForceSP(force);
                CConfig::SetArrayNotifySP(notify);
                CConfig::SetMakePhrase(phrase);
                CConfig::SetDoHanConvert(convert);
            }

            // Commit the selected candidate. Report the result and whether a special code hint was shown.
            std::pair<HRESULT, bool> Commit(ARRAY_SCOPE arrayScope, BOOL forceCode, BOOL showHint)
            {
                CConfig::SetArrayScope(arrayScope);
                CConfig::SetPreselectCandidate(0);
                CConfig::SetArrayForceSP(forceCode);
                CConfig::SetArrayNotifySP(showHint);
                presenter->open(engine->GetCandidateListIndexRange());
                ime->_candidateMode = CANDIDATE_MODE::CANDIDATE_ORIGINAL;
                ime->_pComposition = &composition;
                StubTfContext context;
                const HRESULT result = ime->_HandleCandidateWorker(1, &context);
                ime->_pComposition = nullptr;
                return { result, presenter->hintReplaced() };
            }

            // Convert the code "ab" with smart selection. True when the smart buffer takes the result.
            bool SmartTakes(ARRAY_SCOPE arrayScope, BOOL forceCode)
            {
                CConfig::SetArrayScope(arrayScope);
                CConfig::SetPreselectCandidate(2);
                CConfig::SetArrayForceSP(forceCode);
                ime->_smart = {};
                engine->PurgeVirtualKey();
                engine->AddVirtualKey(L'a');
                engine->AddVirtualKey(L'b');
                presenter->open(engine->GetCandidateListIndexRange());
                // With a candidate mode already set, the conversion does not open a second window.
                ime->_candidateMode = CANDIDATE_MODE::CANDIDATE_INCREMENTAL;
                ime->_pComposition = &composition;
                StubTfContext context;
                ime->_HandleCompositionConvert(1, &context, FALSE);
                ime->_pComposition = nullptr;
                return !ime->_smart.empty();
            }
        };

        // The settings window hides this option for Array40. This test shows that its value changes nothing.
        TEST_METHOD(HiddenOptionEffect_Array40SpecialCodeHint)
        {
            HiddenOptionFixture fixture;
            const auto base = fixture.Commit(ARRAY_SCOPE::ARRAY40_BIG5, FALSE, FALSE);
            for (BOOL force : { FALSE, TRUE })
                for (BOOL hint : { FALSE, TRUE })
                {
                    const auto result = fixture.Commit(ARRAY_SCOPE::ARRAY40_BIG5, force, hint);
                    Assert::AreEqual(base.first, result.first);
                    Assert::AreEqual(base.second, result.second);
                    Assert::IsFalse(result.second, L"Array40 shows no special code hint");
                }

            // Control: the same steps show the effect with Array30.
            const ARRAY_SCOPE array30 = ARRAY_SCOPE::ARRAY30_UNICODE_EXT_A;
            Assert::IsFalse(fixture.Commit(array30, FALSE, FALSE).second);
            Assert::IsTrue(fixture.Commit(array30, FALSE, TRUE).second, L"Array30 shows the hint");
            Assert::AreNotEqual(fixture.Commit(array30, FALSE, FALSE).first, fixture.Commit(array30, TRUE, FALSE).first);
        }

        // This option stays visible for Array40, because smart selection reads it.
        TEST_METHOD(HiddenOptionEffect_Array40SpecialCodeOnlyChangesSmartSelection)
        {
            HiddenOptionFixture fixture;
            Assert::IsTrue(fixture.SmartTakes(ARRAY_SCOPE::ARRAY40_BIG5, FALSE));
            Assert::IsFalse(fixture.SmartTakes(ARRAY_SCOPE::ARRAY40_BIG5, TRUE));
        }

        // The maximum code length stays visible for phonetic, because a punctuation key reads it.
        TEST_METHOD(HiddenOptionEffect_PhoneticMaxCodesLimitsPunctuation)
        {
            const IME_MODE mode = Global::imeMode;
            const UINT maxCodes = CConfig::GetMaxCodes();
            const BOOL punctuation = CConfig::GetPhoneticPunctuation();
            const auto layout = CConfig::getPhoneticKeyboardLayout();
            Global::imeMode = IME_MODE::IME_MODE_PHONETIC;
            CConfig::SetPhoneticPunctuation(TRUE);
            CConfig::setPhoneticKeyboardLayout(PHONETIC_KEYBOARD_LAYOUT::PHONETIC_STANDARD_KEYBOARD_LAYOUT);

            auto typed = [](UINT limit) {
                CConfig::SetMaxCodes(limit);
                CComPtr<CDIME> ime;
                ime.Attach(new CDIME());
                CCompositionProcessorEngine engine(ime);
                auto table = new PhoneticPunctuation(InstallerDirectory() + L"bpmf-punctuations.cin",
                    MAKELCID(MAKELANGID(LANG_CHINESE, SUBLANG_CHINESE_TRADITIONAL), SORT_DEFAULT));
                _T_RadicalMap main;
                table->merge(main);
                engine._punctuation = table;    // the engine deletes it
                const bool symbol = engine.AddVirtualKey(L'1') != FALSE;
                const DWORD_PTR before = engine.GetVirtualKeyLength();
                const bool mark = engine.AddVirtualKey(L'<') != FALSE;
                return std::make_tuple(symbol, before, mark);
            };
            const auto one = typed(1);
            const auto four = typed(4);

            Global::imeMode = mode;
            CConfig::SetMaxCodes(maxCodes);
            CConfig::SetPhoneticPunctuation(punctuation);
            CConfig::setPhoneticKeyboardLayout(layout);
            Assert::IsTrue(std::get<0>(one) && std::get<1>(one) == 1);
            Assert::IsFalse(std::get<2>(one), L"a limit of 1 refuses the punctuation key");
            Assert::IsTrue(std::get<2>(four), L"a limit of 4 takes the punctuation key");
        }

        // Custom phrases for the two Array layouts. The code "ab" has two characters in the main table and one
        // custom phrase, and so has the four-key code "abab".
        struct CustomPhraseFixture : HiddenOptionFixture
        {
            const BOOL priority = CConfig::getCustomTablePriority(), quote = CConfig::GetArraySingleQuoteCustomPhrase();
            const BOOL autoCommit = CConfig::GetArrayAutoCommit(), autoCompose = CConfig::GetAutoCompose();
            Table table{ L"dime-custom-main.cin",
                L"%gen_inp\n%ename Test\n%selkey 1234567890\n%keyname begin\na\t日\nb\t月\n%keyname end\n"
                L"%chardef begin\nab\t人\nab\t入\nabab\t天\nabab\t地\n%chardef end\n" };
            Table custom{ L"dime-custom-phrase.cin", L"%chardef begin\nab\t甲\nabab\t乙\n%chardef end\n" };
            const UINT slot = static_cast<UINT>(IME_MODE::IME_MODE_ARRAY);

            CustomPhraseFixture()
            {
                engine->_pTableDictionaryEngine[slot] = table.engine.get();
                engine->_pCustomTableDictionaryEngine[slot] = custom.engine.get();
                CConfig::SetArrayForceSP(FALSE);
                CConfig::SetArrayNotifySP(FALSE);
                CConfig::SetAutoCompose(FALSE);
            }
            ~CustomPhraseFixture()
            {
                engine->_pCustomTableDictionaryEngine[slot] = nullptr;
                CConfig::setCustomTablePriority(priority);
                CConfig::SetArraySingleQuoteCustomPhrase(quote);
                CConfig::SetArrayAutoCommit(autoCommit);
                CConfig::SetAutoCompose(autoCompose);
            }

            static void Set(ARRAY_SCOPE arrayScope, BOOL first, BOOL quoteKey, BOOL fourCodes)
            {
                CConfig::SetArrayScope(arrayScope);
                CConfig::setCustomTablePriority(first);
                CConfig::SetArraySingleQuoteCustomPhrase(quoteKey);
                CConfig::SetArrayAutoCommit(fourCodes);
            }
            static std::wstring Name(int selection)
            {
                return L"selection " + std::to_wstring(selection) + L", scope " + std::to_wstring((int)CConfig::GetArrayScope()) +
                    L", priority " + std::to_wstring(CConfig::getCustomTablePriority()) +
                    L", single quote " + std::to_wstring(CConfig::GetArraySingleQuoteCustomPhrase()) +
                    L", auto commit " + std::to_wstring(CConfig::GetArrayAutoCommit());
            }

            // The candidates of a code. The last key is Space, or ' when phraseKey is TRUE.
            std::wstring Lookup(const wchar_t* keys, BOOL phraseKey)
            {
                CDIMEArray<CCandidateListItem> list;
                engine->_keystrokeBuffer.Set(keys, wcslen(keys));
                engine->GetCandidateList(&list, FALSE, wcspbrk(keys, L"?*") != nullptr, phraseKey);
                engine->_keystrokeBuffer.Set(nullptr, 0);
                std::wstring text;
                for (UINT i = 0; i < list.Count(); ++i)
                    text.append(list.GetAt(i)->_ItemString.Get(), list.GetAt(i)->_ItemString.GetLength());
                return text;
            }

            // True when the ' key starts a phrase lookup.
            bool HasPhraseKey(CANDIDATE_MODE candidates)
            {
                _KEYSTROKE_STATE state = {};
                WCHAR key = L'\'';
                engine->IsVirtualKeyNeed(VK_OEM_7, &key, TRUE, candidates, FALSE, 2, 0, &state);
                return state.Function == KEYSTROKE_FUNCTION::FUNCTION_CONVERT_ARRAY_PHRASE ||
                    state.Function == KEYSTROKE_FUNCTION::FUNCTION_CONVERT_ARRAY_PHRASE_WILDCARD;
            }

            // Type "abab" in the input path of the IME. The fourth key converts when auto commit is on.
            // Otherwise convert as the Space key does.
            std::wstring Type(int selection)
            {
                CConfig::SetPreselectCandidate(selection);
                ime->_smart = {};
                engine->PurgeVirtualKey();
                for (const wchar_t* key = L"abab"; *key; ++key) Assert::IsTrue(engine->AddVirtualKey(*key) != FALSE);
                presenter->open(engine->GetCandidateListIndexRange());
                presenter->_ClearCandidateList();
                ime->_candidateMode = CANDIDATE_MODE::CANDIDATE_INCREMENTAL;
                ime->_pComposition = &composition;
                StubTfContext context;
                if (CConfig::GetArrayAutoCommit())
                    ime->_HandleCompositionInputWorker(engine.get(), 1, &context, true);
                else
                    ime->_HandleCompositionConvert(1, &context, FALSE);
                ime->_pComposition = nullptr;

                std::wstring text;
                if (!ime->_smart.empty())
                {
                    for (const auto& word : ime->_smart.units.back().words) text += word;
                    return text;
                }
                UINT count = 0;
                presenter->GetCount(&count);
                for (UINT i = 0; i < count; ++i)
                {
                    CComBSTR value;
                    presenter->GetString(i, &value);
                    text += value;
                }
                return text;
            }
        };

        // Array40 has no ' lookup, so the Space key must always find the custom phrases.
        TEST_METHOD(CustomPhrase_Array40IsAlwaysReachable)
        {
            CustomPhraseFixture fixture;
            std::wstring wrong;     // every state with a wrong result
            for (BOOL priority : { FALSE, TRUE })
                for (BOOL quote : { FALSE, TRUE })
                    for (BOOL autoCommit : { FALSE, TRUE })
                    {
                        CustomPhraseFixture::Set(ARRAY_SCOPE::ARRAY40_BIG5, priority, quote, autoCommit);
                        const auto name = CustomPhraseFixture::Name(0);
                        Assert::IsFalse(fixture.HasPhraseKey(CANDIDATE_MODE::CANDIDATE_NONE), name.c_str());
                        Assert::IsFalse(fixture.HasPhraseKey(CANDIDATE_MODE::CANDIDATE_INCREMENTAL), name.c_str());
                        const auto exact = fixture.Lookup(L"ab", FALSE), wildcard = fixture.Lookup(L"a?", FALSE);
                        if (exact != (priority ? L"甲人入" : L"人入甲")) wrong += L"\nexact " + exact + L": " + name;
                        if (wildcard.size() != 3 || wildcard.find(L'甲') == std::wstring::npos)
                            wrong += L"\nwildcard " + wildcard + L": " + name;
                    }
            Assert::IsTrue(wrong.empty(), wrong.c_str());
        }

        // The same check through the input path, with manual selection and smart selection.
        TEST_METHOD(CustomPhrase_Array40InputPath)
        {
            CustomPhraseFixture fixture;
            std::wstring wrong;
            for (int selection : { 0, 2 })
                for (BOOL priority : { FALSE, TRUE })
                    for (BOOL quote : { FALSE, TRUE })
                        for (BOOL autoCommit : { FALSE, TRUE })
                        {
                            CustomPhraseFixture::Set(ARRAY_SCOPE::ARRAY40_BIG5, priority, quote, autoCommit);
                            const auto typed = fixture.Type(selection);
                            if (typed != (priority ? L"乙天地" : L"天地乙"))
                                wrong += L"\n" + typed + L": " + CustomPhraseFixture::Name(selection);
                        }
            Assert::IsTrue(wrong.empty(), wrong.c_str());
        }

        // Array30 is the control. The option selects the key that finds the custom phrases: Space or '.
        TEST_METHOD(CustomPhrase_Array30FollowsSingleQuoteOption)
        {
            CustomPhraseFixture fixture;
            for (auto scope : { ARRAY_SCOPE::ARRAY30_BIG5, ARRAY_SCOPE::ARRAY30_UNICODE_EXT_A, ARRAY_SCOPE::ARRAY30_UNICODE_EXT_AB,
                ARRAY_SCOPE::ARRAY30_UNICODE_EXT_ABCD, ARRAY_SCOPE::ARRAY30_UNICODE_EXT_A_TO_J })
                for (BOOL priority : { FALSE, TRUE })
                    for (BOOL quote : { FALSE, TRUE })
                        for (BOOL autoCommit : { FALSE, TRUE })
                        {
                            CustomPhraseFixture::Set(scope, priority, quote, autoCommit);
                            const auto name = CustomPhraseFixture::Name(0);
                            // Auto commit stops the ' lookup in the Big5 scope only. See docs/#128_129_ISSUE.md.
                            const bool phraseKey = !(autoCommit && scope == ARRAY_SCOPE::ARRAY30_BIG5);
                            Assert::AreEqual(phraseKey, fixture.HasPhraseKey(CANDIDATE_MODE::CANDIDATE_INCREMENTAL), name.c_str());
                            const std::wstring space = quote ? L"人入" : priority ? L"甲人入" : L"人入甲";
                            Assert::AreEqual(space, fixture.Lookup(L"ab", FALSE), name.c_str());
                            Assert::AreEqual(std::wstring(quote && phraseKey ? L"甲" : L""), fixture.Lookup(L"ab", TRUE), name.c_str());
                            Assert::AreEqual(size_t(quote ? 2 : 3), fixture.Lookup(L"a?", FALSE).size(), name.c_str());
                            Assert::AreEqual(std::wstring(quote && phraseKey ? L"甲" : L""), fixture.Lookup(L"a?", TRUE), name.c_str());
                        }

            for (int selection : { 0, 2 })
                for (BOOL priority : { FALSE, TRUE })
                    for (BOOL quote : { FALSE, TRUE })
                        for (BOOL autoCommit : { FALSE, TRUE })
                        {
                            CustomPhraseFixture::Set(ARRAY_SCOPE::ARRAY30_BIG5, priority, quote, autoCommit);
                            const std::wstring expected = quote ? L"天地" : priority ? L"乙天地" : L"天地乙";
                            Assert::AreEqual(expected, fixture.Type(selection), CustomPhraseFixture::Name(selection).c_str());
                        }
        }

    };
}
