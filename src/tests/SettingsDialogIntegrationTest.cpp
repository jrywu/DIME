// SettingsDialogIntegrationTest.cpp - IT-07 Settings Dialog Integration Tests
// Tests: Create Dialog → Change Controls → Send PSN_APPLY → Verify Persistence

#include "pch.h"
#include "CppUnitTest.h"
#include "../Config.h"
#include "../Globals.h"
#include "../resource.h"
#include <shlwapi.h>
#include <Prsht.h>
#include <commctrl.h>
#include <richedit.h>
#include <filesystem>
#include <memory>

#pragma comment(lib, "shlwapi.lib")

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace DIMEIntegratedTests
{
    TEST_CLASS(SettingsDialogIntegrationTest)
    {
    public:
        // Use the same child page and context as the property sheet.
        class CommonPage
        {
            IME_MODE mode;
            IME_MODE previousMode = CConfig::_imeMode;
            BOOL previousWindowsVersion = Global::isWindows1809OrLater;
            BOOL previousPermission = CConfig::_appPermissionSet;
            struct _stat previousTimestamp = CConfig::_initTimeStamp;
            WCHAR previousPath[MAX_PATH] = {};
            WCHAR temporary[MAX_PATH] = {};
            HMODULE resources = nullptr;
            HWND parent = nullptr;
            HWND dialog = nullptr;

        public:
            explicit CommonPage(IME_MODE inputMode) : mode(inputMode)
            {
                WCHAR folder[MAX_PATH] = {};
                const DWORD length = GetTempPathW(MAX_PATH, folder);
                Assert::IsTrue(length > 0 && length < MAX_PATH);
                Assert::IsTrue(GetTempFileNameW(folder, L"dim", 0, temporary) != 0);
                wcscpy_s(previousPath, CConfig::_pwszINIFileName);
                wcscpy_s(CConfig::_pwszINIFileName, temporary);
                CConfig::_imeMode = mode;
                CConfig::_configIMEMode = IME_MODE::IME_MODE_NONE;
                CConfig::_appPermissionSet = TRUE;
                // The test DLL does not run the input method's version detection.
                Global::isWindows1809OrLater = TRUE;
                CConfig::ResetAllDefaults(mode);
            }

            CommonPage(const CommonPage&) = delete;
            CommonPage& operator=(const CommonPage&) = delete;

            ~CommonPage()
            {
                // WM_DESTROY releases the context and its brushes.
                if (parent) DestroyWindow(parent);
                if (resources) FreeLibrary(resources);
                DeleteFileW(temporary);
                Global::isWindows1809OrLater = previousWindowsVersion;
                CConfig::_appPermissionSet = previousPermission;
                CConfig::_initTimeStamp = previousTimestamp;
                CConfig::_imeMode = previousMode;
                wcscpy_s(CConfig::_pwszINIFileName, previousPath);
                CConfig::_configIMEMode = IME_MODE::IME_MODE_NONE;
            }

            HWND Open()
            {
                CConfig::WriteConfig(mode, FALSE);
                // The solution puts tests in bin/<platform>/<configuration>.
                WCHAR path[MAX_PATH] = {};
                HMODULE tests = GetModuleHandleW(L"DIMETests.dll");
                Assert::IsNotNull(tests);
                const DWORD length = GetModuleFileNameW(tests, path, MAX_PATH);
                Assert::IsTrue(length > 0 && length < MAX_PATH);
                const auto directory = std::filesystem::path(path).parent_path();
                const auto source = directory.parent_path().parent_path().parent_path();
                auto platform = directory.parent_path().filename();
                if (platform == L"ARM64") platform = L"ARM64EC";
                const auto dll = source / directory.filename() / platform / L"DIME.dll";
                resources = LoadLibraryExW(dll.c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE);
                Assert::IsNotNull(resources, dll.c_str());
                parent = CreateWindowExW(0, L"STATIC", nullptr, WS_POPUP, 0, 0, 800, 600,
                    nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
                Assert::IsNotNull(parent, L"Cannot create the property page host");

                PROPSHEETPAGEW page = {};
                page.dwSize = sizeof(page);
                page.hInstance = resources;
                page.pszTemplate = MAKEINTRESOURCEW(IDD_DIALOG_COMMON);
                page.pfnDlgProc = CConfig::CommonPropertyPageWndProc;
                auto context = std::make_unique<DialogContext>();
                context->imeMode = mode;
                context->maxCodes = CConfig::GetMaxCodes();
                page.lParam = reinterpret_cast<LPARAM>(context.get());
                dialog = CreateDialogParamW(resources, page.pszTemplate, parent,
                    page.pfnDlgProc, reinterpret_cast<LPARAM>(&page));
                Assert::IsNotNull(dialog, L"Cannot create the common settings page");
                const auto stored = GetWindowLongPtrW(dialog, GWLP_USERDATA);
                if (stored == page.lParam) context.release();
                Assert::IsTrue(stored == page.lParam, L"WM_INITDIALOG must attach the page context");
                return dialog;
            }

            void Select(int control, WPARAM index)
            {
                HWND combo = GetDlgItem(dialog, control);
                Assert::IsNotNull(combo);
                Assert::IsTrue(SendMessageW(combo, CB_SETCURSEL, index, 0) != CB_ERR);
                SendMessageW(dialog, WM_COMMAND, MAKEWPARAM(control, CBN_SELCHANGE),
                    reinterpret_cast<LPARAM>(combo));
            }

            void Apply()
            {
                PSHNOTIFY notification = {};
                notification.hdr.code = PSN_APPLY;
                notification.hdr.hwndFrom = parent;
                SendMessageW(dialog, WM_NOTIFY, 0, reinterpret_cast<LPARAM>(&notification));
                // Two writes in the same second can share a timestamp.
                CConfig::_configIMEMode = IME_MODE::IME_MODE_NONE;
                Assert::IsTrue(CConfig::LoadConfig(mode), L"Cannot reload the test settings");
            }
        };

        TEST_CLASS_INITIALIZE(ClassSetup)
        {
            CoInitialize(NULL);
        }

        TEST_CLASS_CLEANUP(ClassCleanup)
        {
            CoUninitialize();
        }

        // ====================================================================
        // IT07_01: Font Settings - Complete Workflow
        // ====================================================================

        TEST_METHOD(IT07_01_FontSize_LoadChangeApplyVerify)
        {
            CommonPage page(IME_MODE::IME_MODE_ARRAY);
            HWND hDlg = page.Open();

            UINT newSize = 20;

            Assert::IsTrue(SetDlgItemInt(hDlg, IDC_EDIT_FONTPOINT, newSize, FALSE) != FALSE);

            page.Apply();
            Assert::AreEqual(newSize, CConfig::GetFontSize(), 
                           L"FontSize should persist after PSN_APPLY");
        }

        // IT07_02: REMOVED - No dialog control for FontWeight
        // FontWeight is not exposed in the settings dialog UI
        // Only FontSize (IDC_EDIT_FONTPOINT) and FontName exist

        // ====================================================================
        // IT07_03: Composition Settings
        // ====================================================================

        TEST_METHOD(IT07_03_MaxCodes_LoadChangeApplyVerify)
        {
            CommonPage page(IME_MODE::IME_MODE_ARRAY);
            HWND hDlg = page.Open();

            UINT newMax = 8;

            Assert::IsTrue(SetDlgItemInt(hDlg, IDC_EDIT_MAXWIDTH, newMax, FALSE) != FALSE);

            page.Apply();
            Assert::AreEqual(newMax, CConfig::GetMaxCodes(),
                           L"MaxCodes should persist after PSN_APPLY");
        }

        TEST_METHOD(IT07_04_AutoCompose_LoadChangeApplyVerify)
        {
            CommonPage page(IME_MODE::IME_MODE_ARRAY);
            // Array 30 always enables AutoCompose. Array 40 accepts either value.
            CConfig::SetArrayScope(ARRAY_SCOPE::ARRAY40_BIG5);
            HWND hDlg = page.Open();

            BOOL newValue = !CConfig::GetAutoCompose();

            Assert::IsTrue(CheckDlgButton(hDlg, IDC_CHECKBOX_AUTOCOMPOSE, newValue ? BST_CHECKED : BST_UNCHECKED) != FALSE);

            page.Apply();
            Assert::AreEqual(newValue, CConfig::GetAutoCompose(),
                           L"AutoCompose should persist after PSN_APPLY");
        }

        TEST_METHOD(IT07_05_ClearOnBeep_LoadChangeApplyVerify)
        {
            CommonPage page(IME_MODE::IME_MODE_ARRAY);
            HWND hDlg = page.Open();
            BOOL newValue = !CConfig::GetClearOnBeep();

            Assert::IsTrue(CheckDlgButton(hDlg, IDC_CHECKBOX_CLEAR_ONBEEP, newValue ? BST_CHECKED : BST_UNCHECKED) != FALSE);

            page.Apply();
            Assert::AreEqual(newValue, CConfig::GetClearOnBeep(),
                           L"ClearOnBeep should persist after PSN_APPLY");
        }

        // ====================================================================
        // IT07_06: Beep Settings
        // ====================================================================

        TEST_METHOD(IT07_06_DoBeep_LoadChangeApplyVerify)
        {
            CommonPage page(IME_MODE::IME_MODE_DAYI);
            HWND hDlg = page.Open();
            BOOL newValue = !CConfig::GetDoBeep();

            Assert::IsTrue(CheckDlgButton(hDlg, IDC_CHECKBOX_DOBEEP, newValue ? BST_CHECKED : BST_UNCHECKED) != FALSE);

            page.Apply();
            Assert::AreEqual(newValue, CConfig::GetDoBeep(),
                           L"DoBeep should persist to DayiConfig.ini");
        }

        TEST_METHOD(IT07_07_DoBeepNotify_LoadChangeApplyVerify)
        {
            CommonPage page(IME_MODE::IME_MODE_DAYI);
            HWND hDlg = page.Open();
            BOOL newValue = !CConfig::GetDoBeepNotify();

            Assert::IsTrue(CheckDlgButton(hDlg, IDC_CHECKBOX_DOBEEPNOTIFY, newValue ? BST_CHECKED : BST_UNCHECKED) != FALSE);

            page.Apply();
            Assert::AreEqual(newValue, CConfig::GetDoBeepNotify(),
                           L"DoBeepNotify should persist");
        }

        TEST_METHOD(IT07_08_DoBeepOnCandi_LoadChangeApplyVerify)
        {
            CommonPage page(IME_MODE::IME_MODE_DAYI);
            HWND hDlg = page.Open();
            BOOL newValue = !CConfig::GetDoBeepOnCandi();

            Assert::IsTrue(CheckDlgButton(hDlg, IDC_CHECKBOX_DOBEEP_CANDI, newValue ? BST_CHECKED : BST_UNCHECKED) != FALSE);

            page.Apply();
            Assert::AreEqual(newValue, CConfig::GetDoBeepOnCandi(),
                           L"DoBeepOnCandi should persist");
        }

        // ====================================================================
        // IT07_09: IME Shift Mode - ComboBox (IDC_COMBO_IME_SHIFT_MODE)
        // ====================================================================

        TEST_METHOD(IT07_09_IMEShiftMode_AllValues_Persist)
        {
            CommonPage page(IME_MODE::IME_MODE_ARRAY);
            page.Open();

            IME_SHIFT_MODE testValues[] = {
                IME_SHIFT_MODE::IME_BOTH_SHIFT,
                IME_SHIFT_MODE::IME_RIGHT_SHIFT_ONLY,
                IME_SHIFT_MODE::IME_LEFT_SHIFT_ONLY,
                IME_SHIFT_MODE::IME_NO_SHIFT
            };

            for (auto testValue : testValues)
            {
                page.Select(IDC_COMBO_IME_SHIFT_MODE, static_cast<WPARAM>(testValue));

                page.Apply();
                Assert::IsTrue(CConfig::GetIMEShiftMode() == testValue,
                             L"IMEShiftMode should persist");
            }
        }

        // ====================================================================
        // IT07_10: Double/Single Byte Mode - ComboBox (IDC_COMBO_DOUBLE_SINGLE_BYTE)
        // ====================================================================

        TEST_METHOD(IT07_10_DoubleSingleByteMode_AllValues_Persist)
        {
            CommonPage page(IME_MODE::IME_MODE_ARRAY);
            page.Open();

            DOUBLE_SINGLE_BYTE_MODE testValues[] = {
                DOUBLE_SINGLE_BYTE_MODE::DOUBLE_SINGLE_BYTE_SHIFT_SPACE,
                DOUBLE_SINGLE_BYTE_MODE::DOUBLE_SINGLE_BYTE_ALWAYS_SINGLE,
                DOUBLE_SINGLE_BYTE_MODE::DOUBLE_SINGLE_BYTE_ALWAYS_DOUBLE
            };

            for (auto testValue : testValues)
            {
                page.Select(IDC_COMBO_DOUBLE_SINGLE_BYTE, static_cast<WPARAM>(testValue));

                page.Apply();
                Assert::IsTrue(CConfig::GetDoubleSingleByteMode() == testValue,
                             L"DoubleSingleByteMode should persist");
            }
        }

        // ====================================================================
        // IT07_11: Array Scope - ComboBox (IDC_COMBO_ARRAY_SCOPE)
        // ====================================================================

        TEST_METHOD(IT07_11_ArrayScope_AllValues_Persist)
        {
            CommonPage page(IME_MODE::IME_MODE_ARRAY);
            HWND hDlg = page.Open();

            ARRAY_SCOPE testValues[] = {
                ARRAY_SCOPE::ARRAY30_UNICODE_EXT_A,
                ARRAY_SCOPE::ARRAY30_UNICODE_EXT_AB,
                ARRAY_SCOPE::ARRAY30_UNICODE_EXT_ABCD,
                ARRAY_SCOPE::ARRAY30_UNICODE_EXT_A_TO_J,
                ARRAY_SCOPE::ARRAY40_BIG5,
                ARRAY_SCOPE::ARRAY30_BIG5
            };

            for (auto testValue : testValues)
            {
                HWND hwndCombo = GetDlgItem(hDlg, IDC_COMBO_ARRAY_SCOPE);
                const LRESULT count = SendMessage(hwndCombo, CB_GETCOUNT, 0, 0);
                LRESULT index = 0;
                while (index < count && SendMessage(hwndCombo, CB_GETITEMDATA, index, 0) != static_cast<LRESULT>(testValue))
                    ++index;
                Assert::IsTrue(index < count);
                page.Select(IDC_COMBO_ARRAY_SCOPE, index);

                page.Apply();
                Assert::IsTrue(CConfig::GetArrayScope() == testValue,
                             L"ArrayScope should persist");
            }
        }

        // ====================================================================
        // IT07_NEW: Big5Filter — IDC_COMBO_CHARSET_SCOPE persists for non-Array modes
        // ====================================================================

        TEST_METHOD(IT07_NEW_Big5Filter_Persist_NonArray)
        {
            // Non-Array modes show IDC_COMBO_CHARSET_SCOPE:
            //   index 0 = "完整字集" → _big5Filter = FALSE
            //   index 1 = "Big5 繁體中文" → _big5Filter = TRUE
            // Test with IME_MODE_DAYI as the representative non-Array mode.
            CommonPage page(IME_MODE::IME_MODE_DAYI);
            page.Open();

            // -- Test index 1 → _big5Filter = TRUE --
            page.Select(IDC_COMBO_CHARSET_SCOPE, 1);

            page.Apply();
            Assert::IsTrue(CConfig::GetBig5Filter() == TRUE,
                L"Big5Filter must be TRUE when charset combo index 1 is applied");

            // -- Test index 0 → _big5Filter = FALSE --
            page.Select(IDC_COMBO_CHARSET_SCOPE, 0);
            page.Apply();
            Assert::IsTrue(CConfig::GetBig5Filter() == FALSE,
                L"Big5Filter must be FALSE when charset combo index 0 is applied");
        }

        // The box and the list of 字集查詢範圍 show each name completely.
        TEST_METHOD(IT07_CharsetScopeNamesFit)
        {
            for (const auto mode : { IME_MODE::IME_MODE_PHONETIC, IME_MODE::IME_MODE_DAYI, IME_MODE::IME_MODE_CANGJIE, IME_MODE::IME_MODE_GENERIC })
            {
                CommonPage page(mode);
                const HWND combo = GetDlgItem(page.Open(), IDC_COMBO_CHARSET_SCOPE);
                COMBOBOXINFO info = { sizeof(info) };
                Assert::IsTrue(GetComboBoxInfo(combo, &info));
                const HDC dc = GetDC(combo);
                const HGDIOBJ font = SelectObject(dc, reinterpret_cast<HFONT>(SendMessageW(combo, WM_GETFONT, 0, 0)));
                std::wstring cut;
                bool big5 = false;
                const LRESULT count = SendMessageW(combo, CB_GETCOUNT, 0, 0);
                for (LRESULT i = 0; i < count; ++i)
                {
                    WCHAR name[64] = {};
                    SendMessageW(combo, CB_GETLBTEXT, i, reinterpret_cast<LPARAM>(name));
                    SIZE size = {};
                    GetTextExtentPoint32W(dc, name, static_cast<int>(wcslen(name)), &size);
                    if (size.cx > info.rcItem.right - info.rcItem.left)
                        cut += std::wstring(name) + L" " + std::to_wstring(size.cx) + L" > " + std::to_wstring(info.rcItem.right - info.rcItem.left) + L"; ";
                    big5 |= wcscmp(name, L"Big5 繁體中文") == 0;
                }
                SelectObject(dc, font);
                ReleaseDC(combo, dc);
                Assert::AreEqual(L"", cut.c_str());
                Assert::IsTrue(big5);
                Assert::AreEqual<LRESULT>(mode == IME_MODE::IME_MODE_PHONETIC ? 3 : 2, count);
            }
        }

        // ====================================================================
        // IT07_12: Numeric Pad Mode - ComboBox (IDC_COMBO_NUMERIC_PAD)
        // ====================================================================

        TEST_METHOD(IT07_12_NumericPad_AllValues_Persist)
        {
            CommonPage page(IME_MODE::IME_MODE_ARRAY);
            page.Open();

            NUMERIC_PAD testValues[] = {
                NUMERIC_PAD::NUMERIC_PAD_NUMERIC,
                NUMERIC_PAD::NUMERIC_PAD_NUMERIC_COMPOSITION,
                NUMERIC_PAD::NUMERIC_PAD_NUMERIC_COMPOSITION_ONLY
            };

            for (auto testValue : testValues)
            {
                page.Select(IDC_COMBO_NUMERIC_PAD, static_cast<WPARAM>(testValue));

                page.Apply();
                Assert::IsTrue(CConfig::GetNumericPad() == testValue,
                             L"NumericPad should persist");
            }
        }

        // ====================================================================
        // IT07_13: Phonetic Keyboard Layout - ComboBox (IDC_COMBO_PHONETIC_KEYBOARD)
        // ====================================================================

        TEST_METHOD(IT07_13_PhoneticKeyboardLayout_AllValues_Persist)
        {
            CommonPage page(IME_MODE::IME_MODE_PHONETIC);
            page.Open();

            PHONETIC_KEYBOARD_LAYOUT testValues[] = {
                PHONETIC_KEYBOARD_LAYOUT::PHONETIC_STANDARD_KEYBOARD_LAYOUT,
                PHONETIC_KEYBOARD_LAYOUT::PHONETIC_ETEN_KEYBOARD_LAYOUT
            };

            for (auto testValue : testValues)
            {
                page.Select(IDC_COMBO_PHONETIC_KEYBOARD, static_cast<WPARAM>(testValue));

                page.Apply();
                Assert::IsTrue(CConfig::getPhoneticKeyboardLayout() == testValue,
                             L"PhoneticKeyboardLayout should persist");
            }
        }

        // ====================================================================
        // IT07_14: MakePhrase Checkbox (IDC_CHECKBOX_PHRASE)
        // ====================================================================

        TEST_METHOD(IT07_14_MakePhrase_LoadChangeApplyVerify)
        {
            CommonPage page(IME_MODE::IME_MODE_DAYI);
            HWND hDlg = page.Open();
            BOOL newValue = !CConfig::GetMakePhrase();

            Assert::IsTrue(CheckDlgButton(hDlg, IDC_CHECKBOX_PHRASE, newValue ? BST_CHECKED : BST_UNCHECKED) != FALSE);

            page.Apply();
            Assert::AreEqual(newValue, CConfig::GetMakePhrase(),
                           L"MakePhrase should persist to DayiConfig.ini");
        }

        // ====================================================================
        // IT07_15: ShowNotifyDesktop Checkbox (IDC_CHECKBOX_SHOWNOTIFY)
        // ====================================================================

        TEST_METHOD(IT07_15_ShowNotifyDesktop_LoadChangeApplyVerify)
        {
            CommonPage page(IME_MODE::IME_MODE_ARRAY);
            HWND hDlg = page.Open();
            BOOL newValue = !CConfig::GetShowNotifyDesktop();

            Assert::IsTrue(CheckDlgButton(hDlg, IDC_CHECKBOX_SHOWNOTIFY, newValue ? BST_CHECKED : BST_UNCHECKED) != FALSE);

            page.Apply();
            Assert::AreEqual(newValue, CConfig::GetShowNotifyDesktop(),
                           L"ShowNotifyDesktop should persist");
        }

        // ====================================================================
        // IT-CM-01: Color mode combo initialises with the currently saved mode
        // ====================================================================

        TEST_METHOD(IT_CM_01_ColorModeCombo_InitialisesWithSavedValue)
        {
            CommonPage page(IME_MODE::IME_MODE_ARRAY);

            CConfig::SetColorMode(IME_COLOR_MODE::IME_COLOR_MODE_DARK);

            HWND hDlg = page.Open();
            HWND hCombo = GetDlgItem(hDlg, IDC_COMBO_COLOR_MODE);
            Assert::IsNotNull(hCombo, L"IDC_COMBO_COLOR_MODE must exist in dialog");
            Assert::AreEqual(static_cast<int>(IME_COLOR_MODE::IME_COLOR_MODE_DARK),
                static_cast<int>(SendMessage(hCombo, CB_GETCURSEL, 0, 0)),
                L"Combo selection must reflect the saved DARK mode (index 2)");
        }

        TEST_METHOD(IT_CM_02_ColorBoxes_DisabledUnlessCustomMode)
        {
            CommonPage page(IME_MODE::IME_MODE_ARRAY);
            CConfig::SetColorMode(IME_COLOR_MODE::IME_COLOR_MODE_SYSTEM);
            HWND hDlg = page.Open();

            // Keep the original test name. All three independent palettes are editable.
            auto checkBoxes = [hDlg](bool editable)
            {
                const int ids[] = { IDC_COL_BG, IDC_COL_FR, IDC_COL_NU,
                    IDC_COL_PHRASE, IDC_COL_SEBG, IDC_COL_SEFR };
                for (int id : ids)
                {
                    HWND box = GetDlgItem(hDlg, id);
                    Assert::IsNotNull(box);
                    Assert::AreEqual(editable, IsWindowEnabled(box) != FALSE);
                }
            };
            checkBoxes(false);
            for (auto mode : { IME_COLOR_MODE::IME_COLOR_MODE_LIGHT,
                               IME_COLOR_MODE::IME_COLOR_MODE_DARK,
                               IME_COLOR_MODE::IME_COLOR_MODE_CUSTOM })
            {
                page.Select(IDC_COMBO_COLOR_MODE, static_cast<WPARAM>(mode));
                checkBoxes(true);
            }
            page.Select(IDC_COMBO_COLOR_MODE, static_cast<WPARAM>(IME_COLOR_MODE::IME_COLOR_MODE_SYSTEM));
            checkBoxes(false);
        }

        TEST_METHOD(IT_CM_03_PSN_Apply_PersistsColorMode)
        {
            CommonPage page(IME_MODE::IME_MODE_ARRAY);
            CConfig::SetColorMode(IME_COLOR_MODE::IME_COLOR_MODE_SYSTEM);
            page.Open();
            page.Select(IDC_COMBO_COLOR_MODE, static_cast<WPARAM>(IME_COLOR_MODE::IME_COLOR_MODE_DARK));
            page.Apply();
            Assert::AreEqual(
                static_cast<int>(IME_COLOR_MODE::IME_COLOR_MODE_DARK),
                static_cast<int>(CConfig::GetColorMode()),
                L"DARK mode must be persisted to disk after PSN_APPLY");
        }

        TEST_METHOD(IT_CM_04_RestoreDefault_ResetsCurrentPaletteOnly)
        {
            CommonPage page(IME_MODE::IME_MODE_ARRAY);
            CConfig::SetColorMode(IME_COLOR_MODE::IME_COLOR_MODE_CUSTOM);
            CConfig::SetItemColor(0x123456);
            HWND hDlg = page.Open();

            Assert::AreEqual(static_cast<DWORD>(0x123456), CConfig::GetItemColor());

            // Click Restore Default
            HWND hBtn = GetDlgItem(hDlg, IDC_BUTTON_RESTOREDEFAULT);
            Assert::IsNotNull(hBtn);
            SendMessage(hDlg, WM_COMMAND,
                MAKEWPARAM(IDC_BUTTON_RESTOREDEFAULT, BN_CLICKED), (LPARAM)hBtn);

            // Combo must still show CUSTOM — not reset to SYSTEM
            HWND hCombo = GetDlgItem(hDlg, IDC_COMBO_COLOR_MODE);
            Assert::IsNotNull(hCombo);
            IME_COLOR_MODE mode = CConfig::GetComboSelectedMode(hCombo);
            Assert::AreEqual(
                static_cast<int>(IME_COLOR_MODE::IME_COLOR_MODE_CUSTOM),
                static_cast<int>(mode),
                L"Combo must remain CUSTOM after Restore Default");

            // Colour boxes must remain enabled (CUSTOM mode keeps them enabled)
            const int colorBoxIds[] = {
                IDC_COL_BG, IDC_COL_FR, IDC_COL_NU,
                IDC_COL_PHRASE, IDC_COL_SEBG, IDC_COL_SEFR
            };
            for (int id : colorBoxIds)
            {
                HWND hBox = GetDlgItem(hDlg, id);
                Assert::IsNotNull(hBox);
                Assert::IsTrue(IsWindowEnabled(hBox) != FALSE,
                    L"Colour boxes must remain enabled in CUSTOM mode after Restore Default");
            }

            // Custom item color must be back to factory default
            Assert::AreEqual(
                static_cast<DWORD>(CANDWND_ITEM_COLOR),
                static_cast<DWORD>(CConfig::GetItemColor()),
                L"Custom item color must be reset to factory default");
        }
    };

    // ====================================================================
    // Phase 5 Integration Tests: Custom Table Validation (IT-CV)
    // Covers: per-IME-mode validation, WM_THEMECHANGED, performance, context isolation
    // ====================================================================

    TEST_CLASS(CustomTableValidationIntegrationTest)
    {
    private:
        // Shared RichEdit host used by most tests.
        // Creates a popup parent window containing a RICHEDIT50W child
        // with control ID = IDC_EDIT_CUSTOM_TABLE so that
        // CConfig::ValidateCustomTableLines can be called against it directly.
        struct TestEditHost
        {
            HMODULE hRichEdit = nullptr;
            HWND    hParent   = nullptr;
            bool    ok        = false;

            TestEditHost()
            {
                hRichEdit = LoadLibraryW(L"MSFTEDIT.DLL");
                if (!hRichEdit) return;

                WNDCLASSW wc = {};
                wc.lpfnWndProc   = DefWindowProcW;
                wc.hInstance     = GetModuleHandleW(nullptr);
                wc.lpszClassName = L"DIME_ITCV_Parent";
                RegisterClassW(&wc);

                hParent = CreateWindowExW(0, L"DIME_ITCV_Parent", nullptr,
                    WS_POPUP, 0, 0, 600, 400,
                    nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
                if (!hParent) return;

                HWND hEdit = CreateWindowExW(0, L"RICHEDIT50W", nullptr,
                    WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_WANTRETURN | ES_AUTOVSCROLL,
                    0, 0, 600, 400,
                    hParent, (HMENU)(INT_PTR)IDC_EDIT_CUSTOM_TABLE,
                    GetModuleHandleW(nullptr), nullptr);
                ok = (hEdit != nullptr);
            }

            void SetText(const wchar_t* text)
            {
                HWND hEdit = GetDlgItem(hParent, IDC_EDIT_CUSTOM_TABLE);
                if (hEdit) SetWindowTextW(hEdit, text);
            }

            ~TestEditHost()
            {
                if (hParent) { DestroyWindow(hParent); hParent = nullptr; }
                if (hRichEdit) { FreeLibrary(hRichEdit); hRichEdit = nullptr; }
            }
        };

    public:
        TEST_CLASS_INITIALIZE(ITCV_ClassSetup) { CoInitialize(NULL); }
        TEST_CLASS_CLEANUP(ITCV_ClassCleanup) { CoUninitialize(); }

        // ------------------------------------------------------------------
        // The editor refuses the file contents but still accepts a subsequent warning.
        static LRESULT CALLBACK RejectTable(HWND editor, UINT message, WPARAM w, LPARAM l,
            UINT_PTR id, DWORD_PTR data)
        {
            if (message == WM_SETTEXT && l && !wcscmp(reinterpret_cast<LPCWSTR>(l), L"a 甲"))
            {
                *reinterpret_cast<bool*>(data) = true;
                return FALSE;
            }
            return DefSubclassProc(editor, message, w, l);
        }

        TEST_METHOD(LegacyRejectedControlLoad)
        {
            TestEditHost host;
            Assert::IsTrue(host.ok);
            host.SetText(L"b 乙");
            HWND edit = GetDlgItem(host.hParent, IDC_EDIT_CUSTOM_TABLE);
            WCHAR folder[MAX_PATH] = {};
            const DWORD length = GetTempPathW(MAX_PATH, folder);
            Assert::IsTrue(length && length < MAX_PATH);
            struct Fixture
            {
                WCHAR path[MAX_PATH] = {};
                ~Fixture() { if (*path) DeleteFileW(path); }
            } fixture;
            Assert::IsTrue(GetTempFileNameW(folder, L"dic", 0, fixture.path) != 0);
            HANDLE file = CreateFileW(fixture.path, GENERIC_WRITE, 0, nullptr, TRUNCATE_EXISTING, 0, nullptr);
            Assert::IsTrue(file != INVALID_HANDLE_VALUE);
            const WCHAR row[] = L"\xFEFF" L"a 甲";
            const DWORD size = sizeof(row) - sizeof(WCHAR);
            DWORD written = 0;
            const BOOL ok = WriteFile(file, row, size, &written, nullptr);
            CloseHandle(file);
            Assert::IsTrue(ok && written == size);
            bool rejected = false;
            Assert::IsTrue(SetWindowSubclass(edit, RejectTable, 1, reinterpret_cast<DWORD_PTR>(&rejected)) != FALSE);
            const BOOL loaded = CConfig::importCustomTableFile(host.hParent, fixture.path);
            RemoveWindowSubclass(edit, RejectTable, 1);
            WCHAR current[32] = {};
            GetWindowTextW(edit, current, _countof(current));
            Assert::IsTrue(rejected, L"The editor must receive the decoded row");
            Assert::AreEqual(L"b 乙", current);
            Assert::IsFalse(loaded != FALSE, L"An editor write failure must fail the import");
        }

        // IT-CV-01: Array mode — valid 4-char key passes, 5-char key fails
        // ------------------------------------------------------------------
        TEST_METHOD(IT_CV_01_ArrayMode_MaxCodes4_BoundaryCheck)
        {
            TestEditHost host;
            if (!host.ok) { Logger::WriteMessage(L"Skip: MSFTEDIT.DLL not available"); return; }

            // Exactly 4 chars (maxCodes = 4): should pass
            host.SetText(L"abcd 測試詞");
            BOOL result4 = CConfig::ValidateCustomTableLines(
                host.hParent, IME_MODE::IME_MODE_ARRAY, nullptr, 4, false);
            Assert::IsTrue(result4 == TRUE, L"Array: 4-char key should pass");

            // 5 chars: Level 2 failure
            host.SetText(L"abcde 測試詞");
            BOOL result5 = CConfig::ValidateCustomTableLines(
                host.hParent, IME_MODE::IME_MODE_ARRAY, nullptr, 4, false);
            Assert::IsTrue(result5 == FALSE, L"Array: 5-char key should fail Level 2");
        }

        // ------------------------------------------------------------------
        // IT-CV-02: Dayi mode — valid ASCII-only key passes
        // ------------------------------------------------------------------
        TEST_METHOD(IT_CV_02_DayiMode_ASCIILetterKey_Passes)
        {
            TestEditHost host;
            if (!host.ok) { Logger::WriteMessage(L"Skip"); return; }

            host.SetText(L"ab 大義字根");

            BOOL result = CConfig::ValidateCustomTableLines(
                host.hParent, IME_MODE::IME_MODE_DAYI, nullptr, 4, false);

            Assert::IsTrue(result == TRUE, L"Dayi mode: ASCII-letter key should pass");
        }

        // ------------------------------------------------------------------
        // IT-CV-03: Phonetic mode — ASCII-letter key passes
        // ------------------------------------------------------------------
        TEST_METHOD(IT_CV_03_PhoneticMode_ValidKey_Passes)
        {
            TestEditHost host;
            if (!host.ok) { Logger::WriteMessage(L"Skip"); return; }

            host.SetText(L"su3 速度");

            BOOL result = CConfig::ValidateCustomTableLines(
                host.hParent, IME_MODE::IME_MODE_PHONETIC, nullptr, 10, false);

            Assert::IsTrue(result == TRUE, L"Phonetic mode: printable ASCII key should pass");
        }

        // ------------------------------------------------------------------
        // IT-CV-04: Phonetic mode — wildcard '*' in key fails (Level 3)
        // ------------------------------------------------------------------
        TEST_METHOD(IT_CV_04_PhoneticMode_WildcardInKey_Fails)
        {
            TestEditHost host;
            if (!host.ok) { Logger::WriteMessage(L"Skip"); return; }

            // '*' is excluded from valid phonetic key characters
            host.SetText(L"a*b 測試");

            BOOL result = CConfig::ValidateCustomTableLines(
                host.hParent, IME_MODE::IME_MODE_PHONETIC, nullptr, 10, false);

            Assert::IsTrue(result == FALSE,
                L"Phonetic mode: wildcard '*' in key should fail Level 3");
        }

        // ------------------------------------------------------------------
        // IT-CV-05: Phonetic mode — separator '?' in key fails (Level 3)
        // ------------------------------------------------------------------
        TEST_METHOD(IT_CV_05_PhoneticMode_QuestionMarkInKey_Fails)
        {
            TestEditHost host;
            if (!host.ok) { Logger::WriteMessage(L"Skip"); return; }

            host.SetText(L"a?b 測試");

            BOOL result = CConfig::ValidateCustomTableLines(
                host.hParent, IME_MODE::IME_MODE_PHONETIC, nullptr, 10, false);

            Assert::IsTrue(result == FALSE,
                L"Phonetic mode: '?' separator character in key should fail Level 3");
        }

        // ------------------------------------------------------------------
        // IT-CV-06: Generic mode — ASCII-letter key passes
        // ------------------------------------------------------------------
        TEST_METHOD(IT_CV_06_GenericMode_ASCIIKey_Passes)
        {
            TestEditHost host;
            if (!host.ok) { Logger::WriteMessage(L"Skip"); return; }

            host.SetText(L"abc 通用詞");

            BOOL result = CConfig::ValidateCustomTableLines(
                host.hParent, IME_MODE::IME_MODE_GENERIC, nullptr, 4, false);

            Assert::IsTrue(result == TRUE, L"Generic mode: ASCII-letter key should pass");
        }

        // ------------------------------------------------------------------
        // IT-CV-07: All 4 IME modes accept same valid line format
        // ------------------------------------------------------------------
        TEST_METHOD(IT_CV_07_AllIMEModes_ValidLine_AllPass)
        {
            TestEditHost host;
            if (!host.ok) { Logger::WriteMessage(L"Skip"); return; }

            IME_MODE modes[] = {
                IME_MODE::IME_MODE_ARRAY,
                IME_MODE::IME_MODE_DAYI,
                IME_MODE::IME_MODE_PHONETIC,
                IME_MODE::IME_MODE_GENERIC,
                IME_MODE::IME_MODE_CANGJIE
            };

            const wchar_t* validLine = L"ab 詞彙";

            for (IME_MODE mode : modes)
            {
                host.SetText(validLine);
                BOOL result = CConfig::ValidateCustomTableLines(
                    host.hParent, mode, nullptr, 10, false);
                Assert::IsTrue(result == TRUE,
                    L"All IME modes should accept a valid ASCII-key line");
            }
        }

        // ------------------------------------------------------------------
        // IT-CV-08: All IME modes reject line without separator
        // ------------------------------------------------------------------
        TEST_METHOD(IT_CV_08_AllIMEModes_NoSeparator_AllFail)
        {
            TestEditHost host;
            if (!host.ok) { Logger::WriteMessage(L"Skip"); return; }

            IME_MODE modes[] = {
                IME_MODE::IME_MODE_ARRAY,
                IME_MODE::IME_MODE_DAYI,
                IME_MODE::IME_MODE_PHONETIC,
                IME_MODE::IME_MODE_GENERIC,
                IME_MODE::IME_MODE_CANGJIE
            };

            const wchar_t* badLine = L"ab詞彙"; // no space

            for (IME_MODE mode : modes)
            {
                host.SetText(badLine);
                BOOL result = CConfig::ValidateCustomTableLines(
                    host.hParent, mode, nullptr, 10, false);
                Assert::IsTrue(result == FALSE,
                    L"All IME modes should reject a line without separator");
            }
        }

        // ------------------------------------------------------------------
        // IT-CV-09: WM_THEMECHANGED on a window with DialogContext updates isDarkTheme
        // ------------------------------------------------------------------
        TEST_METHOD(IT_CV_09_WM_THEMECHANGED_UpdatesDarkThemeFlag)
        {
            SettingsDialogIntegrationTest::CommonPage page(IME_MODE::IME_MODE_ARRAY);
            HWND hDlg = page.Open();
            auto* pCtx = reinterpret_cast<DialogContext*>(GetWindowLongPtrW(hDlg, GWLP_USERDATA));
            const bool realTheme = CConfig::IsSystemDarkTheme();
            pCtx->isDarkTheme = !realTheme;
            SendMessage(hDlg, WM_THEMECHANGED, 0, 0);
            const bool updated = pCtx->isDarkTheme;

            Assert::AreEqual(realTheme, updated,
                L"WM_THEMECHANGED should update isDarkTheme to match system theme");
        }

        // ------------------------------------------------------------------
        // IT-CV-10: Context isolation — each DialogContext stores its own imeMode
        // ------------------------------------------------------------------
        TEST_METHOD(IT_CV_10_ContextIsolation_Each_DialogContext_StoresOwnMode)
        {
            DialogContext ctx1, ctx2;
            ctx1.imeMode = IME_MODE::IME_MODE_ARRAY;
            ctx2.imeMode = IME_MODE::IME_MODE_PHONETIC;

            // Change global _imeMode (simulates user switching the system IME)
            IME_MODE original = CConfig::GetIMEMode();
            CConfig::SetIMEMode(IME_MODE::IME_MODE_DAYI);

            // DialogContext values must not change when global mode changes
            Assert::IsTrue(ctx1.imeMode == IME_MODE::IME_MODE_ARRAY,
                L"ctx1.imeMode should remain ARRAY after global mode change");
            Assert::IsTrue(ctx2.imeMode == IME_MODE::IME_MODE_PHONETIC,
                L"ctx2.imeMode should remain PHONETIC after global mode change");

            // Restore
            CConfig::SetIMEMode(original);
        }

        // ------------------------------------------------------------------
        // IT-CV-11: Performance — 1000 valid lines validate within 500 ms
        // ------------------------------------------------------------------
        TEST_METHOD(IT_CV_11_Performance_1000ValidLines_CompletesWithin500ms)
        {
            TestEditHost host;
            if (!host.ok) { Logger::WriteMessage(L"Skip"); return; }

            // Build 1000 valid lines
            std::wstring content;
            content.reserve(1000 * 20);
            for (int i = 0; i < 1000; ++i)
            {
                content += L"ab 詞彙\r\n";
            }
            host.SetText(content.c_str());

            DWORD start = GetTickCount();
            BOOL result = CConfig::ValidateCustomTableLines(
                host.hParent, IME_MODE::IME_MODE_ARRAY, nullptr, 4, false);
            DWORD elapsed = GetTickCount() - start;

            Assert::IsTrue(result == TRUE, L"1000 valid lines should pass validation");
            Assert::IsTrue(elapsed < 500,
                L"Validation of 1000 lines should complete within 500ms");

            WCHAR msg[64];
            swprintf_s(msg, L"1000-line validation: %u ms", elapsed);
            Logger::WriteMessage(msg);
        }

        // ------------------------------------------------------------------
        // IT-CV-12: Performance — 100 lines with errors validates within 200 ms
        // ------------------------------------------------------------------
        TEST_METHOD(IT_CV_12_Performance_100ErrorLines_CompletesWithin2000ms)
        {
            TestEditHost host;
            if (!host.ok) { Logger::WriteMessage(L"Skip"); return; }

            // Alternate valid/invalid lines
            std::wstring content;
            for (int i = 0; i < 50; ++i)
            {
                content += L"ab 詞彙\r\n";
                content += L"abcdef詞彙\r\n"; // no separator: Level 1 error
            }
            host.SetText(content.c_str());

            DWORD start = GetTickCount();
            BOOL result = CConfig::ValidateCustomTableLines(
                host.hParent, IME_MODE::IME_MODE_ARRAY, nullptr, 4, false);
            DWORD elapsed = GetTickCount() - start;

            Assert::IsTrue(result == FALSE, L"Content with errors should fail validation");
            Assert::IsTrue(elapsed < 2000,
                L"Validation of 100 lines (with errors) should complete within 2000ms");

            WCHAR msg[64];
            swprintf_s(msg, L"100-line error validation: %u ms", elapsed);
            Logger::WriteMessage(msg);
        }

        // ------------------------------------------------------------------
        // IT-CV-13: Dark IME color mode produces white valid-line color on RichEdit
        // ValidateCustomTableLines derives dark/light from GetActiveItemBGColor()
        // luminance, so the test drives _colorMode rather than GWLP_USERDATA.
        // ------------------------------------------------------------------
        TEST_METHOD(IT_CV_13_DarkThemeContext_ValidLine_UsesWhiteColor)
        {
            TestEditHost host;
            if (!host.ok) { Logger::WriteMessage(L"Skip"); return; }

            host.SetText(L"ab 測試");

            // Set IME color mode to dark so GetActiveItemBGColor() returns a dark
            // colour (RGB(30,30,30)), making bgIsDark=true inside ValidateCustomTableLines.
            IME_COLOR_MODE savedMode = CConfig::GetColorMode();
            CConfig::SetColorMode(IME_COLOR_MODE::IME_COLOR_MODE_DARK);

            BOOL result = CConfig::ValidateCustomTableLines(
                host.hParent, IME_MODE::IME_MODE_ARRAY, nullptr, 4, false);

            // After validation the text color for a valid line should be white (dark valid)
            HWND hEdit = GetDlgItem(host.hParent, IDC_EDIT_CUSTOM_TABLE);
            CHARFORMAT2W cf = {};
            cf.cbSize = sizeof(cf);
            SendMessageW(hEdit, EM_SETSEL, 0, 1);
            SendMessageW(hEdit, EM_GETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);

            CConfig::SetColorMode(savedMode);

            Assert::IsTrue(result == TRUE, L"Valid line should pass in dark theme");
            Assert::AreEqual((DWORD)CUSTOM_TABLE_DARK_VALID, (DWORD)cf.crTextColor,
                L"Dark IME mode: valid text should be painted white");
        }

        // ------------------------------------------------------------------
        // IT-CV-14: Light IME color mode produces black valid-line color on RichEdit
        // ------------------------------------------------------------------
        TEST_METHOD(IT_CV_14_LightThemeContext_ValidLine_UsesBlackColor)
        {
            TestEditHost host;
            if (!host.ok) { Logger::WriteMessage(L"Skip"); return; }

            host.SetText(L"ab 測試");

            // Set IME color mode to light so GetActiveItemBGColor() returns a light colour.
            IME_COLOR_MODE savedMode = CConfig::GetColorMode();
            CConfig::SetColorMode(IME_COLOR_MODE::IME_COLOR_MODE_LIGHT);

            BOOL result = CConfig::ValidateCustomTableLines(
                host.hParent, IME_MODE::IME_MODE_ARRAY, nullptr, 4, false);

            HWND hEdit = GetDlgItem(host.hParent, IDC_EDIT_CUSTOM_TABLE);
            CHARFORMAT2W cf = {};
            cf.cbSize = sizeof(cf);
            SendMessageW(hEdit, EM_SETSEL, 0, 1);
            SendMessageW(hEdit, EM_GETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);

            CConfig::SetColorMode(savedMode);

            Assert::IsTrue(result == TRUE, L"Valid line should pass in light theme");
            Assert::AreEqual((DWORD)CUSTOM_TABLE_LIGHT_VALID, (DWORD)cf.crTextColor,
                L"Light IME mode: valid text should be painted black");
        }

        // ====================================================================
        // IT-PT: Per-theme palette customization integration tests
        // ====================================================================

        // IT-PT-01: LIGHT mode – GetEffectiveDarkMode returns false
        TEST_METHOD(IT_PT_01_LightMode_EffectiveDarkModeFalse)
        {
            IME_COLOR_MODE saved = CConfig::GetColorMode();
            CConfig::SetColorMode(IME_COLOR_MODE::IME_COLOR_MODE_LIGHT);
            Assert::IsFalse(CConfig::GetEffectiveDarkMode(),
                L"LIGHT mode must report GetEffectiveDarkMode() == false");
            CConfig::SetColorMode(saved);
        }

        // IT-PT-02: DARK mode – GetEffectiveDarkMode returns true
        TEST_METHOD(IT_PT_02_DarkMode_EffectiveDarkModeTrue)
        {
            IME_COLOR_MODE saved = CConfig::GetColorMode();
            CConfig::SetColorMode(IME_COLOR_MODE::IME_COLOR_MODE_DARK);
            Assert::IsTrue(CConfig::GetEffectiveDarkMode(),
                L"DARK mode must report GetEffectiveDarkMode() == true");
            CConfig::SetColorMode(saved);
        }

        // IT-PT-03: CUSTOM mode – GetEffectiveDarkMode returns false
        TEST_METHOD(IT_PT_03_CustomMode_EffectiveDarkModeFalse)
        {
            IME_COLOR_MODE saved = CConfig::GetColorMode();
            CConfig::SetColorMode(IME_COLOR_MODE::IME_COLOR_MODE_CUSTOM);
            Assert::IsFalse(CConfig::GetEffectiveDarkMode(),
                L"CUSTOM mode must report GetEffectiveDarkMode() == false");
            CConfig::SetColorMode(saved);
        }

        // IT-PT-04: Light palette getter/setter round-trip in memory
        TEST_METHOD(IT_PT_04_LightPalette_GetSet_RoundTrip)
        {
            COLORREF savedItem = CConfig::GetLightItemColor();
            COLORREF savedPhrase = CConfig::GetLightPhraseColor();
            COLORREF savedBG = CConfig::GetLightItemBGColor();

            CConfig::SetLightItemColor(0xABCDEF);
            CConfig::SetLightPhraseColor(0x123456);
            CConfig::SetLightItemBGColor(0xFEDCBA);

            Assert::AreEqual(0xABCDEFul, (unsigned long)CConfig::GetLightItemColor(),
                L"LightItemColor get/set in memory");
            Assert::AreEqual(0x123456ul, (unsigned long)CConfig::GetLightPhraseColor(),
                L"LightPhraseColor get/set in memory");
            Assert::AreEqual(0xFEDCBAul, (unsigned long)CConfig::GetLightItemBGColor(),
                L"LightItemBGColor get/set in memory");

            CConfig::SetLightItemColor(savedItem);
            CConfig::SetLightPhraseColor(savedPhrase);
            CConfig::SetLightItemBGColor(savedBG);
        }

        // IT-PT-05: Dark palette getter/setter round-trip in memory
        TEST_METHOD(IT_PT_05_DarkPalette_GetSet_RoundTrip)
        {
            COLORREF savedItem = CConfig::GetDarkItemColor();
            COLORREF savedPhrase = CConfig::GetDarkPhraseColor();
            COLORREF savedBG = CConfig::GetDarkItemBGColor();

            CConfig::SetDarkItemColor(0x112233);
            CConfig::SetDarkPhraseColor(0x445566);
            CConfig::SetDarkItemBGColor(0x778899);

            Assert::AreEqual(0x112233ul, (unsigned long)CConfig::GetDarkItemColor(),
                L"DarkItemColor get/set in memory");
            Assert::AreEqual(0x445566ul, (unsigned long)CConfig::GetDarkPhraseColor(),
                L"DarkPhraseColor get/set in memory");
            Assert::AreEqual(0x778899ul, (unsigned long)CConfig::GetDarkItemBGColor(),
                L"DarkItemBGColor get/set in memory");

            CConfig::SetDarkItemColor(savedItem);
            CConfig::SetDarkPhraseColor(savedPhrase);
            CConfig::SetDarkItemBGColor(savedBG);
        }

        // IT-PT-06: Light palette factory defaults match compile-time constants
        TEST_METHOD(IT_PT_06_LightPalette_StaticDefaults_MatchConstants)
        {
            // Reset to factory defaults
            CConfig::SetLightItemColor(CANDWND_ITEM_COLOR);
            CConfig::SetLightPhraseColor(CANDWND_PHRASE_COLOR);
            CConfig::SetLightNumberColor(CANDWND_NUM_COLOR);
            CConfig::SetLightSelectedColor(CANDWND_SELECTED_ITEM_COLOR);
            CConfig::SetLightSelectedBGColor(CANDWND_SELECTED_BK_COLOR);

            Assert::AreEqual((unsigned long)CANDWND_ITEM_COLOR,
                (unsigned long)CConfig::GetLightItemColor(),
                L"Light ItemColor factory default");
            Assert::AreEqual((unsigned long)CANDWND_PHRASE_COLOR,
                (unsigned long)CConfig::GetLightPhraseColor(),
                L"Light PhraseColor factory default");
            Assert::AreEqual((unsigned long)CANDWND_NUM_COLOR,
                (unsigned long)CConfig::GetLightNumberColor(),
                L"Light NumberColor factory default");
            Assert::AreEqual((unsigned long)CANDWND_SELECTED_ITEM_COLOR,
                (unsigned long)CConfig::GetLightSelectedColor(),
                L"Light SelectedColor factory default");
            Assert::AreEqual((unsigned long)CANDWND_SELECTED_BK_COLOR,
                (unsigned long)CConfig::GetLightSelectedBGColor(),
                L"Light SelectedBGColor factory default");
        }

        // IT-PT-07: Dark palette factory defaults match compile-time constants
        TEST_METHOD(IT_PT_07_DarkPalette_StaticDefaults_MatchConstants)
        {
            CConfig::SetDarkItemColor(CANDWND_DARK_ITEM_COLOR);
            CConfig::SetDarkPhraseColor(CANDWND_DARK_PHRASE_COLOR);
            CConfig::SetDarkNumberColor(CANDWND_DARK_NUM_COLOR);
            CConfig::SetDarkItemBGColor(CANDWND_DARK_ITEM_BG_COLOR);
            CConfig::SetDarkSelectedColor(CANDWND_DARK_SELECTED_COLOR);
            CConfig::SetDarkSelectedBGColor(CANDWND_DARK_SELECTED_BG_COLOR);

            Assert::AreEqual((unsigned long)CANDWND_DARK_ITEM_COLOR,
                (unsigned long)CConfig::GetDarkItemColor(),
                L"Dark ItemColor factory default");
            Assert::AreEqual((unsigned long)CANDWND_DARK_PHRASE_COLOR,
                (unsigned long)CConfig::GetDarkPhraseColor(),
                L"Dark PhraseColor factory default");
            Assert::AreEqual((unsigned long)CANDWND_DARK_NUM_COLOR,
                (unsigned long)CConfig::GetDarkNumberColor(),
                L"Dark NumberColor factory default");
            Assert::AreEqual((unsigned long)CANDWND_DARK_ITEM_BG_COLOR,
                (unsigned long)CConfig::GetDarkItemBGColor(),
                L"Dark ItemBGColor factory default");
            Assert::AreEqual((unsigned long)CANDWND_DARK_SELECTED_COLOR,
                (unsigned long)CConfig::GetDarkSelectedColor(),
                L"Dark SelectedColor factory default");
            Assert::AreEqual((unsigned long)CANDWND_DARK_SELECTED_BG_COLOR,
                (unsigned long)CConfig::GetDarkSelectedBGColor(),
                L"Dark SelectedBGColor factory default");
        }

        // IT-PT-08: Dark palette has higher luminance than light palette for
        //           item colors (dark mode text must be lighter than black)
        TEST_METHOD(IT_PT_08_DarkPalette_ItemColor_LighterThanLight)
        {
            COLORREF lightItem = CANDWND_ITEM_COLOR;        // RGB(0,0,0) = black
            COLORREF darkItem  = CANDWND_DARK_ITEM_COLOR;   // RGB(220,220,220) = near-white

            auto luminance = [](COLORREF c) -> int {
                return GetRValue(c) + GetGValue(c) + GetBValue(c);
            };

            int lightLum = luminance(lightItem);
            int darkLum  = luminance(darkItem);

            Assert::IsTrue(darkLum > lightLum,
                L"Dark item color must have higher total luminance than light item color (dark text must be lighter for visibility)");
        }

    };
}
