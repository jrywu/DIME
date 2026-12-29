// SettingsWindowTest.cpp - Hidden options in the real settings window.
//
// The tests give the DPI to the layout code through CConfig::SetGetDpiForMonitor and select the theme by
// replacing imports of this test DLL only. They do not change the display settings or the system theme.
//
// The window writes tables to %APPDATA%\DIME, so the tests run only with an isolated profile.
// scripts/test_isolated_profile.ps1 sets that up. Set DIME_TEST_PICTURE_DIR to also save pictures.

#include "pch.h"
#include "CppUnitTest.h"
#include <commctrl.h>
#include <atomic>
#include <thread>
#include <gdiplus.h>
#include <userenv.h>
#include "..\DIMESettings\SettingsWindow.h"
#include "..\ProfileFiles.h"

#pragma comment(lib, "userenv.lib")
// The same common controls that DIMESettings.exe uses. Without them the window shows classic controls.
#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' \
version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace
{
    UINT g_dpi = 96;
    bool g_dark = false;
    // The earlier import addresses. A replacement must call these, because a direct call goes through
    // the replaced import and calls the replacement again.
    void* g_imports[3] = {};

    HRESULT WINAPI TestDpiForMonitor(HMONITOR, MONITOR_DPI_TYPE, UINT* x, UINT* y)
    {
        *x = *y = g_dpi;
        return S_OK;
    }
    bool WINAPI TestShouldAppsUseDarkMode() { return g_dark; }

    FARPROC WINAPI TestGetProcAddress(HMODULE module, LPCSTR name)
    {
        // uxtheme ordinal 132 is ShouldAppsUseDarkMode.
        if (name == MAKEINTRESOURCEA(132) && module == GetModuleHandleW(L"uxtheme.dll"))
            return reinterpret_cast<FARPROC>(TestShouldAppsUseDarkMode);
        return reinterpret_cast<decltype(&GetProcAddress)>(g_imports[0])(module, name);
    }
    // The window position is stored in HKCU, which a temporary profile does not redirect.
    LSTATUS APIENTRY TestRegCreateKeyExW(HKEY root, LPCWSTR key, DWORD reserved, LPWSTR type, DWORD options,
        REGSAM access, const LPSECURITY_ATTRIBUTES security, PHKEY result, LPDWORD disposition)
    {
        if (key && !_wcsicmp(key, L"SOFTWARE\\DIME\\SettingsUI")) return ERROR_ACCESS_DENIED;
        return reinterpret_cast<decltype(&RegCreateKeyExW)>(g_imports[1])(root, key, reserved, type, options, access,
            security, result, disposition);
    }
    LSTATUS APIENTRY TestRegGetValueW(HKEY root, LPCWSTR key, LPCWSTR value, DWORD flags, LPDWORD type,
        PVOID data, LPDWORD size)
    {
        if (key && !_wcsicmp(key, L"SOFTWARE\\DIME\\SettingsUI")) return ERROR_FILE_NOT_FOUND;
        return reinterpret_cast<decltype(&RegGetValueW)>(g_imports[2])(root, key, value, flags, type, data, size);
    }

    // Windows limits a window to the screen size. The high DPI cases can need a larger window.
    WNDPROC g_windowProc = nullptr;
    LRESULT CALLBACK LargeWindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
    {
        if (message == WM_APP + 873) {
            RECT bounds = {};
            GetWindowRect(window, &bounds);
            return CallWindowProcW(g_windowProc, window, WM_DPICHANGED, MAKELONG(120, 120),
                reinterpret_cast<LPARAM>(&bounds));
        }
        const LRESULT result = CallWindowProcW(g_windowProc, window, message, wParam, lParam);
        if (message == WM_GETMINMAXINFO)
            reinterpret_cast<MINMAXINFO*>(lParam)->ptMaxTrackSize = { 8000, 8000 };
        return result;
    }

    HMODULE ThisModule()
    {
        HMODULE module = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&g_dpi), &module);
        return module;
    }

    // Replace one import of this DLL. Returns the earlier address.
    void* ReplaceImport(const char* function, void* replacement)
    {
        auto base = reinterpret_cast<BYTE*>(ThisModule());
        auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
        const auto& directory = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
        for (auto library = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + directory.VirtualAddress);
            library->Name; ++library)
        {
            auto names = reinterpret_cast<IMAGE_THUNK_DATA*>(base + library->OriginalFirstThunk);
            auto slots = reinterpret_cast<IMAGE_THUNK_DATA*>(base + library->FirstThunk);
            for (; names->u1.AddressOfData; ++names, ++slots)
            {
                if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) continue;
                auto import = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData);
                if (strcmp(import->Name, function)) continue;
                void* previous = reinterpret_cast<void*>(slots->u1.Function);
                DWORD protection = 0;
                VirtualProtect(&slots->u1.Function, sizeof(void*), PAGE_READWRITE, &protection);
                slots->u1.Function = reinterpret_cast<ULONG_PTR>(replacement);
                VirtualProtect(&slots->u1.Function, sizeof(void*), protection, &protection);
                return previous;
            }
        }
        return nullptr;
    }

    // Run the window as DIMESettings.exe does: common controls version 6, and the dark app mode for a
    // dark theme (uxtheme ordinal 135, SetPreferredAppMode). Both change this process only.
    void RunSettingsWindow(IME_MODE mode)
    {
        ACTCTXW request = { sizeof(request) };
        request.dwFlags = ACTCTX_FLAG_HMODULE_VALID | ACTCTX_FLAG_RESOURCE_NAME_VALID;
        request.hModule = ThisModule();
        request.lpResourceName = ISOLATIONAWARE_MANIFEST_RESOURCE_ID;
        const HANDLE context = CreateActCtxW(&request);
        ULONG_PTR cookie = 0;
        const bool active = context != INVALID_HANDLE_VALUE && ActivateActCtx(context, &cookie);
        const HMODULE controls = LoadLibraryW(L"comctl32.dll");
        if (controls)
            if (const auto initialize = reinterpret_cast<void (WINAPI*)()>(GetProcAddress(controls, "InitCommonControls")))
                initialize();
        const HMODULE uxtheme = LoadLibraryW(L"uxtheme.dll");
        const auto setAppMode = uxtheme ? reinterpret_cast<void (WINAPI*)(int)>(
            GetProcAddress(uxtheme, MAKEINTRESOURCEA(135))) : nullptr;
        if (g_dark && setAppMode) setAppMode(2);    // ForceDark

        CoInitialize(nullptr);
        SettingsWindow::Run(ThisModule(), SW_SHOWNOACTIVATE, mode);
        CoUninitialize();

        if (g_dark && setAppMode) setAppMode(0);    // Default
        if (uxtheme) FreeLibrary(uxtheme);
        if (controls) FreeLibrary(controls);
        if (active) DeactivateActCtx(0, cookie);
        if (context != INVALID_HANDLE_VALUE) ReleaseActCtx(context);
    }

    // True when %APPDATA% is not the folder of the signed-in user. The environment does not change
    // the folder that GetUserProfileDirectoryW returns.
    bool ProfileIsIsolated()
    {
        WCHAR appData[MAX_PATH] = {}, profile[MAX_PATH] = {};
        DWORD length = MAX_PATH;
        HANDLE token = nullptr;
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
        const BOOL found = GetUserProfileDirectoryW(token, profile, &length);
        CloseHandle(token);
        if (!found || FAILED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, appData))) return false;
        return _wcsicmp(appData, (std::wstring(profile) + L"\\AppData\\Roaming").c_str()) != 0;
    }
}

namespace DIMEIntegratedTests
{
    TEST_CLASS(SettingsWindowTest)
    {
        // Runs the settings window on its own thread, with its own settings file.
        class Window
        {
            std::thread thread;
            HANDLE done = nullptr;
            WCHAR previousPath[MAX_PATH] = {};
            WCHAR settings[MAX_PATH] = {};
            IME_MODE previousMode = CConfig::_imeMode;
            _T_GetDpiForMonitor previousDpi = CConfig::_GetDpiForMonitor;

        public:
            HWND main = nullptr;
            HWND content = nullptr;
            SettingsWindow::WindowData* data = nullptr;
            const UINT dpi;
            const IME_MODE mode;

            Window(UINT testDpi, bool dark, int width, int height, IME_MODE testMode = IME_MODE::IME_MODE_ARRAY)
                : dpi(testDpi), mode(testMode)
            {
                g_dpi = testDpi;
                g_dark = dark;
                WCHAR folder[MAX_PATH] = {};
                GetTempPathW(MAX_PATH, folder);
                GetTempFileNameW(folder, L"dim", 0, settings);
                DeleteFileW(settings);
                wcscpy_s(previousPath, CConfig::_pwszINIFileName);
                wcscpy_s(CConfig::_pwszINIFileName, settings);
                CConfig::_imeMode = mode;
                CConfig::_configIMEMode = IME_MODE::IME_MODE_NONE;
                CConfig::ResetAllDefaults(mode);
                CConfig::SetGetDpiForMonitor(TestDpiForMonitor);
                g_imports[0] = ReplaceImport("GetProcAddress", TestGetProcAddress);
                g_imports[1] = ReplaceImport("RegCreateKeyExW", TestRegCreateKeyExW);
                g_imports[2] = ReplaceImport("RegGetValueW", TestRegGetValueW);
                Assert::IsNotNull(g_imports[0]);
                Assert::IsNotNull(g_imports[1]);
                Assert::IsNotNull(g_imports[2]);

                thread = std::thread(RunSettingsWindow, mode);
                done = thread.native_handle();
                // The window thread makes COM calls before it shows the window. This thread may own a
                // single-threaded apartment, so it must pump messages while it waits.
                for (int i = 0; i < 400 && !(main && IsWindowVisible(main)); ++i)
                {
                    Pump(50);
                    main = FindOwnWindow();
                }
                if (!main || !IsWindowVisible(main))
                {
                    thread.detach();
                    RestoreImports();
                    Assert::Fail(L"The settings window did not open");
                }
                content = GetDlgItem(main, 2000);
                data = reinterpret_cast<SettingsWindow::WindowData*>(GetWindowLongPtrW(main, GWLP_USERDATA));
                g_windowProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(main, GWLP_WNDPROC,
                    reinterpret_cast<LONG_PTR>(LargeWindowProc)));
                Resize(width, height);
            }

            ~Window()
            {
                PostMessageW(main, WM_CLOSE, 0, 0);
                while (MsgWaitForMultipleObjects(1, &done, FALSE, INFINITE, QS_ALLINPUT) == WAIT_OBJECT_0 + 1)
                    Pump(0);
                thread.join();
                RestoreImports();
                CConfig::_GetDpiForMonitor = previousDpi;
                CConfig::_imeMode = previousMode;
                CConfig::_configIMEMode = IME_MODE::IME_MODE_NONE;
                wcscpy_s(CConfig::_pwszINIFileName, previousPath);
                DeleteFileW(settings);
            }

            static void RestoreImports()
            {
                const char* names[3] = { "GetProcAddress", "RegCreateKeyExW", "RegGetValueW" };
                for (int i = 0; i < 3; ++i) ReplaceImport(names[i], g_imports[i]);
            }

            static void Pump(DWORD milliseconds)
            {
                Sleep(milliseconds);
                MSG message = {};
                while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
                {
                    TranslateMessage(&message);
                    DispatchMessageW(&message);
                }
            }

            static HWND FindOwnWindow()
            {
                for (HWND h = nullptr; (h = FindWindowExW(nullptr, h, SETTINGS_WND_CLASS, nullptr)) != nullptr;)
                {
                    DWORD process = 0;
                    GetWindowThreadProcessId(h, &process);
                    if (process == GetCurrentProcessId()) return h;
                }
                return nullptr;
            }

            int S(int value) const { return MulDiv(value, dpi, 96); }
            int Pitch() const { return S(g_geo.childRowH) + 1; }

            // Width and height are in 96 DPI units.
            void Resize(int width, int height)
            {
                SetWindowPos(main, nullptr, 0, 0, S(width), S(height), SWP_NOZORDER | SWP_NOACTIVATE);
            }
            HWND Control(SettingsControlId id) const { return SettingsWindow::FindControl(data, id); }

            void Select(SettingsControlId id, int index)
            {
                HWND combo = Control(id);
                Assert::IsNotNull(combo);
                SendMessageW(combo, CB_SETCURSEL, index, 0);
                SendMessageW(content, WM_COMMAND, MAKEWPARAM(3000 + id, CBN_SELCHANGE), reinterpret_cast<LPARAM>(combo));
            }
            void Click(int x, int y) { SendMessageW(content, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x, y)); }
            void Scroll(bool toEnd)
            {
                for (int i = 0; i < 80; ++i) SendMessageW(content, WM_VSCROLL, toEnd ? SB_LINEDOWN : SB_LINEUP, 0);
            }

            std::vector<const LayoutRow*> ShownRows() const
            {
                std::vector<const LayoutRow*> rows;
                int count = 0;
                const LayoutCard* cards = GetIMEPageLayout(&count);
                for (int c = 0; c < count; ++c)
                {
                    if (cards[c].action != RowAction::ExpandSection || !data->cardExpanded[c]) continue;
                    for (int r = 0; r < cards[c].rowCount; ++r)
                        if (IsRowShown(cards[c].rows[r], mode == IME_MODE::IME_MODE_DAYI ? SM_MODE_DAYI : SM_MODE_ARRAY, data->snapshot))
                            rows.push_back(&cards[c].rows[r]);
                }
                return rows;
            }
            // Index of a shown row, or -1.
            int RowIndex(SettingsControlId id) const
            {
                const auto rows = ShownRows();
                for (size_t i = 0; i < rows.size(); ++i)
                    if (rows[i]->id == id) return static_cast<int>(i);
                return -1;
            }
            // Top of a control in page coordinates, which do not depend on the scroll position.
            int PageTop(SettingsControlId id) const
            {
                RECT rc = {};
                GetWindowRect(Control(id), &rc);
                MapWindowPoints(nullptr, content, reinterpret_cast<POINT*>(&rc), 2);
                return rc.top + data->scrollPos;
            }
            // Top of the first shown row. A toggle row has no control, so the first control gives the position.
            int FirstRowTop() const
            {
                const auto rows = ShownRows();
                for (size_t i = 0; i < rows.size(); ++i)
                    if (rows[i]->type == RowType::ComboBox || rows[i]->type == RowType::Edit)
                        return PageTop(rows[i]->id) - static_cast<int>(i) * Pitch();
                Assert::Fail(L"No row has a control");
                return 0;
            }
            void ClickRow(SettingsControlId id)
            {
                const int index = RowIndex(id);
                Assert::IsTrue(index >= 0, L"The row to click is hidden");
                const int y = FirstRowTop() - data->scrollPos + S(g_geo.ctrlHeight) / 2
                    + index * Pitch();
                Click(S(200), y);
            }

            // Every shown control is on its own row, rows have one pitch, and hidden controls stay hidden.
            void CheckRows(const wchar_t* state)
            {
                Scroll(false);
                const auto rows = ShownRows();
                const int first = FirstRowTop();
                for (size_t i = 0; i < rows.size(); ++i)
                {
                    if (rows[i]->type != RowType::ComboBox && rows[i]->type != RowType::Edit) continue;
                    Assert::IsTrue(IsWindowVisible(Control(rows[i]->id)) != FALSE, state);
                    Assert::AreEqual(first + static_cast<int>(i) * Pitch(), PageTop(rows[i]->id), state);
                }
                for (const auto& control : data->controlHandles)
                {
                    const bool fixed = control.id == CTRL_AUTO_COMPOSE && mode == IME_MODE::IME_MODE_ARRAY &&
                        static_cast<ARRAY_SCOPE>(data->snapshot.arrayScope) != ARRAY_SCOPE::ARRAY40_BIG5;
                    const bool applies = !fixed && SettingsModel::OptionApplies(control.id, data->snapshot);
                    Assert::AreEqual(!applies, control.hidden, state);
                    if (!applies) Assert::IsFalse(IsWindowVisible(control.hWnd) != FALSE, state);
                }
                RECT client = {};
                GetClientRect(content, &client);
                Assert::AreEqual(max(0, data->totalContentHeight - static_cast<int>(client.bottom)), data->scrollMax, state);
            }

            // The page height without the rows. It must be the same in every state.
            int FrameHeight() const
            {
                return data->totalContentHeight - static_cast<int>(ShownRows().size()) * Pitch();
            }

            // Draw the window into a bitmap. The caller deletes the bitmap.
            HBITMAP Capture() const
            {
                RedrawWindow(main, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
                Sleep(200);
                RECT rc = {};
                GetWindowRect(main, &rc);
                HDC screen = GetDC(nullptr);
                HDC memory = CreateCompatibleDC(screen);
                HBITMAP bitmap = CreateCompatibleBitmap(screen, rc.right - rc.left, rc.bottom - rc.top);
                HGDIOBJ previous = SelectObject(memory, bitmap);
                PrintWindow(main, memory, 2);   // PW_RENDERFULLCONTENT
                SelectObject(memory, previous);
                DeleteDC(memory);
                ReleaseDC(nullptr, screen);
                return bitmap;
            }

            void Picture(const wchar_t* name)
            {
                WCHAR folder[MAX_PATH] = {};
                if (!GetEnvironmentVariableW(L"DIME_TEST_PICTURE_DIR", folder, MAX_PATH)) return;
                HBITMAP bitmap = Capture();
                {
                    const CLSID png = { 0x557cf406, 0x1a04, 0x11d3, { 0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e } };
                    Gdiplus::Bitmap image(bitmap, nullptr);
                    WCHAR path[MAX_PATH] = {};
                    StringCchPrintfW(path, MAX_PATH, L"%s\\%s.png", folder, name);
                    Assert::IsTrue(image.Save(path, &png) == Gdiplus::Ok, path);
                }
                DeleteObject(bitmap);
            }

            // Check the drawn labels of the combo box and edit rows. A label must end before its control, must
            // stay inside its row, and must use a second line only when one line is too short.
            // Returns the number of labels with two lines.
            int CheckLabels()
            {
                Scroll(false);
                int wrapped = 0;
                for (const auto row : ShownRows())
                {
                    if (row->type != RowType::ComboBox && row->type != RowType::Edit) continue;
                    // Bring the whole row into view.
                    RECT control = {}, client = {};
                    GetClientRect(content, &client);
                    for (int i = 0; i < 80; ++i)
                    {
                        GetWindowRect(Control(row->id), &control);
                        MapWindowPoints(nullptr, content, reinterpret_cast<POINT*>(&control), 2);
                        if (control.bottom + S(g_geo.childRowH) / 2 < client.bottom) break;
                        SendMessageW(content, WM_VSCROLL, SB_LINEDOWN, 0);
                    }

                    HDC dc = GetDC(content);
                    const HGDIOBJ font = SelectObject(dc, data->hFontBody);
                    SIZE text = {};
                    GetTextExtentPoint32W(dc, row->label, static_cast<int>(wcslen(row->label)), &text);
                    SelectObject(dc, font);
                    ReleaseDC(content, dc);

                    const int left = S(g_geo.contentMargin + g_geo.rowIconPadLeft + 2 * (g_geo.rowIconSize + g_geo.rowIconGap));
                    const int middle = control.top + S(g_geo.ctrlHeight) / 2, half = S(row->description ? g_geo.rowHeight : g_geo.childRowH) / 2 - 1;
                    // An explanation is the second line.
                    const bool twoLines = row->description || text.cx > control.left - S(g_geo.rowLabelGap) - left;
                    // A busy PC can show the drawn label late, so take the picture again until the label is correct.
                    RECT ink = {};
                    const ULONGLONG start = GetTickCount64();
                    bool correct = false;
                    do
                    {
                        ink = Ink({ left - S(2), middle - half, control.left, middle + half });
                        correct = ink.right > ink.left && ink.right <= control.left - S(4) &&
                            ink.top > middle - half + S(2) && ink.bottom < middle + half - S(2) &&
                            twoLines == (ink.bottom - ink.top > text.cy * 5 / 4);
                    } while (!correct && GetTickCount64() - start < 10000);
                    if (!correct) Picture(L"wrong-label");
                    const auto message = std::wstring(row->label) + L": ink " + std::to_wstring(ink.left) + L"-" + std::to_wstring(ink.right) +
                        L", " + std::to_wstring(ink.top) + L"-" + std::to_wstring(ink.bottom) + L"; row " + std::to_wstring(left) + L"-" +
                        std::to_wstring(control.left) + L", " + std::to_wstring(middle - half) + L"-" + std::to_wstring(middle + half) +
                        L"; text " + std::to_wstring(text.cx) + L"x" + std::to_wstring(text.cy);
                    Assert::IsTrue(ink.right > ink.left, message.c_str());
                    Assert::IsTrue(ink.right <= control.left - S(4), message.c_str());
                    Assert::IsTrue(ink.top > middle - half + S(2) && ink.bottom < middle + half - S(2), message.c_str());
                    const bool two = ink.bottom - ink.top > text.cy * 5 / 4;
                    Assert::AreEqual(twoLines, two, message.c_str());
                    wrapped += two && !row->description;
                }
                return wrapped;
            }

        private:
            // The bounds of the drawn pixels in a card area, in content coordinates.
            RECT Ink(RECT area) const
            {
                RECT frame = {};
                GetWindowRect(main, &frame);
                POINT origin = {};
                ClientToScreen(content, &origin);
                const int dx = origin.x - frame.left, dy = origin.y - frame.top;
                HBITMAP bitmap = Capture();
                HDC memory = CreateCompatibleDC(nullptr);
                const HGDIOBJ previous = SelectObject(memory, bitmap);
                const COLORREF back = data->theme.cardBg;
                RECT ink = { area.right, area.bottom, area.left, area.top };
                for (int y = area.top; y < area.bottom; ++y)
                    for (int x = area.left; x < area.right; ++x)
                    {
                        const COLORREF pixel = GetPixel(memory, x + dx, y + dy);
                        if (abs(GetRValue(pixel) - GetRValue(back)) + abs(GetGValue(pixel) - GetGValue(back)) +
                            abs(GetBValue(pixel) - GetBValue(back)) < 90) continue;
                        ink.left = min(ink.left, x);
                        ink.right = max(ink.right, x + 1);
                        ink.top = min(ink.top, y);
                        ink.bottom = max(ink.bottom, y + 1);
                    }
                SelectObject(memory, previous);
                DeleteDC(memory);
                DeleteObject(bitmap);
                return ink;
            }
        };

        // Set the states of the hidden rows. The indexes are the combo box indexes.
        static constexpr int kManual = 0, kSmart = 2, kBig5 = 0, kExtA = 1, kArray40 = 5;

        // Go through the states and check the rows in each one.
        static void CheckStates(Window& window, const std::wstring& pictures)
        {
            const auto picture = [&](const wchar_t* state) {
                if (pictures.empty()) return;
                window.Scroll(false);
                window.Picture((pictures + state + L"-top").c_str());
                window.Scroll(true);
                window.Picture((pictures + state + L"-bottom").c_str());
            };
            window.Select(CTRL_PRESELECT_CANDIDATE, kManual);
            window.Select(CTRL_ARRAY_SCOPE, kExtA);
            window.CheckRows(L"manual, Unicode");
            const int frame = window.FrameHeight();

            window.Select(CTRL_PRESELECT_CANDIDATE, kSmart);
            window.CheckRows(L"smart, Unicode");
            Assert::AreEqual(frame, window.FrameHeight(), L"gap after smart selection");
            picture(L"smart-array");

            window.Select(CTRL_PRESELECT_CANDIDATE, kManual);
            window.Select(CTRL_ARRAY_SCOPE, kBig5);
            window.CheckRows(L"manual, Big5");
            Assert::AreEqual(frame, window.FrameHeight(), L"gap with Big5");

            window.Scroll(true);
            window.ClickRow(CTRL_ARRAY_AUTO_COMMIT);
            Assert::IsTrue(window.data->snapshot.arrayAutoCommit != FALSE, L"the click must hit the toggle row");
            Assert::IsTrue(window.RowIndex(CTRL_ARRAY_SINGLE_QUOTE) < 0, L"single quote row is hidden");
            window.CheckRows(L"manual, Big5, auto commit");
            Assert::AreEqual(frame, window.FrameHeight(), L"gap with auto commit");
            picture(L"big5-autocommit");

            Assert::IsTrue(window.RowIndex(CTRL_ARRAY_NOTIFY_SP) >= 0);
            window.Select(CTRL_ARRAY_SCOPE, kArray40);
            Assert::IsTrue(window.RowIndex(CTRL_ARRAY_NOTIFY_SP) < 0, L"Array40 hides the special code hint");
            Assert::IsTrue(window.RowIndex(CTRL_ARRAY_FORCE_SP) >= 0, L"Array40 keeps the special code only option");
            window.CheckRows(L"Array40");
            Assert::AreEqual(frame, window.FrameHeight(), L"gap with Array40");
            picture(L"array40");
            window.Select(CTRL_ARRAY_SCOPE, kBig5);
            Assert::IsTrue(window.data->snapshot.arrayNotifySP != FALSE, L"the stored value stays");
            window.CheckRows(L"Array30 again");

            // Array40 also hides the single quote option when auto commit is off.
            window.Scroll(true);
            window.ClickRow(CTRL_ARRAY_AUTO_COMMIT);
            window.ClickRow(CTRL_ARRAY_SINGLE_QUOTE);
            Assert::IsFalse(window.data->snapshot.arrayAutoCommit != FALSE);
            Assert::IsTrue(window.data->snapshot.arraySingleQuoteCustomPhrase != FALSE);
            window.Select(CTRL_ARRAY_SCOPE, kArray40);
            Assert::IsTrue(window.RowIndex(CTRL_ARRAY_SINGLE_QUOTE) < 0, L"Array40 hides the single quote option");
            window.CheckRows(L"Array40 without auto commit");
            window.Select(CTRL_ARRAY_SCOPE, kBig5);
            Assert::IsTrue(window.RowIndex(CTRL_ARRAY_SINGLE_QUOTE) >= 0, L"Array30 shows it again");
            Assert::IsTrue(window.data->snapshot.arraySingleQuoteCustomPhrase != FALSE, L"the stored value stays");
        }

        static bool Skip()
        {
            if (ProfileIsIsolated()) return false;
            Logger::WriteMessage("SKIPPED: run with scripts/test_isolated_profile.ps1\n");
            return true;
        }

    public:
        TEST_METHOD(HiddenRows_Dpi100) { CheckDpi(96); }
        TEST_METHOD(HiddenRows_Dpi125) { CheckDpi(120); }
        TEST_METHOD(HiddenRows_Dpi150) { CheckDpi(144); }
        TEST_METHOD(HiddenRows_Dpi200) { CheckDpi(192); }

        TEST_METHOD(RowLabels_Dpi100) { CheckRowLabels(96); }
        TEST_METHOD(RowLabels_Dpi150) { CheckRowLabels(144); }
        TEST_METHOD(RowLabels_Dpi200) { CheckRowLabels(192); }

        TEST_METHOD(HiddenRows_DarkMode)
        {
            if (Skip()) return;
            Window window(96, true, 900, 900);
            Assert::IsTrue(window.data->isDarkTheme, L"dark theme override");
            CheckStates(window, L"dark-");
        }

        TEST_METHOD(HiddenRows_NarrowWindowWithOverlaySidebar)
        {
            if (Skip()) return;
            Window window(96, false, 640, 900);
            Assert::IsTrue(window.data->sidebarNarrowMode && window.data->sidebarCollapsed, L"starts narrow");
            CheckStates(window, L"narrow-");

            const auto openOverlay = [&] {
                window.Scroll(false);
                window.Click(5, 5);     // hamburger button
                Assert::IsFalse(window.data->sidebarCollapsed, L"the button opens the overlay");
                RedrawWindow(window.content, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
                for (const auto& control : window.data->controlHandles)
                    Assert::IsFalse(IsWindowVisible(control.hWnd) != FALSE, L"the overlay covers every control");
            };
            openOverlay();
            window.Picture(L"narrow-overlay");
            window.Click(5, 5);
            Assert::IsTrue(window.data->sidebarCollapsed, L"the button closes the overlay");
            window.CheckRows(L"overlay closed by the button");

            openOverlay();
            window.Click(450, 20);      // outside the sidebar, above the first card
            Assert::IsTrue(window.data->sidebarCollapsed, L"a click outside closes the overlay");
            window.CheckRows(L"overlay closed by a click outside");

            // Select another mode and come back through the overlay.
            const int item = window.S(g_geo.sidebarItemH);
            for (int mode = 0; mode <= 1; ++mode)
            {
                openOverlay();
                window.Click(50, window.S(g_geo.sidebarStartY) + mode * item + item / 2);
                Assert::IsTrue(window.data->sidebarCollapsed, L"a mode click closes the overlay");
            }
            window.CheckRows(L"after a mode change in the overlay");

            window.Resize(900, 900);
            Assert::IsFalse(window.data->sidebarNarrowMode, L"wide after resize");
            window.CheckRows(L"wide again");
        }

        TEST_METHOD(MaxCodesRetryAfterOutage) { CheckMaxCodesRetry(nullptr); }
        TEST_METHOD(MaxCodesRetryPreservesOtherChoice) { CheckMaxCodesRetry(L"ShowNotifyDesktop"); }
        TEST_METHOD(MaxCodesRetryRefusesConflict) { CheckMaxCodesRetry(L"MaxCodes"); }

        TEST_METHOD(MaxCodesPendingDpi) { CheckMaxCodesRetry(nullptr, true); }

        static void CheckMaxCodesRetry(LPCWSTR otherEdit, bool rebuild = false)
        {
            Assert::IsTrue(ProfileIsIsolated(), L"Use a disposable profile");
            const auto mode = IME_MODE::IME_MODE_DAYI;
            Window window(96, false, 1050, 800, mode);
            const std::wstring ini = CConfig::_pwszINIFileName;
            const auto appearance = [&] {
                window.Click(160, g_geo.topMargin + g_geo.cardPad + g_geo.categoryRowH / 2);
                Assert::AreEqual(1, window.data->navLevel);
                Assert::AreEqual(0, window.data->currentCardIndex);
            };
            const auto dayi = [&] {
                SendMessageW(window.main, WM_LBUTTONDOWN, MK_LBUTTON,
                    MAKELPARAM(100, g_geo.sidebarStartY + g_geo.sidebarItemH / 2));
            };

            CConfig::SetFontSize(19);
            CConfig::SetMaxCodes(5);
            CConfig::SetDoBeep(FALSE);
            CConfig::SetClearOnBeep(FALSE);
            CConfig::SetShowNotifyDesktop(TRUE);
            Assert::IsTrue(CConfig::WriteConfig(mode, FALSE));
            const auto populated = ProfileFiles::Look(ini.c_str());
            appearance();
            dayi();
            Assert::IsTrue(populated.exists && populated == ProfileFiles::Look(ini.c_str()));
            Assert::AreEqual(0, window.data->navLevel);
            const auto initial = window.data->snapshot;
            Assert::IsTrue(initial.fontSize == 19 && !initial.doBeep && !initial.clearOnBeep && initial.showNotifyDesktop);
            appearance();
            // Four tests use this function and one folder. Each test has its own names, and it replaces the files of an earlier run.
            const std::wstring test = std::wstring(L"maxcodes-") + (rebuild ? L"PendingDpi" : otherEdit ? otherEdit : L"AfterOutage") + L"-";
            const auto picture = [&](LPCWSTR name) { window.Picture((test + name).c_str()); };
            picture(L"dayi-before-outage");
            const auto snapshotIni = [&](LPCWSTR name) {
                WCHAR out[MAX_PATH] = {};
                if (GetEnvironmentVariableW(L"DIME_TEST_PICTURE_DIR",out,MAX_PATH))
                    Assert::IsTrue(CopyFileW(ini.c_str(),(std::wstring(out)+L"\\"+test+name).c_str(),FALSE) != FALSE, name);
            };
            snapshotIni(L"before.ini");
            const auto mark = ProfileFiles::Look(ini.c_str());
            Assert::IsTrue(mark.exists);

            // Only the test path becomes unusable. The original file stays in place.
            const auto offline = ini + L".offline?";
            Assert::IsTrue(offline.size() < MAX_PATH);
            const DWORD attributes = GetFileAttributesW(offline.c_str());
            const DWORD error = GetLastError();
            Assert::IsTrue(attributes == INVALID_FILE_ATTRIBUTES && error == ERROR_INVALID_NAME);

            wcscpy_s(CConfig::_pwszINIFileName, offline.c_str());
            Logger::WriteMessage(L"Returning offline");
            dayi();
            Logger::WriteMessage(L"Returned offline");
            Assert::IsTrue(mark == ProfileFiles::Look(ini.c_str()));
            int shown = 0;
            const auto edit = [&](WCHAR digit, LPCWSTR name) {
                auto box = window.Control(CTRL_MAX_CODES);
                Assert::IsTrue(box && IsWindowEnabled(box));
                int warnings=0;
                std::atomic<bool> stop{false};
                Logger::WriteMessage(name);
                std::thread closer([&, tid=GetWindowThreadProcessId(window.main,nullptr)] {
                    for (int i=0; i<100 && !stop; ++i, Sleep(50)) {
                        EnumThreadWindows(tid, [](HWND h, LPARAM count) -> BOOL {
                            WCHAR cls[32]={};
                            GetClassNameW(h,cls,32);
                            if (wcscmp(cls,L"#32770") || !IsWindowVisible(h)) return TRUE;
                            WCHAR title[64]={};
                            GetWindowTextW(h,title,64);
                            if(wcscmp(title,L"設定錯誤")) return TRUE;
                            auto& n=*reinterpret_cast<int*>(count);
                            if(n<2) { ++n; PostMessageW(h,WM_CLOSE,0,0); }
                            return FALSE;
                        }, reinterpret_cast<LPARAM>(&warnings));
                    }
                });
                SendMessageW(box, EM_SETSEL, 0, -1);
                SendMessageW(box, WM_CHAR, digit, 1);
                stop=true;
                closer.join();
                WCHAR text[16] = {}, msg[240] = {};
                GetWindowTextW(window.Control(CTRL_MAX_CODES),text,16);
                shown = _wtoi(text);
                StringCchPrintfW(msg,240,L"%s typed=%c ui=%s snapshot=%u inMemory=%u warnings=%d\n",name,digit,text,window.data->snapshot.maxCodes,CConfig::GetMaxCodes(),warnings);
                Logger::WriteMessage(msg);
                snapshotIni(name);
                picture(name);
                Assert::IsTrue(warnings < 2);
                return warnings;
            };
            Assert::IsTrue(edit(L'7', L"offline.ini") == 1);
            Assert::IsTrue(mark == ProfileFiles::Look(ini.c_str()));
            Assert::IsTrue(window.data->snapshot.maxCodes == 5 && CConfig::GetMaxCodes() == 5);
            if (rebuild) {
                Assert::AreEqual(7, shown);
                const HWND previous = window.Control(CTRL_MAX_CODES);
                SendMessageW(window.main, WM_APP + 873, 0, 0);
                Assert::IsTrue(previous && !IsWindow(previous) && window.Control(CTRL_MAX_CODES),
                    L"The DPI handler must replace the edit control");
                WCHAR pending[16] = {};
                GetWindowTextW(window.Control(CTRL_MAX_CODES), pending, 16);
                Logger::WriteMessage((std::wstring(L"After DPI: ") + pending + L"\n").c_str());
                picture(L"pending-dpi");
                snapshotIni(L"dpi.ini");
                Assert::IsTrue(mark == ProfileFiles::Look(ini.c_str()));
                Assert::IsTrue(window.data->snapshot.maxCodes == 5 && CConfig::GetMaxCodes() == 5);
                Assert::AreEqual(L"7", pending);
            }
            wcscpy_s(CConfig::_pwszINIFileName, ini.c_str());
            const bool conflict = otherEdit && !wcscmp(otherEdit, L"MaxCodes");
            if (otherEdit) {
                Assert::IsTrue(WritePrivateProfileStringW(L"Config", otherEdit, conflict ? L"9" : L"0", ini.c_str()) != FALSE);
                snapshotIni(L"external.ini");
            }
            const auto current = ProfileFiles::Look(ini.c_str());
            const auto same = edit(L'7', L"same.ini");
            if (conflict) {
                Assert::IsTrue(same == 1 && shown == 9 && window.data->snapshot.maxCodes == 9);
                Assert::IsTrue(current == ProfileFiles::Look(ini.c_str()));
                Assert::IsTrue(GetPrivateProfileIntW(L"Config", L"MaxCodes", 0, ini.c_str()) == 9);
                return;
            }
            Assert::IsTrue(same == 0 && current != ProfileFiles::Look(ini.c_str()),
                L"The first deliberate retry must save");
            Assert::IsTrue(shown == 7 && window.data->snapshot.maxCodes == 7);
            Assert::IsTrue(GetPrivateProfileIntW(L"Config", L"MaxCodes", 0, ini.c_str()) == 7);
            Assert::IsTrue(edit(L'8', L"changed.ini") == 0 && shown == 8);
            const auto saved = ProfileFiles::Look(ini.c_str());
            appearance();
            dayi();
            Assert::IsTrue(saved == ProfileFiles::Look(ini.c_str()));
            WCHAR value[16] = {};
            GetWindowTextW(window.Control(CTRL_MAX_CODES), value, 16);
            Assert::IsTrue(!wcscmp(value, L"8") && window.data->snapshot.maxCodes == 8);
            bool loaded = false;
            CConfig::LoadConfig(mode, &loaded);
            Assert::IsTrue(loaded && CConfig::GetMaxCodes() == 8 && CConfig::GetFontSize() == 19);
            Assert::IsTrue(!CConfig::GetDoBeep() && !CConfig::GetClearOnBeep());
            Assert::IsTrue(!!CConfig::GetShowNotifyDesktop() == !otherEdit);
        }

        TEST_METHOD(DayiCategoryReturnDuringIniOutage)
        {
            Assert::IsTrue(ProfileIsIsolated(), L"Use a disposable profile");
            const auto mode = IME_MODE::IME_MODE_DAYI;
            Window window(96, false, 1050, 800, mode);
            const std::wstring ini = CConfig::_pwszINIFileName;
            const auto appearance = [&] {
                window.Click(160, g_geo.topMargin + g_geo.cardPad + g_geo.categoryRowH / 2);
                Assert::AreEqual(1, window.data->navLevel);
                Assert::AreEqual(0, window.data->currentCardIndex);
            };
            const auto dayi = [&] {
                SendMessageW(window.main, WM_LBUTTONDOWN, MK_LBUTTON,
                    MAKELPARAM(100, g_geo.sidebarStartY + g_geo.sidebarItemH / 2));
            };

            CConfig::SetFontSize(19);
            CConfig::SetDoBeep(FALSE);
            CConfig::SetClearOnBeep(FALSE);
            CConfig::SetShowNotifyDesktop(TRUE);
            Assert::IsTrue(CConfig::WriteConfig(mode, FALSE));
            appearance();
            dayi();
            Assert::AreEqual(0, window.data->navLevel);
            const auto initial = window.data->snapshot;
            Assert::IsTrue(initial.fontSize == 19 && !initial.doBeep && !initial.clearOnBeep && initial.showNotifyDesktop);
            appearance();
            window.Picture(L"dayi-before-outage");
            const auto mark = ProfileFiles::Look(ini.c_str());
            Assert::IsTrue(mark.exists);

            // Only the test path becomes unusable. The original file stays in place.
            const auto offline = ini + L".offline?";
            Assert::IsTrue(offline.size() < MAX_PATH);
            const DWORD attributes = GetFileAttributesW(offline.c_str());
            const DWORD error = GetLastError();
            Assert::IsTrue(attributes == INVALID_FILE_ATTRIBUTES && error == ERROR_INVALID_NAME);
            wcscpy_s(CConfig::_pwszINIFileName, offline.c_str());
            dayi();
            wcscpy_s(CConfig::_pwszINIFileName, ini.c_str());
            Assert::IsTrue(mark == ProfileFiles::Look(ini.c_str()));
            const auto returned = window.data->snapshot;
            if (window.data->navLevel == 1) dayi(); // Retry if the page stayed open.
            Assert::AreEqual(0, window.data->navLevel);
            window.ClickRow(CTRL_SHOW_NOTIFY);
            const auto toggled = window.data->snapshot;
            appearance();
            window.Picture(L"dayi-after-outage");
            const auto displayed = window.data->snapshot;
            bool loaded = false;
            CConfig::LoadConfig(mode, &loaded);
            Assert::IsTrue(loaded);
            wchar_t report[256] = {};
            StringCchPrintfW(report, _countof(report),
                L"Font on return %u, after toggle %u, preview %u, INI %u. Beep %d, clear %d, notify %d.\n",
                returned.fontSize, toggled.fontSize, displayed.fontSize, CConfig::GetFontSize(),
                CConfig::GetDoBeep(), CConfig::GetClearOnBeep(), CConfig::GetShowNotifyDesktop());
            Logger::WriteMessage(report);
            Assert::AreEqual<UINT>(19, CConfig::GetFontSize(), report);
            Assert::IsTrue(!CConfig::GetDoBeep() && !CConfig::GetClearOnBeep() && !CConfig::GetShowNotifyDesktop(), report);
            Assert::IsTrue(returned.showNotifyDesktop && !toggled.showNotifyDesktop && !displayed.showNotifyDesktop, report);
            for (const auto state : { &returned, &toggled, &displayed })
                Assert::IsTrue(state->fontSize == 19 && !state->doBeep && !state->clearOnBeep, report);
        }

        // 二碼模式 hides the options that have no effect in the mode. The C++ core has no such mode.
        TEST_METHOD(HiddenRows_DayiTwoCode)
        {
            if (Skip()) return;
            Window window(96, false, 900, 900, IME_MODE::IME_MODE_DAYI);
            const auto picture = [&](const std::wstring& name) {
                window.Scroll(false);
                window.Picture((name + L"-top").c_str());
                window.Scroll(true);
                window.Picture((name + L"-bottom").c_str());
            };
            window.CheckRows(L"full codes");
            Assert::IsTrue(window.RowIndex(CTRL_DAYI_LIVE_LIST) < 0);
            Assert::AreEqual(CConfig::HasTwoCodeMode(), window.RowIndex(CTRL_DAYI_TWO_CODE) == 0);
            if (!CConfig::HasTwoCodeMode()) return;
            const auto rows = window.ShownRows();
            const auto before = window.data->snapshot;
            const int frame = window.FrameHeight();
            picture(L"dayi-full-code");

            window.Scroll(false);
            window.ClickRow(CTRL_DAYI_TWO_CODE);
            Assert::IsTrue(window.data->snapshot.dayiTwoCode && window.data->snapshot.dayiTwoCodeLiveList);
            window.CheckRows(L"two codes");
            Assert::AreEqual(frame, window.FrameHeight(), L"gap with two codes");
            Assert::AreEqual(1, window.RowIndex(CTRL_DAYI_LIVE_LIST));
            Assert::IsTrue(window.RowIndex(CTRL_SMART_BUFFER) > 0);
            for (auto id : { CTRL_PRESELECT_CANDIDATE, CTRL_AUTO_COMPOSE, CTRL_MAKE_PHRASE, CTRL_MAX_CODES, CTRL_NUMERIC_PAD,
                CTRL_ARROW_KEY_SW_PAGES, CTRL_SPACE_AS_PAGEDOWN, CTRL_CLEAR_ON_BEEP, CTRL_CUSTOM_TABLE_PRIORITY,
                CTRL_SHIFT_ENGLISH_DIGIT_MODE, CTRL_SHIFT_ENGLISH_PUNCTUATION_MODE, CTRL_REVERSE_CONVERSION,
                CTRL_DO_BEEP_CANDI, CTRL_DAYI_ARTICLE })
                Assert::IsTrue(window.RowIndex(id) < 0, std::to_wstring(id).c_str());
            picture(L"dayi-two-code");

            window.Scroll(false);
            window.ClickRow(CTRL_DAYI_LIVE_LIST);
            Assert::IsFalse(window.data->snapshot.dayiTwoCodeLiveList != FALSE);
            window.CheckRows(L"two codes without the visible list");

            // The saved values of the hidden options stay.
            window.ClickRow(CTRL_DAYI_TWO_CODE);
            window.CheckRows(L"full codes again");
            Assert::IsTrue(rows == window.ShownRows());
            Assert::AreEqual(before.maxCodes, window.data->snapshot.maxCodes);
            Assert::AreEqual(before.preselectCandidate, window.data->snapshot.preselectCandidate);
            Assert::AreEqual(before.dayiArticleMode, window.data->snapshot.dayiArticleMode);
        }

    private:
        // The labels of the two Shift rows are longer than the space beside the combo box in a narrow window.
        static void CheckRowLabels(UINT dpi)
        {
            if (Skip()) return;
            const auto name = L"labels-dpi" + std::to_wstring(MulDiv(dpi, 100, 96));
            Window window(dpi, false, 900, 700);
            for (int width : { 900, 820, g_geo.windowMinW })
            {
                window.Resize(width, 700);
                window.Picture((name + L"-width" + std::to_wstring(width)).c_str());
            }
            window.Resize(900, 700);
            Assert::AreEqual(0, window.CheckLabels(), L"one line at the default width");

            window.Resize(820, 700);
            Assert::IsFalse(window.data->sidebarNarrowMode, L"the sidebar is visible");
            Assert::AreEqual(2, window.CheckLabels(), L"two long labels with the sidebar");

            window.Resize(g_geo.windowMinW, 700);
            Assert::IsTrue(window.data->sidebarNarrowMode, L"no sidebar");
            Assert::AreEqual(2, window.CheckLabels(), L"two long labels at the minimum width");
        }

        static void CheckDpi(UINT dpi)
        {
            if (Skip()) return;
            // 820 units is just wider than the width that collapses the sidebar.
            Window window(dpi, false, 820, 620);
            Assert::IsFalse(window.data->sidebarNarrowMode, L"the screen is too small for this DPI");
            CheckStates(window, L"dpi" + std::to_wstring(MulDiv(dpi, 100, 96)) + L"-");
        }
    };
}
