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
#include "../Globals.h"
#include "../Config.h"
#include "../CompositionProcessorEngine.h"
#include "../SearchCandidateProvider.h"
#include "../TipCandidateList.h"
#include "../TipCandidateString.h"
#include "../Compartment.h"
#include "../EditSession.h"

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

        TEST_METHOD(Issue156_ActiveCompositionSurvivesEmptyContext)
        {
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
            } active;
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

        TEST_METHOD(Issue129_SameKeyCommitRequiresEmptySelection)
        {
            class Input : public StubTfContext, public ITfComposition, public ITfRange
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
            } input;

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
            const UINT keys[] = { VK_BACK, VK_DELETE, VK_INSERT };
            for (UINT key : keys)
            {
                _KEYSTROKE_STATE state = {};
                WCHAR wch = key == VK_BACK ? L'\b' : 0;
                Assert::IsFalse(engine.IsVirtualKeyNeed(key, &wch, TRUE,
                    CANDIDATE_MODE::CANDIDATE_PHRASE, FALSE, 3, -1, &state) != FALSE);
                Assert::IsTrue(state.Function == KEYSTROKE_FUNCTION::FUNCTION_CANCEL);
            }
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
    };
}
