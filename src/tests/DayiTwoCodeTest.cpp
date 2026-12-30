// Tests of 大易二碼模式. docs/DAYI_TWO_CODE.md describes the design.
// The key sequences use the TSF thread manager of Windows, a small text store, and the Dayi table of Windows.
// The C++ core has no 二碼模式. Its build tests that the mode is off, and that 智慧選字 keeps the open text.
#include "pch.h"
#include "CppUnitTest.h"
#include <atlbase.h>
#include <textstor.h>
#include <inputscope.h>
#include <tsattrs.h>
#include <psapi.h>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <set>
#include <thread>
#include "../Globals.h"
#include "../Config.h"
#include "../DIME.h"
#include "../UIPresenter.h"
#include "../CompositionProcessorEngine.h"
#include "../DictionarySearch.h"
#include "../SmartSelection.h"
#include "../Emoji.h"
#include "../DIMESettings/SuppliedTables.h"
#include <gdiplus.h>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
namespace fs = std::filesystem;

// Simulate an allocation error. The allocation with this number fails one time in this thread. -1: no allocation fails.
static thread_local int failingAllocation = -1;
void* operator new(size_t size)
{
    if (failingAllocation >= 0 && failingAllocation-- == 0) throw std::bad_alloc();
    if (void* memory = malloc(size ? size : 1)) return memory;
    throw std::bad_alloc();
}
void operator delete(void* memory) noexcept { free(memory); }
void operator delete(void* memory, size_t) noexcept { free(memory); }
// The code of the application and of the test does not fail.
struct NoFailure
{
    const int saved = failingAllocation;
    NoFailure() { failingAllocation = -1; }
    ~NoFailure() { failingAllocation = saved; }
};

namespace DIMEIntegratedTests
{
    using Text = std::wstring;
#ifdef DIME_TWO_CODE
    using Kind = LimeStore::TwoKeyActionKind;
#endif
    using Words = std::vector<Text>;

    // The input scopes that an application gives for its text field.
    class Scopes : public ITfInputScope
    {
        LONG refs = 1;
        std::vector<InputScope> values;
        const HRESULT error;
    public:
        explicit Scopes(const std::vector<InputScope>& scopes, HRESULT result = S_OK) : values(scopes), error(result) {}
        STDMETHODIMP QueryInterface(REFIID id, void** out) override
        {
            *out = nullptr;
            if (id != IID_IUnknown && id != __uuidof(ITfInputScope)) return E_NOINTERFACE;
            *out = static_cast<ITfInputScope*>(this);
            AddRef();
            return S_OK;
        }
        STDMETHODIMP_(ULONG) AddRef() override { return ++refs; }
        STDMETHODIMP_(ULONG) Release() override { const ULONG left = --refs; if (!left) delete this; return left; }
        STDMETHODIMP GetInputScopes(InputScope** scopes, UINT* count) override
        {
            *count = 0;
            *scopes = nullptr;
            if (FAILED(error)) return error;
            *count = UINT(values.size());
            *scopes = static_cast<InputScope*>(CoTaskMemAlloc(sizeof(InputScope) * values.size()));
            std::copy(values.begin(), values.end(), *scopes);
            return S_OK;
        }
        STDMETHODIMP GetPhrase(BSTR**, UINT*) override { return E_NOTIMPL; }
        STDMETHODIMP GetRegularExpression(BSTR*) override { return E_NOTIMPL; }
        STDMETHODIMP GetSRGS(BSTR*) override { return E_NOTIMPL; }
        STDMETHODIMP GetXML(BSTR*) override { return E_NOTIMPL; }
    };

    // The text of an application. It accepts one lock at a time, as a normal edit control does.
    class Store : public ITextStoreACP
    {
        LONG refs = 1;
        DWORD lock = 0, pending = 0;
    public:
        Text text;
        LONG first = 0, last = 0;
        HWND window = nullptr;
        CComPtr<ITextStoreACPSink> sink;
        bool readOnly = false;
        bool rejectCandidate = false;
        unsigned rejected = 0;
        bool refusesRead = false; // For a read session that DIME needs at once.
        unsigned writes = 0;
        enum class Lines { Kept, OneUnit, OneUnitWithSentLength } lines = Lines::Kept; // Notepad stores CR+LF as one unit.
        std::vector<InputScope> scopes;
        HRESULT scopeError = S_OK;     // The answer of ITfInputScope::GetInputScopes.
        HRESULT attributeError = S_OK; // The answer to each question about the attributes of the text.

        STDMETHODIMP QueryInterface(REFIID id, void** out) override
        {
            *out = nullptr;
            if (id != IID_IUnknown && id != IID_ITextStoreACP) return E_NOINTERFACE;
            *out = static_cast<ITextStoreACP*>(this);
            AddRef();
            return S_OK;
        }
        STDMETHODIMP_(ULONG) AddRef() override { return ++refs; }
        STDMETHODIMP_(ULONG) Release() override { return --refs; } // The fixture owns the object.
        STDMETHODIMP AdviseSink(REFIID, IUnknown* unknown, DWORD) override { sink = nullptr; return unknown->QueryInterface(&sink); }
        STDMETHODIMP UnadviseSink(IUnknown*) override { sink = nullptr; return S_OK; }
        STDMETHODIMP RequestLock(DWORD flags, HRESULT* session) override
        {
            if (refusesRead && flags == (TS_LF_READ | TS_LF_SYNC)) { *session = TS_E_SYNCHRONOUS; return S_OK; }
            if (lock)
            {
                *session = flags & TS_LF_SYNC ? TS_E_SYNCHRONOUS : TS_S_ASYNC;
                if (!(flags & TS_LF_SYNC)) pending = flags;
                return S_OK;
            }
            lock = flags;
            *session = sink->OnLockGranted(flags);
            while ((lock = pending) != 0)
            {
                pending = 0;
                sink->OnLockGranted(lock);
            }
            return S_OK;
        }
        STDMETHODIMP GetStatus(TS_STATUS* status) override { *status = {DWORD(readOnly ? TS_SD_READONLY : 0), 0}; return S_OK; }
        STDMETHODIMP QueryInsert(LONG a, LONG b, ULONG, LONG* start, LONG* end) override { *start = a; *end = b; return S_OK; }
        STDMETHODIMP GetSelection(ULONG, ULONG, TS_SELECTION_ACP* value, ULONG* count) override
        {
            *value = {first, last, {TS_AE_END, FALSE}};
            *count = 1;
            return S_OK;
        }
        STDMETHODIMP SetSelection(ULONG, const TS_SELECTION_ACP* value) override
        {
            if (value->acpStart < 0 || value->acpStart > value->acpEnd || value->acpEnd > LONG(text.size())) return TS_E_INVALIDPOS;
            first = value->acpStart;
            last = value->acpEnd;
            return S_OK;
        }
        STDMETHODIMP GetText(LONG start, LONG end, WCHAR* plain, ULONG size, ULONG* read, TS_RUNINFO* runs, ULONG runSize, ULONG* runCount, LONG* next) override
        {
            if (end < 0) end = LONG(text.size());
            if (start < 0 || start > end || end > LONG(text.size())) return TS_E_INVALIDPOS;
            const ULONG count = size ? (std::min)(size, ULONG(end - start)) : ULONG(end - start);
            if (size) wmemcpy(plain, text.data() + start, count);
            *read = size ? count : 0;
            *runCount = 0;
            if (runSize && count) { runs[0] = {count, TS_RT_PLAIN}; *runCount = 1; }
            *next = start + LONG(count);
            return S_OK;
        }
        STDMETHODIMP SetText(DWORD, LONG start, LONG end, const WCHAR* value, ULONG size, TS_TEXTCHANGE* change) override
        {
            const NoFailure application;
            ++writes;
            if (rejectCandidate && size == 1 && *value == L'乙')
            {
                ++rejected;
                return TS_E_READONLY;
            }
            if (readOnly) return TS_E_READONLY;
            if (start < 0 || start > end || end > LONG(text.size())) return TS_E_INVALIDPOS;
            Text stored(value, size);
            if (lines != Lines::Kept)
                for (size_t i = 0; (i = stored.find(L"\r\n", i)) != Text::npos;) stored.erase(i + 1, 1);
            text.replace(start, end - start, stored);
            *change = {start, end, start + LONG(lines == Lines::OneUnitWithSentLength ? size : stored.size())};
            // An application that reports a wrong length leaves the insertion point where it is.
            if (lines != Lines::OneUnitWithSentLength) first = last = change->acpNewEnd;
            return S_OK;
        }
        STDMETHODIMP InsertTextAtSelection(DWORD flags, const WCHAR* value, ULONG size, LONG* start, LONG* end, TS_TEXTCHANGE* change) override
        {
            const LONG a = first, b = last;
            if (flags & TS_IAS_QUERYONLY) { *start = a; *end = b; return S_OK; }
            const HRESULT result = SetText(0, a, b, value, size, change);
            if (start) *start = a;
            if (end) *end = change->acpNewEnd;
            return result;
        }
        STDMETHODIMP GetFormattedText(LONG, LONG, IDataObject**) override { return E_NOTIMPL; }
        STDMETHODIMP GetEmbedded(LONG, REFGUID, REFIID, IUnknown**) override { return E_NOTIMPL; }
        STDMETHODIMP QueryInsertEmbedded(const GUID*, const FORMATETC*, BOOL* can) override { *can = FALSE; return S_OK; }
        STDMETHODIMP InsertEmbedded(DWORD, LONG, LONG, IDataObject*, TS_TEXTCHANGE*) override { return E_NOTIMPL; }
        STDMETHODIMP InsertEmbeddedAtSelection(DWORD, IDataObject*, LONG*, LONG*, TS_TEXTCHANGE*) override { return E_NOTIMPL; }
        STDMETHODIMP RequestSupportedAttrs(DWORD, ULONG, const TS_ATTRID*) override { return S_OK; }
        STDMETHODIMP RequestAttrsAtPosition(LONG, ULONG, const TS_ATTRID*, DWORD) override { return attributeError; }
        STDMETHODIMP RequestAttrsTransitioningAtPosition(LONG, ULONG, const TS_ATTRID*, DWORD) override { return S_OK; }
        STDMETHODIMP FindNextAttrTransition(LONG, LONG, ULONG, const TS_ATTRID*, DWORD, LONG*, BOOL* found, LONG*) override { *found = FALSE; return S_OK; }
        STDMETHODIMP RetrieveRequestedAttrs(ULONG size, TS_ATTRVAL* values, ULONG* count) override
        {
            const NoFailure application;
            *count = 0;
            if (FAILED(attributeError)) return attributeError;
            if (scopes.empty() || !size) return S_OK;
            values[0].idAttr = GUID_PROP_INPUTSCOPE;
            values[0].dwOverlapId = 0;
            values[0].varValue.vt = VT_UNKNOWN;
            values[0].varValue.punkVal = new Scopes(scopes, scopeError);
            *count = 1;
            return S_OK;
        }
        STDMETHODIMP GetEndACP(LONG* end) override { *end = LONG(text.size()); return S_OK; }
        STDMETHODIMP GetActiveView(TsViewCookie* view) override { *view = 1; return S_OK; }
        STDMETHODIMP GetACPFromPoint(TsViewCookie, const POINT*, DWORD, LONG*) override { return E_NOTIMPL; }
        STDMETHODIMP GetTextExt(TsViewCookie, LONG start, LONG end, RECT* rect, BOOL* clipped) override
        {
            *rect = {100 + start * 10, 100, 100 + end * 10, 120};
            *clipped = FALSE;
            return S_OK;
        }
        STDMETHODIMP GetScreenExt(TsViewCookie, RECT* rect) override { *rect = {0, 0, 1000, 800}; return S_OK; }
        STDMETHODIMP GetWnd(TsViewCookie, HWND* value) override { *value = window; return S_OK; }
    };

    struct Variable
    {
        const wchar_t* name;
        Text saved;
        Variable(const wchar_t* variable, const Text& value) : name(variable)
        {
            wchar_t old[MAX_PATH * 2] = {};
            GetEnvironmentVariableW(variable, old, ARRAYSIZE(old));
            saved = old;
            SetEnvironmentVariableW(variable, value.c_str());
        }
        ~Variable() { SetEnvironmentVariableW(name, saved.empty() ? nullptr : saved.c_str()); }
    };

    static fs::path InstallerDirectory()
    {
        wchar_t directory[MAX_PATH] = {};
        if (GetEnvironmentVariableW(L"DIME_TEST_INSTALLER_DIR", directory, MAX_PATH)) return directory;
        return fs::path(_CRT_WIDE(__FILE__)).parent_path() / L"..\\..\\installer";
    }

    static fs::path WindowsTable()
    {
        wchar_t path[MAX_PATH] = {};
        ExpandEnvironmentStringsW(L"%SystemDrive%\\Program Files\\Windows NT\\TableTextService\\TableTextServiceDaYi.txt", path, MAX_PATH);
        return path;
    }

    // A temporary profile. DIME makes lime.db there from the seed and from the Dayi table of Windows.
    struct Profile
    {
        fs::path root = fs::temp_directory_path() / (L"DimeTwoCode-" + std::to_wstring(GetCurrentProcessId()));
        std::unique_ptr<Variable> local, appdata, programs;
        Profile()
        {
            // DIME also copies tables to the folder of the shell. The test needs the temporary profile of
            // scripts\\test_isolated_profile.ps1. There, TEMP and APPDATA are in the same new folder.
            wchar_t roaming[MAX_PATH] = {};
            SHGetSpecialFolderPathW(nullptr, roaming, CSIDL_APPDATA, FALSE);
            if (!Inside(roaming, fs::temp_directory_path().parent_path().parent_path()))
                Assert::Fail(L"The profile is not isolated. Use scripts\\test_isolated_profile.ps1.");
            Remove();
            fs::create_directories(root / L"programs\\DIME");
            fs::create_directories(root / L"programs\\Windows NT\\TableTextService");
            fs::create_directories(root / L"local\\DIME");
            fs::create_directories(root / L"roaming");
            fs::copy_file(InstallerDirectory() / L"lime.db", root / L"programs\\DIME\\lime.db");
            fs::copy_file(InstallerDirectory() / L"TCSC.cin", root / L"programs\\DIME\\TCSC.cin");
            if (fs::exists(WindowsTable())) fs::copy_file(WindowsTable(), Installed());
            local = std::make_unique<Variable>(L"LOCALAPPDATA", (root / L"local").wstring());
            appdata = std::make_unique<Variable>(L"APPDATA", (root / L"roaming").wstring());
            programs = std::make_unique<Variable>(L"ProgramW6432", (root / L"programs").wstring());
        }
        ~Profile() { Remove(); }
        static bool Inside(const fs::path& path, const fs::path& folder)
        {
            const Text start = folder.wstring() + L"\\";
            return !folder.empty() && !_wcsnicmp(path.c_str(), start.c_str(), start.size());
        }
        fs::path Settings(IME_MODE input) const { return root / (input == IME_MODE::IME_MODE_CANGJIE ? L"CangjieConfig.ini" : L"DayiConfig.ini"); }
        void Remove() { std::error_code error; fs::remove_all(root, error); }
        fs::path Installed() const { return root / L"programs\\Windows NT\\TableTextService\\TableTextServiceDaYi.txt"; }
        fs::path Lime() const { return root / L"roaming\\DIME\\Private\\lime.db"; }
    };

    // The list and its parts are real windows while this object exists.
    struct ListWindows
    {
        ListWindows() { Assert::IsTrue(!!Global::RegisterWindowClass()); }
        ~ListWindows()
        {
            for (ATOM* atom : {&Global::AtomCandidateWindow, &Global::AtomCandidateShadowWindow, &Global::AtomCandidateScrollBarWindow,
                               &Global::AtomNotifyWindow, &Global::AtomNotifyShadowWindow})
            {
                CBaseWindow::_UninitWindowClass(*atom);
                *atom = 0;
            }
        }
    };

    // The composition of an application that does not let DIME move the start.
    class FixedStart : public ITfComposition
    {
        LONG refs = 1;
        CComPtr<ITfComposition> real;
    public:
        unsigned refused = 0;
        explicit FixedStart(ITfComposition* composition) { real.Attach(composition); }
        STDMETHODIMP QueryInterface(REFIID id, void** out) override
        {
            if (id != IID_IUnknown && id != IID_ITfComposition) return real->QueryInterface(id, out);
            *out = static_cast<ITfComposition*>(this);
            AddRef();
            return S_OK;
        }
        STDMETHODIMP_(ULONG) AddRef() override { return ++refs; }
        STDMETHODIMP_(ULONG) Release() override
        {
            const LONG left = --refs;
            if (!left) delete this;
            return left;
        }
        const Store* failFormatting = nullptr;
        bool formattingFailed = false;
        STDMETHODIMP GetRange(ITfRange** range) override
        {
            // 文字已寫入。第一次讀取組字範圍以設定語言時才失敗。
            if (failFormatting && !formattingFailed && failFormatting->text == L"甲乙")
            {
                formattingFailed = true;
                *range = nullptr;
                return E_FAIL;
            }
            return real->GetRange(range);
        }
        STDMETHODIMP ShiftStart(TfEditCookie, ITfRange*) override { ++refused; return E_FAIL; }
        STDMETHODIMP ShiftEnd(TfEditCookie cookie, ITfRange* range) override { return real->ShiftEnd(cookie, range); }
        STDMETHODIMP EndComposition(TfEditCookie cookie) override { return real->EndComposition(cookie); }
    };

    TEST_CLASS(DayiTwoCodeTest)
    {
        // One profile for all tests of the class. The import of the table needs about one second.
        static inline std::unique_ptr<Profile> profile;

        // The settings file is in the temporary profile. CConfig keeps the path while the mode is the same.
        struct SettingsFile
        {
            wchar_t path[MAX_PATH] = {};
            explicit SettingsFile(IME_MODE input)
            {
                wcscpy_s(path, CConfig::_pwszINIFileName);
                wcscpy_s(CConfig::_pwszINIFileName, profile->Settings(input).c_str());
                CConfig::_imeMode = input;
            }
            ~SettingsFile()
            {
                wcscpy_s(CConfig::_pwszINIFileName, path);
                CConfig::_imeMode = IME_MODE::IME_MODE_NONE; // The next test calculates its own path.
            }
        };

        struct Host
        {
            SettingsFile settings;
            CComPtr<ITfThreadMgr> manager;
            CComPtr<ITfDocumentMgr> document, previous;
            CComPtr<ITfContext> context;
            TfClientId client = TF_CLIENTID_NULL;
            Store store;
            CComPtr<CDIME> ime;
            std::unique_ptr<CCompositionProcessorEngine> engine;
            std::unique_ptr<CCompartment> open;
            BOOL wasOpen = FALSE;
            BYTE keyboard[256] = {};
            IME_MODE mode = Global::imeMode;
            HWND window = nullptr;
#ifdef DIME_TWO_CODE
            Kind action = Kind::Pass; // The decision for the last key.
#endif
            Text passed;              // The keys that the application receives.
            size_t before = 0;        // The length of the text before the open text.

            // The other input methods use the value of CConfig::GetPreselectCandidate() in selection.
            explicit Host(bool live = true, const wchar_t* start = L"", bool password = false, IME_MODE input = IME_MODE::IME_MODE_DAYI, int selection = 2)
                : settings(input), before(wcslen(start))
            {
                // The learned rows of an earlier test have no effect.
                Rows(true);
                const bool dayi = input == IME_MODE::IME_MODE_DAYI;
                Global::imeMode = input;
                CConfig::LoadConfig(input);
                CConfig::SetIMEModeDefaults(input);
                CConfig::SetDayiTwoCode(dayi);
                if (!dayi) CConfig::SetPreselectCandidate(selection);
                CConfig::SetDayiTwoCodeLiveList(live);
#ifndef DIME_TWO_CODE
                CConfig::SetPreselectCandidate(2);
#endif
                CConfig::SetDoBeep(FALSE);
                CConfig::SetDoBeepNotify(FALSE);
                CConfig::SetShowNotifyDesktop(FALSE);
                // DIME reads the file again when it changes. So the file must contain the mode.
                Assert::AreEqual(profile->Settings(input).c_str(), CConfig::_pwszINIFileName, L"The settings file is not in the temporary profile");
                CConfig::WriteConfig(input, FALSE);
                CConfig::LoadConfig(input);
#ifdef DIME_TWO_CODE
                Assert::AreEqual(dayi, CConfig::DayiTwoCodeMode(input));
#endif
                GetKeyboardState(keyboard);
                window = CreateWindowExW(0, password ? L"EDIT" : L"STATIC", L"", WS_OVERLAPPED | (password ? ES_PASSWORD : 0), 0, 0, 100, 100, nullptr, nullptr, nullptr, nullptr);
                SetFocus(window);
                store.window = window;
                store.text = start;
                store.first = store.last = LONG(store.text.size());
                Assert::IsTrue(SUCCEEDED(manager.CoCreateInstance(CLSID_TF_ThreadMgr)));
                Assert::IsTrue(SUCCEEDED(manager->Activate(&client)));
                manager->GetFocus(&previous);
                ime.Attach(new CDIME());
                ime->_langid = MAKELANGID(LANG_CHINESE, SUBLANG_CHINESE_TRADITIONAL);
                engine = std::make_unique<CCompositionProcessorEngine>(ime);
                engine->SetImeMode(input);
                Assert::IsTrue(!!engine->SetupDictionaryFile(input, 0x0404));
                engine->SetupConfiguration(input);
                engine->SetupKeystroke(input);
                engine->SetupCandidateListRange(input);
                Assert::AreEqual(S_OK, manager->CreateDocumentMgr(&document));
                TfEditCookie cookie = 0;
                Assert::AreEqual(S_OK, document->CreateContext(client, 0, static_cast<ITextStoreACP*>(&store), &context, &cookie));
                Assert::AreEqual(S_OK, document->Push(context));
                Assert::IsTrue(SUCCEEDED(manager->SetFocus(document)));
                CCompartment disabled(context, client, GUID_COMPARTMENT_KEYBOARD_DISABLED), empty(context, client, GUID_COMPARTMENT_EMPTYCONTEXT);
                disabled._SetCompartmentBOOL(FALSE);
                empty._SetCompartmentBOOL(FALSE);
                open = std::make_unique<CCompartment>(manager, client, Global::DIMEGuidCompartmentIMEMode);
                open->_GetCompartmentBOOL(wasOpen);
                open->_SetCompartmentBOOL(TRUE);
                ime->_tfClientId = client;
                ime->_pThreadMgr = manager;
                ime->_isChinese = TRUE;
                ime->_pCompositionProcessorEngine = engine.get();
                ime->_pUIPresenter = new CUIPresenter(ime, engine.get());
                Assert::IsTrue(!!ime->_InitDisplayAttributeGuidAtom());
            }
            ~Host()
            {
                if (ime->_pContext) ime->_EndComposition(ime->_pContext);
                ime->_InitTextEditSink(nullptr);
                ime->_DisconnectUI();
                ime->_pCompositionProcessorEngine = nullptr;
                ime->_pThreadMgr = nullptr;
                engine.reset();
                open->_SetCompartmentBOOL(wasOpen);
                document->Pop(TF_POPF_ALL);
                manager->SetFocus(previous);
                manager->Deactivate();
                SetKeyboardState(keyboard);
                DestroyWindow(window);
                Global::imeMode = mode;
                CConfig::SetDayiTwoCode(FALSE);
                CConfig::SetDayiTwoCodeLiveList(TRUE);
                CConfig::SetPreselectCandidate(0);
                // A test can switch 聯想字 off. The order of the tests is not the same in Debug and Release.
                CConfig::SetMakePhrase(TRUE);
                CConfig::setDayiArticleMode(FALSE);
            }

            // One key. Windows asks first and then sends it.
            bool Press(UINT key, bool shift = false, bool control = false, bool caps = false)
            {
                BYTE state[256] = {};
                if (shift) state[VK_SHIFT] = state[VK_LSHIFT] = 0x80;
                if (control) state[VK_CONTROL] = state[VK_LCONTROL] = 0x80;
                if (caps) state[VK_CAPITAL] = 1;
                state[VK_NUMLOCK] = 1;
                SetKeyboardState(state);
                const WCHAR wch = ime->ConvertVKey(key);
#ifdef DIME_TWO_CODE
                action = ime->_DecideTwoKey(key, wch).kind;
#endif
                BOOL test = FALSE, eaten = FALSE;
                Assert::AreEqual(S_OK, ime->OnTestKeyDown(context, key, 1, &test));
                Assert::AreEqual(S_OK, ime->OnKeyDown(context, key, 1, &eaten));
                Assert::AreEqual(test, eaten, L"The two key events differ");
                if (!eaten && wch >= L' ') passed += wch;
                return eaten != FALSE;
            }
            bool Type(const wchar_t* keys)
            {
                bool eaten = true;
                for (; *keys; ++keys)
                {
                    // The keys of a US keyboard. DIME uses this layout.
                    const SHORT key = VkKeyScanExW(*keys, LoadKeyboardLayoutW(L"00000409", KLF_NOTELLSHELL));
                    eaten = Press(LOBYTE(key), (HIBYTE(key) & 1) != 0);
                }
                return eaten;
            }
            Text Value() const { return ime->_smart.text(); }
            WCHAR Open() const { return engine->GetVirtualKey(0); }
            bool Composing() const { return ime->_pComposition != nullptr; }
            // The user clicks at another place. The application tells Windows.
            void Click(LONG place)
            {
                store.first = store.last = place;
                store.sink->OnSelectionChange();
                Pump();
            }
            static void Pump() { MSG message; while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&message); }
            CCandidateWindow* List() const { return ime->_pUIPresenter ? ime->_pUIPresenter->_pCandidateWnd.get() : nullptr; }
            bool ListShown() const { return List() && List()->_GetWnd() && IsWindowVisible(List()->_GetWnd()); }
            // Windows gives a mouse message to the application. DIME sees it before that. The result is false when DIME takes it.
            bool Mouse(UINT message, POINT point)
            {
                MOUSEHOOKSTRUCTEX mouse = {};
                mouse.hwnd = window;
                mouse.pt = point;
                if (CDIME::_openText && CDIME::_ClickHook(HC_ACTION, message, reinterpret_cast<LPARAM>(&mouse))) return false;
                return GetCapture() == nullptr && !CCandidateWindow::_WheelHook(HC_ACTION, message, reinterpret_cast<LPARAM>(&mouse));
            }
            // Edge ends the text before DIME gets a posted message. The page keeps the text of that time and ignores the later writes of DIME.
            // If the focus moves to the address bar, Edge deletes the open text instead. The Chromium file tsf_text_store.cc has these rules.
            void EdgeEnds(bool deletes)
            {
                if (!Composing()) return;
                Text page = store.text;
                if (deletes) page.erase(before, page.size() - before);
                CComQIPtr<ITfContextOwnerCompositionServices> services(context);
                Assert::AreEqual(S_OK, services->TerminateComposition(nullptr));
                const TS_TEXTCHANGE change = {0, LONG(store.text.size()), LONG(page.size())};
                store.text = page;
                store.first = store.last = LONG(page.size());
                store.sink->OnTextChange(0, &change);
            }
            // A click in the page of Edge, or in its address bar.
            void EdgeClick(POINT point, LONG place, bool addressBar = false)
            {
                Assert::IsTrue(Mouse(WM_LBUTTONDOWN, point), L"The application does not get the click");
                EdgeEnds(addressBar);
                if (!addressBar) Click(place);
                Pump();
            }
            // Windows calls the keyboard hook. TSF does not call DIME.
            void SystemKey(UINT key, bool alt)
            {
                BYTE state[256] = {};
                if (alt) state[VK_MENU] = state[VK_LMENU] = 0x80;
                SetKeyboardState(state);
                if (CDIME::_openText) CDIME::_AltKeyHook(HC_ACTION, key, MAKELPARAM(1, alt ? KF_ALTDOWN : 0));
            }
            // Edge moves the focus to its address bar with this key.
            void EdgeKey(UINT key, bool control)
            {
                Assert::IsFalse(Press(key, false, control), L"The application does not get the key");
                EdgeEnds(true);
                Pump();
            }
            void ApplicationEnds()
            {
                CComQIPtr<ITfContextOwnerCompositionServices> services(context);
                Assert::AreEqual(S_OK, services->TerminateComposition(nullptr));
                Pump();
            }
            // Use 智慧選字 with full codes, or 二碼模式.
            void Mode(bool two)
            {
                CConfig::SetDayiTwoCode(two);
                CConfig::SetPreselectCandidate(two ? 0 : 2);
            }
            // Type into an application that does not let DIME move the start of the composition.
            CComPtr<FixedStart> fixed;
            unsigned refused = 0;
            bool TypeWithFixedStart(const wchar_t* keys)
            {
                bool eaten = true;
                for (; *keys; ++keys)
                {
                    const wchar_t one[] = {*keys, 0};
                    const unsigned before = fixed ? fixed->refused : 0;
                    eaten = Type(one);
                    refused += (fixed ? fixed->refused : 0) - before;
                    if (!ime->_pComposition || ime->_pComposition == fixed.p) continue;
                    // DIME gives its reference to the new object.
                    fixed.Attach(new FixedStart(ime->_pComposition));
                    ime->_pComposition = fixed.p;
                    fixed.p->AddRef();
                }
                return eaten;
            }
            // The place of the insertion point in the text that is not sent.
            size_t Caret() const { return ime->_smart.caretOffset(); }
#ifdef DIME_TWO_CODE
            bool Visible() const { return ime->_smart.listed && !ime->_pUIPresenter->InlinePreview(); }
            Words Page()
            {
                Words words;
                const UINT count = ime->_TwoKeyPage();
                const UINT start = count ? UINT(ime->_pUIPresenter->_GetCandidateSelection()) / 10 * 10 : 0;
                for (UINT i = start; i < start + count; ++i)
                {
                    CComBSTR word;
                    ime->_pUIPresenter->GetString(i, &word);
                    words.emplace_back(word, word.Length());
                }
                return words;
            }
            int Find(const wchar_t* word)
            {
                const auto page = Page();
                const auto at = std::find(page.begin(), page.end(), word);
                return at == page.end() ? -1 : int(at - page.begin());
            }
            // The keys of a character: two keys, or one key and Space.
            Text Code(const wchar_t* word)
            {
                const auto has = [&](const Text& code) {
                    const auto words = engine->TwoCode().Find(code);
                    return std::find(words.begin(), words.end(), word) != words.end();
                };
                for (wchar_t a = L','; a <= L'z'; ++a)
                {
                    if (has({a})) return {a, L' '};
                    for (wchar_t b = L','; b <= L'z'; ++b) if (has({a, b})) return {a, b};
                }
                Assert::Fail(word);
                return {};
            }
#endif
            void Clear() { ime->_EndComposition(context); store.text.clear(); store.first = store.last = 0; passed.clear(); }
        };

        // The learned rows, after all writes. Each row is the context, the word, and the number of uses.
        static std::vector<Text> Rows(bool clear = false, bool wait = true)
        {
            if (wait) Smart::LearningQueue::get().wait();
            std::vector<Text> rows;
            if (!fs::exists(profile->Lime())) return rows;
            if (clear)
            {
                Assert::IsTrue(Smart::Model(profile->Lime().wstring()).clearLearning());
                return rows;
            }
            Smart::Sql api;
            sqlite3* db = nullptr;
            sqlite3_stmt* stmt = nullptr;
            Assert::AreEqual(SQLITE_OK, api.open_v2(profile->Lime().u8string().c_str(), &db, SQLITE_OPEN_READWRITE, nullptr));
            Assert::AreEqual(SQLITE_OK, api.prepare_v2(db, "SELECT context||'='||word||':'||userscore FROM ngram WHERE userscore>0 ORDER BY 1", -1, &stmt, nullptr));
            while (api.step(stmt) == SQLITE_ROW) rows.emplace_back(static_cast<const wchar_t*>(api.column_text16(stmt, 0)));
            api.finalize(stmt);
            api.close(db);
            return rows;
        }
        static void SameRows(std::vector<Text> wanted)
        {
            std::sort(wanted.begin(), wanted.end());
            auto rows = Rows();
            std::sort(rows.begin(), rows.end());
            Text all;
            for (const auto& row : rows) all += row + L"\n";
            Assert::IsTrue(wanted == rows, all.c_str());
        }

        static void Same(const wchar_t* wanted, const Text& value, const wchar_t* message = nullptr) { Assert::AreEqual(wanted, value.c_str(), message); }
        static constexpr const wchar_t* keys = L"'[]-\\\"{}_|";
#ifdef DIME_TWO_CODE
        static constexpr bool modes[] = {true, false};
#else
        static constexpr bool modes[] = {false};
#endif

    public:
        TEST_CLASS_INITIALIZE(Setup)
        {
            CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
            profile = std::make_unique<Profile>();
        }
        TEST_CLASS_CLEANUP(Finish) { profile.reset(); }

        TEST_METHOD(SettingsStayInTheTemporaryProfile)
        {
            wchar_t roaming[MAX_PATH] = {};
            SHGetSpecialFolderPathW(nullptr, roaming, CSIDL_APPDATA, FALSE);
            const fs::path file = fs::path(roaming) / L"DIME\\DayiConfig.ini";
            const auto read = [&] {
                std::ifstream stream(file, std::ios::binary);
                return std::string(std::istreambuf_iterator<char>(stream), {});
            };
            const bool existed = fs::exists(file);
            const auto before = read();
            { Host host; host.Type(L"at"); }
            Assert::AreEqual(existed, fs::exists(file));
            Assert::IsTrue(before == read());
            Assert::IsTrue(fs::exists(profile->Settings(IME_MODE::IME_MODE_DAYI)));
        }

        // An event outside DIME ends the composition. The converted text stays one time, and the open code goes.
        void KeepsOpenText(const std::function<void(Host&)>& event, LONG caret)
        {
            struct Case { const wchar_t* two; const wchar_t* smart; bool left; const wchar_t* kept; };
            for (const bool two : modes)
                for (const Case& c : {Case{L"atlg", L"at lg ", false, L"XYZ你好"}, {L"atlga", L"at lg a", false, L"XYZ你好"},
                                      {L"atlg", L"at lg ", true, L"XYZ你好"}, {L"a", L"a", false, L"XYZ"}})
                    for (const bool open : {false, true})
                    {
                        Host host(true, L"XYZ");
                        host.Mode(two);
                        host.ime->_InitTextEditSink(host.document);
                        host.Type(two ? c.two : c.smart);
                        if (c.left)
                        {
                            host.Press(VK_LEFT);
                            if (open) host.Type(L"a");
                        }
                        else if (open) continue;
                        const Text why = Text(two ? L"二碼 " : L"智慧 ") + (two ? c.two : c.smart) + (c.left ? L" Left" : L"") + (open ? L" a" : L"");
                        Assert::IsTrue(host.Composing(), why.c_str());
                        event(host);
                        Same(c.kept, host.store.text, why.c_str());
                        Assert::IsFalse(host.Composing(), why.c_str());
                        Assert::AreEqual(L'\0', host.Open(), why.c_str());
                        Assert::IsTrue(host.Value().empty(), why.c_str());
                        Assert::IsTrue(host.ime->_candidateMode == CANDIDATE_MODE::CANDIDATE_NONE, why.c_str());
                        const LONG place = caret >= 0 ? caret : LONG(host.store.text.size());
                        if (caret != -2) Assert::AreEqual(place, host.store.first, why.c_str());
                        // The next text starts at the insertion point, with all keys.
                        const Text shape = host.ime->_isFullShape ? L"" : L"你好";
                        const LONG start = host.store.first;
                        host.Type(two ? L"atlg" : L"at lg ");
                        if (!shape.empty()) Same(shape.c_str(), host.Value(), why.c_str());
                        Same((Text(c.kept).insert(start, host.Value())).c_str(), host.store.text, why.c_str());
                        host.Press(VK_RETURN);
                        Same((Text(c.kept).insert(start, L"你好")).c_str(), host.store.text, why.c_str());
                    }
        }
        TEST_METHOD(ClickKeepsTheOpenText) { KeepsOpenText([](Host& host) { host.Click(0); }, 0); }
        TEST_METHOD(EdgeClickKeepsTheOpenText)
        {
            KeepsOpenText([](Host& host) { host.EdgeClick({500, 500}, 0); }, 0);
            ListWindows windows;
            KeepsOpenText([](Host& host) { host.EdgeClick({500, 500}, 0); }, 0);
        }
        TEST_METHOD(EdgeAddressBarKeepsTheOpenText)
        {
            const auto click = [](Host& host) { host.EdgeClick({500, 500}, 0, true); };
            // With an open full code, DIME takes Ctrl+L and does nothing. Then the address bar does not get the focus.
            const auto key = [](Host& host) {
                if (!host.ime->_smart.twoKey && host.Open())
                {
                    const Text shown = host.store.text;
                    if (host.Press('L', false, true))
                    {
                        Same(shown.c_str(), host.store.text);
                        Assert::IsTrue(host.Composing());
                        host.EdgeKey(VK_F6, false);
                    }
                    else host.EdgeEnds(true);
                }
                else host.EdgeKey('L', true);
            };
            // Alt+D and F10 are system keys. Only the keyboard hook gets them.
            const auto alt = [](Host& host) { host.SystemKey('D', true); host.EdgeEnds(true); };
            const auto menu = [](Host& host) { host.SystemKey(VK_F10, false); host.EdgeEnds(true); };
            KeepsOpenText(alt, -2);
            KeepsOpenText(menu, -2);
            KeepsOpenText(click, -2);
            KeepsOpenText(key, -2);
            KeepsOpenText([](Host& host) { host.EdgeKey(VK_F6, false); }, -2);
            ListWindows windows;
            KeepsOpenText(click, -2);
            KeepsOpenText(key, -2);
        }
        // A click in the text has the same effect in the page. The converted text stays, and the open code goes.
        TEST_METHOD(EdgeClickInTheTextRemovesTheOpenCode)
        {
            for (const bool lists : {false, true})
            {
                std::unique_ptr<ListWindows> windows(lists ? new ListWindows : nullptr);
                for (const bool two : modes)
                    for (const bool open : {false, true})
                    {
                        Host host(true, L"XYZ");
                        host.Mode(two);
                        host.ime->_InitTextEditSink(host.document);
                        host.Type(two ? L"atlg" : L"at lg ");
                        if (open) host.Type(L"a");
                        host.EdgeClick({135, 110}, 4);
                        Same(L"XYZ你好", host.store.text);
                        Assert::IsFalse(host.Composing() || host.ListShown());
                        host.Type(two ? L"at" : L"at ");
                        Same(L"XYZ你你好", host.store.text);
                    }
            }
        }
        // The keys that change only the keyboard state do not end the text.
        TEST_METHOD(ModifierKeysKeepTheTextOpen)
        {
            for (const bool two : modes)
                for (const UINT key : {VK_CONTROL, VK_LCONTROL, VK_MENU, VK_SHIFT, VK_LWIN, VK_CAPITAL, VK_NUMLOCK})
                {
                    Host host(true, L"XYZ");
                    host.Mode(two);
                    host.Type(two ? L"atlga" : L"at lg a");
                    const Text shown = host.store.text;
                    host.Press(key, key == VK_SHIFT, key == VK_CONTROL || key == VK_LCONTROL);
                    if (key == VK_MENU) host.SystemKey(key, true);
                    Assert::IsTrue(host.Composing());
                    Same(shown.c_str(), host.store.text);
                }
        }
        // DIME sees the clicks only while text is open.
        TEST_METHOD(ClickHookFollowsTheOpenText)
        {
            for (int end = 0; end < 4; ++end)
            {
                Host host(true, L"XYZ");
                host.Mode(modes[0]);
                Assert::IsNull(host.ime->_clickHook);
                Assert::IsNull(host.ime->_altKeyHook);
                host.Type(modes[0] ? L"atlg" : L"at lg ");
                Assert::IsNotNull(host.ime->_clickHook);
                Assert::IsNotNull(host.ime->_altKeyHook);
                Assert::IsTrue(CDIME::_openText == host.ime);
                if (end == 0) host.Press(VK_RETURN);
                else if (end == 1) host.ApplicationEnds();
                else if (end == 2) host.ime->_EndComposition(host.context);
                else host.Mouse(WM_LBUTTONDOWN, {500, 500});
                Same(L"XYZ你好", host.store.text);
                Assert::IsNull(host.ime->_clickHook);
                Assert::IsNull(host.ime->_altKeyHook);
                Assert::IsNull(CDIME::_openText);
            }
        }
        TEST_METHOD(ApplicationEndKeepsTheOpenText) { KeepsOpenText([](Host& host) { host.ApplicationEnds(); }, -2); }
        TEST_METHOD(SettingsWindowKeepsTheOpenText) { KeepsOpenText([](Host& host) { host.ime->_EndComposition(host.context); host.ime->_DeleteCandidateList(TRUE, host.context); }, -2); }
        TEST_METHOD(WidthKeepsTheOpenText)
        {
            KeepsOpenText([](Host& host) { host.ime->OnSwitchedToFullShape(); }, -1);
            KeepsOpenText([](Host& host) { host.ime->OnSwitchedToHalfShape(); }, -1);
        }
        // Another application gets the focus. The application then ends the composition or keeps it.
        TEST_METHOD(FocusLossKeepsTheOpenText)
        {
            KeepsOpenText([](Host& host) { host.ime->OnKillThreadFocus(); host.ApplicationEnds(); }, -2);
            ListWindows windows;
            KeepsOpenText([](Host& host) { host.ime->OnKillThreadFocus(); host.ApplicationEnds(); }, -2);
            for (const bool two : modes)
            {
                Host host(true, L"XYZ");
                host.Mode(two);
                host.Type(two ? L"atlg" : L"at lg ");
                if (!two) host.Press(VK_DOWN);
                Assert::IsTrue(host.ListShown());
                host.ime->OnKillThreadFocus();
                Same(L"XYZ你好", host.store.text);
                Assert::IsFalse(host.ListShown());
            }
        }
        TEST_METHOD(DeactivationKeepsTheOpenText)
        {
            for (const bool two : modes)
                for (const bool open : {false, true})
                {
                    Host host(true, L"XYZ");
                    host.Mode(two);
                    host.Type(two ? L"atlg" : L"at lg ");
                    if (open) host.Type(L"a");
                    // Deactivate deletes the engine and releases the manager.
                    host.engine.release();
                    host.manager.p->AddRef();
                    host.ime->Deactivate();
                    host.Pump();
                    Same(L"XYZ你好", host.store.text);
                    Assert::IsFalse(host.Composing());
                }
        }

        // DIME cannot end the text of a read-only document. The hooks still go when DIME stops.
        TEST_METHOD(DeactivationRemovesTheHooks)
        {
            for (const bool two : modes)
            {
                Host host(true, L"XYZ");
                host.Mode(two);
                host.Type(two ? L"atlga" : L"at lg a");
                const Text shown = host.store.text;
                host.store.readOnly = true;
                host.store.sink->OnStatusChange(TS_SD_READONLY);
                // Deactivate deletes the engine and releases the manager.
                host.engine.release();
                host.manager.p->AddRef();
                host.ime->Deactivate();
                host.Pump();
                Assert::IsTrue(host.Composing(), L"The text ended, so the test does not check the hooks");
                Assert::IsNull(host.ime->_clickHook);
                Assert::IsNull(host.ime->_altKeyHook);
                Assert::IsNull(CDIME::_openText);
                Assert::IsTrue(host.Mouse(WM_LBUTTONDOWN, {500, 500}));
                Same(shown.c_str(), host.store.text);
                host.store.readOnly = false;
                host.store.sink->OnStatusChange(0);
                host.ApplicationEnds();
                Assert::IsFalse(host.Composing());
            }
        }

        // The first click outside the list goes to the application and ends the text.
        TEST_METHOD(ClickOutsideTheListEndsTheText)
        {
            ListWindows windows;
            for (const bool two : modes)
                for (const bool open : {false, true})
                    for (const UINT message : {WM_LBUTTONDOWN, WM_RBUTTONDOWN, WM_MBUTTONDOWN, WM_NCLBUTTONDOWN})
                        for (const bool moves : {false, true})
                        {
                            if (!two && open) continue; // 智慧選字 shows no list for one open key.
                            Host host(true, L"XYZ");
                            host.Mode(two);
                            host.ime->_InitTextEditSink(host.document);
                            host.Type(two ? L"atlg" : L"at lg ");
                            if (open) host.Type(L"a");
                            else if (!two) host.Press(VK_DOWN);
                            Assert::IsTrue(host.ListShown());
                            Assert::IsTrue(host.Mouse(message, {500, 500}), L"The application does not get the click");
                            if (moves) host.Click(0);
                            else host.Pump();
                            Same(L"XYZ你好", host.store.text);
                            Assert::IsFalse(host.Composing());
                            Assert::AreEqual(L'\0', host.Open());
                            Assert::IsFalse(host.ListShown());
                            Assert::AreEqual(LONG(moves ? 0 : 5), host.store.first);
                            // The click has no effect on the next text.
                            host.Type(two ? L"at" : L"at ");
                            host.Pump();
                            Assert::IsTrue(host.Composing());
                            Same(L"你", host.Value());
                        }
        }
        TEST_METHOD(ClickInTheTextKeepsItOpen)
        {
            ListWindows windows;
            for (const bool two : modes)
            {
                Host host(true, L"XYZ");
                host.Mode(two);
                host.ime->_InitTextEditSink(host.document);
                host.Type(two ? L"atlg" : L"at lg ");
                if (!two) host.Press(VK_DOWN);
                Assert::IsTrue(host.ListShown());
                Assert::IsTrue(host.Mouse(WM_LBUTTONDOWN, {135, 110}), L"The application does not get the click");
                host.Click(4);
                Same(L"XYZ你好", host.store.text);
                Assert::IsTrue(host.Composing());
                Assert::AreEqual(two, host.ListShown());
                host.Press(VK_RETURN);
                Same(L"XYZ你好", host.store.text);
            }
        }
        TEST_METHOD(ClickOutsideTheListClearsAFullCode)
        {
            ListWindows windows;
            Host host(true, L"XYZ");
            CConfig::SetDayiTwoCode(FALSE);
            CConfig::SetPreselectCandidate(0);
            host.Type(L"at");
            host.Press(VK_SPACE);
            Assert::IsTrue(host.ListShown());
            Assert::IsTrue(host.Mouse(WM_LBUTTONDOWN, {500, 500}), L"The application does not get the click");
            host.Pump();
            Same(L"XYZ", host.store.text);
            Assert::IsFalse(host.Composing() || host.ListShown());
        }

        // A password field gets the keys. DIME shows nothing, converts nothing, and learns nothing.
        TEST_METHOD(PasswordFieldGetsTheKeys)
        {
            for (int mode = 0; mode < 3; ++mode)
                for (const InputScope scope : {IS_DEFAULT, IS_PASSWORD, IS_NUMERIC_PASSWORD, IS_NUMERIC_PIN, IS_ALPHANUMERIC_PIN, IS_ALPHANUMERIC_PIN_SET})
                {
#ifndef DIME_TWO_CODE
                    if (!mode) continue;
#endif
                    Host host(true, L"", scope == IS_DEFAULT); // IS_DEFAULT is for a Win32 password field.
                    CConfig::SetDayiTwoCode(mode == 0);
                    CConfig::SetPreselectCandidate(mode == 1 ? 2 : 0);
                    host.store.scopes = {IS_DEFAULT, scope};
                    host.Type(L"atlg =");
                    Same(L"atlg =", host.passed);
                    Assert::IsFalse(host.ime->_IsComposing());
                    Assert::AreEqual(0u, host.store.writes);
                    Assert::IsTrue(host.ime->_candidateMode == CANDIDATE_MODE::CANDIDATE_NONE);
                    SameRows({});
                }
        }
        // WinForms, Delphi and VB6 give their own class name to the edit control of Windows.
        // With visual styles, the control is in version 6 of comctl32. There, RealGetWindowClassW gives the new name.
        TEST_METHOD(PasswordFieldWithItsOwnClassNameGetsTheKeys)
        {
            wchar_t shell[MAX_PATH] = {};
            GetSystemDirectoryW(shell, MAX_PATH);
            wcscat_s(shell, L"\\shell32.dll");
            ACTCTXW styles = {sizeof(styles), ACTCTX_FLAG_RESOURCE_NAME_VALID, shell};
            styles.lpResourceName = MAKEINTRESOURCEW(124); // The manifest for version 6 of comctl32.
            const HANDLE visual = CreateActCtxW(&styles);
            Assert::IsTrue(visual != INVALID_HANDLE_VALUE);
            const HMODULE rich = LoadLibraryW(L"msftedit.dll");
            struct Case { const wchar_t* base; const wchar_t* name; bool visual; };
            for (const Case& c : {Case{L"Edit", L"WindowsForms10.EDIT.app.0.test", false}, {L"Edit", L"WindowsForms10.EDIT.app.0.visual", true},
                                  {L"RICHEDIT50W", L"WindowsForms10.RichEdit50W.app.0.test", false}})
                for (const bool password : {true, false})
                {
                    ULONG_PTR cookie = 0;
                    if (c.visual)
                    {
                        Assert::IsTrue(!!ActivateActCtx(visual, &cookie));
                        LoadLibraryW(L"comctl32.dll");
                    }
                    WNDCLASSEXW type = {sizeof(type)};
                    const bool found = GetClassInfoExW(c.visual || rich == nullptr || *c.base == L'E' ? nullptr : rich, c.base, &type) != FALSE;
                    type.lpszClassName = c.name;
                    type.hInstance = GetModuleHandleW(nullptr);
                    type.style &= ~CS_GLOBALCLASS;
                    RegisterClassExW(&type);
                    const HWND field = CreateWindowExW(0, c.name, L"", WS_OVERLAPPED | (password ? ES_PASSWORD : 0), 0, 0, 100, 30, nullptr, nullptr, type.hInstance, nullptr);
                    if (c.visual) DeactivateActCtx(0, cookie);
                    Assert::IsTrue(found && field, c.name);
                    {
                        Host host(true, L"");
                        host.Mode(false);
                        SetFocus(field);
                        host.manager->SetFocus(host.document);
                        Assert::IsTrue(GetFocus() == field, c.name);
                        host.Type(L"at");
                        Same(password ? L"at" : L"", host.passed, c.name);
                        Assert::AreEqual(!password, host.Composing(), c.name);
                        Assert::AreEqual(password, host.store.writes == 0, c.name);
                    }
                    DestroyWindow(field);
                    UnregisterClassW(c.name, type.hInstance);
                }
            ReleaseActCtx(visual);
        }
        // Shift+Space is a preserved key, so it does not use the usual key events.
        TEST_METHOD(ShiftSpaceInAPasswordFieldGoesToTheApplication)
        {
            const auto setting = CConfig::GetDoubleSingleByteMode();
            for (const bool two : modes)
                for (const bool full : {false, true})
                    for (const bool window : {false, true})
                        for (const auto keys : {DOUBLE_SINGLE_BYTE_MODE::DOUBLE_SINGLE_BYTE_ALWAYS_SINGLE, DOUBLE_SINGLE_BYTE_MODE::DOUBLE_SINGLE_BYTE_SHIFT_SPACE})
                        {
                            Host host(true, L"", window);
                            host.Mode(two);
                            CConfig::SetDoubleSingleByteMode(keys);
                            if (!window) host.store.scopes = {IS_PASSWORD};
                            host.engine->SetupPreserved(host.manager, host.client);
                            host.ime->_isFullShape = full;
                            CCompartment width(host.manager, host.client, Global::DIMEGuidCompartmentDoubleSingleByte);
                            BOOL before = FALSE, after = FALSE, eaten = TRUE;
                            width._GetCompartmentBOOL(before);
                            host.engine->OnPreservedKey(Global::DIMEGuidDoubleSingleBytePreserveKey, &eaten, host.manager, host.client);
                            host.Pump();
                            width._GetCompartmentBOOL(after);
                            width._SetCompartmentBOOL(before);
                            CConfig::SetDoubleSingleByteMode(setting);
                            host.ime->_isFullShape = FALSE;
                            Assert::IsFalse(!!eaten);
                            Assert::AreEqual(0u, host.store.writes);
                            Assert::AreEqual(before, after);
                            Assert::IsFalse(host.Composing());
                        }
        }
        // An application can refuse the check of the field. The user can still type Chinese there.
        TEST_METHOD(RefusedPasswordCheckDoesNotStopTheInput)
        {
            Host host;
            host.Mode(false);
            host.store.refusesRead = true;
            Assert::IsFalse(host.ime->_IsPasswordField(host.context));
            host.Type(L"at ");
            Same(L"你", host.store.text);
        }
        // The password field of Edge and a game have an empty text context, and both disable the keyboard.
        // Only the password field has the input scope.
        TEST_METHOD(EmptyContextOfAPasswordFieldIsNotAGame)
        {
            Host host;
            for (REFGUID flag : {GUID_COMPARTMENT_KEYBOARD_DISABLED, GUID_COMPARTMENT_EMPTYCONTEXT})
                CCompartment(host.context, host.client, flag)._SetCompartmentBOOL(TRUE);
            Assert::IsFalse(host.ime->_IsPasswordField(host.context));
            Assert::IsTrue(!!host.ime->_ApplyKeyboardState(TRUE, TRUE, host.window));
            Assert::IsTrue(!!host.ime->_isGameMode);
            // Edge gives IS_PRIVATE for a password field. Firefox gives IS_PASSWORD.
            for (const InputScope scope : {IS_PRIVATE, IS_PASSWORD})
                for (int mode = 0; mode < 3; ++mode)
                {
                    CConfig::SetDayiTwoCode(mode == 0);
                    CConfig::SetPreselectCandidate(mode == 1 ? 2 : 0);
                    host.store.scopes = {scope};
                    host.passed.clear();
                    Assert::IsTrue(host.ime->_IsPasswordField(host.context));
                    host.Type(L"atlg =");
                    Same(L"atlg =", host.passed);
                    Assert::IsFalse(host.ime->_isGameMode || host.ime->_IsComposing());
                    Assert::AreEqual(0u, host.store.writes);
                }
            // An application can also give no text store at all.
            CComPtr<ITfContext> none;
            TfEditCookie cookie = 0;
            Assert::AreEqual(S_OK, host.document->CreateContext(host.client, 0, nullptr, &none, &cookie));
            Assert::AreEqual(S_OK, host.document->Push(none));
            Assert::IsFalse(host.ime->_IsPasswordField(none));
        }
        // The private window of a browser gives IS_PRIVATE. The user can type Chinese there, and DIME learns nothing.
        TEST_METHOD(PrivateFieldConvertsWithoutLearning)
        {
            for (const bool two : modes)
            {
                Host host;
                host.Mode(two);
                host.store.scopes = {IS_DEFAULT, IS_PRIVATE};
                host.Type(two ? L"at[lg" : L"at lg ");
                host.Press(VK_RETURN);
                Assert::AreEqual(size_t(2), host.store.text.size());
                SameRows({});
            }
        }
        TEST_METHOD(EnglishKeepsTheOpenText)
        {
            KeepsOpenText([](Host& host) { host.ime->OnKeyboardClosed(); host.ime->OnKeyboardOpen(); }, -1);
        }

        // The application can remove or change the text before it ends the composition. DIME adds nothing.
        TEST_METHOD(ApplicationTextIsNotRestored)
        {
            for (const bool two : modes)
                for (const wchar_t* text : {L"", L"XYZ", L"XYZ好你人"})
                {
                    Host host(true, L"XYZ");
                    host.Mode(two);
                    host.Type(two ? L"atlga" : L"at lg a");
                    const TS_TEXTCHANGE change = {0, LONG(host.store.text.size()), LONG(wcslen(text))};
                    host.store.text = text;
                    host.store.first = host.store.last = LONG(wcslen(text));
                    host.store.sink->OnTextChange(0, &change);
                    host.store.writes = 0;
                    host.ApplicationEnds();
                    Same(text, host.store.text);
                    Assert::AreEqual(0u, host.store.writes);
                    Assert::IsFalse(host.Composing());
                    Assert::AreEqual(L'\0', host.Open());
                }
        }

        TEST_METHOD(ReadOnlyTextGetsNoChange)
        {
            for (const bool two : modes)
                for (const bool click : {false, true})
                {
                    Host host(true, L"XYZ");
                    host.Mode(two);
                    host.ime->_InitTextEditSink(host.document);
                    host.Type(two ? L"atlga" : L"at lg a");
                    const Text shown = host.store.text;
                    host.store.readOnly = true;
                    host.store.sink->OnStatusChange(TS_SD_READONLY);
                    host.store.writes = 0;
                    if (click) host.Click(0);
                    else host.ApplicationEnds();
                    Same(shown.c_str(), host.store.text);
                    Assert::AreEqual(0u, host.store.writes);
                    if (click) Assert::AreEqual(LONG(0), host.store.first);
                    else Assert::AreEqual(L'\0', host.Open());
                    host.store.readOnly = false;
                    host.store.sink->OnStatusChange(0);
                }
        }

        // The output in simplified Chinese also applies to text that DIME keeps.
        TEST_METHOD(KeptTextIsConverted)
        {
            for (const bool two : modes)
            {
                Host host(true, L"XYZ");
                host.Mode(two);
                host.ime->_InitTextEditSink(host.document);
                host.Type(two ? L"atlg" : L"at lg ");
                // The converter changes 個.
                auto& unit = host.ime->_smart.units[0];
                unit.words[unit.selected] = L"個";
                host.ime->_smartDisplay = L"個好";
                host.store.text = L"XYZ個好";
                const TS_TEXTCHANGE change = {3, 4, 4};
                host.store.sink->OnTextChange(0, &change);
                Assert::IsTrue(host.Composing());
                CConfig::SetDoHanConvert(TRUE);
                CStringRange from, to;
                Assert::IsTrue(!!host.engine->GetSCFromTC(&from.Set(L"個", 1), &to), L"The table TCSC.cin is missing");
                Same(L"个", Text(to.Get(), to.GetLength()));
                host.Click(0);
                CConfig::SetDoHanConvert(FALSE);
                Same(L"XYZ个好", host.store.text);
                Assert::AreEqual(LONG(0), host.store.first);
            }
        }

        // The full-code mode without 智慧選字 also starts the next code with its first key.
        TEST_METHOD(ClickClearsTheOpenFullCode)
        {
            Host host(true, L"XYZ");
            CConfig::SetDayiTwoCode(FALSE);
            CConfig::SetPreselectCandidate(0);
            host.ime->_InitTextEditSink(host.document);
            host.Type(L"a");
            host.Click(0);
            Same(L"XYZ", host.store.text);
            Assert::AreEqual(L'\0', host.Open());
            host.Type(L"at");
            Assert::AreEqual(DWORD_PTR(2), host.engine->GetVirtualKeyLength());
        }

#ifdef DIME_TWO_CODE
        TEST_METHOD(PreservedKeysHaveTheFullDescription)
        {
            Host host;
            host.engine->SetupPreserved(host.manager, host.client);
            Same(L"Show Config Pages", host.engine->_PreservedKey_Config.Description);
            Same(Global::ImeModeDescription, host.engine->_PreservedKey_IMEMode.Description);
        }

        // Windows sends Shift+Space as a preserved key.
        TEST_METHOD(ShiftSpaceAddsABlank)
        {
            struct Case { const wchar_t* keys; bool home; bool full; const wchar_t* text; WCHAR open; };
            for (const Case& c : {Case{L"atlg", false, false, L"你好 ", 0}, {L"atlg", true, false, L" 你好", 0}, {L"atAB", false, false, L"你AB ", 0},
                                  {L"atlg", false, true, L"你好\x3000", 0}, {L"atlga", false, false, L"你好", L'a'}, {L"a", false, false, L"", L'a'}})
            {
                Host host;
                host.engine->SetupPreserved(host.manager, host.client);
                host.Type(c.keys);
                if (c.home) host.Press(VK_HOME);
                host.ime->_isFullShape = c.full;
                const Text before = host.store.text;
                BYTE state[256] = {};
                state[VK_SHIFT] = state[VK_LSHIFT] = 0x80;
                SetKeyboardState(state);
                BOOL eaten = FALSE;
                host.engine->OnPreservedKey(Global::DIMEGuidDoubleSingleBytePreserveKey, &eaten, host.manager, host.client);
                Assert::IsTrue(!!eaten);
                Same(c.text, host.Value(), c.keys);
                Same(c.open ? before.c_str() : c.text, host.store.text, c.keys);
                Assert::AreEqual(c.open, host.Open(), c.keys);
                Assert::IsTrue(host.Composing(), c.keys);
                SameRows({}); // The key selects no candidate.
                host.ime->_isFullShape = FALSE;
                if (c.open) continue;
                host.Press(VK_RETURN);
                Same(c.text, host.store.text, c.keys);
            }
            // Without text, the application gets the blank.
            Host host;
            host.engine->SetupPreserved(host.manager, host.client);
            BOOL eaten = FALSE;
            host.engine->OnPreservedKey(Global::DIMEGuidDoubleSingleBytePreserveKey, &eaten, host.manager, host.client);
            Same(L" ", host.store.text);
            Assert::IsFalse(host.Composing());
        }

        // A selected character has its own keys, so the other modes do not change. A selected phrase is for all modes.
        TEST_METHOD(OtherModesDoNotChange)
        {
            Host host;
            const auto full = [&](int select) {
                Text result;
                host.Clear();
                CConfig::SetDayiTwoCode(FALSE);
                CConfig::SetPreselectCandidate(select);
                for (const wchar_t* code : {L"at lg ", L"at ", L"lg "})
                {
                    host.Type(code);
                    result += host.store.text + L"/";
                    host.Clear();
                    host.ime->_DeleteCandidateList(TRUE, host.context);
                }
                host.Mode(true);
                return result;
            };
            const Text smart = full(2), plain = full(0);
            // 手動選字 learns the typed pair for 聯想字. It changes no list.
            SameRows({L"@>你=好:1"});
            Rows(true);
            for (size_t slot = 0; slot < 10; ++slot)
            {
                host.Clear();
                host.Type(L"atlg");
                host.Press(VK_HOME);
                const auto page = host.Page();
                if (slot >= page.size()) break;
                const bool phrase = Smart::tail(page[slot], 1) != page[slot];
                const wchar_t key[] = {keys[slot], 0};
                host.Type(key);
                host.Press(VK_RETURN);
                const auto rows = Rows();
                Assert::IsFalse(rows.empty());
                const Text shared = L"=" + page[slot] + L":1";
                Assert::AreEqual(phrase ? 1 : 0, int(std::count(rows.begin(), rows.end(), shared)), key);
                for (const auto& row : rows) Assert::IsTrue(row == shared || row.find(L"#e/") != Text::npos, row.c_str());
                if (!phrase) Same(smart.c_str(), full(2), key);
                Same(plain.c_str(), full(0), key);
                Rows(true);
            }
        }
#endif

        // The text is longer than the default of 8. Only the first part goes out if the application allows it. If not, or with
        // 繁簡 conversion, all text stays open until 64 characters. Then all of it goes out.
        enum class Release { FirstPart, Refused, Converted };
        static void FillTheBuffer(Host& host, const wchar_t* keys, const wchar_t* pair, const wchar_t* sent, Release release)
        {
            const BOOL convert = CConfig::GetDoHanConvert();
            CConfig::SetDoHanConvert(release == Release::Converted);
            Text failures, open;
            const auto check = [&](bool good, const wchar_t* name, size_t characters) {
                if (!good) failures += Text(name) + L" after " + std::to_wstring(characters) + L" characters, open: " +
                    std::to_wstring(host.ime->_smart.units.size()) + L", text: " + host.store.text + L"\n";
            };
            check(CConfig::SmartBufferLimit() == 8, L"the default length", 0);
            for (size_t count = 2; count <= 70; count += 2)
            {
                if (release == Release::Refused) host.TypeWithFixedStart(keys);
                else host.Type(keys);
                const size_t units = host.ime->_smart.units.size();
                if (release == Release::FirstPart)
                {
                    check(units == count || (count > 8 && units >= 2 && units <= 9), L"the first part goes out", count);
                    open += pair;
                    check(host.store.text == open, L"the text", count);
                    continue;
                }
                check(units == (count <= 64 ? count : count - 64), L"the open text", count);
                Text wanted;
                for (size_t i = 0; i < count; i += 2) wanted += count > 64 && i < 64 ? sent : pair;
                check(host.store.text == wanted, L"the text", count);
            }
            if (release == Release::Refused) check(host.refused > 0, L"the application refuses", 70);
            host.Press(VK_RETURN);
            CConfig::SetDoHanConvert(convert);
            Assert::IsTrue(failures.empty(), failures.c_str());
        }

        TEST_METHOD(FullBufferSendsTheFirstPart)
        {
            for (const bool two : modes)
            {
                Host host;
                host.Mode(two);
                FillTheBuffer(host, two ? L"atlg" : L"at lg ", L"你好", L"你好", Release::FirstPart);
            }
        }
        TEST_METHOD(RefusedShiftKeepsTheTextUntil64)
        {
            for (const bool two : modes)
            {
                Host host;
                host.Mode(two);
                FillTheBuffer(host, two ? L"atlg" : L"at lg ", L"你好", L"你好", Release::Refused);
            }
        }
        TEST_METHOD(ConversionKeepsTheTextUntil64)
        {
            for (const bool two : modes)
            {
                Host host;
                host.Mode(two);
                FillTheBuffer(host, two ? L"atlg" : L"at lg ", L"你好", L"你好", Release::Converted);
            }
        }

        // Type three characters at each place of a full buffer. The document must be the same as in a plain text editor. The test sets
        // the size of the first phrase. All characters are locked, so a new character does not change the other characters.
        static void ActsAsAPlainEditor(size_t size, const std::vector<size_t>& phrases)
        {
            Text failures;
            for (const bool two : modes)
                for (const bool refused : {false, true})
                {
                    size_t kept = 0, sent = 0;
                    Host host;
                    host.Mode(two);
                    const auto type = [&](const wchar_t* keys) { refused ? host.TypeWithFixedStart(keys) : host.Type(keys); };
                    for (const size_t phrase : phrases)
                    {
                        std::vector<size_t> places;
                        for (size_t i = two ? 0 : 1; i <= size; ++i)
                            if (size == 8 || i < 2 || i == phrase - 1 || i == phrase || i == phrase + 1 || i == size) places.push_back(i);
                        for (const size_t place : places)
                        {
                            CConfig::SetSmartBufferMode(3);
                            const size_t start = host.store.text.size();
                            for (size_t i = 0; i < size; i += 2) type(two ? L"atlg" : L"at lg ");
                            auto& buffer = host.ime->_smart;
                            const bool full = buffer.units.size() == size;
                            Text wanted = host.store.text;
                            host.Press(VK_HOME);
                            for (size_t i = two ? 0 : 1; i < place; ++i) host.Press(VK_RIGHT);
                            const bool there = host.store.first == LONG(start + place);
                            CConfig::SetSmartBufferMode(0);
                            const auto next = [&] {
                                buffer.learningBlocked = true;
                                buffer.graph.reset();
                                for (size_t i = 0; i < buffer.units.size(); ++i)
                                {
                                    buffer.units[i].locked = true;
                                    buffer.units[i].segmentEnd = i + 1 >= phrase;
                                }
                                const size_t before = buffer.units.size();
                                type(L"a ");
                                if (before >= 8) ++(buffer.units.size() > before ? kept : sent);
                            };
                            const auto check = [&](bool good, const wchar_t* name) {
                                if (!good) failures += Text(name) + (two ? L", two keys" : L", full codes") + (refused ? L", refused" : L"") + L", phrase " + std::to_wstring(phrase) +
                                    L", place " + std::to_wstring(place) + L", units " + std::to_wstring(buffer.units.size()) + L", caret " + std::to_wstring(host.store.first - LONG(start)) +
                                    L": " + host.store.text.substr(start) + L" / " + wanted.substr(start) + L"\n";
                            };
                            check(full && there, L"the start");
                            for (size_t i = 0; i < 3; ++i)
                            {
                                next();
                                wanted.insert(start + place + i, L"人");
                                check(host.store.text == wanted && host.store.first == LONG(start + place + i + 1), L"the document");
                                check(buffer.units.size() <= CConfig::SmartBufferMaximum + 1, L"the length");
                            }
                            // The insertion point leaves the first phrase. The next key sends the phrase if the application allows it.
                            host.Press(VK_END);
                            wanted.insert(host.store.first, L"人");
                            const size_t before = buffer.units.size();
                            next();
                            check(host.store.text == wanted, L"the document after End");
                            if (!refused && before >= 8 && phrase < before) check(buffer.units.size() <= before, L"the phrase goes out after End");
                            host.Press(VK_RETURN);
                            host.store.first = host.store.last = LONG(host.store.text.size());
                        }
                    }
                    if (!kept || (!sent && (size > 8 || !refused))) failures += L"The buffer kept " + std::to_wstring(kept) + L" times and sent " + std::to_wstring(sent) + L" times\n";
                }
            Assert::IsTrue(failures.empty(), failures.substr(0, 3000).c_str());
        }
        TEST_METHOD(FullBufferActsAsAPlainEditor) { ActsAsAPlainEditor(8, {1, 2, 3, 7, 8}); }
        TEST_METHOD(LongestBufferActsAsAPlainEditor) { ActsAsAPlainEditor(64, {1, 3, 64}); }

        // DIME cannot send the first phrase alone. At 64 characters, the new character goes to the insertion point. The next key sends all
        // text and keeps the insertion point.
        TEST_METHOD(LongestBufferKeepsTheInsertionPoint)
        {
            Text failures;
            for (const bool two : modes)
                for (const auto release : {Release::Refused, Release::Converted})
                {
                    Host host;
                    host.Mode(two);
                    const BOOL convert = CConfig::GetDoHanConvert();
                    CConfig::SetDoHanConvert(release == Release::Converted);
                    const auto type = [&](const wchar_t* keys) { release == Release::Refused ? host.TypeWithFixedStart(keys) : host.Type(keys); };
                    for (int i = 0; i < 32; ++i) type(two ? L"atlg" : L"at lg ");
                    const size_t full = host.ime->_smart.units.size();
                    host.Press(VK_HOME);
                    for (int i = 0; i < 5; ++i) host.Press(VK_RIGHT);
                    const LONG before = host.store.first;
                    type(L"a ");
                    const Text text = host.store.text;
                    const LONG place = host.store.first;
                    const size_t units = host.ime->_smart.units.size();
                    type(L"a ");
                    const Text value = host.Value();
                    const bool good = full == 64 && units == 65 && text.size() == 65 && place == before + 1 && text[before] == L'人' &&
                        host.ime->_smart.units.size() == 1 && host.store.text == Text(text).insert(place, value) && host.store.first == place + 1;
                    CConfig::SetDoHanConvert(convert);
                    if (!good) failures += Text(two ? L"二碼" : L"full codes") + L", release " + std::to_wstring(int(release)) + L", units " + std::to_wstring(full) + L" " +
                        std::to_wstring(units) + L" " + std::to_wstring(host.ime->_smart.units.size()) + L", place " + std::to_wstring(before) + L" " + std::to_wstring(place) +
                        L" " + std::to_wstring(host.store.first) + L"\n" + text + L"\n" + host.store.text + L"\n";
                }
            Assert::IsTrue(failures.empty(), failures.c_str());
        }

#ifdef DIME_TWO_CODE
        // The buffer is longer than the setting, and the cursor is in the text.
        TEST_METHOD(RefusedShiftKeepsTheInsertionPoint)
        {
            Host host;
            for (int i = 0; i < 6; ++i) host.TypeWithFixedStart(L"atlg");
            Assert::AreEqual(size_t(12), host.ime->_smart.units.size());
            for (int i = 0; i < 4; ++i) host.Press(VK_LEFT);
            Assert::AreEqual(size_t(8), host.Caret());
            host.TypeWithFixedStart(L"atlg");
            Assert::IsTrue(host.refused > 0);
            Assert::AreEqual(size_t(14), host.ime->_smart.units.size());
            Assert::AreEqual(size_t(10), host.Caret());
            Same(L"你好你好你好你好你好你好你好", host.store.text);
        }

        // Section 2.1 and test 1 of section 6.
        TEST_METHOD(TwoKeysMakeOneCharacter)
        {
            Host host;
            Assert::IsTrue(host.Type(L"a"));
            Assert::AreEqual(L'a', host.Open());
            Assert::IsTrue(host.Value().empty() && host.Composing() && !host.store.text.empty());
            host.Type(L"t");
            Same(L"你", host.Value());
            Assert::AreEqual(L'\0', host.Open());
            host.Type(L"l");
            Assert::AreEqual(L'l', host.Open());
            Same(L"你", host.Value());
            host.Type(L"g");
            Same(L"你好", host.Value());
            Same(L"你好", host.store.text);
            Assert::IsTrue(host.Composing());
            Assert::IsTrue(host.Press(VK_RETURN));
            Same(L"你好", host.store.text);
            Assert::IsFalse(host.Composing());
            Assert::IsTrue(host.passed.empty());
            Assert::AreEqual(1, host.engine->TwoCode().Source(), L"The rows must come from lime.db");
        }

        // Test 2 of section 6.
        TEST_METHOD(OneKeyAndSpaceMakeOneCharacter)
        {
            Host host;
            host.Type(L"a ");
            Same(L"人", host.Value());
            host.Type(L"t");
            Assert::AreEqual(L't', host.Open());
            Same(L"人", host.Value());
        }

        // Test 3 of section 6, and Space of section 2.2.
        TEST_METHOD(SpaceAddsABlank)
        {
            Host host;
            Assert::IsFalse(host.Type(L" "));
            Same(L" ", host.passed);
            Assert::IsFalse(host.Composing());
            host.Type(L"atlg ");
            Same(L"你好 ", host.Value());
            host.Press(VK_RETURN);
            Same(L"你好 ", host.store.text);
            Assert::IsFalse(host.Press(VK_RETURN));
        }

        // Test 4 of section 6. An open code stays, and the list takes no keys.
        TEST_METHOD(OpenCodeOnlyGivesASound)
        {
            Host host;
            host.Type(L"atlga");
            const Text shown = host.store.text;
            Assert::IsTrue(host.Visible());
            for (UINT key : {VK_RETURN, VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_HOME, VK_END, VK_DELETE, VK_PRIOR, VK_NEXT, VK_INSERT, VK_NUMPAD1, VK_ADD})
            {
                Assert::IsTrue(host.Press(key));
                Assert::IsTrue(host.action == Kind::Beep, std::to_wstring(key).c_str());
            }
            for (const wchar_t* key = L"'[]-\\\"{}_|!<A="; *key; ++key)
            {
                const wchar_t text[] = {*key, 0};
                Assert::IsTrue(host.Type(text));
                Assert::IsTrue(host.action == Kind::Beep, text);
            }
            Assert::IsTrue(host.Press(VK_TAB) && host.action == Kind::Nothing);
            Assert::AreEqual(L'a', host.Open());
            Same(L"你好", host.Value());
            Same(shown.c_str(), host.store.text);
            Assert::IsTrue(host.Composing() && host.Visible() && host.passed.empty());
            Assert::IsTrue(host.Page().size() == 0 || host.Visible());
        }

        TEST_METHOD(EscapeAndBackspaceRemoveTheOpenCode)
        {
            Host host;
            host.Type(L"at");
            for (UINT key : {VK_ESCAPE, VK_BACK})
            {
                host.Type(L"l");
                Assert::IsTrue(host.Press(key));
                Assert::AreEqual(L'\0', host.Open());
                Same(L"你", host.Value());
                Same(L"你", host.store.text);
            }
            // Without an open code, Esc keeps the text.
            Assert::IsTrue(host.Press(VK_ESCAPE));
            Same(L"你", host.Value());
            host.Clear();
            host.Type(L"l");
            host.Press(VK_BACK);
            Assert::IsTrue(!host.Composing() && host.store.text.empty());
            Assert::IsTrue(!host.Press(VK_ESCAPE) && !host.Press(VK_BACK) && !host.Press(VK_DELETE) && !host.Press(VK_TAB));
        }

        TEST_METHOD(CodeWithoutCharacterIsCleared)
        {
            Host host;
            const BOOL clear = CConfig::GetClearOnBeep();
            for (BOOL setting : {FALSE, TRUE})
            {
                CConfig::SetClearOnBeep(setting); // This setting has no effect on the mode.
                Assert::IsTrue(host.engine->TwoCode().Find(L"=a").empty());
                host.Type(L"at=a");
                Assert::AreEqual(L'\0', host.Open());
                Same(L"你", host.Value());
                Same(L"你", host.store.text);
                host.Clear();
                host.Type(L"=a");
                Assert::IsTrue(!host.Composing() && host.store.text.empty());
            }
            CConfig::SetClearOnBeep(clear);
        }

        TEST_METHOD(CapitalsAndPrintedKeys)
        {
            Host host;
            for (const wchar_t* key : {L"!", L"<", L"?", L"*", L":"}) Assert::IsFalse(host.Type(key), key);
            Same(L"!<?*:", host.passed);
            Assert::IsFalse(host.Composing());
            Assert::IsTrue(host.Type(L"A"));
            Same(L"A", host.Value());
            host.Type(L"!<?*:");
            Same(L"A!<?*:", host.Value());
            host.Press(VK_RETURN);
            Same(L"A!<?*:", host.store.text);
            // The full width setting applies to the typed characters.
            host.Clear();
            host.ime->_isFullShape = TRUE;
            host.Type(L"A! ");
            Same(L"Ａ！　", host.Value());
            host.Clear();
            host.ime->_isFullShape = FALSE;
        }

        // The cursor rules of section 2.2, and rule 2 of section 2.3.
        TEST_METHOD(ListBelongsToTheCharacterAtTheCursor)
        {
            Host host;
            host.Type(L"atlg");
            Assert::AreEqual(size_t(2), host.Caret());
            Assert::AreEqual(size_t(1), host.ime->_smart.target());
            Assert::IsTrue(host.Find(L"好") >= 0);
            host.Press(VK_LEFT);
            Assert::AreEqual(size_t(1), host.Caret());
            Assert::AreEqual(size_t(1), host.ime->_smart.target());
            host.Press(VK_LEFT);
            Assert::AreEqual(size_t(0), host.Caret());
            Assert::AreEqual(size_t(0), host.ime->_smart.target());
            Assert::IsTrue(host.Find(L"你") >= 0);
            Assert::AreEqual(0L, host.store.first);
            host.Press(VK_LEFT);
            Assert::AreEqual(size_t(0), host.Caret());
            host.Press(VK_RIGHT);
            Assert::AreEqual(size_t(1), host.Caret());
            Assert::AreEqual(1L, host.store.first);
            host.Press(VK_HOME);
            Assert::AreEqual(size_t(0), host.Caret());
            host.Press(VK_END);
            Assert::AreEqual(size_t(2), host.Caret());
            // A new character goes to the cursor.
            host.Press(VK_HOME);
            host.Type(L"a ");
            Same(L"人你好", host.Value());
            Assert::AreEqual(size_t(1), host.Caret());
            Same(L"人你好", host.store.text);
        }

        TEST_METHOD(BackspaceAndDeleteAtTheCursor)
        {
            Host host;
            host.Type(L"a atlg");
            Same(L"人你好", host.Value());
            Assert::IsTrue(host.Press(VK_DELETE)); // At the end, no character is after the cursor.
            Same(L"人你好", host.Value());
            host.Press(VK_LEFT);
            host.Press(VK_BACK);
            Same(L"人好", host.Value());
            Assert::AreEqual(size_t(1), host.Caret());
            host.Press(VK_HOME);
            Assert::IsTrue(host.Press(VK_BACK));
            Same(L"人好", host.Value());
            host.Press(VK_DELETE);
            Same(L"好", host.Value());
            Same(L"好", host.store.text);
            Assert::AreEqual(size_t(0), host.Caret());
            host.Press(VK_DELETE);
            Assert::IsTrue(!host.Composing() && host.store.text.empty());
        }

        TEST_METHOD(TabSetsAPhraseBoundary)
        {
            Host host;
            host.Type((host.Code(L"大") + host.Code(L"家")).c_str());
            Same(L"大家", host.Value());
            host.Press(VK_LEFT);
            Assert::AreEqual(0, host.Find(L"大家"));
            Assert::IsTrue(host.Press(VK_TAB));
            Assert::IsTrue(host.ime->_smart.units[0].boundary);
            Assert::AreEqual(-1, host.Find(L"大家"));
            Assert::IsTrue(host.Find(L"家") >= 0);
            host.Press(VK_TAB);
            Assert::IsFalse(host.ime->_smart.units[0].boundary);
            Assert::AreEqual(0, host.Find(L"大家"));
        }

        // Section 2.3: the visible list, its order, and the selection keys.
        TEST_METHOD(ListIsVisibleAndSelects)
        {
            Host host;
            host.Type((host.Code(L"大") + host.Code(L"家")).c_str());
            Assert::IsTrue(host.Visible());
            auto page = host.Page();
            Assert::IsTrue(page.size() > 1 && page.size() <= 10);
            Same(L"大家", page[0]); // A phrase is before the characters.
            host.Type(L"'");
            Same(L"大家", host.Value());
            Assert::IsTrue(host.ime->_smart.units[0].locked && host.ime->_smart.units[1].locked);
            for (size_t i = 1; i < page.size(); ++i) Assert::IsTrue(page[i].size() <= page[i-1].size());
            host.Clear();
            for (size_t i = 0; i < wcslen(keys); ++i)
            {
                host.Type(L"at"); // This code has more than ten characters.
                page = host.Page();
                if (i >= page.size()) { host.Clear(); continue; }
                const wchar_t key[] = {keys[i], 0};
                Assert::IsTrue(host.Type(key));
                Same(page[i].c_str(), host.Value(), key);
                Assert::IsTrue(host.ime->_smart.units[0].locked);
                Assert::IsTrue(host.Visible());
                host.Clear();
            }
            // The digits of the keypad also select. A digit of the main keyboard is a code key.
            host.Type(L"at");
            page = host.Page();
            host.Press(VK_NUMPAD2);
            Same(page[1].c_str(), host.Value());
            host.Type(L"2");
            Assert::AreEqual(L'2', host.Open());
        }

        // A click in the list sends the same notification as the candidate window.
        TEST_METHOD(MouseSelects)
        {
            Host host;
            const auto click = [&](UINT index) {
                host.ime->_pUIPresenter->_SetCandidateSelection(index, FALSE);
                host.ime->_pUIPresenter->Finalize();
            };
            host.Type(L"at");
            const auto page = host.Page();
            click(2);
            Same(page[2].c_str(), host.Value());
            Same(page[2].c_str(), host.store.text);
            Assert::IsTrue(host.Composing() && host.Visible() && host.passed.empty());
            // With an open code, the list takes no click.
            host.Type(L"l");
            click(1);
            Same(page[2].c_str(), host.Value());
            Assert::AreEqual(L'l', host.Open());
            host.Type(L"g");
            Assert::AreEqual(size_t(2), host.Value().size());
        }

        // A selection keeps the insertion point. A phrase that does not start the text gets two boundaries.
        TEST_METHOD(SelectionKeepsTheInsertionPoint)
        {
            Host host;
            const Text phrase = host.Code(L"大") + host.Code(L"家");
            host.Type((L"a " + phrase + L"at").c_str());
            Same(L"人大家你", host.Value());
            host.Press(VK_HOME);
            host.Press(VK_RIGHT);
            const int index = host.Find(L"大家");
            Assert::IsTrue(index >= 0);
            const wchar_t select[] = {keys[index], 0};
            host.Type(select);
            Same(L"人大家你", host.Value());
            Assert::AreEqual(size_t(1), host.Caret());
            Assert::AreEqual(1L, host.store.first);
            const auto& units = host.ime->_smart.units;
            Assert::IsTrue(units[0].boundary && !units[1].boundary && units[2].boundary && !units[3].boundary);
            Assert::IsTrue(units[1].locked && units[2].locked);
            // The list still belongs to the same character. A new character goes to the insertion point.
            Assert::AreEqual(size_t(1), host.ime->_smart.target());
            Assert::IsTrue(host.Find(L"大家") >= 0 && host.Find(L"人大") < 0); // 人 is outside the boundary.
            host.Type(L"at");
            Same(L"人你大家你", host.Value());
            Assert::AreEqual(size_t(2), host.Caret());

            // A phrase at the start of the text gets no boundary.
            host.Clear();
            host.Type((phrase + L"at").c_str());
            host.Press(VK_HOME);
            host.Type(L"'");
            Assert::AreEqual(size_t(0), host.Caret());
            for (const auto& unit : host.ime->_smart.units) Assert::IsFalse(unit.boundary);

            // One character gets no boundary.
            host.Clear();
            host.Type(L"a atlg");
            host.Press(VK_HOME);
            host.Press(VK_RIGHT);
            const auto page = host.Page();
            const auto one = std::find_if(page.begin(), page.end(), [](const Text& word) { return Smart::tail(word, 1) == word; });
            Assert::IsTrue(one != page.end());
            const wchar_t key[] = {keys[one - page.begin()], 0};
            host.Type(key);
            Assert::AreEqual(size_t(1), host.Caret());
            for (const auto& unit : host.ime->_smart.units) Assert::IsFalse(unit.boundary);
        }

        TEST_METHOD(SelectedCandidateStaysFixed)
        {
            Host host;
            host.Type(L"at");
            const auto page = host.Page();
            host.Type(L"[");
            const Text chosen = host.Value();
            Same(page[1].c_str(), chosen);
            host.Type(L"lg");
            Assert::IsTrue(host.Value().compare(0, chosen.size(), chosen) == 0);
            host.Press(VK_HOME);
            host.Press(VK_DELETE);
            Assert::AreEqual(size_t(1), host.Value().size());
        }

        TEST_METHOD(DownAndUpChangeThePage)
        {
            Host host;
            // Find a code with more than two pages.
            Text code;
            for (wchar_t a = L'a'; a <= L'z' && code.empty(); ++a)
                for (wchar_t b = L'a'; b <= L'z' && code.empty(); ++b)
                    if (host.engine->TwoCode().Find({a, b}).size() > 20) code = {a, b};
            Assert::IsFalse(code.empty());
            host.Type(code.c_str());
            while (host.ime->_pUIPresenter->_GetCandidateSelection() >= 10) host.Press(VK_UP); // The list opens at the selected character.
            const auto first = host.Page();
            Assert::AreEqual(size_t(10), first.size());
            Assert::IsTrue(host.Press(VK_UP)); // The first page stays.
            Assert::IsTrue(first == host.Page());
            host.Press(VK_DOWN);
            const auto second = host.Page();
            Assert::IsTrue(second != first);
            // Ctrl, Shift and CapsLock keep the page.
            host.Press(VK_DOWN, true);
            host.Press(VK_DOWN, false, true);
            host.Press(VK_DOWN, false, false, true);
            Assert::IsTrue(second == host.Page());
            host.Press(VK_UP);
            Assert::IsTrue(first == host.Page());
            // The last page goes to the first page.
            UINT count = 0;
            host.ime->_pUIPresenter->GetCount(&count);
            for (UINT i = 0; i < (count + 9) / 10; ++i) host.Press(VK_DOWN);
            Assert::IsTrue(first == host.Page());
            // A selection key uses the visible page.
            host.Press(VK_DOWN);
            host.Type(L"'");
            Same(second[0].c_str(), host.Value());
        }

        // The list has the order of the table, so the character that DIME selected can be on a later page. The list opens on this page,
        // it marks the character, and the keys select the characters of this page.
        TEST_METHOD(ListOpensOnThePageOfTheSelectedCharacter)
        {
            for (const bool live : { true, false })
            {
                Host host(live);
                const auto open = [&](const Text& code) {
                    host.Clear();
                    host.Type(code.c_str());
                    if (!live) host.Press(VK_DOWN);
                };
                int later = 0;
                for (wchar_t a = L'a'; a <= L'z' && later < 3; ++a)
                    for (wchar_t b = L'a'; b <= L'z' && later < 3; ++b)
                    {
                        const Text code = { a, b };
                        const auto words = host.engine->TwoCode().Find(code);
                        if (words.size() <= 10) continue;
                        open(code);
                        const Text text = host.Value();
                        const size_t place = std::find(words.begin(), words.end(), text) - words.begin();
                        Assert::IsTrue(place < words.size(), code.c_str());
                        Assert::AreEqual(int(place), host.ime->_pUIPresenter->_GetCandidateSelection(), code.c_str());
                        const auto page = host.Page();
                        Assert::IsTrue(page == Words(words.begin() + place / 10 * 10, words.begin() + (std::min)(words.size(), place / 10 * 10 + 10)), code.c_str());
                        if (place < 10) continue;
                        ++later;
                        for (size_t i = 0; i < page.size(); ++i)
                        {
                            Rows(true); // The learning of the previous selection has no effect.
                            open(code);
                            Assert::IsTrue(page == host.Page(), code.c_str());
                            host.Press(UINT(i == 9 ? VK_NUMPAD0 : VK_NUMPAD1 + i));
                            Same(page[i].c_str(), host.Value(), (code + L" " + std::to_wstring(i)).c_str());
                        }
                        Rows(true);
                    }
                Assert::IsTrue(later > 0, L"No code has its selected character on a later page");
            }
        }

        TEST_METHOD(LastPageHasOnlyItsOwnKeys)
        {
            Host host;
            Text code;
            size_t rest = 0;
            for (wchar_t a = L'a'; a <= L'z' && code.empty(); ++a)
                for (wchar_t b = L'a'; b <= L'z' && code.empty(); ++b)
                {
                    const size_t count = host.engine->TwoCode().Find({a, b}).size();
                    if (count > 10 && count < 15) { code = {a, b}; rest = count - 10; }
                }
            Assert::IsFalse(code.empty());
            host.Type(code.c_str());
            if (host.ime->_pUIPresenter->_GetCandidateSelection() < 10) host.Press(VK_DOWN);
            Assert::AreEqual(rest, host.Page().size());
            // The list does not use this key, so it gives its mark.
            const Text before = host.Value();
            host.Type(L"|");
            Same((before + L"；").c_str(), host.Value());
        }

        // Section 2.3 with 即時選字 off.
        TEST_METHOD(HiddenListOpensWithDown)
        {
            Host host(false);
            host.Type(L"atlg");
            Same(L"你好", host.Value());
            Assert::IsFalse(host.Visible());
            Assert::IsTrue(host.Page().empty());
            // The keys give their marks while the list is closed.
            host.Type(L"[");
            Same(L"你好「", host.Value());
            Assert::IsTrue(host.Press(VK_DOWN)); // A mark has no list.
            Assert::IsFalse(host.Visible());
            host.Type(L"a");
            Assert::AreEqual(L'a', host.Open());
            host.Type(L"t");
            host.Press(VK_DOWN);
            Assert::IsTrue(host.Visible());
            const auto page = host.Page();
            const Text text = host.Value();
            for (const wchar_t* key : {L"a", L"A", L"!", L" ", L"="})
            {
                Assert::IsTrue(host.Type(key));
                Assert::IsTrue(host.action == Kind::Nothing, key);
            }
            Assert::IsTrue(host.Visible() && host.Open() == 0);
            Same(text.c_str(), host.Value());
            host.Press(VK_ESCAPE);
            Assert::IsFalse(host.Visible());
            Same(text.c_str(), host.Value());
            host.Press(VK_DOWN);
            Assert::IsTrue(page == host.Page());
            host.Type(L"2"); // A digit selects now.
            Same((L"你好「" + page[1]).c_str(), host.Value());
            Assert::IsFalse(host.Visible());
            host.Press(VK_RETURN);
            Same((L"你好「" + page[1]).c_str(), host.store.text);
        }

        // Section 2.4 and test 5 of section 6.
        TEST_METHOD(MarksByCodeAndByKey)
        {
            const wchar_t* marks[] = {L"，", L"「", L"」", L"。", L"：", L"、", L"（", L"）", L"？", L"；"};
            const wchar_t* codes[] = {L",m", L"rm", L"tm", L".m", L"=:", L"mm", L"wm", L"em", L"jm", L"dm"};
            for (bool live : {true, false})
            {
                Host host(live);
                for (int i = 0; i < 10; ++i)
                {
                    host.Type(codes[i]);
                    Same(marks[i], host.Value(), codes[i]);
                    host.Clear();
                    const wchar_t key[] = {keys[i], 0};
                    Assert::IsTrue(host.Type(key));
                    Same(marks[i], host.Value(), key);
                    host.Press(VK_RETURN);
                    Same(marks[i], host.store.text, key);
                    host.Clear();
                }
            }
            // The characters with the same code are after the mark.
            Host host;
            for (auto pair : {std::pair{L",m", L"犻"}, {L".m", L"旆"}, {L"mm", L"霈"}, {L"jm", L"肺"}})
            {
                host.Type(pair.first);
                Assert::IsTrue(host.Find(pair.second) > 0, pair.second);
                host.Clear();
            }
            host.Type(L"atlg");
            host.Type(L",m");
            host.Type(L"at");
            Same(L"你好，你", host.Value());
        }

        // Test 12 of section 6.
        TEST_METHOD(AddressKeySettingHasNoEffect)
        {
            for (BOOL article : {FALSE, TRUE})
            {
                Host host;
                CConfig::setDayiArticleMode(article);
                Assert::IsTrue(host.Type(L"["));
                Same(L"「", host.Value());
                host.Clear();
                CConfig::SetDayiTwoCode(FALSE);
                Assert::IsTrue(host.Type(L"["));
                Same(article ? L"。" : L"路", host.store.text);
            }
        }

        // Test 13 of section 6.
        TEST_METHOD(SymbolsMatchTheFullCodeMode)
        {
            Host host;
            unsigned found = 0;
            for (wchar_t key = L' '; key <= L'~'; ++key)
            {
                const Text code = {L'=', key};
                CDIMEArray<CCandidateListItem> list;
                host.engine->PurgeVirtualKey();
                host.engine->AddVirtualKey(L'=');
                host.engine->AddVirtualKey(key);
                host.engine->GetCandidateList(&list, FALSE, FALSE);
                Words wanted;
                for (UINT i = 0; i < list.Count(); ++i)
                {
                    const auto& item = list.GetAt(i)->_ItemString;
                    Text word(item.Get(), item.GetLength());
                    if (std::find(wanted.begin(), wanted.end(), word) == wanted.end()) wanted.push_back(word);
                }
                host.engine->PurgeVirtualKey();
                auto words = host.engine->TwoCode().Find(code);
                if (key == L':') Same(L"：", words.at(0)); // The fixed mark is first.
                else Assert::IsTrue(wanted == words, code.c_str());
                found += !words.empty();
            }
            Assert::IsTrue(found > 20);
            host.Type(L"atlg=[");
            Assert::AreEqual(size_t(3), host.ime->_smart.units.size());
            Same(host.engine->TwoCode().Find(L"=[")[0].c_str(), host.ime->_smart.units[2].value());
        }

        // Test 10 of section 6.
        TEST_METHOD(EachCharacterAppearsOneTime)
        {
            Host host;
            const std::pair<const wchar_t*, const wchar_t*> pairs[] = {{L"at", L"你"}, {L"lg", L"好"}};
            for (const auto& pair : pairs)
            {
                const auto words = host.engine->TwoCode().Find(pair.first);
                Assert::AreEqual(1, int(std::count(words.begin(), words.end(), pair.second)), pair.second);
            }
        }

        // Test 11 of section 6. The memory table is the source of a process in an AppContainer.
        TEST_METHOD(DatabaseAndMemoryGiveTheSameCandidates)
        {
            Host host;
            CDayiTwoCode stored, memory;
            stored.SetSource(profile->Installed().c_str(), L"", 0x0404);
            memory.SetSource(profile->Installed().c_str(), L"", 0x0404);
            const Text letters = L",./;0123456789abcdefghijklmnopqrstuvwxyz";
            std::vector<std::pair<Text, Words>> rows;
            for (wchar_t a : letters)
            {
                rows.push_back({{a}, stored.Find({a})});
                for (wchar_t b : letters) rows.push_back({{a, b}, stored.Find({a, b})});
            }
            Assert::AreEqual(1, stored.Source());
            Variable missing(L"APPDATA", (profile->root / L"missing").wstring());
            using Clock = std::chrono::steady_clock;
            PROCESS_MEMORY_COUNTERS_EX before = {}, after = {};
            GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&before), sizeof(before));
            const auto start = Clock::now();
            memory.Find(L"at");
            const auto time = std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - start).count();
            GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&after), sizeof(after));
            size_t codes = 0;
            for (const auto& row : rows)
            {
                Assert::IsTrue(row.second == memory.Find(row.first), row.first.c_str());
                codes += !row.second.empty();
            }
            Assert::AreEqual(2, memory.Source());
            Assert::IsTrue(codes > 1500);
            Logger::WriteMessage((L"codes=" + std::to_wstring(codes) + L" memory table us=" + std::to_wstring(time) +
                L" private KB=" + std::to_wstring((long long(after.PrivateUsage) - long long(before.PrivateUsage)) / 1024) + L"\n").c_str());
        }

        // A Dayi.cin of the user does not change the mode.
        TEST_METHOD(CustomTableHasNoEffect)
        {
            Host host;
            const fs::path path = profile->root / L"Dayi.cin";
            {
                std::ofstream file(path, std::ios::binary);
                const Text content = L"\xfeff%chardef begin\r\nat\t甲\r\n=[\t乙\r\n%chardef end\r\n";
                file.write(reinterpret_cast<const char*>(content.data()), content.size() * sizeof(wchar_t));
            }
            CFile table;
            Assert::IsTrue(!!table.CreateFile(path.c_str(), GENERIC_READ, OPEN_EXISTING, FILE_SHARE_READ));
            CTableDictionaryEngine custom(0x0404, &table, DICTIONARY_TYPE::CIN_DICTIONARY);
            custom.ParseConfig(IME_MODE::IME_MODE_DAYI);
            auto*& slot = host.engine->_pTableDictionaryEngine[UINT(IME_MODE::IME_MODE_DAYI)];
            const auto words = host.engine->TwoCode().Find(L"at"), symbols = host.engine->TwoCode().Find(L"=[");
            auto* saved = slot;
            slot = &custom;
            const auto withCustom = host.engine->TwoCode().Find(L"at"), withSymbols = host.engine->TwoCode().Find(L"=[");
            slot = saved;
            Assert::IsTrue(words == withCustom && symbols == withSymbols);
            Assert::IsTrue(std::find(words.begin(), words.end(), L"甲") == words.end());
        }

        // The Big5 setting of Dayi also applies here.
        TEST_METHOD(Big5SettingFiltersTheCandidates)
        {
            Host host;
            const BOOL saved = CConfig::GetBig5Filter();
            bool fewer = false;
            for (const wchar_t* code : {L"at", L"lg", L"jm", L"=["})
            {
                CConfig::SetBig5Filter(FALSE);
                const auto all = host.engine->TwoCode().Find(code);
                CConfig::SetBig5Filter(TRUE);
                const auto some = host.engine->TwoCode().Find(code);
                fewer |= some.size() < all.size();
                for (const auto& word : some) Assert::IsTrue(std::find(all.begin(), all.end(), word) != all.end());
            }
            CConfig::SetBig5Filter(saved);
            Assert::IsTrue(fewer);
        }

        // Scoring uses the text before the insertion point and the choices of the user.
        TEST_METHOD(SelectionIsLearnedAtOnce)
        {
            Host host;
            host.Type(L"atat");
            const auto page = host.Page();
            Assert::IsTrue(page.size() > 2);
            host.Type(L"[");
            const Text first = page[1], second = page[2];
            SameRows({L"@#e/at=" + first + L":1"});
            // A new selection for the same character replaces the row.
            host.Type(L"'");
            const Text last = host.ime->_smart.units[1].value();
            Assert::IsTrue(last != first);
            SameRows({L"@#e/at=" + last + L":1"});
            // The text is not sent, and the selection stays learned.
            host.Press(VK_BACK);
            host.Press(VK_BACK);
            Assert::IsFalse(host.Composing());
            SameRows({L"@#e/at=" + last + L":1"});
        }

        // A restore changes the generation of the data. A text that started before it teaches nothing.
        TEST_METHOD(RestoreStopsLearningOfTheOpenText)
        {
            Host host;
            host.Type(L"atat");
            Smart::Sql api;
            sqlite3* db = nullptr;
            Assert::AreEqual(SQLITE_OK, api.open_v2(profile->Lime().u8string().c_str(), &db, SQLITE_OPEN_READWRITE, nullptr));
            Assert::AreEqual(SQLITE_OK, api.exec(db, "INSERT INTO metadata(key,value) VALUES('generation',1) ON CONFLICT(key) DO UPDATE SET value=value+1", nullptr, nullptr, nullptr));
            api.close(db);
            host.Type(L"[");
            host.Press(VK_RETURN);
            Assert::IsFalse(host.Composing());
            SameRows({});
            // The next text reads the new data and teaches again.
            host.Clear();
            host.Type(L"atat");
            const Text chosen = host.Page()[1];
            host.Type(L"[");
            SameRows({L"@#e/at=" + chosen + L":1"});
        }

        TEST_METHOD(EnterLearnsTheTextWithoutASelection)
        {
            Host host;
            host.Type((host.Code(L"大") + host.Code(L"家")).c_str());
            const auto& units = host.ime->_smart.units;
            const Text codes = units[0].key + L" " + units[1].key;
            host.Type(L",mat");
            Same(L"大家，你", host.Value());
            SameRows({});
            host.Press(VK_RETURN);
            SameRows({L"+" + codes + L"=大家:1", L"+#e/at=你:1"});
            // Text that Windows ends without Enter is not learned.
            Rows(true);
            host.Type(L"at");
            host.Clear();
            SameRows({});
            // The selected part has its own rows. The other part has the rows of Enter.
            host.Type(L"at,mlg");
            host.Press(VK_HOME);
            const Text chosen = host.Page().at(1);
            host.Type(L"[");
            host.Press(VK_RETURN);
            SameRows({L"@#e/at=" + chosen + L":1", L"+#e/lg=好:1"});
        }

        // One Enter with a wrong guess does not prevent the correction by one selection.
        TEST_METHOD(OneSelectionCorrectsSentText)
        {
            for (int sent : {0, 1, 5})
            {
                Host host;
                for (int i = 0; i < sent; ++i)
                {
                    host.Type(L"atlg");
                    Same(L"你好", host.Value());
                    host.Press(VK_RETURN);
                }
                Rows();
                host.Clear();
                host.Type(L"atlg");
                Same(L"你好", host.Value());
                host.Press(VK_HOME);
                // The first other character for this code
                const auto page = host.Page();
                const auto other = std::find_if(page.begin(), page.end(), [](const Text& word) { return Smart::tail(word, 1) == word && word != L"你"; });
                Assert::IsTrue(other != page.end());
                const Text wanted = *other + L"好";
                const wchar_t key[] = {keys[other - page.begin()], 0};
                host.Type(key);
                Same(wanted.c_str(), host.Value());
                host.Press(VK_RETURN);
                Rows();
                host.Clear();
                host.Type(L"atlg");
                Same(wanted.c_str(), host.Value(), std::to_wstring(sent).c_str());
            }
        }

        // The process can end directly after these events. The last selection is in the database then.
        TEST_METHOD(TheLastSelectionIsWrittenBeforeTheEnd)
        {
            // A busy PC can write later than the limit, so the test tries three times.
            for (const bool focus : { false, true })
            for (int round = 0; ; ++round)
            {
                NextWordHost host(1);
                host.Type(L"hqi 1");
                Rows();
                Smart::Sql api;
                sqlite3* db = nullptr;
                Assert::AreEqual(SQLITE_OK, api.open_v2(profile->Lime().u8string().c_str(), &db, SQLITE_OPEN_READWRITE, nullptr));
                // Other programs can read, but DIME waits for its turn to write.
                Assert::AreEqual(SQLITE_OK, api.exec(db, "BEGIN IMMEDIATE", nullptr, nullptr, nullptr));
                host.Type(L"oan vnd ");
                std::thread other([&] { Sleep(60); api.exec(db, "ROLLBACK", nullptr, nullptr, nullptr); });
                const ULONGLONG start = GetTickCount64();
                if (focus) host.ime->OnKillThreadFocus();
                else
                {
                    // Deactivate deletes the engine and releases the manager.
                    host.engine.release();
                    host.manager.p->AddRef();
                    host.ime->Deactivate();
                }
                const ULONGLONG time = GetTickCount64() - start;
                const bool written = !Smart::LearningQueue::get().open;
                other.join();
                const auto rows = written ? Rows(false, false) : std::vector<Text>{};
                Smart::LearningQueue::get().wait();
                const auto all = Rows();
                api.close(db);
                Logger::WriteMessage((L"wait ms=" + std::to_wstring(time) + L" rows=" + std::to_wstring(rows.size()) + L"\n").c_str());
                Assert::IsFalse(all.empty(), L"The test must learn");
                if (round < 2 && (rows.size() != all.size() || time >= 400)) { Rows(true); continue; }
                Assert::AreEqual(all.size(), rows.size(), focus ? L"focus" : L"deactivation");
                Assert::IsTrue(time < 400, std::to_wstring(time).c_str());
                break;
            }
        }

#ifndef _DEBUG
        // An allocation error at any place. No exception goes through COM to the application, and the text does not stay open.
        // In a debug build, the containers of the C++ library allocate in functions that cannot report an error.
        TEST_METHOD(AnAllocationErrorDoesNotLeaveDime)
        {
            const std::pair<const wchar_t*, std::function<void(Host&)>> events[] = {
                { L"end", [](Host& host) { host.ime->_EndComposition(host.context); } },
                { L"commit", [](Host& host) { host.ime->_EndComposition(host.context, true); } },
                { L"application", [](Host& host) { CComQIPtr<ITfContextOwnerCompositionServices> services(host.context); services->TerminateComposition(nullptr); } },
                { L"Enter", [](Host& host) { BOOL eaten = FALSE; host.ime->OnKeyDown(host.context, VK_RETURN, 1, &eaten); } },
            };
            for (const auto& event : events)
            {
                CangjieHost host(2);
                int number = 0, escaped = 0, open = 0;
                for (bool failed = true; failed && number < 2000; ++number)
                {
                    host.Clear();
                    host.Type(L"hqi oan ");
                    Assert::IsTrue(host.Composing(), (event.first + std::to_wstring(number)).c_str());
                    failingAllocation = number;
                    try { event.second(host); }
                    catch (...) { ++escaped; }
                    failed = failingAllocation < 0;
                    failingAllocation = -1;
                    // The Enter key gives an error to the application, and the text stays. All other events end the text.
                    if (host.Composing() && wcscmp(event.first, L"Enter")) ++open;
                    host.Pump();
                }
                Logger::WriteMessage((Text(event.first) + L": allocations=" + std::to_wstring(number - 1) + L" exceptions=" + std::to_wstring(escaped) + L" open=" + std::to_wstring(open) + L"\n").c_str());
                Assert::IsTrue(number > 1 && number < 2000, event.first);
                Assert::AreEqual(0, escaped, event.first);
                // Without the memory for the request to TSF, DIME can do nothing. The text stays open, and the next event ends it.
                Assert::IsTrue(open <= 1, event.first);
            }
        }
#endif

        // Another program keeps the database locked. The visible text goes out, and no key stops the application for long.
        TEST_METHOD(ALockedDatabaseStopsNoKeyForLong)
        {
            for (const int selection : { 0, 1, 2 })
            {
                CangjieHost host(selection);
                host.Type(L"hqi oan ");
                host.Press(VK_RETURN);
                Smart::LearningQueue::get().wait();
                ULONGLONG shortest = ULLONG_MAX;
                // On a busy PC a key can take longer, so the test tries three times.
                for (int round = 0; round < 3 && shortest > 250; ++round)
                {
                host.Clear();
                Smart::Sql api;
                sqlite3* db = nullptr;
                Assert::AreEqual(SQLITE_OK, api.open_v2(profile->Lime().u8string().c_str(), &db, SQLITE_OPEN_READWRITE, nullptr));
                Assert::AreEqual(SQLITE_OK, api.exec(db, "BEGIN EXCLUSIVE", nullptr, nullptr, nullptr));
                Smart::patience() = Smart::lastPatience() = true;
                ULONGLONG longest = 0;
                Text times;
                for (const UINT key : std::vector<UINT>{ 'H', 'Q', 'I', VK_SPACE, 'O', 'A', 'N', VK_SPACE, VK_RETURN })
                {
                    const ULONGLONG start = GetTickCount64();
                    host.Press(key);
                    const ULONGLONG time = GetTickCount64() - start;
                    longest = (std::max)(longest, time);
                    times += L" " + std::to_wstring(time);
                }
                const Text sent = host.store.text;
                api.exec(db, "COMMIT", nullptr, nullptr, nullptr);
                api.close(db);
                Smart::patience() = Smart::lastPatience() = true;
                Logger::WriteMessage((L"selection " + std::to_wstring(selection) + L" ms:" + times + L" text " + sent + L"\n").c_str());
                Assert::IsTrue(sent.size() >= 2 || selection != 2, sent.c_str());
                shortest = (std::min)(shortest, longest);
                }
                Assert::IsTrue(shortest <= 250, std::to_wstring(shortest).c_str());
            }
        }

        // Another process locks the database. The text has the order of the table, so DIME must not learn it.
        TEST_METHOD(UnreadTextIsNotLearned)
        {
            Host host;
            const auto lock = [](const char* sql) {
                static Smart::Sql api;
                static sqlite3* db = nullptr;
                if (!db) Assert::AreEqual(SQLITE_OK, api.open_v2(profile->Lime().u8string().c_str(), &db, SQLITE_OPEN_READWRITE, nullptr));
                Assert::AreEqual(SQLITE_OK, api.exec(db, sql, nullptr, nullptr, nullptr));
                if (strcmp(sql, "COMMIT") == 0) { api.close(db); db = nullptr; }
            };
            host.Type(L"at");
            lock("BEGIN EXCLUSIVE");
            host.Type(L"lg");
            const bool unread = host.ime->_smart.unread;
            host.Press(VK_RETURN);
            lock("COMMIT");
            const auto rows = Rows();
            Smart::patience() = Smart::lastPatience() = true;
            Assert::IsTrue(unread);
            Assert::AreEqual(size_t(2), host.store.text.size());
            Assert::IsTrue(rows.empty(), rows.empty() ? L"" : rows[0].c_str());
            // The same text after a successful read
            host.Clear();
            host.Type(L"atlg");
            host.Press(VK_RETURN);
            Assert::IsFalse(Rows().empty());
        }

#ifdef DIME_RUST_STORE
        // The database is locked for longer than one key waits. The selection of the user counts after the lock, exactly one time.
        TEST_METHOD(APickDuringALockIsLearned)
        {
            CangjieHost host(2);
            Rows(true);
            Smart::Sql api;
            sqlite3* db = nullptr;
            Assert::AreEqual(SQLITE_OK, api.open_v2(profile->Lime().u8string().c_str(), &db, SQLITE_OPEN_READWRITE, nullptr));
            const auto run = [&](const char* sql) { return api.exec(db, sql, nullptr, nullptr, nullptr) == SQLITE_OK; };
            const bool locked = run("BEGIN EXCLUSIVE");
            host.Type(L"a ");
            host.Press(VK_DOWN);
            UINT place = 0;
            while (place < host.Count() && host.At(place) != L"曰") ++place;
            const bool listed = place < host.Count();
            if (listed) host.Type(Text(1, wchar_t(L'0' + (place + 1) % 10)).c_str());
            const Text text = host.Value();
            host.Press(VK_RETURN);
            const Text sent = host.store.text;
            // Earlier the queue gave up after about 5 seconds.
            Sleep(6000);
            const bool unlocked = run("COMMIT");
            api.close(db);
            const auto rows = Rows();
            Smart::patience() = Smart::lastPatience() = true;
            Assert::IsTrue(locked && unlocked && listed);
            Same(L"曰", text);
            Same(L"曰", sent);
            Text all;
            for (const auto& row : rows) all += row + L"\n";
            Assert::AreEqual(ptrdiff_t(1), std::count(rows.begin(), rows.end(), L"@#c/a=曰:1"), all.c_str());
        }
#endif

        // The user opens a composition while the database is locked. DIME opens the database again before it sends the text.
        TEST_METHOD(LockedStartReadsBeforeTheTextIsSent)
        {
            Host host;
            Smart::Sql api;
            sqlite3* db = nullptr;
            Assert::AreEqual(SQLITE_OK, api.open_v2(profile->Lime().u8string().c_str(), &db, SQLITE_OPEN_READWRITE, nullptr));
            const auto run = [&](const char* sql) { return api.exec(db, sql, nullptr, nullptr, nullptr) == SQLITE_OK; };
            const bool locked = run("BEGIN EXCLUSIVE");
            host.Type(L"atlg");
            const bool unread = host.ime->_smart.unread;
            bool unlocked = false;
            std::thread other([&] { Sleep(30); unlocked = run("COMMIT"); });
            host.Press(VK_RETURN);
            other.join();
            api.close(db);
            Rows();
            Assert::IsTrue(locked && unread && unlocked);
            Same(L"你好", host.store.text);
        }

        // 智慧選字 uses a phrase that the user selected in 二碼模式. It does not use sent text.
        TEST_METHOD(SelectedPhraseIsForAllModes)
        {
            Host host;
            Words first;
            Text code;
            const auto full = [&](const Text& a) {
                host.Clear();
                CConfig::SetDayiTwoCode(FALSE);
                CConfig::SetPreselectCandidate(2);
                host.Type((a + L" lg ").c_str());
                const auto result = host.Value();
                first = host.ime->_smart.units.empty() ? Words() : host.ime->_smart.units[0].words;
                host.Clear();
                host.Mode(true);
                return result;
            };
            // Find a full code with two characters that 二碼模式 also gives for these keys.
            Text before, phrase;
            for (wchar_t a = L'a'; a <= L'z' && phrase.empty(); ++a)
                for (wchar_t b = L'a'; b <= L'z' && phrase.empty(); ++b)
                {
                    code = {a, b};
                    before = full(code);
                    if (before.size() != 2) continue;
                    const auto words = host.engine->TwoCode().Find(code);
                    for (const auto& word : first)
                        if (word.size() == 1 && Smart::tail(word, 1) == word && word[0] != before[0] &&
                            std::find(words.begin(), words.end(), word) != words.end()) { phrase = word + before[1]; break; }
                }
            Assert::IsFalse(phrase.empty());
            const Text typed = code + L"lg";
            // One selection must be sufficient: use the highest score that does not change the result.
            const auto score = [&](double value) {
                Smart::Sql api;
                sqlite3* db = nullptr;
                Assert::AreEqual(SQLITE_OK, api.open_v2(profile->Lime().u8string().c_str(), &db, SQLITE_OPEN_READWRITE, nullptr));
                const auto sql = "INSERT INTO ngram(context,word,basescore) VALUES('','" + fs::path(phrase).u8string() + "'," +
                    std::to_string(value) + ") ON CONFLICT(context,word) DO UPDATE SET basescore=excluded.basescore";
                Assert::AreEqual(SQLITE_OK, api.exec(db, sql.c_str(), nullptr, nullptr, nullptr));
                api.close(db);
            };
            double value = -9.5;
            for (score(value); full(code) == before && value < 0; score(value)) value += 0.5;
            value -= 0.5;
            score(value);
            Same(before.c_str(), full(code));
            Rows(true);

            // Text without a selection
            for (int i = 0; i < 5; ++i) { host.Clear(); host.Type(typed.c_str()); host.Press(VK_RETURN); }
            for (const auto& row : Rows()) Assert::AreEqual(size_t(0), row.find(L"+#e/"), row.c_str());
            Same(before.c_str(), full(code));
            Rows(true);

            // One selection of the phrase
            const auto select = [&](const Text& wanted) {
                host.Clear();
                host.Type(typed.c_str());
                host.Press(VK_HOME);
                int index = host.Find(wanted.c_str());
                for (int page = 0; index < 0 && page < 30; ++page)
                {
                    host.Press(VK_NEXT);
                    index = host.Find(wanted.c_str());
                }
                Assert::IsTrue(index >= 0, wanted.c_str());
                const wchar_t key[] = {keys[index], 0};
                host.Type(key);
                host.Press(VK_RETURN);
            };
            select(phrase);
            const Text own = L"#e/" + code + L" #e/lg=";
            SameRows({L"=" + phrase + L":1", L"@" + own + phrase + L":1"});
            Same(phrase.c_str(), full(code));
            host.Clear();
            host.Type(typed.c_str());
            Same(phrase.c_str(), host.Value());

            // A correction of one character replaces the phrase in 二碼模式. 智慧選字 keeps it.
            select({before[0]});
            const auto rows = Rows();
            Assert::AreEqual(1, int(std::count(rows.begin(), rows.end(), L"!" + own + phrase + L":1")));
            Assert::AreEqual(1, int(std::count(rows.begin(), rows.end(), L"=" + phrase + L":1")));
            host.Clear();
            host.Type(typed.c_str());
            Assert::AreEqual(before[0], host.Value()[0]);
            Same(phrase.c_str(), full(code));
        }

        // The rows of Enter have no effect on the full-code mode with 智慧選字, and it adds none.
        TEST_METHOD(SentTextIsOnlyForThisMode)
        {
            Host host;
            const auto full = [&] {
                CConfig::SetDayiTwoCode(FALSE);
                CConfig::SetPreselectCandidate(2);
                host.Clear();
                host.Type(L"at lg ");
                const auto result = host.Value();
                host.Press(VK_RETURN);
                CConfig::SetDayiTwoCode(TRUE);
                return result;
            };
            const auto before = full();
            Assert::AreEqual(size_t(2), before.size());
            SameRows({});
            for (int i = 0; i < 3; ++i) { host.Clear(); host.Type(L"atlg"); host.Press(VK_RETURN); }
            const auto rows = Rows();
            Assert::IsFalse(rows.empty());
            for (const auto& row : rows) Assert::AreEqual(size_t(0), row.find(L"+#e/"), row.c_str());
            Same(before.c_str(), full());
            SameRows(rows);
        }

        // The text can be longer than the setting. The first part goes to the application.
        TEST_METHOD(LongTextSendsTheFirstPart)
        {
            Host host;
            const int saved = CConfig::GetSmartBufferMode();
            CConfig::SetSmartBufferMode(0); // 8 characters
            Text wanted;
            for (int i = 0; i < 12; ++i)
            {
                host.Type(L"atlg");
                wanted += L"你好";
                Same(wanted.c_str(), host.store.text);
                Assert::IsTrue(host.ime->_smart.units.size() <= 9);
            }
            host.Press(VK_RETURN);
            CConfig::SetSmartBufferMode(saved);
            Same(wanted.c_str(), host.store.text);
        }

        // The keys with Ctrl belong to the application. The keypad operators are text.
        TEST_METHOD(ControlKeysAndKeypad)
        {
            Host host;
            Assert::IsFalse(host.Press('A', false, true));
            Assert::IsFalse(host.Press(VK_NUMPAD1));
            Assert::IsFalse(host.Press(VK_SUBTRACT));
            Assert::IsFalse(host.Press(VK_SHIFT, true));
            Assert::IsFalse(host.Composing());
            host.Type(L"at");
            Assert::IsFalse(host.Press('C', false, true));
            // The key can move the focus, so the text ends before the application gets the key.
            Assert::IsFalse(host.Composing());
            Same(L"你", host.store.text);
            host.Type(L"at");
            Assert::IsTrue(host.Press(VK_SUBTRACT));
            Same(L"你-", host.Value());
            Assert::IsTrue(host.Press(VK_NUMPAD1)); // The mark has no list.
            Same(L"你-1", host.Value());
        }

        // Game mode has no text store. It keeps the full codes.
        TEST_METHOD(GameModeKeepsFullCodes)
        {
            Host host;
            Assert::IsTrue(host.ime->_UsesTwoKeys());
            host.ime->_isGameMode = TRUE;
            Assert::IsFalse(host.ime->_UsesTwoKeys());
            host.ime->_isGameMode = FALSE;
            CConfig::SetDayiTwoCode(FALSE);
            Assert::IsFalse(host.ime->_UsesTwoKeys());
            for (auto mode : {IME_MODE::IME_MODE_ARRAY, IME_MODE::IME_MODE_PHONETIC, IME_MODE::IME_MODE_GENERIC, IME_MODE::IME_MODE_CANGJIE})
                Assert::IsFalse(CConfig::DayiTwoCodeMode(mode));
        }

        // The time of a key in the mode, and in the full-code mode with 智慧選字.
        TEST_METHOD(KeyTime)
        {
            Host host;
            CConfig::SetSmartBufferMode(2); // The earlier times are for a buffer of 32 characters.
            using Clock = std::chrono::steady_clock;
            auto measure = [&](const wchar_t* text, int rounds = 12) {
                std::vector<long long> times;
                for (int round = 0; round < rounds; ++round)
                {
                    for (const wchar_t* key = text; *key; ++key)
                    {
                        const wchar_t one[] = {*key, 0};
                        const auto start = Clock::now();
                        host.Type(one);
                        times.push_back(std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - start).count());
                    }
                    host.Clear();
                }
                std::sort(times.begin(), times.end());
                return L"median=" + std::to_wstring(times[times.size() / 2]) + L" p95=" + std::to_wstring(times[times.size() * 95 / 100]) +
                    L" max=" + std::to_wstring(times.back());
            };
            const auto two = measure(L"atlgatlgatlgatlgatlgatlgatlgatlg");
            // The parts of a key that converts, with 16 characters in the text.
            const auto part = [](auto work) {
                const auto start = Clock::now();
                for (int i = 0; i < 20; ++i) work();
                return std::to_wstring(std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - start).count() / 20);
            };
            host.Type(L"atlgatlgatlgatlgatlgatlgatlgatlg");
            auto& smart = host.ime->_smart;
            std::wstring parts = L"find=" + part([&] { host.engine->TwoCode().Find(L"at"); });
            parts += L" score=" + part([&] { Smart::rescore(smart); });
            Assert::IsNotNull(smart.model.get());
            parts += L" menu=" + part([&] {
                Assert::IsTrue(smart.model->beginRead());
                Smart::Model::Read transaction{*smart.model};
                Smart::options(smart, *smart.model);
            });
            CDIMEArray<CCandidateListItem> list;
            for (const auto& word : smart.units[0].words) list.Append()->_ItemString.Set(word.c_str(), word.size());
            parts += L" list=" + part([&] {
                host.ime->_pUIPresenter->_ClearCandidateList();
                host.ime->_pUIPresenter->_SetCandidateText(&list, host.engine->TwoCode().SelectionKeys(), FALSE, 10);
                host.ime->_pUIPresenter->_SetCandidateSelection(0, FALSE);
                host.ime->_pUIPresenter->RevealCandidates();
            });
            host.Clear();
            // The longest text, with the code that has the most characters.
            Text largest;
            size_t most = 0;
            for (wchar_t a = L'a'; a <= L'z'; ++a)
                for (wchar_t b = L'a'; b <= L'z'; ++b)
                    if (const size_t count = host.engine->TwoCode().Find({a, b}).size(); count > most) { most = count; largest = {a, b}; }
            Text longest;
            for (int i = 0; i < 40; ++i) longest += i % 2 ? L"at" : largest;
            Logger::WriteMessage((L"long text us: candidates=" + std::to_wstring(most) + L" " + measure(longest.c_str(), 1) + L"\n").c_str());
            Logger::WriteMessage((L"parts us: " + parts + L"\n").c_str());
            CConfig::SetDayiTwoCode(FALSE);
            CConfig::SetPreselectCandidate(2);
            const auto full = measure(L"at lg at lg at lg at lg at lg at lg at lg at lg ");
            Logger::WriteMessage((L"two-key us: " + two + L"\nfull-code us: " + full + L"\n").c_str());
        }

        // The time of a key with the longest lists of 注音: u4 has 924 rows, and the first key a has 7,953 rows with 打字時同步組字.
        TEST_METHOD(PhoneticKeyTime)
        {
            const TestFile phonetic(L"bpmf-ext.cin");
            for (const int scope : { 0, 2 })
                for (const int selection : { 0, 2 })
                    for (const bool live : { false, true })
                    {
                        if (live && selection == 2) continue; // 智慧選字 has no live list.
                        Host host(true, L"", false, IME_MODE::IME_MODE_PHONETIC, selection);
                        CConfig::SetCharsetScope(scope);
                        CConfig::SetPreselectCandidate(selection);
                        CConfig::SetAutoCompose(live);
                        CConfig::SetMakePhrase(FALSE);
                        CConfig::WriteConfig(IME_MODE::IME_MODE_PHONETIC, FALSE);
                        CConfig::LoadConfig(IME_MODE::IME_MODE_PHONETIC);
                        using Clock = std::chrono::steady_clock;
                        std::vector<std::pair<long long, Text>> times;
                        long long first = 0;
                        UINT most = 0;
                        for (int round = 0; round < 6; ++round)
                            for (const Text code : { L"u4", L"ru4", L"vu/6", L"a", L"xu4" })
                            {
                                host.Clear();
                                for (const wchar_t key : code)
                                {
                                    const wchar_t one[] = { key, 0 };
                                    const auto start = Clock::now();
                                    host.Type(one);
                                    times.emplace_back(std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - start).count(), code + L"/" + one);
                                    if (times.size() == 1) first = times[0].first;
                                    UINT count = 0;
                                    if (host.ime->_pUIPresenter) host.ime->_pUIPresenter->GetCount(&count);
                                    most = (std::max)(most, count);
                                }
                            }
                        std::sort(times.begin(), times.end());
                        Logger::WriteMessage((L"注音 scope " + std::to_wstring(scope) + L" selection " + std::to_wstring(selection) + (live ? L" live" : L"") + L" us: first=" +
                            std::to_wstring(first) + L" median=" + std::to_wstring(times[times.size() / 2].first) + L" p95=" + std::to_wstring(times[times.size() * 95 / 100].first) +
                            L" max=" + std::to_wstring(times.back().first) + L" at " + times.back().second + L", longest list " + std::to_wstring(most) + L"\n").c_str());
                    }
        }

        // 倉頡 with the installed table. The host is the same as for 大易.
        static constexpr IME_MODE cangjie = IME_MODE::IME_MODE_CANGJIE;
        struct CangjieHost : Host
        {
            explicit CangjieHost(int selection, IME_MODE input = cangjie) : Host(true, L"", false, input, selection) {}
            ~CangjieHost() { Scores(true); }
            // The rows that the user selected.
            static Text Scores(bool clear = false)
            {
                Smart::LearningQueue::get().wait();
                Smart::Sql api;
                sqlite3* db = nullptr;
                sqlite3_stmt* stmt = nullptr;
                Text result;
                if (api.open_v2(profile->Lime().u8string().c_str(), &db, SQLITE_OPEN_READWRITE, nullptr) == SQLITE_OK)
                {
                    // The selections of a list are in ngram. The context is the method and the code.
                    if (clear) api.exec(db, "DELETE FROM ngram WHERE context GLOB '@#cj/*'", nullptr, nullptr, nullptr);
                    if (api.prepare_v2(db, "SELECT substr(context,6)||word||userscore FROM ngram WHERE context GLOB '@#cj/*' AND userscore<>0 ORDER BY context,word", -1, &stmt, nullptr) == SQLITE_OK)
                        while (api.step(stmt) == SQLITE_ROW) result += Text(static_cast<const wchar_t*>(api.column_text16(stmt, 0))) + L" ";
                    api.finalize(stmt);
                }
                api.close(db);
                return result;
            }
            // The character at one place of the open list.
            Text At(UINT place)
            {
                CComBSTR word;
                return ime->_pUIPresenter && SUCCEEDED(ime->_pUIPresenter->GetString(place, &word)) && word ? Text(word, word.Length()) : Text();
            }
            UINT Count()
            {
                UINT count = 0;
                if (ime->_pUIPresenter) ime->_pUIPresenter->GetCount(&count);
                return count;
            }
        };

        TEST_METHOD(CangjieSpaceEndsTheCodeAndDigitsSelect)
        {
            CangjieHost host(0);
            // One candidate is sent at once.
            host.Type(L"yrmmr ");
            Same(L"語", host.store.text);
            Same(L"", CangjieHost::Scores());
            host.Clear();
            host.Type(L"a ");
            Same(L"日", host.At(0));
            Same(L"曰", host.At(1));
            host.Type(L"2");
            Same(L"曰", host.store.text);
            Same(L"", CangjieHost::Scores(), L"A selection does not change the table");
            host.Clear();
            host.Type(L"a ");
            Same(L"日", host.At(0));
        }

        TEST_METHOD(CangjieContinuedTypingIsNoSelection)
        {
            CangjieHost host(0);
            host.Type(L"a ");
            host.Type(L"ab ");
            Same(L"日", host.store.text.substr(0, 1));
            Same(L"", CangjieHost::Scores());
        }

        TEST_METHOD(CangjieWildcardListSelects)
        {
            CangjieHost host(0);
            host.Type(L"yrmm? ");
            const UINT count = host.Count();
            Assert::IsTrue(count > 1);
            UINT place = 0;
            while (place < count && host.At(place) != L"語") ++place;
            Assert::IsTrue(place < 10, L"語 is on the first page");
            const wchar_t key[] = {wchar_t(L'0' + (place + 1) % 10), 0};
            host.Type(key);
            Same(L"語", host.store.text);
            Same(L"", CangjieHost::Scores());
        }

        TEST_METHOD(CangjieExtendedCharacters)
        {
            for (const auto& row : { std::pair{L"aabbb ", L"𩩪"}, {L"aabrs ", L"𰖦"}, {L"aahaf ", L"𪂇"} })
            {
                CangjieHost host(0);
                host.Type(row.first);
                UINT place = 0;
                while (place < host.Count() && host.At(place) != row.second) ++place;
                if (host.Count())
                {
                    Assert::IsTrue(place < 10, row.first);
                    const wchar_t key[] = {wchar_t(L'0' + (place + 1) % 10), 0};
                    host.Type(key);
                }
                Same(row.second, host.store.text, row.first);
            }
        }

        // 智慧選字: Space ends a code, ↓ corrects a character, and Enter sends the text.
        TEST_METHOD(CangjieSmartSelection)
        {
            CangjieHost host(2);
            host.Type(L"hqi oan ");
            Same(L"我們", host.Value());
            Assert::IsTrue(host.Composing());
            host.Press(VK_RETURN);
            Same(L"我們", host.store.text);
            Same(L"", CangjieHost::Scores());
            for (const auto& row : Rows()) Assert::IsTrue(row.find(L"#d/") == Text::npos && row.find(L"#g/") == Text::npos, row.c_str());

            host.Clear();
            host.Type(L"a ");
            Same(L"日", host.Value());
            host.Press(VK_DOWN);
            UINT place = 0;
            while (place < host.Count() && host.At(place) != L"曰") ++place;
            Assert::IsTrue(place < host.Count(), L"The list has the other character");
            const wchar_t key[] = {wchar_t(L'0' + (place + 1) % 10), 0};
            host.Type(key);
            Same(L"曰", host.Value());
            host.Press(VK_RETURN);
            Same(L"曰", host.store.text);
            Same(L"", CangjieHost::Scores());
            const auto rows = Rows();
            Assert::IsTrue(std::any_of(rows.begin(), rows.end(), [](const Text& row) { return row.find(L"#c/a") != Text::npos; }), L"The key has the prefix of 倉頡");
        }

        // 行列 30 and 行列 40 have the code fjz, and 契 is in both lists. A correction in one must not clear the uses of the other.
        TEST_METHOD(ArrayTablesKeepTheirOwnSelections)
        {
            ArrayTables tables;
            for (const auto name : {L"Array.cin", L"Array40.cin"})
                fs::copy_file(InstallerDirectory() / name, tables.installed / name, fs::copy_options::overwrite_existing);
            std::vector<Text> rows;
            {
                Host host(true, L"", false, IME_MODE::IME_MODE_ARRAY);
                const auto select = [&](ARRAY_SCOPE scope, const wchar_t* wanted) {
                    CConfig::SetArrayScope(scope);
                    Assert::IsTrue(!!host.engine->SetupDictionaryFile(IME_MODE::IME_MODE_ARRAY, 0x0404));
                    host.engine->SetupKeystroke(IME_MODE::IME_MODE_ARRAY);
                    // The end keys must come from the table that is in use now.
                    Assert::IsTrue(host.engine->_pEndkey ==
                        host.engine->_pTableDictionaryEngine[(UINT)IME_MODE::IME_MODE_ARRAY]->GetEndkey());
                    host.engine->SetupCandidateListRange(IME_MODE::IME_MODE_ARRAY);
                    host.Type(L"fjz ");
                    host.Press(VK_DOWN);
                    UINT count = 0, place = 0;
                    if (host.ime->_pUIPresenter) host.ime->_pUIPresenter->GetCount(&count);
                    for (; place < count; ++place)
                    {
                        CComBSTR word;
                        if (SUCCEEDED(host.ime->_pUIPresenter->GetString(place, &word)) && word && !wcscmp(word, wanted)) break;
                    }
                    Assert::IsTrue(place < count, wanted);
                    // 行列 40 uses the digits in its codes. So its table has other selection keys.
                    const Text keys = scope == ARRAY_SCOPE::ARRAY40_BIG5 ? L"'[]-=\"{}_" : L"1234567890";
                    Assert::IsTrue(place < keys.size());
                    const wchar_t key[] = {keys[place], 0};
                    host.Type(key);
                    Same(wanted, host.Value());
                    host.Press(VK_RETURN);
                    Same(wanted, host.store.text);
                    host.Clear();
                };
                select(ARRAY_SCOPE::ARRAY30_UNICODE_EXT_A, L"契");
                select(ARRAY_SCOPE::ARRAY40_BIG5, L"抰");
                rows = Rows();
                CConfig::SetArrayScope(ARRAY_SCOPE::ARRAY30_UNICODE_EXT_A);
            }
            Text all;
            for (const auto& row : rows) all += row + L"\n";
            // The prefix of 行列 40 is the full name of the table. There, a correction has its own row, apart from the row of the list.
            for (const auto wanted : {L"@#a/fjz=契:1", L"@#array40/fjz #array40/=抰:1"})
                Assert::IsTrue(std::find(rows.begin(), rows.end(), wanted) != rows.end(), all.c_str());
            Assert::IsTrue(all.find(L"@#array40/fjz=") == Text::npos, all.c_str());
        }

        TEST_METHOD(CangjieFullBuffer)
        {
            for (const auto release : {Release::FirstPart, Release::Refused, Release::Converted})
            {
                CangjieHost host(2);
                FillTheBuffer(host, L"hqi oan ", L"我們", release == Release::Converted ? L"我们" : L"我們", release);
            }
        }

        // A private field uses the table and keeps no selection.
        TEST_METHOD(CangjiePrivateFieldDoesNotCount)
        {
            CangjieHost host(0);
            host.store.scopes = {IS_PRIVATE};
            host.Type(L"a 2");
            Same(L"曰", host.store.text);
            Same(L"", CangjieHost::Scores());
        }

        // 聯想字. docs/NEXT_WORDS.md describes the rules. 我 has the code hqi and is the first of two candidates. 們 (oan) and 好 (vnd) are
        // the only candidate of their code, so Space sends them.
        struct NextWordHost : CangjieHost
        {
            explicit NextWordHost(int selection, bool list = true, IME_MODE input = cangjie) : CangjieHost(selection, input)
            {
                CConfig::SetMakePhrase(list);
                CConfig::SetDoHanConvert(FALSE);
            }
            ~NextWordHost() { CConfig::SetMakePhrase(TRUE); CConfig::SetDoHanConvert(FALSE); }
            bool Suggests() const { return ime->_candidateMode == CANDIDATE_MODE::CANDIDATE_PHRASE; }
            Words Suggestions()
            {
                Words words;
                for (UINT i = 0; Suggests() && i < Count(); ++i) words.push_back(At(i));
                return words;
            }
            // The user typed the word this number of times after the other text. last is the number of characters of the last commit.
            static void Teach(const wchar_t* before, const wchar_t* word, int times, int last = 0)
            {
                Smart::Model model(profile->Lime().wstring());
                for (int i = 0; i < times; ++i) Assert::IsTrue(model.learnNext({before, word, last}, -1));
            }
            // DIME does not send this text. The user typed it in the English mode or pasted it.
            void AddByHand(const wchar_t* text)
            {
                const TS_TEXTCHANGE change = {LONG(store.text.size()), LONG(store.text.size()), LONG(store.text.size() + wcslen(text))};
                store.text += text;
                store.first = store.last = LONG(store.text.size());
                store.sink->OnTextChange(0, &change);
                store.sink->OnSelectionChange();
                Pump();
            }
            static size_t Place(const Words& words, const wchar_t* word) { return std::find(words.begin(), words.end(), word) - words.begin(); }
            static Text Join(const Words& words) { Text all; for (const auto& word : words) all += word + L" "; return all; }
        };

        TEST_METHOD(NextWordsLearnTypedText)
        {
            for (const int selection : {0, 1})
                for (const bool list : {true, false})
                {
                    NextWordHost host(selection, list);
                    host.Type(L"hqi 1");
                    Same(L"我", host.store.text);
                    Assert::AreEqual(list, host.Suggests());
                    if (list)
                    {
                        const auto words = host.Suggestions();
                        Assert::IsTrue(words.size() > 1000, L"The list has all texts that can follow 我");
                        Assert::IsTrue(NextWordHost::Place(words, L"們") < 10, NextWordHost::Join(words).c_str());
                    }
                    // The next code closes the list and selects nothing from it.
                    host.Type(L"oan vnd ");
                    Same(L"我們好", host.store.text);
                    // Without the list and without 聯想預選, nothing uses the pairs.
                    if (selection || list) SameRows({L"@>我=們:1", L"@>們=好:1", L"@>我們=好:1"});
                    else SameRows({});
                }
        }

        // 智慧選字 learns in its own way. It shows no list.
        TEST_METHOD(NextWordsAreNotForSmartSelection)
        {
            NextWordHost host(2);
            host.Type(L"hqi oan ");
            host.Press(VK_RETURN);
            Same(L"我們", host.store.text);
            Assert::IsFalse(host.Suggests());
            for (const auto& row : Rows()) Assert::IsTrue(row.find(L"@>") == Text::npos, row.c_str());
        }

        // The build of the supplied model can leave out a pair. The user teaches it as each other pair.
        TEST_METHOD(NextWordsLearnAPairThatTheModelDoesNotHave)
        {
            NextWordHost host(0);
            const auto words = [&] {
                std::vector<Smart::NextWord> found;
                Assert::IsTrue(host.ime->_FindNextWords({L"我", 1}, found));
                Words result;
                for (const auto& one : found) result.push_back(one.text);
                return result;
            };
            const auto before = words();
            Assert::AreEqual(before.size(), NextWordHost::Place(before, L"牫"), L"The model has no such pair");
            host.Type(L"hqi 1hqi 2");
            Same(L"我牫", host.store.text);
            SameRows({L"@>我=牫:1"});
            const auto once = words();
            const size_t first = NextWordHost::Place(once, L"牫");
            Assert::IsTrue(first > 0 && first < once.size(), std::to_wstring(first).c_str());
            NextWordHost::Teach(L"我", L"牫", 10);
            const size_t second = NextWordHost::Place(words(), L"牫");
            Assert::IsTrue(second < first, (std::to_wstring(first) + L" " + std::to_wstring(second)).c_str());
            NextWordHost::Teach(L"我", L"牫", 500);
            host.Clear();
            host.Type(L"hqi 1");
            Same(L"牫", host.At(0));
            // The list of the input method keeps the order of the table.
            host.Clear();
            host.ime->_DeleteCandidateList(TRUE, host.context);
            host.Type(L"hqi ");
            Same(L"我", host.At(0));
            Same(L"牫", host.At(1));
        }

        // 聯想預選 marks the best candidate. No candidate moves.
        TEST_METHOD(NextWordsMoveOnlyTheMark)
        {
            NextWordHost host(1);
            const auto marked = [&] {
                host.Clear();
                host.Type(L"vnd a ");
                Same(L"日", host.At(0));
                Same(L"曰", host.At(1));
                const auto place = host.ime->_pUIPresenter->_GetCandidateSelection();
                host.ime->_HandleCancel(1, host.context);
                host.ime->_DeleteCandidateList(TRUE, host.context);
                return int(place);
            };
            Assert::AreEqual(0, marked());
            NextWordHost::Teach(L"好", L"曰", 30);
            Assert::AreEqual(1, marked());
            NextWordHost::Teach(L"好", L"日", 300);
            Assert::AreEqual(0, marked());
        }

        TEST_METHOD(NextWordsLearnAPick)
        {
            // The mouse and Enter use another way than the selection keys.
            for (const bool enter : {true, false})
                for (const UINT place : {0u, 1u, 3u})
                {
                    NextWordHost host(0);
                    host.Type(L"hqi 1");
                    const Text word = host.At(place);
                    Assert::IsTrue(host.Suggests() && host.ime->_nextWords.list[place].text == word);
                    const int kind = host.ime->_nextWords.list[place].kind;
                    if (enter) PickPlace(host, place);
                    else host.Press('1' + place, true);
                    Same((L"我" + word).c_str(), host.store.text);
                    // The first text is already the best, so this pick teaches nothing.
                    if (!place) SameRows({});
                    else SameRows({kind & LimeStore::NextFollowing ? L"我=" + word + L":1" : L"=我" + word + L":1"});
                }
        }

        // A related phrase of LIME can hold a line break. The insertion point must be after the text, also if the application
        // stores CR+LF as one unit.
        TEST_METHOD(ANextWordWithALineBreakKeepsTheInsertionPointAfterIt)
        {
            for (const auto lines : {Store::Lines::Kept, Store::Lines::OneUnit, Store::Lines::OneUnitWithSentLength})
                for (const wchar_t* after : {L"", L"後面的字"})
                {
                    NextWordHost host(0);
                    NextWordHost::Teach(L"我", L"第一行\r\n第二行", 20);
                    host.store.lines = lines;
                    host.store.text = after;
                    host.Type(L"hqi 1");
                    const size_t place = NextWordHost::Place(host.Suggestions(), L"第一行\r\n第二行");
                    Assert::IsTrue(place < 9, NextWordHost::Join(host.Suggestions()).c_str());
                    host.Press(UINT('1' + place), true);
                    const Text sent = lines == Store::Lines::Kept ? L"我第一行\r\n第二行" : L"我第一行\r第二行";
                    Same((sent + after).c_str(), host.store.text);
                    Assert::AreEqual(LONG(sent.size()), host.store.first);
                    Assert::AreEqual(LONG(sent.size()), host.store.last);
                    // The next character goes after the text, and DIME learns it as the word after this text. A typed pair counts after
                    // the last character and after the last two characters, see `uses::typed` in lime-core.
                    const auto learned = [] {
                        Text found;
                        for (const auto& row : Rows()) if (row.rfind(L"@>", 0) == 0 && row.find(L"=我:") != Text::npos) found += row + L"\n";
                        return found;
                    };
                    Same(L"", learned());
                    host.Type(L"hqi 1");
                    Same((sent + L"我" + after).c_str(), host.store.text);
                    const Text pairs = learned();
                    Assert::AreEqual(size_t(2), size_t(std::count(pairs.begin(), pairs.end(), L'\n')), pairs.c_str());
                    Assert::IsTrue(pairs.find(L"@>行=我:1\n") != Text::npos && pairs.find(L"@>二行=我:1\n") != Text::npos, pairs.c_str());
                    Rows(true);
                }
        }

        TEST_METHOD(NextWordsLearnNothingInAPrivateField)
        {
            for (const int selection : {0, 1})
                for (const InputScope scope : {IS_PRIVATE, IS_PASSWORD})
                {
                    NextWordHost host(selection);
                    host.store.scopes = {scope};
                    host.Type(L"hqi 1oan vnd ");
                    if (host.Suggests() && host.Count() > 1) PickPlace(host, 1);
                    SameRows({});
                }
        }

        // TSF gives these answers to the question about the input scope. DIME uses them in CDIME::_HasInputScope.
        TEST_METHOD(AnswersOfTheInputScope)
        {
            struct Question : CEditSessionBase
            {
                HRESULT property = E_PENDING, value = E_PENDING;
                VARTYPE type = 0;
                int answer = -1;
                Question(CDIME* service, ITfContext* context) : CEditSessionBase(service, context) {}
                STDMETHODIMP DoEditSession(TfEditCookie cookie) override
                {
                    TF_SELECTION selection = {};
                    ULONG count = 0;
                    _pContext->GetSelection(cookie, TF_DEFAULT_SELECTION, 1, &selection, &count);
                    CComPtr<ITfReadOnlyProperty> scope;
                    property = _pContext->GetAppProperty(GUID_PROP_INPUTSCOPE, &scope);
                    CComVariant data;
                    if (scope) value = scope->GetValue(cookie, selection.range, &data);
                    type = data.vt;
                    answer = int(CDIME::_HasInputScope(cookie, _pContext, selection.range, [](InputScope each) { return each == IS_PRIVATE; }));
                    selection.range->Release();
                    return S_OK;
                }
            };
            struct Case { const wchar_t* name; std::vector<InputScope> scopes; HRESULT scope, attributes; CDIME::ScopeAnswer answer; };
            using Answer = CDIME::ScopeAnswer;
            Text wrong;
            for (const auto& each : { Case{ L"no input scope", {}, S_OK, S_OK, Answer::No }, { L"normal", { IS_DEFAULT }, S_OK, S_OK, Answer::No }, { L"private", { IS_PRIVATE }, S_OK, S_OK, Answer::Yes },
                                      { L"scope error", { IS_DEFAULT }, E_FAIL, S_OK, Answer::Unknown }, { L"attribute error", {}, S_OK, E_FAIL, Answer::No }, { L"no access", {}, S_OK, E_ACCESSDENIED, Answer::No }, { L"no attributes", {}, S_OK, E_NOTIMPL, Answer::No } })
            {
                Host host;
                host.store.scopes = each.scopes;
                host.store.scopeError = each.scope;
                host.store.attributeError = each.attributes;
                auto* const question = new Question(host.ime, host.context);
                HRESULT result = E_PENDING;
                host.context->RequestEditSession(host.client, question, TF_ES_SYNC | TF_ES_READ, &result);
                wchar_t line[200];
                swprintf_s(line, L"%s: GetAppProperty %08X, GetValue %08X, type %d, answer %d\n", each.name, unsigned(question->property), unsigned(question->value), int(question->type), question->answer);
                Logger::WriteMessage(line);
                if (question->answer != int(each.answer)) wrong += line;
                question->Release();
            }
            Assert::IsTrue(wrong.empty(), wrong.c_str());
        }

        // The field can be a password field if the question about its input scope gives an error. DIME then learns nothing
        // and does not read the text before the insertion point. The user can still type.
        TEST_METHOD(NextWordsLearnNothingAfterAnErrorOfTheInputScope)
        {
            const std::pair<HRESULT, HRESULT> errors[] = { { E_FAIL, S_OK }, { E_NOTIMPL, S_OK }, { E_ACCESSDENIED, S_OK }, { S_OK, E_NOTIMPL } };
            for (const int selection : { 0, 1 })
                for (const auto& error : errors)
                {
                    NextWordHost host(selection);
                    if (error.first != S_OK) host.store.scopes = { IS_DEFAULT };
                    host.store.scopeError = error.first;
                    host.store.attributeError = error.second;
                    host.Type(L"hqi 1oan vnd ");
                    wchar_t message[80] = {};
                    swprintf_s(message, L"selection %d, scopes %08X, attributes %08X: ", selection, unsigned(error.first), unsigned(error.second));
                    Logger::WriteMessage((message + host.store.text + L" / " + NextWordHost::Join(Rows()) + L"\n").c_str());
                    Assert::IsTrue(host.store.text.size() >= 2, message);
                    // An application without input scopes learns as usual.
                    Assert::AreEqual(error.second != E_NOTIMPL, Rows().empty(), message);
                }
        }

        // With 繁簡轉換, the application has 简体 text. The learning and the search use the text in 繁體.
        TEST_METHOD(NextWordsUseTheTextBeforeTheConversion)
        {
            NextWordHost host(1);
            CConfig::SetDoHanConvert(TRUE);
            host.Type(L"hqi 1oan vnd ");
            Same(L"我们好", host.store.text);
            SameRows({L"@>我=們:1", L"@>們=好:1", L"@>我們=好:1"});
            // A pick is in 简体 too.
            host.Clear();
            Rows(true);
            NextWordHost::Teach(L"我", L"們", 500);
            NextWordHost::Teach(L"我", L"個", 400);
            host.Type(L"hqi 1");
            Same(L"們", host.At(0));
            Same(L"個", host.At(1));
            host.Press('1', true);
            Same(L"我们", host.store.text);
            host.Clear();
            host.Type(L"hqi 1");
            PickPlace(host, 1);
            Same(L"我个", host.store.text);
            const auto rows = Rows();
            Assert::IsTrue(std::any_of(rows.begin(), rows.end(), [](const Text& row) { return row == L"我=個:1" || row == L"=我個:1"; }), NextWordHost::Join(rows).c_str());
        }

        // The user has an own list. Its texts are on the first page, and the texts of the model are in the same list.
        TEST_METHOD(NextWordsShowTheOwnList)
        {
            wchar_t roaming[MAX_PATH] = {};
            SHGetSpecialFolderPathW(nullptr, roaming, CSIDL_APPDATA, TRUE);
            const fs::path file = fs::path(roaming) / L"DIME\\Phrase.cin";
            Assert::IsFalse(fs::exists(file), L"The temporary profile has an own list");
            fs::create_directories(file.parent_path());
            const Text text = L"\xFEFF%chardef begin\r\n\"我\"\t\"鑫鑫\"\r\n\"我\"\t\"們\"\r\n\"我\"\t\"淼\"\r\n%chardef end\r\n";
            std::ofstream(file, std::ios::binary).write(reinterpret_cast<const char*>(text.data()), text.size() * sizeof(wchar_t));
            {
                NextWordHost host(0);
                Assert::IsTrue(host.engine->HasCustomPhrases());
                host.Type(L"hqi 1");
                const auto words = host.Suggestions();
                const auto all = NextWordHost::Join(words);
                Assert::IsTrue(words.size() > 1000, L"The list has all texts that can follow 我");
                Assert::IsTrue(NextWordHost::Place(words, L"鑫鑫") < NextWordHost::Place(words, L"淼") && NextWordHost::Place(words, L"淼") < 10, all.c_str());
                Assert::AreEqual(ptrdiff_t(1), std::count(words.begin(), words.end(), L"們"), all.c_str());

                // Without a database, the own list is complete and has the order of the file.
                const fs::path empty = profile->root / L"empty";
                fs::create_directories(empty);
                Variable appdata(L"APPDATA", empty.wstring()), programs(L"ProgramW6432", empty.wstring());
                host.Clear();
                host.ime->_DeleteCandidateList(TRUE, host.context);
                host.ime->_nextWords.reset();
                host.Type(L"hqi 1");
                Same(L"鑫鑫 們 淼 ", NextWordHost::Join(host.Suggestions()));
                PickPlace(host, 1);
                Same(L"我們", host.store.text);
            }
            SameRows({});
            fs::remove(file);
        }

#ifdef DIME_RUST_STORE
        // 1.3 listed each row of the own list, and the list of 2.0 has each text of the model too. No number stops the list.
        TEST_METHOD(NextWordsHaveNoLastPlace)
        {
            // Read the rows directly. These texts can follow 的 and 我.
            const auto stored = [](const Text& end) {
                std::set<Text> words;
                Smart::Sql api;
                sqlite3* db = nullptr;
                sqlite3_stmt* stmt = nullptr;
                Assert::AreEqual(SQLITE_OK, api.open_v2(profile->Lime().u8string().c_str(), &db, SQLITE_OPEN_READWRITE, nullptr));
                Assert::AreEqual(SQLITE_OK, api.prepare_v2(db, "SELECT CASE context WHEN '' THEN substr(word,2) ELSE word END FROM ngram WHERE basescore>-100 AND "
                    "(context=?1 OR context='' AND substr(word,1,1)=?1 AND length(word)>1) AND coalesce(customorder,0)<>-2 AND word NOT IN('^^','$$')", -1, &stmt, nullptr));
                Assert::AreEqual(SQLITE_OK, api.bind_text16(stmt, 1, end.c_str(), -1, SQLITE_TRANSIENT));
                while (api.step(stmt) == SQLITE_ROW) words.emplace(static_cast<const wchar_t*>(api.column_text16(stmt, 0)));
                api.finalize(stmt);
                api.close(db);
                return words;
            };
            for (const Text end : {L"的", L"我"})
            {
                Rows(true);
                Smart::NextWords next;
                std::vector<Smart::NextWord> all;
                Assert::IsTrue(next.find({end, 1}, {}, all));
                const auto wanted = stored(end);
                std::set<Text> found;
                for (const auto& word : all) Assert::IsTrue(found.insert(word.text).second, (L"Two times: " + word.text).c_str());
                Text errors;
                for (const auto& word : wanted) if (!found.count(word)) errors += L"-" + word + L" ";
                for (const auto& word : found) if (!wanted.count(word)) errors += L"+" + word + L" ";
                Assert::IsTrue(errors.empty(), errors.c_str());
                // 聯想預選 compared 1,000 texts before.
                Assert::IsTrue(all.size() > 1000, std::to_wstring(all.size()).c_str());

                Words own;
                for (int i = 0; i < 2300; ++i) own.push_back(L"列" + std::to_wstring(i));
                Assert::IsTrue(next.find({end, 1}, own, all));
                Assert::AreEqual(wanted.size() + own.size(), all.size());
                size_t place = 0;
                for (const auto& word : all)
                    if (place < own.size() && word.text == own[place]) ++place;
                Assert::AreEqual(own.size(), place, L"The own rows have the order of the file");
            }
        }
#endif

        // An own table of the user with texts without a Chinese character. Each code with one text sends it with Space.
        static constexpr wchar_t mixedTable[] = L"a\t天氣\r\nb\tOK\r\nc\t店\r\nd\t，\r\nh\t3C\r\no\t大\r\no\t太\r\np\t😀\r\nu\t房\r\nu\t店\r\n";
        static fs::path MixedTable() { return ConversionTable::Folder() / L"Generic.cin"; }

        struct GenericFile
        {
            const fs::path path = MixedTable();
            GenericFile(const Text& rows, bool sorted = false)
            {
                Assert::IsFalse(fs::exists(path));
                Write(rows, sorted);
            }
            void Write(const Text& rows, bool sorted)
            {
                Text text = L"\xFEFF%selkey 1234567890\r\n";
                if (sorted) text += L"%sorted\t1\r\n";
                text += L"%keyname begin\r\na\ta\r\nb\tb\r\n%keyname end\r\n%chardef begin\r\n" + rows + L"%chardef end\r\n";
                std::ofstream out(path, std::ios::binary);
                out.write(reinterpret_cast<const char*>(text.data()), text.size() * sizeof(wchar_t));
                out.close();
                Assert::IsTrue(out.good());
            }
            ~GenericFile() { std::error_code error; fs::remove(path, error); }
        };

        struct ManualGeneric : NextWordHost
        {
            const BOOL live = CConfig::GetAutoCompose(), automatic = CConfig::GetFullCodeAutoCommit();
            ManualGeneric() : NextWordHost(0, true, IME_MODE::IME_MODE_GENERIC)
            {
                CConfig::SetAutoCompose(FALSE);
                CConfig::SetFullCodeAutoCommit(FALSE);
                CConfig::WriteConfig(IME_MODE::IME_MODE_GENERIC, FALSE);
            }
            ~ManualGeneric()
            {
                CConfig::SetAutoCompose(live);
                CConfig::SetFullCodeAutoCommit(automatic);
            }
        };

        static void CheckOrder(CangjieHost& host, const Text& keys, const Words& expected, bool smart, Text& errors)
        {
            Assert::IsTrue(host.Type(keys.c_str()), keys.c_str());
            if (smart) Assert::IsTrue(host.Press(VK_DOWN), L"Down");
            Words actual;
            for (UINT i = 0; i < host.Count(); ++i) actual.push_back(host.At(i));
            const Text result = keys + L" count=" + std::to_wstring(actual.size()) + L" first=" +
                (actual.empty() ? L"" : actual.front()) + L" smart=" + std::to_wstring(smart);
            const Text detail = result + L" expected=" + expected.front() + L" match=" + std::to_wstring(actual == expected);
            Logger::WriteMessage(detail.c_str());
            if (actual != expected) errors += detail + L"\n";
            Assert::IsTrue(host.Press(VK_ESCAPE));
        }

        TEST_METHOD(GenericWildcardOrder)
        {
            GenericFile file(L"aa\t甲\r\nab\t乙\r\n");
            const TestFile freq(ConversionTable::Folder() / L"TCFreq.cin", L"甲\t1\r\n乙\t9999\r\n");
            Text errors;
            for (bool smart : {false, true})
                for (auto keys : {L"a* ", L"a? "})
                {
                    ManualGeneric host;
                    CConfig::SetPreselectCandidate(smart ? 2 : 0);
                    CConfig::SetMakePhrase(FALSE);
                    Assert::IsTrue(host.engine->HasOwnFrequencyTable());
                    CheckOrder(host, keys, {L"乙", L"甲"}, smart, errors);
                }
            Assert::IsTrue(errors.empty(), errors.c_str());
        }

        TEST_METHOD(CangjiePatternOrder)
        {
            Text errors;
            for (bool smart : {false, true})
                for (const Text pattern : {L"a?", L"yrmm*", L"a"})
                {
                    CangjieHost host(smart ? 2 : 0);
                    CConfig::SetAutoCompose(FALSE);
                    CConfig::SetMakePhrase(FALSE);
                    Smart::Model model;
                    Words expected;
                    // An exact code has the order of the rows. A pattern starts with the common characters.
                    const bool exact = pattern == L"a";
                    const auto search = exact ? LimeStore::TableSearch::Exact : LimeStore::TableSearch::Pattern;
                    Assert::AreEqual(1, model.tableRows(L"cj", search, pattern, [&](const LimeStore::TableRow& row) {
                        Text word(row.word.data, row.word.size);
                        if (std::find(expected.begin(), expected.end(), word) == expected.end()) expected.push_back(word);
                    }, 0, exact ? LimeStore::TableOrder::Entered : LimeStore::TableOrder::Table));
                    Assert::IsTrue(expected.size() > 1);
                    CheckOrder(host, pattern + L" ", expected, smart, errors);
                }
            Assert::IsTrue(errors.empty(), errors.c_str());
        }

        struct GameHost : ManualGeneric
        {
            const BOOL horizontal = CConfig::GetHorizontalCandidate();
            static constexpr auto fixedWidth = DOUBLE_SINGLE_BYTE_MODE::DOUBLE_SINGLE_BYTE_ALWAYS_SINGLE;
            const DOUBLE_SINGLE_BYTE_MODE width = CConfig::GetDoubleSingleByteMode();
            HWND other = nullptr;
            Text received, elsewhere;
            static LRESULT CALLBACK Collect(HWND hwnd, UINT msg, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR data)
            {
                if (msg == WM_CHAR) reinterpret_cast<Text*>(data)->push_back(WCHAR(w));
                return DefSubclassProc(hwnd, msg, w, l);
            }
            explicit GameHost(bool wide)
            {
                CConfig::SetMakePhrase(FALSE);
                CConfig::SetHorizontalCandidate(wide);
                CConfig::SetDoubleSingleByteMode(fixedWidth);
                ime->_isFullShape = FALSE;
                CConfig::SetDefaultTextFont();
                SetWindowPos(window, HWND_TOP, 100, 100, 500, 240, SWP_SHOWWINDOW);
                const DWORD front = GetWindowThreadProcessId(GetForegroundWindow(), nullptr), self = GetCurrentThreadId();
                const bool attached = front && front != self && AttachThreadInput(self, front, TRUE);
                SetForegroundWindow(window);
                if (attached) AttachThreadInput(self, front, FALSE);
                SetFocus(window);
                Assert::IsTrue(GetForegroundWindow() == window && GetFocus() == window, L"foreground");
                other = CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE, 0, 0, 100, 30, window, nullptr, nullptr, nullptr);
                Assert::IsTrue(!!SetWindowSubclass(window, Collect, 1, DWORD_PTR(&received)));
                Assert::IsTrue(!!SetWindowSubclass(other, Collect, 1, DWORD_PTR(&elsewhere)));
                CCompartment(context, client, GUID_COMPARTMENT_EMPTYCONTEXT)._SetCompartmentBOOL(TRUE);
                Assert::IsTrue(Type(L"a "), L"game keys");
                Assert::IsTrue(ime->_isGameMode && ime->_gameTarget == window && GetFocus() == window, L"game target");
                Assert::IsTrue(List() && List()->_IsHorizontal() == wide && Count() == 2, L"game list");
                Same(L"乙", At(1));
            }
            ~GameHost()
            {
                RemoveWindowSubclass(window, Collect, 1);
                RemoveWindowSubclass(other, Collect, 1);
                ime->_LeaveGameMode();
                CConfig::SetHorizontalCandidate(horizontal);
                CConfig::SetDoubleSingleByteMode(width);
            }
            void ClickSecond()
            {
                auto list = List();
                list->_ResizeWindow();
                RECT r = {};
                const HWND hwnd = list->_GetWnd();
                Assert::IsTrue(!!GetClientRect(hwnd, &r) && r.right > 0 && r.bottom > 0, L"list bounds");
                const bool wide = list->_IsHorizontal();
                const LPARAM point = wide ? MAKELPARAM(3*r.right/4, r.bottom/2) :
                    MAKELPARAM(list->_padding + 4, list->_cyRow * 11/6);
                SendMessageW(hwnd, WM_LBUTTONDOWN, MK_LBUTTON, point);
                if (wide && IsWindow(hwnd)) SendMessageW(hwnd, WM_LBUTTONUP, 0, point);
            }
            bool Space()
            {
                engine->SetupPreserved(manager, client);
                BOOL eaten = FALSE;
                engine->OnPreservedKey(Global::DIMEGuidDoubleSingleBytePreserveKey, &eaten, manager, client);
                return !!eaten;
            }
            void Check(const wchar_t* word)
            {
                Pump();
                const int selection = List() ? ime->_pUIPresenter->_GetCandidateSelection() : -1;
                const auto result = L"selection=" + std::to_wstring(selection) + L" received=" + received + L" other=" + elsewhere;
                Logger::WriteMessage(result.c_str());
                Same(word, received, result.c_str());
                Same(L"", elsewhere);
                Assert::AreEqual(0u, store.writes);
            }
        };

        static void GameSelect(bool wide, bool keyboard)
        {
            ListWindows windows;
            GenericFile file(L"a\t甲\r\na\t乙\r\n");
            GameHost host(wide);
            if (keyboard) Assert::IsTrue(host.Press('2'));
            else host.ClickSecond();
            host.Check(L"乙");
        }
        TEST_METHOD(GameTargetKeyboard) { GameSelect(false,true); GameSelect(true,true); }
        TEST_METHOD(GameTargetVertical) { GameSelect(false,false); }
        TEST_METHOD(GameTargetHorizontal) { GameSelect(true,false); }

        TEST_METHOD(GameTargetSpace)
        {
            ListWindows windows;
            GenericFile file(L"a\t甲\r\na\t乙\r\n");
            GameHost host(false);
            Assert::IsTrue(host.Press(VK_ESCAPE));
            Assert::IsTrue(host.Space());
            host.Check(L" ");
        }

        TEST_METHOD(GameTargetGuards)
        {
            ListWindows windows;
            GenericFile file(L"a\t甲\r\na\t乙\r\n");
            for (bool wide : {false,true})
                for (bool space : {false,true})
                for (int guard : {0,1,2,3,4})
                {
                    GameHost host(wide);
                    if (space) Assert::IsTrue(host.Press(VK_ESCAPE));
                    if (guard == 0) SetFocus(host.other);
                    else if (guard == 1) host.store.scopes = {IS_PASSWORD};
                    else if (guard == 2) host.store.scopes = {IS_PRIVATE};
                    else if (guard == 3) host.store.refusesRead = true;
                    else
                    {
                        host.store.readOnly = true;
                        host.store.sink->OnStatusChange(TS_SD_READONLY);
                    }
                    if (space) Assert::IsFalse(host.Space());
                    else host.ClickSecond();
                    host.Check(L"");
                }
        }

        static void CandidateWrite(bool reject, bool formatting)
        {
            GenericFile file(L"b\t乙\r\n");
            ManualGeneric host;
            Assert::IsTrue(bool(Smart::Model()), L"詞庫未開啟");
            NextWordHost::Teach(L"乙", L"丁", 10);
            const auto prior = Rows();
            host.AddByHand(L"甲");
            Assert::IsTrue(host.TypeWithFixedStart(L"b"));
            Same(L"甲b", host.store.text);
            host.store.rejectCandidate = reject;
            if (formatting) host.fixed->failFormatting = &host.store;
            _KEYSTROKE_STATE key = {};
            key.Category = KEYSTROKE_CATEGORY::CATEGORY_COMPOSING;
            key.Function = KEYSTROKE_FUNCTION::FUNCTION_CONVERT;
            CComPtr<CKeyHandlerEditSession> space;
            space.Attach(new CKeyHandlerEditSession(host.ime, host.context, VK_SPACE, L' ', key));
            HRESULT result = E_FAIL;
            Assert::AreEqual(S_OK, host.context->RequestEditSession(host.client, space, TF_ES_SYNC | TF_ES_READWRITE, &result));
            const auto words = host.Suggestions();
            const auto rows = Rows();
            const auto report = L"hr=" + std::to_wstring(result) + L" text=" + host.store.text +
                L" composing=" + std::to_wstring(host.Composing()) + L" predictions=" + std::to_wstring(words.size()) + L" first=" + (words.empty() ? L"" : words.front()) +
                L" learned=" + NextWordHost::Join(rows);
            Logger::WriteMessage(report.c_str());
            Assert::AreEqual(formatting, host.fixed->formattingFailed, report.c_str());
            if (reject)
            {
                Assert::IsTrue(host.store.rejected > 0, report.c_str());
                Same(L"甲b", host.store.text, report.c_str());
                Assert::IsTrue(FAILED(result) && host.Composing() && !host.Suggests() && rows == prior, report.c_str());
                host.store.rejectCandidate = false;
                Assert::IsTrue(host.Press(VK_ESCAPE));
                Same(L"甲", host.store.text);
                Assert::IsTrue(Rows() == prior);
            }
            else
            {
                Same(L"甲乙", host.store.text, report.c_str());
                Assert::IsTrue(result == S_OK && !host.Composing() && NextWordHost::Place(words,L"丁") < words.size(), report.c_str());
                auto expected = prior;
                expected.push_back(L"@>甲=乙:1");
                SameRows(expected);
            }
        }

        TEST_METHOD(GenericRejectedWrite) { CandidateWrite(true, false); }
        TEST_METHOD(GenericAcceptedWrite) { CandidateWrite(false, false); }
        TEST_METHOD(GenericFormattingFailure) { CandidateWrite(false, true); }

        TEST_METHOD(GenericRejectedWriteRetry)
        {
            GenericFile file(L"b\t乙\r\n");
            ManualGeneric host;
            host.AddByHand(L"甲");
            Assert::IsTrue(host.Press('B'));
            Same(L"甲b", host.store.text);
            host.store.rejectCandidate = true;
            Assert::IsTrue(host.Press(VK_SPACE));
            Same(L"甲b", host.store.text);
            Assert::IsTrue(host.store.rejected > 0 && host.Composing() && !host.Suggests());
            SameRows({});
            host.store.rejectCandidate = false;
            Assert::IsTrue(host.Press(VK_RETURN));
            Same(L"甲乙", host.store.text);
            Assert::IsFalse(host.Composing());
            SameRows({L"@>甲=乙:1"});
        }

        static Words Lookup(CTableDictionaryEngine* table, const Text& code)
        {
            Assert::IsNotNull(table);
            CStringRange key;
            key.Set(code.c_str(), DWORD(code.size()));
            CDIMEArray<CCandidateListItem> list;
            table->SetSearchSection(SEARCH_SECTION::SEARCH_SECTION_TEXT);
            table->CollectWord(&key, &list);
            Words words;
            for (UINT i = 0; i < list.Count(); ++i)
            {
                const auto& word = list.GetAt(i)->_ItemString;
                words.emplace_back(word.Get(), word.GetLength());
            }
            return words;
        }

        TEST_METHOD(DayiPhraseOwnership)
        {
            constexpr auto mode = IME_MODE::IME_MODE_DAYI;
            const auto folder = ConversionTable::Folder();
            TestFile custom(folder / L"DAYI-CUSTOM.cin", L"a\t甲乙\r\n");
            Host host;
            auto& engine = *host.engine;
            auto* main = engine._pTableDictionaryEngine[UINT(mode)];
            auto* source = engine._pTableDictionaryFile[UINT(mode)];
            auto* own = engine._pCustomTableDictionaryEngine[UINT(mode)];
            Assert::IsNotNull(main);
            Assert::IsTrue(main == engine._pPhraseTableDictionaryEngine && !engine._pPhraseDictionaryFile);
            const Words original = Lookup(main, L"qc");
            Assert::IsTrue(original.size() >= 2);
            TestFile phrase(folder / L"Phrase.cin", L"甲\t乙\r\n甲\t丙\r\n");
            for (bool reload : {false, true})
            {
                if (reload)
                {
                    TestFile update(folder / L"next.cin", L"甲\t丁\r\n");
                    Assert::IsTrue(!!MoveFileExW(update.path.c_str(), phrase.path.c_str(), MOVEFILE_REPLACE_EXISTING));
                }
                Assert::IsTrue(!!engine.SetupDictionaryFile(mode, 0x0404));
                engine.SetupKeystroke(mode);
                Assert::IsTrue(main == engine._pTableDictionaryEngine[UINT(mode)] && source == engine._pTableDictionaryFile[UINT(mode)]);
                Assert::IsTrue(main->GetDictionaryType() == DICTIONARY_TYPE::TTS_DICTIONARY && original == Lookup(main, L"qc"));
                Assert::IsTrue(engine._pPhraseDictionaryFile && main != engine._pPhraseTableDictionaryEngine && engine.HasCustomPhrases());
                const Words expected = reload ? Words{L"丁"} : Words{L"乙", L"丙"};
                Assert::IsTrue(Lookup(engine._pPhraseTableDictionaryEngine, L"甲") == expected);
                Assert::IsTrue(own == engine._pCustomTableDictionaryEngine[UINT(mode)] && Lookup(own, L"a") == Words{L"甲乙"});
                Logger::WriteMessage(reload ? L"Reload preserved main and custom" : L"Added phrases preserved main and custom");
            }
        }

        TEST_METHOD(GenericLookupVersion)
        {
            constexpr auto mode = IME_MODE::IME_MODE_GENERIC;
            GenericFile file(L"a\t甲\r\nb\t丁\r\na\t乙\r\n");
            TestFile custom(ConversionTable::Folder() / L"GENERIC-CUSTOM.cin", L"a\t甲乙\r\n");
            ManualGeneric host;
            auto& engine = *host.engine;
            auto* table = engine._pTableDictionaryFile[UINT(mode)];
            CStringRange key;
            key.Set(L"a", 1);
            {
                CDictionarySearch search(0x0404, table, &key, L'\t');
                Words words;
                CDictionaryResult* result = nullptr;
                while (search.FindPhrase(&result))
                {
                    std::unique_ptr<CDictionaryResult> row(result);
                    Assert::AreEqual(1u, row->_FindPhraseList.Count());
                    const auto& word = *row->_FindPhraseList.GetAt(0);
                    words.emplace_back(word.Get(), word.GetLength());
                    if (words.size() == 1) file.Write(L"a\t丙\r\na\t丁\r\n", false);
                    Assert::IsTrue(words.size() <= 2);
                }
                Assert::IsTrue(words == Words{L"甲", L"乙"});
            }
            Assert::IsTrue(!!engine.SetupDictionaryFile(mode, 0x0404));
            Assert::IsTrue(Lookup(engine._pTableDictionaryEngine[UINT(mode)], L"a") == Words{L"丙", L"丁"});
            Assert::IsTrue(Lookup(engine._pCustomTableDictionaryEngine[UINT(mode)], L"a") == Words{L"甲乙"});
            Logger::WriteMessage(L"Original rows U+7532 U+4E59. Fresh rows U+4E19 U+4E01. Custom unchanged.");
        }

        TEST_METHOD(GenericFreshIndex)
        {
            GenericFile file(L"a\t甲\r\na\t乙\r\nb\t丙\r\n", true);
            ManualGeneric host;
            auto* table = host.engine->_pTableDictionaryEngine[UINT(IME_MODE::IME_MODE_GENERIC)];
            Assert::IsTrue(table->IsSortedForTest());
            Assert::IsTrue(Lookup(table, L"a") == Words{L"甲", L"乙"});
            file.Write(L"a\t丁\r\nb\t甲\r\na\t丙\r\n", false);
            for (int pass = 0; pass < 2; ++pass)
            {
                const auto words = Lookup(table, L"a");
                Logger::WriteMessage((L"Fresh lookup count=" + std::to_wstring(words.size())).c_str());
                Assert::IsTrue(words == Words{L"丁", L"丙"});
            }
        }

        TEST_METHOD(GenericSortedReload)
        {
            constexpr auto mode = IME_MODE::IME_MODE_GENERIC;
            const Text sorted = L"a\t甲\r\na\t乙\r\nb\t丙\r\n";
            GenericFile file(sorted, true);
            ManualGeneric host;
            CConfig::SetMakePhrase(FALSE);
            CConfig::WriteConfig(mode, FALSE);
            auto table = host.engine->_pTableDictionaryEngine[UINT(mode)];
            Assert::IsNotNull(table);
            for (int step = 0; step < 3; ++step)
            {
                if (step)
                {
                    file.Write(step == 1 ? L"a\t甲\r\nb\t丙\r\na\t乙\r\n" : sorted, step == 2);
                    Assert::IsTrue(!!host.engine->SetupDictionaryFile(mode, 0x0404));
                    Assert::IsTrue(table == host.engine->_pTableDictionaryEngine[UINT(mode)]);
                }
                Assert::IsFalse(!!CConfig::GetAutoCompose());
                Assert::IsFalse(!!CConfig::GetMakePhrase());
                Assert::IsTrue(host.Type(L"a "));
                const auto report = L"step=" + std::to_wstring(step) + L" sorted=" + std::to_wstring(table->IsSortedForTest()) +
                    L" text=" + host.store.text + L" count=" + std::to_wstring(host.Count()) + L" words=" + (host.Count() ? host.At(0) : L"") + (host.Count() > 1 ? host.At(1) : L"");
                Logger::WriteMessage(report.c_str());
                Assert::IsTrue(host.Count() == 2 && host.At(0) == L"甲" && host.At(1) == L"乙", report.c_str());
                Assert::AreEqual(step != 1, table->IsSortedForTest(), report.c_str());
                Assert::IsTrue(host.Press(VK_ESCAPE));
            }
        }

        struct PendingGeneric : Host
        {
            const DOUBLE_SINGLE_BYTE_MODE width = CConfig::GetDoubleSingleByteMode();
            const BOOL automatic = CConfig::GetFullCodeAutoCommit();
            PendingGeneric() : Host(true, L"", false, IME_MODE::IME_MODE_GENERIC, 2)
            {
                CConfig::SetFullCodeAutoCommit(FALSE);
                CConfig::SetDoubleSingleByteMode(DOUBLE_SINGLE_BYTE_MODE::DOUBLE_SINGLE_BYTE_ALWAYS_SINGLE);
                ime->_isFullShape = FALSE;
                Assert::IsTrue(Type(L"a b"));
                Same(L"甲", Value());
                Same(L"甲乙", store.text);
                Assert::AreEqual(L'b', Open());
                Assert::IsFalse(!!CConfig::GetFullCodeAutoCommit());
                Assert::AreEqual(size_t(1), size_t(engine->GetVirtualKeyLength()));
                Assert::IsTrue(ime->_candidateMode == CANDIDATE_MODE::CANDIDATE_NONE);
            }
            ~PendingGeneric()
            {
                CConfig::SetDoubleSingleByteMode(width);
                CConfig::SetFullCodeAutoCommit(automatic);
            }
            void ShiftSpace()
            {
                engine->SetupPreserved(manager, client);
                BYTE state[256] = {};
                state[VK_SHIFT] = state[VK_LSHIFT] = 0x80;
                SetKeyboardState(state);
                BOOL eaten = FALSE;
                engine->OnPreservedKey(Global::DIMEGuidDoubleSingleBytePreserveKey, &eaten, manager, client);
                Pump();
                Assert::IsTrue(!!eaten);
            }
        };
        static constexpr wchar_t pendingTable[] = L"a\t甲\r\nb\t乙\r\nbc\t丙\r\n";

        TEST_METHOD(SmartPendingShiftSpace)
        {
            const TestFile table(MixedTable(), pendingTable);
            PendingGeneric host;
            host.ShiftSpace();
            Same(L"甲 ", host.store.text);
            Assert::IsFalse(host.Composing());
            Assert::IsTrue(host.Value().empty() && !host.engine->GetVirtualKeyLength());
            SameRows({});
        }

        TEST_METHOD(SmartPendingFailedLayout)
        {
            const TestFile table(MixedTable(), pendingTable);
            for (UINT commit : {VK_RETURN, VK_SPACE})
            {
                PendingGeneric host;
                host.ime->_pUIPresenter->failNextLayoutRegistration = true;
                Assert::IsTrue(host.Press(VK_BACK));
                Assert::IsFalse(host.ime->_pUIPresenter->failNextLayoutRegistration);
                Same(L"甲", host.store.text);
                Same(L"甲", host.Value());
                Assert::IsTrue(host.Composing() && !host.engine->GetVirtualKeyLength());
                SameRows({});
                Assert::IsTrue(host.Press(commit));
                Same(L"甲", host.store.text);
                Assert::IsFalse(host.Composing());
                SameRows({});
            }
        }

        TEST_METHOD(SmartPendingControls)
        {
            const TestFile table(MixedTable(), pendingTable);
            {
                PendingGeneric host;
                Assert::IsTrue(host.Type(L"c "));
                Same(L"甲丙", host.Value());
                Assert::IsTrue(host.Press(VK_RETURN));
                Same(L"甲丙", host.store.text);
                Assert::IsFalse(host.Composing());
            }
            {
                PendingGeneric host;
                Assert::IsTrue(host.Press(VK_BACK));
                Same(L"甲", host.store.text);
                Assert::IsTrue(host.ime->_candidateMode == CANDIDATE_MODE::CANDIDATE_ORIGINAL);
                Assert::IsTrue(host.Press(VK_ESCAPE));
                Same(L"", host.store.text);
                SameRows({});
            }
            {
                PendingGeneric host;
                CConfig::SetDoubleSingleByteMode(DOUBLE_SINGLE_BYTE_MODE::DOUBLE_SINGLE_BYTE_SHIFT_SPACE);
                CCompartment width(host.manager, host.client, Global::DIMEGuidCompartmentDoubleSingleByte);
                BOOL before = FALSE, after = FALSE;
                width._GetCompartmentBOOL(before);
                const auto text = host.store.text;
                host.ShiftSpace();
                width._GetCompartmentBOOL(after);
                width._SetCompartmentBOOL(before);
                Assert::AreNotEqual(before, after);
                Same(text.c_str(), host.store.text);
                Same(L"甲", host.Value());
                Assert::AreEqual(L'b', host.Open());
                SameRows({});
            }
        }

        // Each text from a list counts, whatever its characters are.
        TEST_METHOD(NextWordsLearnEachPickedText)
        {
            const TestFile table(MixedTable(), mixedTable);
            for (const int selection : {0, 1})
            {
                NextWordHost host(selection, true, IME_MODE::IME_MODE_GENERIC);
                host.Type(L"a b c h p c ");
                Same(L"天氣OK店3C😀店", host.store.text);
                SameRows({L"@>氣=OK:1", L"@>天氣=OK:1", L"@>OK=店:1", L"@>店=3C:1", L"@>3C=😀:1", L"@>😀=店:1"});
                // The list shows each learned text. The model has no text after OK.
                host.Clear();
                host.Type(L"a ");
                const auto once = host.Suggestions();
                Assert::IsTrue(NextWordHost::Place(once, L"OK") < once.size(), NextWordHost::Join(once).c_str());
                host.Type(L"b ");
                Same(L"店 ", NextWordHost::Join(host.Suggestions()).c_str());
                NextWordHost::Teach(L"天氣", L"OK", 10);
                host.Clear();
                host.Type(L"a ");
                const auto often = host.Suggestions();
                Assert::IsTrue(NextWordHost::Place(often, L"OK") < 3, NextWordHost::Join(often).c_str());
            }
        }

        // 聯想字 takes each text: a reserved sign at the start, more than 64 characters, and a line break.
        TEST_METHOD(NextWordsTakeAnyText)
        {
            const Text address = L"https://example.org/" + Text(100, L'x');
            const TestFile table(MixedTable(), L"a\t天氣\r\nb\t@home\r\nc\t" + address + L"\r\n");
            const auto has = [](const Text& wanted) {
                const auto rows = Rows();
                Assert::IsTrue(std::find(rows.begin(), rows.end(), wanted) != rows.end(), (wanted + L"\n" + NextWordHost::Join(rows)).c_str());
            };
            for (const int selection : {0, 1})
            {
                NextWordHost host(selection, true, IME_MODE::IME_MODE_GENERIC);
                host.Type(L"a b c a ");
                Same((L"天氣@home" + address + L"天氣").c_str(), host.store.text);
                // The core writes @> before a text with a reserved sign. The context has the complete last commit.
                has(L"@>天氣=@>@home:1");
                has(L"@>@home=" + address + L":1");
                has(L"@>" + address + L"=天氣:1");
                host.Clear();
                host.Type(L"a ");
                auto words = host.Suggestions();
                Assert::IsTrue(NextWordHost::Place(words, L"@home") < words.size(), NextWordHost::Join(words).c_str());
                host.Type(L"b ");
                Same((address + L" ").c_str(), NextWordHost::Join(host.Suggestions()));
                host.Press('1', true);
                Same((L"天氣@home" + address).c_str(), host.store.text);
                Same(L"天氣 ", NextWordHost::Join(host.Suggestions()));

                // The list shows ⏎. The application gets the line break.
                const Text lines = L"第一行\r\n第二行";
                NextWordHost::Teach(L"天氣", lines.c_str(), 20, 2);
                host.Clear();
                host.Type(L"a ");
                words = host.Suggestions();
                const size_t place = NextWordHost::Place(words, lines.c_str());
                Assert::IsTrue(place < 9, NextWordHost::Join(words).c_str());
                host.Press('1' + UINT(place), true);
                Same((L"天氣" + lines).c_str(), host.store.text);
            }
        }

        // The file cannot keep these texts. The next pair still counts.
        TEST_METHOD(NextWordsSkipATextThatTheFileCannotKeep)
        {
            for (const Text bad : {Text(1, L'\0'), Text(L"a\xD800"), Text(L"\xDC00z"), Text(L"a\xFFFE"), Text(L"\xFEFF" L"a")})
            {
                Rows(true);
                Smart::NextWords next;
                next.typed({L"我", 1}, bad);
                next.typed({L"我", 1}, L"@們");
                SameRows({L"@>我=@>@們:1"});
            }
        }

#ifdef DIME_RUST_STORE
        // 自建 with the table cj5 of the database. The test removes the table at the end.
        struct ChosenTable
        {
            static void Run(const char* sql)
            {
                Smart::LearningQueue::get().wait();
                Smart::Sql api;
                sqlite3* db = nullptr;
                Assert::AreEqual(SQLITE_OK, api.open_v2(profile->Lime().u8string().c_str(), &db, SQLITE_OPEN_READWRITE, nullptr));
                const int result = api.exec(db, sql, nullptr, nullptr, nullptr);
                api.close(db);
                Assert::AreEqual(SQLITE_OK, result);
            }
            ChosenTable()
            {
                { Smart::Model first; } // The first use makes the database.
                Run(u8"DELETE FROM cj5;INSERT INTO cj5(code,word,basescore) VALUES('ab','明',1),('a','日',2),('a','曰',900),('ac','丙',800),('b','月',1);"
                    u8"INSERT INTO im(code,title,desc) VALUES('cj5','selkey','1234567890')");
            }
            ~ChosenTable()
            {
                try { Run("DELETE FROM cj5;DELETE FROM im WHERE code='cj5';DELETE FROM ngram WHERE context GLOB '@#cj5/*'"); }
                catch (...) {}
            }
        };
        struct ChosenHost : NextWordHost
        {
            const BOOL live = CConfig::GetAutoCompose(), automatic = CConfig::GetFullCodeAutoCommit();
            explicit ChosenHost(int selection, bool compose = false) : NextWordHost(selection, false, IME_MODE::IME_MODE_GENERIC)
            {
                const auto generic = IME_MODE::IME_MODE_GENERIC;
                CConfig::SetAutoCompose(compose);
                CConfig::SetFullCodeAutoCommit(FALSE);
                CConfig::SetGenericTable(L"cj5");
                CConfig::WriteConfig(generic, FALSE);
                CConfig::LoadConfig(generic);
                engine->SetupDictionaryFile(generic, 0x0404);
                engine->SetupConfiguration(generic);
                engine->SetupKeystroke(generic);
                engine->SetupCandidateListRange(generic);
                Same(L"cj5", engine->ChosenTableCode());
            }
            ~ChosenHost()
            {
                CConfig::SetGenericTable(L"");
                CConfig::SetAutoCompose(live);
                CConfig::SetFullCodeAutoCommit(automatic);
            }
            Words Listed()
            {
                Words words;
                for (UINT i = 0; i < Count(); ++i) words.push_back(At(i));
                return words;
            }
        };

        // A selection counts for its code. The list keeps the order of the table.
        TEST_METHOD(ChosenTableLearnsTheSelections)
        {
            ChosenTable table;
            ChosenHost host(0);
            for (int time = 1; time <= 3; ++time)
            {
                host.Type(L"a ");
                Same(L"日 曰 ", NextWordHost::Join(host.Listed()));
                host.Type(L"2");
                Same(L"曰", host.store.text);
                SameRows({L"@#cj5/a=曰:" + std::to_wstring(time)});
                host.Clear();
            }
            // With a wildcard, the count goes to the code of the row.
            Rows(true);
            host.Type(L"a* ");
            Same(L"明 日 曰 丙 ", NextWordHost::Join(host.Listed()));
            host.Type(L"4");
            Same(L"丙", host.store.text);
            SameRows({L"@#cj5/ac=丙:1"});
            host.Clear();
            Rows(true);
            host.store.scopes = {IS_PRIVATE};
            host.Type(L"a 2");
            Same(L"曰", host.store.text);
            SameRows({});
        }

        TEST_METHOD(ChosenTableLearnsFromTheLiveList)
        {
            ChosenTable table;
            ChosenHost host(0, true);
            host.Type(L"a");
            Same(L"明 日 曰 丙 ", NextWordHost::Join(host.Listed()));
            PickPlace(host, 3);
            Same(L"丙", host.store.text);
            SameRows({L"@#cj5/ac=丙:1"});
        }

        // 智慧選字 keeps the keys of this table apart from Generic.cin.
        TEST_METHOD(ChosenTableInSmartSelection)
        {
            ChosenTable table;
            ChosenHost host(2);
            host.Type(L"a ");
            Same(L"日", host.Value());
            host.Press(VK_DOWN);
            Same(L"日 曰 ", NextWordHost::Join(host.Listed()));
            host.Type(L"2");
            Same(L"曰", host.Value());
            host.Press(VK_RETURN);
            Same(L"曰", host.store.text);
            const auto rows = Rows();
            const Text all = NextWordHost::Join(rows);
            // The use in the list and the correction of 智慧選字 have their own rows.
            for (const wchar_t* row : { L"@#cj5/a=曰:1", L"@#cj5/a #cj5/=曰:1" })
                Assert::IsTrue(std::find(rows.begin(), rows.end(), row) != rows.end(), all.c_str());
            Assert::IsTrue(all.find(L"#g/") == Text::npos && all.find(L"#c/") == Text::npos, all.c_str());
        }
#endif

        // Punctuation from a list starts and ends no pair.
        TEST_METHOD(NextWordsDoNotLearnPunctuation)
        {
            const TestFile table(MixedTable(), mixedTable);
            for (const int selection : {0, 1})
            {
                NextWordHost host(selection, true, IME_MODE::IME_MODE_GENERIC);
                host.Type(L"a d b d c ");
                Same(L"天氣，OK，店", host.store.text);
                SameRows({});
            }
        }

        // A sign such as ※ or ％ is no punctuation. It counts as each other text, and a comma still starts and ends no pair.
        TEST_METHOD(NextWordsLearnASign)
        {
            const TestFile table(MixedTable(), L"a\t天氣\r\nb\t※\r\nc\t店\r\nd\t，\r\nh\t％\r\n");
            for (const int selection : {0, 1})
            {
                NextWordHost host(selection, true, IME_MODE::IME_MODE_GENERIC);
                host.Type(L"a b c d b h d ");
                Same(L"天氣※店，※％，", host.store.text);
                SameRows({L"@>氣=※:1", L"@>天氣=※:1", L"@>※=店:1", L"@>※=％:1"});
                host.Clear();
                host.Type(L"a ");
                const auto words = host.Suggestions();
                Assert::IsTrue(NextWordHost::Place(words, L"※") < words.size(), NextWordHost::Join(words).c_str());
                Assert::AreEqual(words.size(), NextWordHost::Place(words, L"，"), NextWordHost::Join(words).c_str());
            }
        }

        // DIME cannot know where such a text comes from. It can be a name of a user or a password.
        TEST_METHOD(NextWordsDoNotLearnTextTypedByHand)
        {
            const TestFile table(MixedTable(), mixedTable);
            for (const int selection : {0, 1})
            {
                NextWordHost host(selection, true, IME_MODE::IME_MODE_GENERIC);
                host.Type(L"a ");
                host.AddByHand(L"OK");
                host.Type(L"c ");
                Same(L"天氣OK店", host.store.text);
                SameRows({});
                host.AddByHand(L"5");
                host.Type(L"b ");
                Same(L"天氣OK店5OK", host.store.text);
                SameRows({});
            }
        }

        TEST_METHOD(NextWordsLearnNoMixedTextInAPrivateField)
        {
            const TestFile table(MixedTable(), mixedTable);
            for (const int selection : {0, 1})
                for (const InputScope scope : {IS_PRIVATE, IS_PASSWORD})
                {
                    NextWordHost host(selection, true, IME_MODE::IME_MODE_GENERIC);
                    host.store.scopes = {scope};
                    host.Type(L"a b c p b ");
                    SameRows({});
                }
        }

        TEST_METHOD(CangjieKeyTime)
        {
            using Clock = std::chrono::steady_clock;
            for (const auto& test : { std::pair{0, L"hqi "}, {1, L"hqi "}, {2, L"hqi oan jd yrmmr "}, {0, L"*b "}, {0, L"h* "} })
            {
                CangjieHost host(test.first);
                std::vector<long long> times;
                for (int round = 0; round < 8; ++round)
                {
                    for (const wchar_t* key = test.second; *key; ++key)
                    {
                        const wchar_t one[] = {*key, 0};
                        const auto start = Clock::now();
                        host.Type(one);
                        times.push_back(std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - start).count());
                    }
                    host.Clear();
                    host.ime->_DeleteCandidateList(TRUE, host.context);
                }
                std::sort(times.begin(), times.end());
                Logger::WriteMessage((L"倉頡 us, mode " + std::to_wstring(test.first) + L", " + test.second + L": median=" + std::to_wstring(times[times.size() / 2]) +
                    L" p95=" + std::to_wstring(times[times.size() * 95 / 100]) + L" max=" + std::to_wstring(times.back()) + L"\n").c_str());
            }
        }

#ifdef DIME_EMOJI
        // The emoji of the candidate list. docs/EMOJI_CANDIDATES.md describes the rules.
        struct EmojiOn
        {
            EmojiOn()
            {
                Uses(true);
                Emoji::Reset();
                CConfig::SetEmojiCandidate(TRUE);
                Emoji::Prepare();
                Assert::IsTrue(Emoji::Wait(), L"The data must open");
            }
            ~EmojiOn() { CConfig::SetEmojiCandidate(FALSE); Emoji::Reset(); Uses(true); }
            // The rows of the table emoji_user, after all writes.
            static Text Uses(bool clear = false)
            {
                Emoji::Wait();
                Smart::LearningQueue::get().wait();
                Smart::Sql api;
                sqlite3* db = nullptr;
                sqlite3_stmt* stmt = nullptr;
                Text result;
                if (fs::exists(profile->Lime()) && api.open_v2(profile->Lime().u8string().c_str(), &db, SQLITE_OPEN_READWRITE, nullptr) == SQLITE_OK)
                {
                    if (clear) api.exec(db, "DELETE FROM emoji_user", nullptr, nullptr, nullptr);
                    if (api.prepare_v2(db, "SELECT value||use_count FROM emoji_user ORDER BY value", -1, &stmt, nullptr) == SQLITE_OK)
                        while (api.step(stmt) == SQLITE_ROW) result += Text(static_cast<const wchar_t*>(api.column_text16(stmt, 0))) + L" ";
                    api.finalize(stmt);
                }
                api.close(db);
                return result;
            }
        };
        // The places of the emoji in the open list.
        static std::vector<UINT> EmojiPlaces(Host& host)
        {
            std::vector<UINT> places;
            for (UINT i = 0; host.List() && i < host.List()->_candidateList.Count(); ++i)
                if (host.List()->_candidateList.GetAt(i)->_IsEmoji) places.push_back(i);
            return places;
        }
        static Text ListItem(Host& host, UINT place)
        {
            const auto& item = host.List()->_candidateList.GetAt(place)->_ItemString;
            return Text(item.Get(), item.GetLength());
        }
        static void PickPlace(Host& host, UINT place)
        {
            host.ime->_pUIPresenter->_SetCandidateSelection(int(place), FALSE);
            host.Press(VK_RETURN);
        }

        TEST_METHOD(EmojiSearchAndFont)
        {
            Emoji::Reset();
            Assert::IsTrue(Emoji::Find(L"飛機").empty(), L"A key must not wait for the data");
            Assert::IsTrue(Emoji::Wait());
            const auto plane = Emoji::Find(L"飛機");
            Assert::AreEqual(Emoji::Limit, plane.size());
            const auto at = std::find(plane.begin(), plane.end(), L"\u2708\uFE0F");
            Assert::IsTrue(at - plane.begin() < 4, L"The emoji of the whole word come first");
            Assert::AreEqual(Emoji::Limit, Emoji::Find(L"國旗").size(), L"The flags of countries");
            const auto japan = Emoji::Find(L"日本");
            Assert::IsTrue(std::find(japan.begin(), japan.end(), L"\U0001F1EF\U0001F1F5") != japan.end(), L"The flag of 日本");
            Assert::IsTrue(Emoji::Find(L"").empty());
            Assert::IsTrue(Emoji::Find(L"\xD800").empty());
            Assert::IsTrue(Emoji::Find(Text(150, L'國')).empty());
        }

        // Unicode 17 has these emoji. The font of most Windows versions cannot draw them yet. The list has them all the same.
        TEST_METHOD(EmojiWithoutAGlyphStayInTheList)
        {
            Emoji::Reset();
            Emoji::Prepare();
            Assert::IsTrue(Emoji::Wait());
            const std::pair<const wchar_t*, const wchar_t*> rows[] = { { L"山崩", L"\U0001F6D8" }, { L"虎鯨", L"\U0001FACD" }, { L"長號", L"\U0001FA8A" } };
            for (const auto& row : rows)
            {
                const auto found = Emoji::Find(row.first);
                Assert::IsTrue(std::find(found.begin(), found.end(), row.second) != found.end(), row.first);
            }
        }

        // One of the words is sent alone. The emoji have the places after all words.
        TEST_METHOD(EmojiFollowTheWords)
        {
            for (const int selection : { 0, 1 })
            {
                CangjieHost host(selection);
                host.Type(L"k ");
                const UINT words = host.Count();
                Assert::IsTrue(words > 1 && words < 9);
                Assert::IsTrue(EmojiPlaces(host).empty(), L"The setting is off at first");
                host.ime->_DeleteCandidateList(TRUE, host.context);
                host.Clear();
                {
                    EmojiOn on;
                    const auto wanted = Emoji::Find(L"大");
                    Assert::AreEqual(Emoji::Limit, wanted.size());
                    host.Type(L"k ");
                    const auto places = EmojiPlaces(host);
                    Assert::AreEqual(wanted.size(), places.size());
                    Assert::AreEqual(words, places[0]);
                    Assert::AreEqual(UINT(words + wanted.size()), host.Count());
                    for (size_t i = 0; i < places.size(); ++i) Same(wanted[i].c_str(), host.At(places[i]));
                    Same(L"大", host.At(0));

                    // The selection key of the second emoji.
                    const wchar_t key[] = { wchar_t(L'1' + words + 1), 0 };
                    host.Type(key);
                    Same(wanted[1].c_str(), host.store.text);
                    Assert::IsFalse(host.Composing());
                    Assert::AreEqual(0u, host.Count(), L"No text follows this emoji before the user teaches one");
                    Assert::AreEqual(selection == 1, host.ime->_previousCommit.length != 0, L"Only 聯想預選 keeps the text before the next word");
                    Same((wanted[1] + L"1 ").c_str(), EmojiOn::Uses());
                    Same(L"", CangjieHost::Scores());
                    SameRows({});

                    // The use moves no emoji, also after the data is opened again.
                    host.Clear();
                    for (const bool again : { false, true })
                    {
                        if (again) { Emoji::Reset(); Emoji::Prepare(); Assert::IsTrue(Emoji::Wait()); }
                        host.Type(L"k ");
                        for (size_t i = 0; i < wanted.size(); ++i) Same(wanted[i].c_str(), host.At(UINT(words + i)), L"The order of the emoji");
                        if (again) break;
                        host.ime->_DeleteCandidateList(TRUE, host.context);
                        host.Clear();
                    }
                    // A code after the list sends the marked word.
                    host.Type(L"hqi ");
                    Same(L"大", host.store.text.substr(0, 1));
                    Same((wanted[1] + L"1 ").c_str(), EmojiOn::Uses());
                }
            }
        }

        // The emoji after the words of the list count for the next words as each other text. No emoji and no word moves.
        TEST_METHOD(EmojiCountForTheNextWords)
        {
            const TestFile table(MixedTable(), mixedTable);
            for (const int selection : { 0, 1 })
                for (const BOOL convert : { FALSE, TRUE })
                {
                    NextWordHost host(selection, true, IME_MODE::IME_MODE_GENERIC);
                    EmojiOn on;
                    CConfig::SetDoHanConvert(convert);
                    const auto wanted = Emoji::Find(L"大");
                    Assert::AreEqual(Emoji::Limit, wanted.size());
                    const auto same = [&] {
                        Same(L"大", host.At(0));
                        Same(L"太", host.At(1));
                        for (size_t i = 0; i < wanted.size(); ++i) Same(wanted[i].c_str(), host.At(UINT(2 + i)), L"The order of the emoji");
                    };
                    const Text emoji = wanted[1], weather = convert ? L"天气" : L"天氣";
                    host.Type(L"a o ");
                    same();
                    PickPlace(host, 3);
                    Same((weather + emoji).c_str(), host.store.text);
                    Assert::IsFalse(host.Composing());
                    host.Type(L"c ");
                    Same((weather + emoji + L"店").c_str(), host.store.text);
                    // Uses waits until the emoji is written. SameRows does not wait for it.
                    Same((emoji + L"1 ").c_str(), EmojiOn::Uses());
                    SameRows({ L"@>氣=" + emoji + L":1", L"@>天氣=" + emoji + L":1", L"@>" + emoji + L"=店:1" });

                    host.Clear();
                    host.Type(L"a ");
                    const auto words = host.Suggestions();
                    Assert::IsTrue(NextWordHost::Place(words, emoji.c_str()) < words.size(), NextWordHost::Join(words).c_str());
                    host.Type(L"o ");
                    same();
                    PickPlace(host, 3);
                    Same(L"店 ", NextWordHost::Join(host.Suggestions()).c_str(), L"The list after the emoji");
                    // 聯想預選 marks 店 after the emoji. The candidates keep their order.
                    host.Type(L"u ");
                    Same(L"房", host.At(0));
                    Same(L"店", host.At(1));
                    Assert::AreEqual(selection, int(host.ime->_pUIPresenter->_GetCandidateSelection()));
                }
        }

        // Without 聯想字 and without 聯想預選, only the use of the emoji counts. A private field counts nothing.
        TEST_METHOD(EmojiWithoutNextWords)
        {
            const TestFile table(MixedTable(), mixedTable);
            for (const bool hidden : { false, true })
            {
                NextWordHost host(0, hidden, IME_MODE::IME_MODE_GENERIC);
                EmojiOn on;
                if (hidden) host.store.scopes = { IS_PRIVATE };
                host.Type(L"a o ");
                const auto places = EmojiPlaces(host);
                Assert::IsTrue(!places.empty());
                const auto emoji = ListItem(host, places[0]);
                PickPlace(host, places[0]);
                Same((L"天氣" + emoji).c_str(), host.store.text);
                Assert::IsFalse(host.Suggests());
                host.Type(L"c ");
                Same(hidden ? L"" : (emoji + L"1 ").c_str(), EmojiOn::Uses());
                SameRows({});
            }
        }

        TEST_METHOD(EmojiOnlyForACompleteWord)
        {
            CangjieHost host(0);
            EmojiOn on;
            const auto places = [&](const wchar_t* code) {
                host.Type(code);
                Assert::IsTrue(host.Count() > 1, code);
                const auto result = EmojiPlaces(host).size();
                host.ime->_DeleteCandidateList(TRUE, host.context);
                host.Clear();
                return result;
            };
            Assert::AreEqual(Emoji::Limit, places(L"k "));
            Assert::AreEqual(size_t(0), places(L"yrmm? "));
            const BOOL saved = CConfig::GetBig5Filter();
            CConfig::SetBig5Filter(TRUE);
            const auto filtered = places(L"k ");
            CConfig::SetBig5Filter(saved);
            Assert::AreEqual(Emoji::Limit, filtered, L"The character set does not switch off the emoji");
        }

        TEST_METHOD(EmojiReplacesTheSmartWord)
        {
            for (const BOOL convert : { FALSE, TRUE })
            {
                CangjieHost host(2);
                EmojiOn on;
                host.Type(L"hqi oan k ");
                Same(L"我們大", host.Value());
                Assert::IsTrue(EmojiPlaces(host).empty(), L"The list is not open");
                host.Press(VK_DOWN);
                auto places = EmojiPlaces(host);
                Assert::AreEqual(Emoji::Limit, places.size());
                const auto emoji = ListItem(host, places[2]);
                PickPlace(host, places[2]);
                Same((L"我們" + emoji).c_str(), host.Value());
                Assert::IsTrue(host.Composing());
                Same(L"", EmojiOn::Uses(), L"The application does not have the text yet");
                host.Type(L"l ");
                Same((L"我們" + emoji + L"中").c_str(), host.Value());
                // The emoji is one character for the keys. Its list has no other word.
                host.Press(VK_LEFT);
                Assert::AreEqual(size_t(2), host.ime->_smart.cursor);
                host.Press(VK_DOWN);
                Assert::AreEqual(1u, host.Count());
                host.Press(VK_ESCAPE);
                Same((L"我們" + emoji + L"中").c_str(), host.Value());
                CConfig::SetDoHanConvert(convert);
                host.Press(VK_RETURN);
                CConfig::SetDoHanConvert(FALSE);
                Same(((convert ? L"我们" : L"我們") + emoji + L"中").c_str(), host.store.text);
                Same((emoji + L"1 ").c_str(), EmojiOn::Uses());
                for (const auto& row : Rows()) Assert::IsTrue(row.find(emoji) == Text::npos, row.c_str());
            }
        }

        // The emoji belong to the phrase at the insertion point, and they replace all of it.
        TEST_METHOD(EmojiReplacesAPhrase)
        {
            CangjieHost host(2);
            EmojiOn on;
            host.Type(L"nohto dvii ");
            Same(L"飛機", host.Value());
            host.Press(VK_DOWN);
            Same(L"飛機", host.At(host.ime->_smart.menuSelection()));
            const auto places = EmojiPlaces(host);
            Assert::IsTrue(!places.empty());
            const auto wanted = Emoji::Find(L"飛機");
            Same(wanted[0].c_str(), ListItem(host, places[0]));
            PickPlace(host, places[0]);
            Same(wanted[0].c_str(), host.Value());
            Assert::AreEqual(size_t(1), host.ime->_smart.units.size());
            host.Type(L"hqi oan ");
            Same((wanted[0] + L"我們").c_str(), host.Value());
            host.Press(VK_BACK);
            host.Press(VK_BACK);
            Same(wanted[0].c_str(), host.Value());
            host.Press(VK_BACK);
            Assert::IsFalse(host.Composing());
            Same(L"", host.store.text);
            Same(L"", EmojiOn::Uses(), L"The user removed the emoji");
        }

        TEST_METHOD(EmojiInTwoCodeMode)
        {
            Host host;
            EmojiOn on;
            const auto code = host.Code(L"大");
            host.Type(code.c_str());
            Same(L"大", host.Value());
            auto places = EmojiPlaces(host);
            Assert::AreEqual(Emoji::Limit, places.size());
            const auto emoji = ListItem(host, places[0]);
            Same(Emoji::Find(L"大")[0].c_str(), emoji);
            host.ime->_pUIPresenter->_SetCandidateSelection(int(places[0]), FALSE);
            host.ime->_pUIPresenter->Finalize();
            Same(emoji.c_str(), host.Value());
            Same(emoji.c_str(), host.store.text);
            Assert::IsTrue(host.Composing());
            host.Type(code.c_str());
            Same((emoji + L"大").c_str(), host.Value());
            Assert::IsTrue(!EmojiPlaces(host).empty());
            host.Press(VK_RETURN);
            Same((emoji + L"大").c_str(), host.store.text);
            Same((emoji + L"1 ").c_str(), EmojiOn::Uses());
            for (const auto& row : Rows()) Assert::IsTrue(row.find(emoji) == Text::npos, row.c_str());
        }

        // Space moves to the next page only when the words need more than one page.
        TEST_METHOD(EmojiDoNotChangeTheSpaceKey)
        {
            const UINT page = 10;
            CangjieHost host(0, IME_MODE::IME_MODE_PHONETIC);
            Assert::IsTrue(!!CConfig::GetSpaceAsPageDown(), L"The default of 注音");
            for (const bool emoji : { false, true })
            {
                std::unique_ptr<EmojiOn> on;
                if (emoji) on = std::make_unique<EmojiOn>();
                host.Clear();
                host.Type(L"a83");
                Same(L"馬", host.At(0));
                const UINT words = host.Count() - UINT(EmojiPlaces(host).size());
                Assert::IsTrue(words > 1 && words < page);
                Assert::AreEqual(emoji, host.Count() > page, L"Only the emoji make a second page");
                host.Press(VK_SPACE);
                Same(L"馬", host.store.text);
                Assert::IsFalse(host.Composing());

                // These words have more than one page.
                host.Clear();
                host.Type(L"u4");
                Assert::IsTrue(host.Count() - EmojiPlaces(host).size() > page);
                host.Press(VK_SPACE);
                Assert::IsTrue(host.Composing());
                Assert::IsTrue(host.ime->_pUIPresenter->_GetCandidateSelection() > 0, L"The next page");
            }
            // On the page of the emoji, Space sends the marked emoji.
            EmojiOn on;
            host.Clear();
            host.Type(L"a83");
            host.Press(VK_NEXT);
            const UINT place = UINT(host.ime->_pUIPresenter->_GetCandidateSelection());
            Assert::IsTrue(place > 0 && host.List()->_candidateList.GetAt(place)->_IsEmoji);
            const Text wanted = ListItem(host, place);
            host.Press(VK_SPACE);
            Same(wanted.c_str(), host.store.text);
        }

        // The live list of 打字時同步組字 has the same rule.
        TEST_METHOD(EmojiDoNotChangeTheSpaceKeyInTheLiveList)
        {
            CangjieHost host(0);
            CConfig::SetAutoCompose(TRUE);
            CConfig::SetSpaceAsPageDown(TRUE);
            EmojiOn on;
            int found = 0;
            for (const wchar_t* code : { L"hqi", L"oan", L"yrmmr", L"nohto", L"dvii", L"eomn", L"jmso", L"mfj", L"yrhn", L"hoinv" })
            {
                host.Clear();
                host.Type(code);
                const UINT words = host.Count() - UINT(EmojiPlaces(host).size());
                if (host.ime->_candidateMode != CANDIDATE_MODE::CANDIDATE_INCREMENTAL || words > 10 || host.Count() <= 10) continue;
                ++found;
                const Text first = host.At(0);
                host.Press(VK_SPACE);
                Same(first.c_str(), host.store.text, code);
            }
            Logger::WriteMessage((std::to_wstring(found) + L" codes\n").c_str());
            CConfig::SetAutoCompose(FALSE);
            CConfig::SetSpaceAsPageDown(FALSE);
            Assert::IsTrue(found > 0, L"No list has only emoji on its second page");
        }

        // A direct mark key selects a word of the page, or it inserts its mark. It does not select an emoji.
        TEST_METHOD(EmojiDoNotTakeTheMarkKeysInTwoCodeMode)
        {
            for (const bool emoji : { false, true })
            {
                Host host;
                std::unique_ptr<EmojiOn> on;
                if (emoji) on = std::make_unique<EmojiOn>();
                host.Type(L",7");
                Same(L"貓", host.Value());
                const auto places = EmojiPlaces(host);
                Assert::AreEqual(emoji, !places.empty());
                const UINT words = host.List()->_candidateList.Count() - UINT(places.size());
                Assert::IsTrue(words < 4, L"The key - has the fourth place");
                host.Type(L"-");
                Same(L"貓。", host.Value());
                Same(L"貓。", host.store.text);
                if (!emoji) continue;

                // The keypad selects each item of the page.
                host.Clear();
                host.Type(L",7");
                const Text wanted = ListItem(host, places[0]);
                Assert::AreEqual(L'\'', host.List()->_KeyLabel(0, 0));
                Assert::AreEqual(wchar_t(L'1' + places[0]), host.List()->_KeyLabel(places[0], places[0]), L"The list shows the key of the keypad");
                host.Press(VK_NUMPAD1 + places[0]);
                Same(wanted.c_str(), host.Value());

                // No word is on the second page.
                host.Clear();
                host.Type(L",7");
                if (words + places.size() > 10)
                {
                    host.Press(VK_DOWN);
                    host.Type(L"-");
                    Same(L"貓。", host.Value());
                }

                // The list that Down opens takes all keys. A mark key is a selection key there.
                Host opened(false);
                CConfig::SetEmojiCandidate(TRUE); // The host reads the settings again.
                opened.Type(L",7");
                opened.Press(VK_DOWN);
                const auto shown = EmojiPlaces(opened);
                Assert::IsTrue(!shown.empty() && shown[0] < 4);
                const Text fourth = ListItem(opened, 3);
                Assert::AreEqual(L'-', opened.List()->_KeyLabel(3, 3));
                opened.Type(L"-");
                Same(fourth.c_str(), opened.Value());
            }
        }

        // The insertion point stays in 二碼模式, also after an emoji.
        TEST_METHOD(EmojiKeepsTheInsertionPointInTwoCodeMode)
        {
            const auto finalize = [](Host& host, UINT place) {
                host.ime->_pUIPresenter->_SetCandidateSelection(int(place), FALSE);
                host.ime->_pUIPresenter->Finalize();
            };
            Host host;
            EmojiOn on;
            const auto code = host.Code(L"大");
            const Text three = L",7" + code + L",7";
            for (const unsigned start : { 0u, 1u })
            {
                host.Clear();
                host.Type(three.c_str());
                host.Press(VK_HOME);
                if (start) host.Press(VK_RIGHT);
                const size_t caret = host.Caret(), cursor = host.ime->_smart.cursor;
                Same(L"貓大貓", host.Value());
                auto places = EmojiPlaces(host);
                Assert::IsTrue(!places.empty());
                // First a word, then the emoji.
                finalize(host, host.ime->_smart.menuSelection());
                Same(L"貓大貓", host.Value());
                Assert::AreEqual(cursor, host.ime->_smart.cursor);
                places = EmojiPlaces(host);
                Assert::IsTrue(!places.empty());
                const Text emoji = ListItem(host, places[0]);
                finalize(host, places[0]);
                Assert::AreEqual(caret, host.Caret());
                Assert::AreEqual(cursor, host.ime->_smart.cursor);
                Same((start ? L"貓" + emoji + L"貓" : emoji + L"大貓").c_str(), host.Value());
                host.Type(L",7");
                Same((start ? L"貓貓" + emoji + L"貓" : L"貓" + emoji + L"大貓").c_str(), host.Value());
            }
            // At the end of the text, the next character follows the emoji, also when the emoji replaces a phrase.
            host.Clear();
            host.Type((host.Code(L"飛") + host.Code(L"機")).c_str());
            Same(L"飛機", host.Value());
            const auto places = EmojiPlaces(host);
            Assert::IsTrue(!places.empty());
            finalize(host, places[0]);
            const Text emoji = host.Value();
            Assert::AreEqual(size_t(1), host.ime->_smart.units.size());
            host.Type(code.c_str());
            Same((emoji + L"大").c_str(), host.Value());
        }

        // The user can pick an emoji in a private field, but DIME does not count it.
        TEST_METHOD(EmojiInAPrivateFieldDoesNotCount)
        {
            for (const int selection : { 0, 2 })
            {
                CangjieHost host(selection);
                EmojiOn on;
                host.store.scopes = { IS_PRIVATE };
                host.Type(L"k ");
                if (selection == 2) host.Press(VK_DOWN);
                const auto places = EmojiPlaces(host);
                Assert::IsTrue(!places.empty());
                const auto emoji = ListItem(host, places[0]);
                PickPlace(host, places[0]);
                if (selection == 2) host.Press(VK_RETURN);
                Same(emoji.c_str(), host.store.text);
                Same(L"", EmojiOn::Uses());
                SameRows({});
            }
        }

        // The windows draw the emoji with the emoji font. DIME_TEST_PICTURE_DIR gets the pictures.
        TEST_METHOD(EmojiPictures)
        {
            ListWindows windows;
            ULONG_PTR token = 0;
            Gdiplus::GdiplusStartupInput input;
            Gdiplus::GdiplusStartup(&token, &input, nullptr);
            const auto horizontal = CConfig::GetHorizontalCandidate();
            const auto color = CConfig::GetColorMode();
            const UINT size = CConfig::GetFontSize();
            for (const BOOL wide : { FALSE, TRUE })
                for (const auto theme : { IME_COLOR_MODE::IME_COLOR_MODE_LIGHT, IME_COLOR_MODE::IME_COLOR_MODE_DARK })
                    for (const UINT points : { 12u, 24u })
                    {
                        CangjieHost host(0);
                        EmojiOn on;
                        CConfig::SetHorizontalCandidate(wide);
                        CConfig::SetColorMode(theme);
                        CConfig::SetFontSize(points);
                        CConfig::SetDefaultTextFont();
                        host.Type(L"k ");
                        const auto places = EmojiPlaces(host);
                        Assert::AreEqual(Emoji::Limit, places.size());
                        // Move as the arrow keys do. They keep the pages.
                        host.List()->_MoveSelection(int(places[1]) - host.ime->_pUIPresenter->_GetCandidateSelection(), FALSE);
                        const Text name = Text(L"emoji-") + (wide ? L"horizontal" : L"vertical") +
                            (theme == IME_COLOR_MODE::IME_COLOR_MODE_DARK ? L"-dark-" : L"-light-") + std::to_wstring(points);
                        const auto withEmoji = Paint(host, name);
                        // Without the mark, the candidate font draws the same text in another way.
                        for (const UINT place : places) host.List()->_candidateList.GetAt(place)->_IsEmoji = false;
                        Assert::IsTrue(withEmoji != Paint(host, L""), name.c_str());
                    }
            CConfig::SetHorizontalCandidate(horizontal);
            CConfig::SetColorMode(color);
            CConfig::SetFontSize(size);
            CConfig::SetDefaultTextFont();
            Gdiplus::GdiplusShutdown(token);
        }
        // Draw the list into a bitmap. The result has all pixels.
        static std::vector<DWORD> Paint(Host& host, const Text& name)
        {
            const HWND window = host.List()->_GetWnd();
            RECT rect = {};
            HDC screen = GetDC(window), dc = CreateCompatibleDC(screen);
            // The first painting finds the width of the list.
            for (int round = 0; round < 2; ++round)
            {
                GetClientRect(window, &rect);
                PAINTSTRUCT paint = {};
                paint.rcPaint = rect;
                HBITMAP bitmap = CreateCompatibleBitmap(screen, max(1L, rect.right), max(1L, rect.bottom));
                HGDIOBJ old = SelectObject(dc, bitmap);
                host.List()->_OnPaint(dc, &paint);
                host.List()->_ResizeWindow();
                SelectObject(dc, old);
                DeleteObject(bitmap);
            }
            GetClientRect(window, &rect);
            BITMAPINFO info = { { sizeof(BITMAPINFOHEADER), rect.right, -rect.bottom, 1, 32, BI_RGB } };
            void* bits = nullptr;
            HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
            Assert::IsTrue(bitmap && rect.right > 0 && rect.bottom > 0,
                (name + L" " + std::to_wstring(rect.right) + L" x " + std::to_wstring(rect.bottom) + L" " + std::to_wstring(IsWindow(window))).c_str());
            HGDIOBJ old = SelectObject(dc, bitmap);
            PAINTSTRUCT paint = {};
            paint.rcPaint = rect;
            host.List()->_OnPaint(dc, &paint);
            GdiFlush();
            const auto* first = static_cast<const DWORD*>(bits);
            std::vector<DWORD> pixels(first, first + size_t(rect.right) * rect.bottom);
            SelectObject(dc, old);
            WCHAR folder[MAX_PATH] = {};
            if (!name.empty() && GetEnvironmentVariableW(L"DIME_TEST_PICTURE_DIR", folder, MAX_PATH))
            {
                const CLSID png = { 0x557cf406, 0x1a04, 0x11d3, { 0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e } };
                Gdiplus::Bitmap image(bitmap, nullptr);
                Assert::IsTrue(image.Save((Text(folder) + L"\\" + name + L".png").c_str(), &png) == Gdiplus::Ok, name.c_str());
            }
            DeleteObject(bitmap);
            DeleteDC(dc);
            ReleaseDC(window, screen);
            return pixels;
        }

        // The search runs in the thread of the keys.
        TEST_METHOD(EmojiSearchTime)
        {
            EmojiOn on;
            LARGE_INTEGER start, end, second;
            QueryPerformanceFrequency(&second);
            std::vector<double> times;
            for (int round = 0; round < 20; ++round)
                for (const wchar_t* word : { L"大", L"飛機", L"我們", L"一", L"日本", L"龘" })
                {
                    QueryPerformanceCounter(&start);
                    Emoji::Find(word);
                    QueryPerformanceCounter(&end);
                    times.push_back(1000.0 * (end.QuadPart - start.QuadPart) / second.QuadPart);
                }
            std::sort(times.begin(), times.end());
            Logger::WriteMessage((L"Emoji search ms: median=" + std::to_wstring(times[times.size() / 2]) + L" max=" + std::to_wstring(times.back()) + L"\n").c_str());
            Assert::IsTrue(times[times.size() / 2] < 5);
        }
#endif
#else
        TEST_METHOD(CppCoreHasNoTwoCodeMode)
        {
            const BOOL saved = CConfig::GetDayiTwoCode();
            CConfig::SetDayiTwoCode(TRUE);
            const bool active = CConfig::HasTwoCodeMode() || CConfig::DayiTwoCodeMode(IME_MODE::IME_MODE_DAYI);
            CConfig::SetDayiTwoCode(saved);
            Assert::IsFalse(active);
        }
#endif

        // A file for one test. The destructor removes it.
        struct TestFile
        {
            fs::path path;
            TestFile(const fs::path& target, const Text& rows) : path(target)
            {
                Assert::IsFalse(fs::exists(path), path.c_str());
                const Text text = L"\xFEFF%selkey 1234567890\r\n%keyname begin\r\na\t甲\r\nb\t乙\r\nc\t丙\r\nd\t丁\r\nh\t戊\r\no\t己\r\np\t庚\r\nu\t辛\r\n%keyname end\r\n%chardef begin\r\n" + rows + L"%chardef end\r\n";
                std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(text.data()), text.size() * sizeof(wchar_t));
            }
            explicit TestFile(const wchar_t* name) : path(profile->root / L"programs\\DIME" / name)
            {
                fs::copy_file(InstallerDirectory() / name, path, fs::copy_options::overwrite_existing);
            }
            ~TestFile() { std::error_code error; fs::remove(path, error); }
        };

        // The user selects the second candidate 20 times. The list keeps the order of the table in all input methods.
        TEST_METHOD(SelectionsKeepTheOrderOfTheTable)
        {
            ArrayTables tables;
            fs::copy_file(InstallerDirectory() / L"Array.cin", tables.installed / L"Array.cin", fs::copy_options::overwrite_existing);
            const TestFile phonetic(L"bpmf-ext.cin"), generic(ConversionTable::Folder() / L"Generic.cin", L"a\t甲\r\na\t乙\r\na\t丙\r\n");
#ifndef DIME_RUST_STORE
            // Only the Rust build has the installed table of 倉頡.
            const TestFile own(ConversionTable::Folder() / L"Cangjie.cin", L"a\t日\r\na\t曰\r\n");
#endif
            const struct { IME_MODE mode; const wchar_t* code; const wchar_t* second; } inputs[] = {
                { IME_MODE::IME_MODE_DAYI, L"qc ", L"乭" }, { IME_MODE::IME_MODE_ARRAY, L"q ", L"七" },
                { IME_MODE::IME_MODE_PHONETIC, L"fu4", L"氣" }, { IME_MODE::IME_MODE_CANGJIE, L"a ", L"曰" },
                { IME_MODE::IME_MODE_GENERIC, L"a ", L"乙" } };
            for (const auto& input : inputs)
                for (const int selection : { 0, 1 })
                {
                    if (input.mode == IME_MODE::IME_MODE_DAYI && !fs::exists(WindowsTable())) continue;
                    const Text name = std::to_wstring(int(input.mode)) + L" " + std::to_wstring(selection);
                    Text first;
                    // The second object stands for an application that starts later.
                    for (int start = 0; start < 2; ++start)
                    {
                        Host host(true, L"", false, input.mode, selection);
                        CConfig::SetDayiTwoCode(FALSE);
                        CConfig::SetPreselectCandidate(selection);
                        CConfig::SetAutoCompose(FALSE);
                        CConfig::SetMakePhrase(FALSE);
                        CConfig::WriteConfig(input.mode, FALSE);
                        CConfig::LoadConfig(input.mode);
                        for (int pick = 0; pick < (start ? 1 : 20); ++pick)
                        {
                            host.Clear();
                            host.Type(input.code);
                            UINT count = 0;
                            Assert::IsNotNull(host.ime->_pUIPresenter);
                            host.ime->_pUIPresenter->GetCount(&count);
                            Assert::IsTrue(count > 1, (name + L" start " + std::to_wstring(start) + L" pick " + std::to_wstring(pick) + L" count " + std::to_wstring(count) + L" " + host.store.text).c_str());
                            Text list;
                            for (UINT i = 0; i < count; ++i)
                            {
                                CComBSTR word;
                                Assert::AreEqual(S_OK, host.ime->_pUIPresenter->GetString(i, &word));
                                list += Text(word, word.Length()) + L" ";
                                if (i == 1) Same(input.second, Text(word, word.Length()), name.c_str());
                            }
                            if (first.empty()) first = list;
                            Same(first.c_str(), list, name.c_str());
                            const wchar_t key[] = { host.engine->GetCandidateListIndexRange()->GetAt(1)->Printable, 0 };
                            host.Type(key);
                            Same(input.second, host.store.text, name.c_str());
                            Smart::LearningQueue::get().wait();
                        }
                    }
                }
        }

        // The list that ↓ opens in 智慧選字 and the list of 二碼模式. The characters have the order of the table, and the phrases have
        // the order of the supplied model. Learning changes the text and the highlight, and it moves no entry. A phrase that is only learned comes at the end.
        TEST_METHOD(LearningMovesNoEntryOfASmartList)
        {
            ArrayTables tables;
            fs::copy_file(InstallerDirectory() / L"Array.cin", tables.installed / L"Array.cin", fs::copy_options::overwrite_existing);
            const TestFile phonetic(L"bpmf-ext.cin"), generic(ConversionTable::Folder() / L"Generic.cin",
                L"a\t甲\r\na\t乙\r\na\t丙\r\nb\t不\r\nb\t大\r\nb\t夫\r\nc\t小\r\nc\t水\r\n");
#ifndef DIME_RUST_STORE
            const TestFile own(ConversionTable::Folder() / L"Cangjie.cin",
                L"a\t日\r\na\t曰\r\na\t昌\r\nhup\t息\r\nhup\t憩\r\nod\t休\r\nod\t人\r\n");
#endif
            const auto list = [](Host& host) {
                UINT count = 0;
                std::vector<Text> words;
                if (host.ime->_pUIPresenter) host.ime->_pUIPresenter->GetCount(&count);
                for (UINT i = 0; i < count; ++i)
                {
                    CComBSTR word;
                    Assert::AreEqual(S_OK, host.ime->_pUIPresenter->GetString(i, &word));
                    words.emplace_back(word, word.Length());
                }
                return words;
            };
            // The entries before the learning have the same places. The entries after them are the learned phrases.
            const auto check = [](const std::vector<Text>& first, const std::vector<Text>& now, const Text& name) {
                bool same = now.size() >= first.size() && std::equal(first.begin(), first.end(), now.begin());
                for (size_t i = first.size(); i < now.size(); ++i) same &= now[i].size() > 1 && !IS_HIGH_SURROGATE(now[i][0]);
                if (same) return;
                Text shown;
                for (const auto& word : now) shown += word + L" ";
                Assert::Fail((name + L": " + shown).c_str());
            };
            // One character and a phrase of two characters
            struct Case { IME_MODE mode; bool twoKeys; const wchar_t* one; const wchar_t* two; };
            const Case inputs[] = {
                { IME_MODE::IME_MODE_DAYI, false, L"qc ", L"at lg " }, { IME_MODE::IME_MODE_ARRAY, false, L"k ", L"z c " },
                { IME_MODE::IME_MODE_PHONETIC, false, L"fu4", L"g4g6" }, { IME_MODE::IME_MODE_CANGJIE, false, L"a ", L"od hup " },
                { IME_MODE::IME_MODE_GENERIC, false, L"a ", L"b c " },
#ifdef DIME_TWO_CODE
                { IME_MODE::IME_MODE_DAYI, true, L"at", L"atlg" },
#endif
            };
            for (const auto& input : inputs)
            {
                if (input.mode == IME_MODE::IME_MODE_DAYI && !fs::exists(WindowsTable())) continue;
                const Text name = std::to_wstring(int(input.mode)) + (input.twoKeys ? L" 二碼" : L"");
                const auto set = [&](int selection) {
                    if (input.twoKeys) return;
                    CConfig::SetDayiTwoCode(FALSE);
                    CConfig::SetPreselectCandidate(selection);
                    CConfig::SetAutoCompose(FALSE);
                    CConfig::SetMakePhrase(FALSE);
                    CConfig::WriteConfig(input.mode, FALSE);
                    CConfig::LoadConfig(input.mode);
                };
                std::vector<Text> table;
                {
                    Host host(true, L"", false, input.mode, 0);
                    set(0);
#ifdef DIME_TWO_CODE
                    if (input.twoKeys) table = host.engine->TwoCode().Find(input.one);
                    else
#endif
                    {
                        host.Type(input.one);
                        table = list(host);
                    }
                    Assert::IsTrue(table.size() > 1, (name + L": the table has one word").c_str());
                }
                for (const auto* code : { input.one, input.two })
                {
                    Host host(true, L"", false, input.mode, 2);
                    set(2);
                    const auto open = [&] {
                        host.Clear();
                        host.Type(code);
                        if (!input.twoKeys) host.Press(VK_DOWN);
                        return list(host);
                    };
                    const auto first = open();
                    Assert::IsTrue(first.size() > 1, (name + L" " + code + L": the list has one word").c_str());
                    // The list of 注音 also has the readings that 手動選字 leaves out. They come after the others.
                    const bool longer = input.mode == IME_MODE::IME_MODE_PHONETIC && first.size() > table.size();
                    if (code == input.one) Assert::IsTrue(longer ? std::equal(table.begin(), table.end(), first.begin()) : first == table, (name + L": the list has not the order of the table").c_str());
                    else Assert::IsTrue(first[0].size() > 1 && !IS_HIGH_SURROGATE(first[0][0]), (name + L": no phrase").c_str());
                    for (int pick = 1; pick <= 20; ++pick)
                    {
                        host.ime->_pUIPresenter->_SetCandidateSelection(1, FALSE);
                        host.ime->_pUIPresenter->Finalize();
                        host.Press(VK_RETURN);
                        Assert::AreNotEqual(Text::npos, host.store.text.find(first[1]), (name + L" " + host.store.text).c_str());
                        Assert::IsFalse(Rows().empty(), (name + L": DIME learned nothing").c_str());
                        check(first, open(), name + L" " + code + L" " + std::to_wstring(pick));
                    }
                    if (input.twoKeys && code == input.one)
                    {
                        // Many characters have the same two keys, so one learned character has a small effect and the model still decides.
                        // docs/DESIGN_SMART_IM.md of lime-core, section 4.2, has the rule. DIME keeps the uses, and the text is an entry of the list.
                        const auto rows = Rows();
                        const Text learned = L"@#e/" + Text(code) + L"=" + first[1] + L":20";
                        Assert::IsTrue(std::find(rows.begin(), rows.end(), learned) != rows.end(), (name + L" " + NextWordHost::Join(rows)).c_str());
                        Assert::IsTrue(std::find(first.begin(), first.end(), host.Value()) != first.end(), (name + L" " + host.Value()).c_str());
                        continue;
                    }
                    // The highlight and the text show the learned word.
                    Assert::AreNotEqual(Text::npos, host.Value().find(first[1]), (name + L" " + host.Value()).c_str());
                    Same(first[1].c_str(), first[host.ime->_smart.menuSelection()], name.c_str());
                }
                // One learned phrase, a second use, and then three learned phrases. A code pair with fewer than three new phrases stops early.
                bool tested = false;
                for (const Text& code : { Text(input.two), Text(input.one) + input.one })
                {
                    if (tested) break;
                    Host host(true, L"", false, input.mode, 2);
                    set(2);
                    const auto open = [&] {
                        host.Clear();
                        host.Type(code.c_str());
                        if (!input.twoKeys) host.Press(VK_DOWN);
                        return list(host);
                    };
                    const auto first = open();
                    Assert::AreEqual(size_t(2), host.ime->_smart.units.size(), name.c_str());
                    std::vector<Text> made; // Rare characters are only in the list of 倉頡, so their phrases need the keys of the selection.
                    for (const auto& head : host.ime->_smart.units[0].words)
                        for (const auto& last : host.ime->_smart.units[1].words)
                            if (made.size() < 3 && head.size() + last.size() == 2 && std::find(first.begin(), first.end(), head + last) == first.end()) made.push_back(head + last);
                    if (made.size() < 3) continue;
                    tested = true;
                    const int uses[] = { 2, 2, 1, 0 };
                    for (size_t i = 0; i < std::size(uses); ++i)
                    {
                        Smart::remember({ made[uses[i]] }, {}, host.ime->_smart.dataGeneration);
                        Smart::LearningQueue::get().wait();
                        const auto now = open();
                        check(first, now, name + L" learned " + std::to_wstring(i));
                        std::vector<Text> wanted(made.begin() + uses[i], made.end());
                        Text shown;
                        for (size_t k = first.size(); k < now.size(); ++k) shown += now[k] + L" ";
                        shown += L"| ";
                        for (const auto& word : wanted) shown += word + L" ";
                        Assert::IsTrue(std::vector<Text>(now.begin() + first.size(), now.end()) == wanted, (name + L" " + code + L": the end of the list " + shown).c_str());
                        Assert::IsTrue(host.ime->_smart.menuSelection() < first.size(), (name + L": the highlight moved to a learned phrase").c_str());
                    }
                    // The entry at the end can be selected.
                    host.ime->_pUIPresenter->_SetCandidateSelection(int(first.size()) + 1, FALSE);
                    host.ime->_pUIPresenter->Finalize();
                    host.Press(VK_RETURN);
                    Assert::AreNotEqual(Text::npos, host.store.text.find(made[1]), (name + L" " + host.store.text).c_str());
                }
                Assert::IsTrue(tested, (name + L": fewer than three new phrases").c_str());
            }
        }

#ifdef DIME_RUST_STORE
        // The code xi of 倉頡 has 、 and then 丶 and 广. 智慧選字 gives 、 until the user selects another character for this code.
        TEST_METHOD(CangjieGivesTheMarkUntilTheUserSelects)
        {
            const struct { const wchar_t* keys; const wchar_t* text; UINT left; } inputs[] = {
                { L"xi ", L"、", 0 }, { L"hqi oan xi ", L"我們、", 0 }, { L"xi hqi oan ", L"、我們", 2 }, { L"hqi oan xi hqi oan ", L"我們、我們", 2 } };
            for (const auto& input : inputs)
                for (const UINT place : { 1u, 2u })
                {
                    CangjieHost host(2);
                    const auto open = [&] {
                        host.Clear();
                        host.Type(input.keys);
                        const Text text = host.Value();
                        for (UINT i = 0; i < input.left; ++i) host.Press(VK_LEFT);
                        host.Press(VK_DOWN);
                        return text;
                    };
                    Same(input.text, open());
                    Assert::AreEqual(3u, host.Count());
                    Same(L"、丶广", host.At(0) + host.At(1) + host.At(2));
                    const Text word = host.At(place);
                    Text wanted = input.text;
                    wanted.replace(wanted.find(L'、'), 1, word);
                    PickPlace(host, place);
                    Same(wanted.c_str(), host.Value());
                    host.Press(VK_RETURN);
                    Same(wanted.c_str(), host.store.text);
                    Smart::LearningQueue::get().wait();
                    Same(wanted.c_str(), open(), L"DIME learned the selection");
                    Same(L"、丶广", host.At(0) + host.At(1) + host.At(2), L"The order stays");
                }
        }

        // The table has a sign for 痲 (kdd), because it got this row later. The sign gives only the place in the list. 智慧選字 can use each
        // character of the table: the text around the code decides, and without such a text the first row stays.
        TEST_METHOD(CangjieUsesEachCharacterOfTheTable)
        {
            CangjieHost host(2);
            host.Type(L"kdd ");
            Same(L"痳", host.Value(), L"The first row of the table");
            host.Press(VK_DOWN);
            Assert::AreEqual(3u, host.Count());
            Same(L"痳㚞痲", host.At(0) + host.At(1) + host.At(2));
            host.Clear();
            host.Type(L"kdd khni ");
            Same(L"痲瘋", host.Value(), L"The user made no selection");
            host.Press(VK_RETURN);
            Same(L"痲瘋", host.store.text);
        }
#endif

        // 繁簡. The Rust build converts with lime-core, except with an own TCSC.cin of the user or after an error of lime-core. The other build always
        // reads TCSC.cin: the user folder has a copy of it, and each application process reads it one time.
        struct ConversionTable
        {
            fs::path installed = profile->root / L"programs\\DIME\\TCSC.cin", copy = Folder() / L"TCSC.cin", previous = Folder() / L"TCSC.old.cin";
            const BOOL convert = CConfig::GetDoHanConvert();
            ConversionTable() { Clear(); }
            ~ConversionTable()
            {
                Clear();
                CConfig::SetDoHanConvert(convert);
            }
            void Clear()
            {
                fs::remove(copy);
                for (const auto& path : Saved()) fs::remove_all(path);
            }
            static std::vector<fs::path> Saved()
            {
                std::vector<fs::path> paths;
                for (const auto& entry : fs::directory_iterator(Folder()))
                    if (entry.path().filename().wstring().rfind(L"TCSC.old", 0) == 0) paths.push_back(entry.path());
                return paths;
            }
            static fs::path Folder()
            {
                wchar_t roaming[MAX_PATH] = {};
                SHGetSpecialFolderPathW(nullptr, roaming, CSIDL_APPDATA, FALSE);
                fs::create_directories(fs::path(roaming) / L"DIME");
                return fs::path(roaming) / L"DIME";
            }
            static std::string Read(const fs::path& path)
            {
                std::ifstream file(path, std::ios::binary);
                return { std::istreambuf_iterator<char>(file), {} };
            }
            static void Write(const fs::path& path, const Text& rows)
            {
                const Text text = L"\xFEFF%chardef begin\r\n" + rows + L"%chardef end\r\n";
                std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(text.data()), text.size() * sizeof(wchar_t));
            }
            void Age(std::chrono::hours hours) const { fs::last_write_time(copy, fs::last_write_time(installed) - hours); }
            // A new object stands for an application that starts later.
            static Text Convert(const Text& text)
            {
                Host host;
                CConfig::SetDoHanConvert(TRUE);
                return Convert(host, text);
            }
            static Text Convert(Host& host, const Text& text)
            {
                CStringRange from, to;
                Assert::IsTrue(!!host.engine->GetSCFromTC(&from.Set(text.c_str(), text.size()), &to), L"The table TCSC.cin is missing");
                const Text result(to.Get(), to.GetLength());
                delete[] to.Get();
                return result;
            }
        };

        TEST_METHOD(ConversionTableGivesEachRow)
        {
            ConversionTable table;
            // In the Rust build, this test compares the file with the table of lime-core.
            const std::string data = ConversionTable::Read(InstallerDirectory() / L"TCSC.cin");
            const Text file(reinterpret_cast<const wchar_t*>(data.data()), data.size() / sizeof(wchar_t));
            const auto single = [](const Text& text) { return text.size() == 1 || (text.size() == 2 && IS_SURROGATE_PAIR(text[0], text[1])); };
            std::map<Text, Text> rows;
            size_t large = 0;
            for (size_t tab = file.find(L'\t'); tab != Text::npos; tab = file.find(L'\t', tab + 1))
            {
                const size_t start = file.rfind(L'\n', tab) + 1, end = file.find(L'\r', tab);
                const Text key = file.substr(start, tab - start), value = file.substr(tab + 1, end - tab - 1);
                Assert::IsTrue(single(key) && single(value), L"A row has more than one character on a side");
                Assert::IsTrue(rows.emplace(key, value).second, L"A character has two rows");
                large += key.size() == 2;
            }
            Assert::AreEqual(size_t(3078), rows.size());
            Assert::AreEqual(size_t(66), large);

            Text from, expected, others = L"abc，。「」𠀀𪚥✈️👨‍👩‍👧";
            for (const auto& row : rows) { from += row.first; expected += row.second; }
            Assert::IsTrue(expected.size() < from.size(), L"No character becomes shorter");
            // Characters without a row: each result of a row, and each eighth character of the main block.
            for (const auto& row : rows) if (!rows.count(row.second)) others += row.second;
            for (wchar_t c = 0x4E00; c < 0x9FFF; c += 8) if (!rows.count(Text(1, c))) others += c;
            Host host;
            CConfig::SetDoHanConvert(TRUE);
            Same(expected.c_str(), ConversionTable::Convert(host, from));
            Same(others.c_str(), ConversionTable::Convert(host, others));
#ifdef DIME_RUST_STORE
            // lime-core refuses a text with one half of a surrogate pair. Then DIME reads the file, with the same result.
            Assert::IsNull(host.engine->_pTCSCTableDictionaryEngine);
            Same((expected + L"\xD840").c_str(), ConversionTable::Convert(host, from + L"\xD840"));
            Same((others + L"⾒\xD840").c_str(), ConversionTable::Convert(host, others + L"⾒\xD840"));
            Assert::IsNotNull(host.engine->_pTCSCTableDictionaryEngine);
            Assert::IsFalse(fs::exists(table.copy), L"DIME made a copy of the table");
#endif
        }

        // The application gets a shorter text than the user typed. The insertion point is before the last character.
        // Windows permits a write only in an edit session.
        class Session : public CEditSessionBase
        {
        public:
            Session(CDIME* ime, ITfContext* context, std::function<HRESULT(TfEditCookie)> work) : CEditSessionBase(ime, context), _work(std::move(work)) {}
            STDMETHODIMP DoEditSession(TfEditCookie ec) { return _work(ec); }
        private:
            std::function<HRESULT(TfEditCookie)> _work;
        };
        static HRESULT Edit(Host& host, std::function<HRESULT(TfEditCookie)> work)
        {
            CComPtr<Session> session;
            session.Attach(new Session(host.ime, host.context, std::move(work)));
            HRESULT result = E_FAIL;
            const HRESULT request = host.context->RequestEditSession(host.ime->_tfClientId, session, TF_ES_SYNC | TF_ES_READWRITE, &result);
            return FAILED(request) ? request : result;
        }

        TEST_METHOD(ConversionCanMakeTheTextShorter)
        {
            for (const BOOL convert : { FALSE, TRUE })
            {
                Host host(true, L"XYZ");
                host.Mode(false);
                host.Type(L"at lg ");
                auto& first = host.ime->_smart.units[0];
                first.words[first.selected] = L"\U000289AB"; // 𨦫 becomes 䦀.
                host.ime->_smart.cursor = 0;
                CConfig::SetDoHanConvert(convert);
                const auto result = Edit(host, [&](TfEditCookie ec) { return host.ime->_CommitSmart(ec, host.context, 0, true); });
                CConfig::SetDoHanConvert(FALSE);
                Assert::AreEqual(S_OK, result);
                Same(convert ? L"XYZ䦀好" : L"XYZ\U000289AB好", host.store.text);
                Assert::AreEqual(LONG(convert ? 4 : 5), host.store.first);
            }
        }

#ifdef DIME_RUST_STORE
        // lime-core has the table. An own TCSC.cin of the user has priority, as in 1.3, and DIME does not change the file.
        TEST_METHOD(ConversionReadsAnOwnFileFirst)
        {
            ConversionTable table;
            Same(L"叠", ConversionTable::Convert(L"疊"));
            Assert::IsFalse(fs::exists(table.copy), L"DIME made a copy of the table");
            ConversionTable::Write(table.copy, L"疊\t甲\r\n");
            const std::string own = ConversionTable::Read(table.copy);
            for (const int hours : { 24, -24 })
            {
                table.Age(std::chrono::hours(hours));
                // The own file alone gives the result. A character without a row stays.
                Same(L"甲國", ConversionTable::Convert(L"疊國"));
                Same(L"甲\xD840", ConversionTable::Convert(L"疊\xD840"));
                Assert::IsTrue(own == ConversionTable::Read(table.copy), L"The own file changed");
                Assert::AreEqual(size_t(0), ConversionTable::Saved().size());
            }
            Host host;
            CConfig::SetDoHanConvert(TRUE);
            Same(L"甲", ConversionTable::Convert(host, L"疊"));
            // The user changes the file while the application runs. The new file has another length.
            ConversionTable::Write(table.copy, L"疊\t乙\r\n國\t丙\r\n");
            Same(L"乙丙", ConversionTable::Convert(host, L"疊國"));
            // A file in UTF-8 is good too.
            std::ofstream(table.copy, std::ios::binary) << u8"%chardef begin\n疊\t丁\n%chardef end\n";
            Same(L"丁國", ConversionTable::Convert(host, L"疊國"));
            // An empty file and a file without a row are no own table.
            for (const char* const empty : {"", "%chardef begin\n%chardef end\n"})
            {
                std::ofstream(table.copy, std::ios::binary) << empty;
                Same(L"叠国", ConversionTable::Convert(host, L"疊國"));
            }
            // An earlier DIME copied its supplied file into this folder. It is not an own file.
            fs::copy_file(table.installed, table.copy, fs::copy_options::overwrite_existing);
            Same(L"叠国", ConversionTable::Convert(host, L"疊國"));
            Same(L"叠\xD840", ConversionTable::Convert(host, L"疊\xD840"));
            Same(table.installed.c_str(), host.engine->_pTCSCTableDictionaryFile->GetFileName());
            // The user removes the file.
            ConversionTable::Write(table.copy, L"疊\t甲\r\n");
            Same(L"甲", ConversionTable::Convert(host, L"疊"));
            fs::remove(table.copy);
            Same(L"叠", ConversionTable::Convert(host, L"疊"));
        }

        // Each TCSC.cin of an earlier DIME can be in the folder of the user. DIME must know all of them, or the old table replaces the new one.
        TEST_METHOD(AnOldSuppliedConversionTableIsNotAnOwnTable)
        {
            // The files in the git history of installer/TCSC.cin, from 2013 to DIME 2.0. 86b01d66 is the file of all 1.3 releases.
            for (const wchar_t* const hash : {
                L"348514536143562b9e16ee2a4f15fbf2e75df8b63481742be35b1fa76e172147",
                L"86b01d66155f8250db8077debbb34974a00d019090f7f4855ff923d62bdd1c6c",
                L"73dc9668ff08d857e17b41e17df30f5e04be8f9de5827c8183aece02f2666d4d",
                L"f744ac0d892694b4baee968f8cdbede3f2f59de21c07d2bea1060f61d1efcf3a",
                L"ac16a0f4d201469fc92f006adf2d006dd10c24821767ab98d9c2115152473a8d" })
                Assert::IsTrue(std::any_of(std::begin(SUPPLIED_TABLES), std::end(SUPPLIED_TABLES),
                    [&](const wchar_t* supplied) { return wcscmp(supplied, hash) == 0; }), hash);
        }

        // DIME sends the original text if lime-core cannot convert it and no file is there.
        TEST_METHOD(ConversionKeepsTheTextWithoutAFile)
        {
            ConversionTable table;
            struct Hidden
            {
                fs::path path, name = path.wstring() + L".hidden";
                explicit Hidden(const fs::path& file) : path(file) { fs::rename(path, name); }
                ~Hidden() { std::error_code error; fs::rename(name, path, error); }
            } hidden(table.installed);
            Host host;
            CConfig::SetDoHanConvert(TRUE);
            const Text broken = L"疊\xD840";
            CStringRange from, to;
            to.Set(broken.c_str(), broken.size());
            const BOOL converted = host.engine->GetSCFromTC(&from.Set(broken.c_str(), broken.size()), &to);
            const BOOL nothing = host.engine->GetSCFromTC(&from.Set(L"", 0), &to);
            CConfig::SetDoHanConvert(FALSE);
            Assert::IsFalse(converted || nothing);
            Same(broken.c_str(), Text(to.Get(), to.GetLength()));
        }
#else
        TEST_METHOD(ConversionTableReplacesAnOldCopy)
        {
            ConversionTable table;
            using std::chrono::hours;
            const std::string supplied = ConversionTable::Read(table.installed);
            // No copy.
            Same(L"叠", ConversionTable::Convert(L"疊"));
            Assert::IsTrue(supplied == ConversionTable::Read(table.copy));
            // The copy is the same file, and it is older. This is also the state after a repair.
            table.Age(hours(24));
            Same(L"叠", ConversionTable::Convert(L"疊"));
            Assert::IsTrue(supplied == ConversionTable::Read(table.copy));
            Assert::IsFalse(fs::exists(table.previous), L"The same file needs no second copy");
            // The copy of an earlier version.
            ConversionTable::Write(table.copy, L"疊\t迭\r\n");
            const std::string old = ConversionTable::Read(table.copy);
            table.Age(hours(1));
            Same(L"叠", ConversionTable::Convert(L"疊"));
            Assert::IsTrue(supplied == ConversionTable::Read(table.copy));
            Assert::IsTrue(old == ConversionTable::Read(table.previous), L"The old copy is lost");
            // The next own copy gets the next free name. The same content does not get a second file.
            ConversionTable::Write(table.copy, L"疊\t甲\r\n");
            const std::string next = ConversionTable::Read(table.copy);
            for (int i = 0; i < 2; ++i)
            {
                std::ofstream(table.copy, std::ios::binary) << next;
                table.Age(hours(1));
                Same(L"叠", ConversionTable::Convert(L"疊"));
                Assert::IsTrue(supplied == ConversionTable::Read(table.copy));
                Assert::IsTrue(old == ConversionTable::Read(table.previous), L"The first own copy is lost");
                Assert::IsTrue(next == ConversionTable::Read(ConversionTable::Folder() / L"TCSC.old.2.cin"), L"The second own copy is lost");
                Assert::AreEqual(size_t(2), ConversionTable::Saved().size());
            }
        }

        TEST_METHOD(ConversionTableDoesNotSaveASuppliedCopy)
        {
            ConversionTable table;
            // A later version has another table. The copy is the table of the present version, so SuppliedTables.h has its hash.
            const std::string supplied = ConversionTable::Read(InstallerDirectory() / L"TCSC.cin");
            struct Restore
            {
                fs::path path; std::string content;
                ~Restore() { std::ofstream(path, std::ios::binary) << content; }
            } restore{ table.installed, supplied };
            ConversionTable::Write(table.installed, L"疊\t甲\r\n");
            const std::string later = ConversionTable::Read(table.installed);
            std::ofstream(table.copy, std::ios::binary) << supplied;
            table.Age(std::chrono::hours(1));
            Same(L"甲", ConversionTable::Convert(L"疊"));
            Assert::IsTrue(later == ConversionTable::Read(table.copy));
            Assert::AreEqual(size_t(0), ConversionTable::Saved().size(), L"DIME saved a table that it supplied. Is SuppliedTables.h current?");
        }

        TEST_METHOD(ConversionTableKeepsACopyThatItCannotSave)
        {
            ConversionTable table;
            ConversionTable::Write(table.copy, L"疊\t甲\r\n");
            const std::string own = ConversionTable::Read(table.copy);
            table.Age(std::chrono::hours(1));
            // A program that reads the file stops the new name. DIME then uses the installed table.
            const HANDLE reader = CreateFileW(table.copy.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
            Assert::IsTrue(reader != INVALID_HANDLE_VALUE);
            Same(L"叠", ConversionTable::Convert(L"疊"));
            CloseHandle(reader);
            Assert::IsTrue(own == ConversionTable::Read(table.copy), L"The own copy is lost");
            Assert::AreEqual(size_t(0), ConversionTable::Saved().size());
            // A read-only file stays.
            SetFileAttributesW(table.copy.c_str(), FILE_ATTRIBUTE_READONLY);
            Same(L"叠", ConversionTable::Convert(L"疊"));
            SetFileAttributesW(table.copy.c_str(), FILE_ATTRIBUTE_NORMAL);
            Assert::IsTrue(own == ConversionTable::Read(table.copy), L"The read-only copy is lost");
            // A folder has the first name, so the file gets the second one.
            fs::create_directory(table.previous);
            Same(L"叠", ConversionTable::Convert(L"疊"));
            Assert::IsTrue(own == ConversionTable::Read(ConversionTable::Folder() / L"TCSC.old.2.cin"), L"The own copy is lost");
        }

        TEST_METHOD(ConversionTableKeepsANewerCopy)
        {
            ConversionTable table;
            ConversionTable::Write(table.copy, L"疊\t甲\r\n");
            const std::string own = ConversionTable::Read(table.copy);
            table.Age(std::chrono::hours(-1));
            Same(L"甲", ConversionTable::Convert(L"疊"));
            Assert::IsTrue(own == ConversionTable::Read(table.copy));
            Assert::IsFalse(fs::exists(table.previous));
        }
#endif

        // The 行列 tables. The user can put an own table in the user folder.
        struct ArrayTables
        {
            fs::path installed = profile->root / L"programs\\DIME", folder = ConversionTable::Folder();
            std::map<fs::path, std::pair<std::string, fs::file_time_type>> before;
            ArrayTables()
            {
                for (const auto& path : Files()) before[path] = { ConversionTable::Read(path), fs::last_write_time(path) };
                Clear();
                // Without Phrase.cin, DIME gets the phrases from this table of Windows. A test computer can be without it.
                const Text table = L"\xFEFF[Text]\r\n\"fjz\"=\"契\"\r\n";
                std::ofstream(profile->root / L"programs\\Windows NT\\TableTextService\\TableTextServiceArray.txt", std::ios::binary)
                    .write(reinterpret_cast<const char*>(table.data()), table.size() * sizeof(wchar_t));
            }
            ~ArrayTables()
            {
                Clear();
                for (const auto& name : Names()) fs::remove(installed / name);
                for (const auto& file : before)
                {
                    std::ofstream(file.first, std::ios::binary) << file.second.first;
                    fs::last_write_time(file.first, file.second.second);
                }
            }
            static std::vector<Text> Names()
            {
                return { L"Array.cin", L"Array40.cin", L"Array-Ext-B.cin", L"Array-Ext-CD.cin", L"Array-Ext-EF.cin", L"Array-Phrase.cin",
                    L"Array-shortcode.cin", L"Array-special.cin" };
            }
            std::vector<fs::path> Files() const
            {
                std::vector<fs::path> paths;
                for (const auto& entry : fs::directory_iterator(folder))
                {
                    const auto name = entry.path().filename().wstring();
                    if (name.rfind(L"Array", 0) == 0 || name.rfind(L"TableTextServiceArray", 0) == 0) paths.push_back(entry.path());
                }
                return paths;
            }
            size_t Count() const
            {
                const auto paths = Files();
                return std::count_if(paths.begin(), paths.end(), [](const fs::path& path) { return path.extension() == L".cin"; });
            }
            void Clear() const
            {
                for (const auto& path : Files())
                {
                    SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_NORMAL);
                    fs::remove_all(path);
                }
            }
            // The installed file and an older file in the user folder.
            void Install(const wchar_t* word) const
            {
                for (const auto& name : Names()) ConversionTable::Write(installed / name, Text(L"a\t") + word + L"\r\n");
            }
            void Own(const Text& name, const std::string& content) const
            {
                std::ofstream(folder / name, std::ios::binary) << content;
                fs::last_write_time(folder / name, fs::last_write_time(installed / name) - std::chrono::hours(1));
            }
            // Each table has its own content. So a wrong name shows.
            void Own(const wchar_t* word) const
            {
                for (const auto& name : Names())
                {
                    ConversionTable::Write(folder / name, Text(L"a\t") + word + L"\r\n%remark " + name + L"\r\n");
                    fs::last_write_time(folder / name, fs::last_write_time(installed / name) - std::chrono::hours(1));
                }
            }
            // An application starts and uses 行列 30 and 行列 40.
            void Start() const
            {
                Host host(true, L"", false, IME_MODE::IME_MODE_ARRAY);
                for (const auto scope : {ARRAY_SCOPE::ARRAY40_BIG5, ARRAY_SCOPE::ARRAY30_UNICODE_EXT_A})
                {
                    CConfig::SetArrayScope(scope);
                    Assert::IsTrue(!!host.engine->SetupDictionaryFile(IME_MODE::IME_MODE_ARRAY, 0x0404));
                }
            }
        };

        // DIME reads an own table and changes nothing in the folder of the user. InputTableTest.cpp tests the candidates.
        TEST_METHOD(OwnArrayTablesStay)
        {
            ArrayTables tables;
            tables.Install(L"新");
            // No own table: DIME copies nothing.
            tables.Start();
            Assert::AreEqual(size_t(0), tables.Count());
            // The second half of the files is read-only.
            tables.Own(L"甲");
            const auto names = tables.Names();
            std::map<Text, std::string> own;
            for (size_t i = 0; i < names.size(); ++i)
            {
                own[names[i]] = ConversionTable::Read(tables.folder / names[i]);
                if (i >= names.size() / 2) SetFileAttributesW((tables.folder / names[i]).c_str(), FILE_ATTRIBUTE_READONLY);
            }
            for (int start = 0; start < 2; ++start)
            {
                tables.Start();
                for (const auto& name : names) Assert::IsTrue(ConversionTable::Read(tables.folder / name) == own[name], (name + L" changed").c_str());
                Assert::AreEqual(names.size(), tables.Count(), L"DIME made a file in the folder of the user");
            }
        }

#ifdef DIME_RUST_STORE
        // Another program keeps an own table open. DIME uses the supplied table for that time, and it tells the user one time.
        TEST_METHOD(AnUnreadableOwnTableHasAMessage)
        {
            struct Held
            {
                HANDLE file;
                explicit Held(const fs::path& path) : file(CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr))
                {
                    Assert::IsTrue(file != INVALID_HANDLE_VALUE);
                }
                void Close() { if (file != INVALID_HANDLE_VALUE) CloseHandle(file); file = INVALID_HANDLE_VALUE; }
                ~Held() { Close(); }
            };
            const auto notice = [] { return CCompositionProcessorEngine::TakeTableNotice(); };
            const auto message = [](const wchar_t* name) { return L"無法讀取您的 " + Text(name) + L"，暫時使用內建的資料"; };
            {
                ArrayTables tables;
                tables.Install(L"新");
                ConversionTable::Write(tables.folder / L"Array.cin", L"a\t甲\r\n");
                ListWindows windows;
                Held held(tables.folder / L"Array.cin");
                notice();
                Host host(true, L"", false, IME_MODE::IME_MODE_ARRAY);
                CConfig::SetArrayScope(ARRAY_SCOPE::ARRAY30_UNICODE_EXT_A);
                const auto load = [&] {
                    Assert::IsTrue(!!host.engine->SetupDictionaryFile(IME_MODE::IME_MODE_ARRAY, 0x0404));
                    return host.engine->_pTableDictionaryEngine[(UINT)IME_MODE::IME_MODE_ARRAY]->Supplied() != nullptr;
                };
                Assert::IsTrue(load(), L"The supplied table is in use");
                host.Type(L"a");
                Same(message(L"Array.cin").c_str(), host.ime->_tableNotice);
                Assert::IsTrue(host.ime->_pUIPresenter->_pNotifyWnds[size_t(NOTIFY_TYPE::NOTIFY_BEEP)] != nullptr, L"The user sees the message");
                Assert::IsTrue(load());
                Same(L"", notice(), L"One message is sufficient");
                held.Close();
                Assert::IsFalse(load(), L"The own table is in use again");
                Same(L"", notice());
            }
            {
                ConversionTable table;
                ConversionTable::Write(table.copy, L"疊\t甲\r\n");
                Held held(table.copy);
                Host host;
                CConfig::SetDoHanConvert(TRUE);
                Same(L"叠", ConversionTable::Convert(host, L"疊"));
                Same(message(L"TCSC.cin").c_str(), notice());
                Same(L"叠", ConversionTable::Convert(host, L"疊"));
                Same(L"", notice());
                held.Close();
                Same(L"甲", ConversionTable::Convert(host, L"疊"));
                // DIME can open this file, but it finds no row in it.
                std::ofstream(table.copy, std::ios::binary) << "no table";
                Same(L"叠", ConversionTable::Convert(host, L"疊"));
                Same(message(L"TCSC.cin").c_str(), notice());
                // A supplied copy and a missing file need no message.
                fs::copy_file(table.installed, table.copy, fs::copy_options::overwrite_existing);
                Same(L"叠", ConversionTable::Convert(host, L"疊"));
                fs::remove(table.copy);
                Same(L"叠", ConversionTable::Convert(host, L"疊"));
                Same(L"", notice());
            }
        }
#endif

        // Each thread stands for a process. The function has no common data, so only the files connect the threads.
        TEST_METHOD(ManyProcessesKeepAnOwnArrayTable)
        {
            ArrayTables tables;
            tables.Install(L"新");
            const Text name = L"Array.cin";
            const fs::path installed = tables.installed / name, copy = tables.folder / name;
            const std::string supplied = ConversionTable::Read(installed);
            for (int round = 0; round < 100; ++round)
            {
                tables.Clear();
                const std::string own = supplied + std::string(200000, char('a' + round % 26));
                tables.Own(name, own);
                std::atomic<bool> go = false;
                std::vector<std::thread> processes;
                for (int i = 0; i < 6; ++i)
                    processes.emplace_back([&] { while (!go) std::this_thread::yield(); CopySuppliedTable(installed.c_str(), copy.c_str()); });
                go = true;
                for (auto& process : processes) process.join();
                size_t saved = 0;
                for (const auto& path : tables.Files()) saved += path != copy && ConversionTable::Read(path) == own;
                const std::string now = ConversionTable::Read(copy);
                Assert::IsTrue(now == supplied || now == own, L"The table in use is not complete");
                Assert::IsTrue(saved > 0 || now == own, (L"The own table is lost in round " + std::to_wstring(round)).c_str());
            }
        }

        TEST_METHOD(ShiftUsesTheSavedHintSetting)
        {
            ListWindows windows;
            Host host;
            const auto save = [](bool shown)
            {
                CConfig::SetShowNotifyDesktop(shown);
                CConfig::WriteConfig(IME_MODE::IME_MODE_DAYI, FALSE);
                // Another program saved this value. The memory of DIME has the other value, and the focus does not change.
                CConfig::SetShowNotifyDesktop(!shown);
                CConfig::_initTimeStamp.st_mtime = 0;
            };
            const auto hint = [&] { return host.ime->_pUIPresenter->_pNotifyWnds[size_t(NOTIFY_TYPE::NOTIFY_CHN_ENG)] != nullptr; };

            save(true);
            host.Press(VK_SHIFT, true);
            Assert::IsTrue(!!CConfig::GetShowNotifyDesktop());
            Assert::IsTrue(hint(), L"The first Shift does not show the hint");
            save(false);
            host.Press(VK_SHIFT, true);
            Assert::IsFalse(!!CConfig::GetShowNotifyDesktop());
            Assert::IsFalse(hint(), L"The first Shift shows the hint that the user switched off");
        }

        // The old text is on a monitor at the left. Then only x is negative, and the caret gives the line of the hint.
        TEST_METHOD(CaretGivesTheLineWhenOnlyXIsNegative)
        {
            ListWindows windows;
            Host host;
            SetWindowPos(host.window, HWND_TOP, 100, 100, 600, 300, SWP_SHOWWINDOW);
            // Windows lets only the thread of the foreground window change the foreground.
            const DWORD front = GetWindowThreadProcessId(GetForegroundWindow(), nullptr), self = GetCurrentThreadId();
            const bool attached = front && front != self && AttachThreadInput(self, front, TRUE);
            SetForegroundWindow(host.window);
            if (attached) AttachThreadInput(self, front, FALSE);
            SetFocus(host.window);
            Assert::IsTrue(GetForegroundWindow() == host.window, L"The caret is known only for the window in the foreground");
            Assert::IsTrue(!!CreateCaret(host.window, nullptr, 2, 24));
            Assert::IsTrue(!!SetCaretPos(200, 50));
            GUITHREADINFO info = {};
            info.cbSize = sizeof(info);
            Assert::IsTrue(GetGUIThreadInfo(0, &info) && info.hwndCaret == host.window);
            POINT caret = { info.rcCaret.left, info.rcCaret.bottom };
            ClientToScreen(host.window, &caret);

            auto* ui = host.ime->_pUIPresenter;
            const LONG old = caret.y + 300;
            for (const POINT place : { POINT{ -5, old }, POINT{ caret.x, old } })
            {
                // This is the line of the old text. The second position is on the screen, so this line counts for it.
                SetRect(&ui->_rectCompRange, -300, old - 20, 1500, old + 10);
                ui->_notifyLocation = place;
                CStringRange text;
                text.Set(L"全形", 2);
                ui->ShowNotifyText(&text, 0, 0, NOTIFY_TYPE::NOTIFY_SINGLEDOUBLEBYTE);
                auto& hint = ui->_pNotifyWnds[size_t(NOTIFY_TYPE::NOTIFY_SINGLEDOUBLEBYTE)];
                Assert::IsTrue(hint && hint->_IsWindowVisible());
                RECT actual = {};
                hint->_GetWindowRect(&actual);
                Logger::WriteMessage((std::to_wstring(actual.left) + L"," + std::to_wstring(actual.top) + L" caret " + std::to_wstring(caret.x) + L"," + std::to_wstring(caret.y) + L"\n").c_str());
                if (place.x < 0)
                    Assert::IsTrue(actual.left >= caret.x && actual.left < caret.x + 20 && actual.top >= caret.y && actual.top < caret.y + 20,
                        L"The hint is directly below the caret, and the old text does not count");
                else Assert::IsTrue(actual.top > caret.y + 100, L"A known position stays at its text");
                hint.reset();
            }
            DestroyCaret();
        }
    };
}
