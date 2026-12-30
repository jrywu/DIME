// SettingsModelTest.cpp — Unit tests for SettingsModel (UT-SM-01 through UT-SM-25)
//
// All tests are pure (no HWND, no GDI) and run in CI/CD.

#include "pch.h"
#include "CppUnitTest.h"
#include "..\DIMESettings\SettingsController.h"
#include "..\DIMESettings\SettingsKeys.h"
#include "..\DIMESettings\SettingsPageLayout.h"
#include "..\DIMESettings\CLI.h"
#include <cmath>
#include <shlobj.h>
#include <strsafe.h>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace DIMEUnitTests
{
    TEST_CLASS(SettingsModelTest)
    {
    public:
        // ================================================================
        // UT-SM-01: Layout tree completeness
        // Every card returned by GetIMEPageLayout() should have a
        // non-null title and non-zero rowCount.
        // ================================================================
        TEST_METHOD(UT_SM_01_LayoutTreeCompleteness)
        {
            int count = 0;
            const LayoutCard* cards = GetIMEPageLayout(&count);
            Assert::IsTrue(count > 0, L"IME page layout should not be empty");
            Assert::IsNotNull(cards, L"IME page layout should not be null");

            for (int i = 0; i < count; i++) {
                Assert::IsNotNull(cards[i].title, L"Card title should not be null");
                Assert::IsTrue(cards[i].rowCount > 0, L"Card should have at least one row");
            }
        }

        // ================================================================
        // UT-SM-02: Visibility rules — Dayi mode
        // ================================================================
        TEST_METHOD(UT_SM_02_DayiVisibility)
        {
            int layoutCount = 0;
            const LayoutCard* cards = GetIMEPageLayout(&layoutCount);

            for (int ci = 0; ci < layoutCount; ci++) {
                for (int ri = 0; ri < cards[ci].rowCount; ri++) {
                    const LayoutRow& row = cards[ci].rows[ri];
                    if (row.id == CTRL_DAYI_ARTICLE) {
                        Assert::IsTrue(IsRowVisible(row, SM_MODE_DAYI),
                            L"Dayi article mode should be visible in Dayi mode");
                        Assert::IsFalse(IsRowVisible(row, SM_MODE_ARRAY),
                            L"Dayi article mode should be hidden in Array mode");
                        Assert::IsFalse(IsRowVisible(row, SM_MODE_PHONETIC),
                            L"Dayi article mode should be hidden in Phonetic mode");
                        Assert::IsFalse(IsRowVisible(row, SM_MODE_GENERIC),
                            L"Dayi article mode should be hidden in Generic mode");
                    }
                    if (row.id == CTRL_DO_BEEP_CANDI) {
                        Assert::IsTrue(IsRowVisible(row, SM_MODE_DAYI),
                            L"Candidate beep should be visible in Dayi mode");
                        Assert::IsFalse(IsRowVisible(row, SM_MODE_ARRAY),
                            L"Candidate beep should be hidden in Array mode");
                    }
                }
            }
        }

        // ================================================================
        // UT-SM-03: Visibility rules — Array mode
        // ================================================================
        TEST_METHOD(UT_SM_03_ArrayVisibility)
        {
            int layoutCount = 0;
            const LayoutCard* cards = GetIMEPageLayout(&layoutCount);

            for (int ci = 0; ci < layoutCount; ci++) {
                for (int ri = 0; ri < cards[ci].rowCount; ri++) {
                    const LayoutRow& row = cards[ci].rows[ri];
                    if (row.id == CTRL_ARRAY_SCOPE) {
                        Assert::IsTrue(IsRowVisible(row, SM_MODE_ARRAY),
                            L"Array scope should be visible in Array mode");
                        Assert::IsFalse(IsRowVisible(row, SM_MODE_DAYI),
                            L"Array scope should be hidden in Dayi mode");
                    }
                    if (row.id == CTRL_ARRAY_FORCE_SP) {
                        Assert::IsTrue(IsRowVisible(row, SM_MODE_ARRAY),
                            L"Array force SP should be visible in Array mode");
                        Assert::IsFalse(IsRowVisible(row, SM_MODE_PHONETIC),
                            L"Array force SP should be hidden in Phonetic mode");
                    }
                }
            }
        }

        // ================================================================
        // UT-SM-04: Visibility rules — Phonetic mode
        // ================================================================
        TEST_METHOD(UT_SM_04_PhoneticVisibility)
        {
            int layoutCount = 0;
            const LayoutCard* cards = GetIMEPageLayout(&layoutCount);

            for (int ci = 0; ci < layoutCount; ci++) {
                for (int ri = 0; ri < cards[ci].rowCount; ri++) {
                    const LayoutRow& row = cards[ci].rows[ri];
                    if (row.id == CTRL_PHONETIC_KB) {
                        Assert::IsTrue(IsRowVisible(row, SM_MODE_PHONETIC),
                            L"Phonetic keyboard should be visible in Phonetic mode");
                        Assert::IsFalse(IsRowVisible(row, SM_MODE_DAYI),
                            L"Phonetic keyboard should be hidden in Dayi mode");
                        Assert::IsFalse(IsRowVisible(row, SM_MODE_ARRAY),
                            L"Phonetic keyboard should be hidden in Array mode");
                    }
                }
            }
        }

        // ================================================================
        // UT-SM-05: Visibility rules — universal controls
        // ================================================================
        TEST_METHOD(UT_SM_05_UniversalControlVisibility)
        {
            int layoutCount = 0;
            const LayoutCard* cards = GetIMEPageLayout(&layoutCount);

            int allModes[] = { SM_MODE_DAYI, SM_MODE_ARRAY, SM_MODE_PHONETIC, SM_MODE_GENERIC };

            for (int ci = 0; ci < layoutCount; ci++) {
                for (int ri = 0; ri < cards[ci].rowCount; ri++) {
                    const LayoutRow& row = cards[ci].rows[ri];
                    if (row.id == CTRL_COLOR_MODE || row.id == CTRL_DO_BEEP) {
                        for (auto mode : allModes) {
                            Assert::IsTrue(IsRowVisible(row, mode),
                                L"Universal control should be visible in all modes");
                        }
                    }
                }
            }
        }

        // ================================================================
        // UT-SM-06: Each card has at least one visible row per mode
        // ================================================================
        TEST_METHOD(UT_SM_06_EachCardHasVisibleRows)
        {
            int layoutCount = 0;
            const LayoutCard* cards = GetIMEPageLayout(&layoutCount);

            int allModes[] = { SM_MODE_DAYI, SM_MODE_ARRAY, SM_MODE_PHONETIC, SM_MODE_GENERIC };

            for (auto mode : allModes) {
                for (int ci = 0; ci < layoutCount; ci++) {
                    int visCount = 0;
                    for (int ri = 0; ri < cards[ci].rowCount; ri++) {
                        if (IsRowVisible(cards[ci].rows[ri], mode))
                            visCount++;
                    }
                    Assert::IsTrue(visCount > 0,
                        L"Each card should have at least one visible row per mode");
                }
            }
        }

        // ================================================================
        // UT-SM-11: SidebarHitTest — normal range
        // ================================================================
        TEST_METHOD(UT_SM_11_SidebarHitTestNormal)
        {
            Assert::AreEqual(0, SettingsModel::SidebarHitTest(0, 40, 8));
            Assert::AreEqual(0, SettingsModel::SidebarHitTest(39, 40, 8));
            Assert::AreEqual(1, SettingsModel::SidebarHitTest(40, 40, 8));
            Assert::AreEqual(1, SettingsModel::SidebarHitTest(79, 40, 8));
            Assert::AreEqual(7, SettingsModel::SidebarHitTest(280, 40, 8));
        }

        // ================================================================
        // UT-SM-12: SidebarHitTest — out of bounds
        // ================================================================
        TEST_METHOD(UT_SM_12_SidebarHitTestOutOfBounds)
        {
            Assert::AreEqual(-1, SettingsModel::SidebarHitTest(-1, 40, 8));
            Assert::AreEqual(-1, SettingsModel::SidebarHitTest(320, 40, 8)); // 8*40=320, index 8 >= count
            Assert::AreEqual(-1, SettingsModel::SidebarHitTest(400, 40, 8));
            Assert::AreEqual(-1, SettingsModel::SidebarHitTest(0, 40, 0));   // no items
            Assert::AreEqual(-1, SettingsModel::SidebarHitTest(0, 0, 8));    // zero height
        }

        // ================================================================
        // UT-SM-13: ComputeScrollRange
        // ================================================================
        TEST_METHOD(UT_SM_13_ComputeScrollRange)
        {
            Assert::AreEqual(400, SettingsModel::ComputeScrollRange(1000, 600));
            Assert::AreEqual(0, SettingsModel::ComputeScrollRange(500, 600));
            Assert::AreEqual(0, SettingsModel::ComputeScrollRange(600, 600));
            Assert::AreEqual(1, SettingsModel::ComputeScrollRange(601, 600));
        }

        // ================================================================
        // UT-SM-14: ClampScrollPos — boundaries
        // ================================================================
        TEST_METHOD(UT_SM_14_ClampScrollPos)
        {
            Assert::AreEqual(0, SettingsModel::ClampScrollPos(-10, 400));
            Assert::AreEqual(400, SettingsModel::ClampScrollPos(500, 400));
            Assert::AreEqual(200, SettingsModel::ClampScrollPos(200, 400));
            Assert::AreEqual(0, SettingsModel::ClampScrollPos(0, 400));
            Assert::AreEqual(400, SettingsModel::ClampScrollPos(400, 400));
            Assert::AreEqual(0, SettingsModel::ClampScrollPos(100, -5)); // negative max treated as 0
        }

        // ================================================================
        // UT-SM-15: SettingsSnapshot round-trip (Load)
        // ================================================================
        TEST_METHOD(UT_SM_15_SnapshotLoadFromConfig)
        {
            // Set known values via CConfig
            CConfig::SetFontSize(18);
            CConfig::SetDoBeep(TRUE);
            CConfig::SetAutoCompose(FALSE);
            CConfig::SetMaxCodes(5);

            auto snap = SettingsModel::LoadFromConfig();

            Assert::AreEqual((UINT)18, snap.fontSize);
            Assert::AreEqual((BOOL)TRUE, snap.doBeep);
            Assert::AreEqual((BOOL)FALSE, snap.autoCompose);
            Assert::AreEqual((UINT)5, snap.maxCodes);
        }

        // ================================================================
        // UT-SM-16: SettingsSnapshot write-back
        // ================================================================
        TEST_METHOD(UT_SM_16_SnapshotApplyToConfig)
        {
            auto snap = SettingsModel::LoadFromConfig();

            // Modify snapshot
            snap.fontSize = 24;
            snap.doBeep = FALSE;
            snap.autoCompose = TRUE;
            snap.maxCodes = 7;

            SettingsModel::ApplyToConfig(snap);

            // Verify CConfig reflects changes
            Assert::AreEqual((UINT)24, CConfig::GetFontSize());
            Assert::AreEqual((BOOL)FALSE, CConfig::GetDoBeep());
            Assert::AreEqual((BOOL)TRUE, CConfig::GetAutoCompose());
            Assert::AreEqual((UINT)7, CConfig::GetMaxCodes());
        }

        // ================================================================
        // UT-SM-17: SettingsSnapshot full-field coverage
        // ================================================================
        TEST_METHOD(Phonetic_CharsetScopeRoundTrip)
        {
            const auto original = SettingsModel::LoadFromConfig();
            auto snapshot = original;
            for (int selection : { 0, 1, 2, 0 })
            {
                SettingsModel::SyncComboToSnapshot(snapshot, CTRL_CHARSET_SCOPE, selection);
                SettingsModel::ApplyToConfig(snapshot);
                Assert::AreEqual(selection, SettingsModel::LoadFromConfig().charsetScope);
                Assert::IsTrue((CConfig::GetBig5Filter() != FALSE) == (selection == 1));
            }
            SettingsModel::ApplyToConfig(original);
        }

        TEST_METHOD(UT_SM_17_SnapshotRoundTripAllFields)
        {
            // Set distinctive values for all fields
            CConfig::SetFontSize(14);
            CConfig::SetFontWeight(700);
            CConfig::SetFontItalic(TRUE);
            CConfig::SetAutoCompose(TRUE);
            CConfig::SetClearOnBeep(FALSE);
            CConfig::SetDoBeep(TRUE);
            CConfig::SetDoBeepNotify(FALSE);
            CConfig::SetDoBeepOnCandi(TRUE);
            CConfig::SetMakePhrase(TRUE);
            CConfig::setCustomTablePriority(FALSE);
            CConfig::SetArrowKeySWPages(TRUE);
            CConfig::SetSpaceAsPageDown(FALSE);
            CConfig::SetSpaceAsFirstCaniSelkey(TRUE);
            CConfig::SetShowNotifyDesktop(TRUE);
            CConfig::SetArrayNotifySP(FALSE);
            CConfig::SetArrayForceSP(TRUE);
            CConfig::SetArraySingleQuoteCustomPhrase(FALSE);
            CConfig::setDayiArticleMode(TRUE);
            CConfig::SetDoHanConvert(FALSE);
            CConfig::SetActivatedKeyboardMode(TRUE);
            CConfig::SetBig5Filter(FALSE);
            CConfig::SetMaxCodes(6);

            // Load → Apply → Load again
            auto snap1 = SettingsModel::LoadFromConfig();
            SettingsModel::ApplyToConfig(snap1);
            auto snap2 = SettingsModel::LoadFromConfig();

            // Compare all fields
            Assert::AreEqual(snap1.fontSize, snap2.fontSize, L"fontSize mismatch");
            Assert::AreEqual(snap1.fontWeight, snap2.fontWeight, L"fontWeight mismatch");
            Assert::AreEqual(snap1.fontItalic, snap2.fontItalic, L"fontItalic mismatch");
            Assert::AreEqual(snap1.autoCompose, snap2.autoCompose, L"autoCompose mismatch");
            Assert::AreEqual(snap1.clearOnBeep, snap2.clearOnBeep, L"clearOnBeep mismatch");
            Assert::AreEqual(snap1.doBeep, snap2.doBeep, L"doBeep mismatch");
            Assert::AreEqual(snap1.doBeepNotify, snap2.doBeepNotify, L"doBeepNotify mismatch");
            Assert::AreEqual(snap1.doBeepOnCandi, snap2.doBeepOnCandi, L"doBeepOnCandi mismatch");
            Assert::AreEqual(snap1.makePhrase, snap2.makePhrase, L"makePhrase mismatch");
            Assert::AreEqual(snap1.customTablePriority, snap2.customTablePriority, L"customTablePriority mismatch");
            Assert::AreEqual(snap1.arrowKeySWPages, snap2.arrowKeySWPages, L"arrowKeySWPages mismatch");
            Assert::AreEqual(snap1.spaceAsPageDown, snap2.spaceAsPageDown, L"spaceAsPageDown mismatch");
            Assert::AreEqual(snap1.spaceAsFirstCandSelkey, snap2.spaceAsFirstCandSelkey, L"spaceAsFirstCandSelkey mismatch");
            Assert::AreEqual(snap1.showNotifyDesktop, snap2.showNotifyDesktop, L"showNotifyDesktop mismatch");
            Assert::AreEqual(snap1.arrayNotifySP, snap2.arrayNotifySP, L"arrayNotifySP mismatch");
            Assert::AreEqual(snap1.arrayForceSP, snap2.arrayForceSP, L"arrayForceSP mismatch");
            Assert::AreEqual(snap1.arraySingleQuoteCustomPhrase, snap2.arraySingleQuoteCustomPhrase, L"arraySingleQuoteCustomPhrase mismatch");
            Assert::AreEqual(snap1.dayiArticleMode, snap2.dayiArticleMode, L"dayiArticleMode mismatch");
            Assert::AreEqual(snap1.doHanConvert, snap2.doHanConvert, L"doHanConvert mismatch");
            Assert::AreEqual(snap1.activatedKeyboardMode, snap2.activatedKeyboardMode, L"activatedKeyboardMode mismatch");
            Assert::AreEqual(snap1.charsetScope, snap2.charsetScope, L"charsetScope mismatch");
            Assert::AreEqual(snap1.maxCodes, snap2.maxCodes, L"maxCodes mismatch");
            Assert::AreEqual(snap1.colorMode, snap2.colorMode, L"colorMode mismatch");
            Assert::AreEqual(snap1.arrayScope, snap2.arrayScope, L"arrayScope mismatch");
            Assert::AreEqual(snap1.numericPad, snap2.numericPad, L"numericPad mismatch");
            Assert::AreEqual(snap1.imeShiftMode, snap2.imeShiftMode, L"imeShiftMode mismatch");
            Assert::AreEqual(snap1.doubleSingleByteMode, snap2.doubleSingleByteMode, L"doubleSingleByteMode mismatch");
        }

        // ================================================================
        // UT-SM-18: Color contrast (WCAG AA: >= 4.5:1)
        // ================================================================
        TEST_METHOD(UT_SM_18_ColorContrast)
        {
            // Card colors from the plan
            // Light: white bg RGB(255,255,255), border RGB(229,229,229)
            // Dark: bg RGB(45,45,48), border RGB(60,60,60)
            // Dark text color from Define.h: DARK_TEXT = RGB(220,220,220)
            // Light text: black RGB(0,0,0) on white bg

            // Helper lambda: relative luminance per WCAG 2.0
            auto luminance = [](COLORREF c) -> double {
                double r = GetRValue(c) / 255.0;
                double g = GetGValue(c) / 255.0;
                double b = GetBValue(c) / 255.0;
                r = (r <= 0.03928) ? r / 12.92 : pow((r + 0.055) / 1.055, 2.4);
                g = (g <= 0.03928) ? g / 12.92 : pow((g + 0.055) / 1.055, 2.4);
                b = (b <= 0.03928) ? b / 12.92 : pow((b + 0.055) / 1.055, 2.4);
                return 0.2126 * r + 0.7152 * g + 0.0722 * b;
            };

            auto contrastRatio = [&](COLORREF fg, COLORREF bg) -> double {
                double l1 = luminance(fg);
                double l2 = luminance(bg);
                if (l1 < l2) { double t = l1; l1 = l2; l2 = t; }
                return (l1 + 0.05) / (l2 + 0.05);
            };

            // Light mode: black text on white card bg
            double lightRatio = contrastRatio(RGB(0, 0, 0), RGB(255, 255, 255));
            Assert::IsTrue(lightRatio >= 4.5, L"Light mode text contrast should be >= 4.5:1");

            // Dark mode: RGB(220,220,220) text on RGB(45,45,48) bg
            double darkRatio = contrastRatio(RGB(220, 220, 220), RGB(45, 45, 48));
            Assert::IsTrue(darkRatio >= 4.5, L"Dark mode text contrast should be >= 4.5:1");
        }

        // ================================================================
        // UT-SM-19: ImeModeToString
        // ================================================================
        TEST_METHOD(UT_SM_19_ImeModeToString)
        {
            Assert::AreEqual(L"dayi", SettingsModel::ImeModeToString(IME_MODE::IME_MODE_DAYI));
            Assert::AreEqual(L"array", SettingsModel::ImeModeToString(IME_MODE::IME_MODE_ARRAY));
            Assert::AreEqual(L"phonetic", SettingsModel::ImeModeToString(IME_MODE::IME_MODE_PHONETIC));
            Assert::AreEqual(L"generic", SettingsModel::ImeModeToString(IME_MODE::IME_MODE_GENERIC));
            Assert::IsNull(SettingsModel::ImeModeToString(IME_MODE::IME_MODE_NONE));
        }

        // ================================================================
        // UT-SM-20: StringToImeMode
        // ================================================================
        TEST_METHOD(UT_SM_20_StringToImeMode)
        {
            Assert::IsTrue(IME_MODE::IME_MODE_DAYI == SettingsModel::StringToImeMode(L"dayi"));
            Assert::IsTrue(IME_MODE::IME_MODE_ARRAY == SettingsModel::StringToImeMode(L"array"));
            Assert::IsTrue(IME_MODE::IME_MODE_PHONETIC == SettingsModel::StringToImeMode(L"phonetic"));
            Assert::IsTrue(IME_MODE::IME_MODE_GENERIC == SettingsModel::StringToImeMode(L"generic"));
            // Case insensitive
            Assert::IsTrue(IME_MODE::IME_MODE_DAYI == SettingsModel::StringToImeMode(L"DAYI"));
            Assert::IsTrue(IME_MODE::IME_MODE_ARRAY == SettingsModel::StringToImeMode(L"Array"));
            // Unknown
            Assert::IsTrue(IME_MODE::IME_MODE_NONE == SettingsModel::StringToImeMode(L"unknown"));
            Assert::IsTrue(IME_MODE::IME_MODE_NONE == SettingsModel::StringToImeMode(nullptr));
            Assert::IsTrue(IME_MODE::IME_MODE_NONE == SettingsModel::StringToImeMode(L""));
        }

        // ================================================================
        // UT-SM-21: StringToImeMode(ImeModeToString(mode)) round-trip
        // ================================================================
        TEST_METHOD(UT_SM_21_ImeModeRoundTrip)
        {
            IME_MODE modes[] = {
                IME_MODE::IME_MODE_DAYI, IME_MODE::IME_MODE_ARRAY,
                IME_MODE::IME_MODE_PHONETIC, IME_MODE::IME_MODE_GENERIC
            };
            for (auto mode : modes) {
                const wchar_t* str = SettingsModel::ImeModeToString(mode);
                Assert::IsNotNull(str);
                IME_MODE result = SettingsModel::StringToImeMode(str);
                Assert::IsTrue(mode == result, L"Round-trip should preserve IME_MODE");
            }
        }

        // ================================================================
        // UT-SM-25: WM_COPYDATA mode parsing (ImeModeToString/StringToImeMode)
        // Simulates the command-line string that would be sent via WM_COPYDATA
        // ================================================================
        TEST_METHOD(UT_SM_25_CopyDataModeParsing)
        {
            // Simulate: DIMESettings.exe --mode dayi
            // The second instance extracts "dayi" and converts to IME_MODE
            const wchar_t* cmdModes[] = { L"dayi", L"array", L"phonetic", L"generic" };
            IME_MODE expected[] = {
                IME_MODE::IME_MODE_DAYI, IME_MODE::IME_MODE_ARRAY,
                IME_MODE::IME_MODE_PHONETIC, IME_MODE::IME_MODE_GENERIC
            };

            for (int i = 0; i < 4; i++) {
                IME_MODE result = SettingsModel::StringToImeMode(cmdModes[i]);
                Assert::IsTrue(expected[i] == result, L"Mode parsing from command string should match");
            }
        }

        // ================================================================
        // Additional: Card and Sidebar definition accessors
        // ================================================================
        TEST_METHOD(CardDefsNotEmpty)
        {
            int count = 0;
            const LayoutCard* cards = GetIMEPageLayout(&count);
            Assert::IsTrue(count > 0, L"IME page layout should have cards");
            Assert::IsNotNull(cards);
            for (int i = 0; i < count; i++) {
                Assert::IsNotNull(cards[i].title, L"Card title should not be null");
            }
        }

        TEST_METHOD(SidebarDefsNotEmpty)
        {
            int count = 0;
            const SidebarItemDef* items = GetSidebarItems(&count);
            Assert::IsTrue(count > 0);
            Assert::IsNotNull(items);
            // Should have 6 items: 4 IME modes + separator + 載入碼表
            Assert::AreEqual(6, count);
        }

        // ================================================================
        // Issue #161: 滿碼自動上字只在自建輸入法顯示
        // ================================================================
        TEST_METHOD(Issue161_FullCodeRowOnlyInGeneric)
        {
            int layoutCount = 0;
            const LayoutCard* cards = GetIMEPageLayout(&layoutCount);
            int found = 0;
            for (int ci = 0; ci < layoutCount; ci++) {
                for (int ri = 0; ri < cards[ci].rowCount; ri++) {
                    const LayoutRow& row = cards[ci].rows[ri];
                    if (row.id == CTRL_FULL_CODE_AUTO_COMMIT) {
                        ++found;
                        Assert::IsTrue(row.type == RowType::Toggle && row.action == RowAction::ToggleValue);
                        Assert::IsNotNull(row.description);
                        Assert::IsTrue(IsRowVisible(row, SM_MODE_GENERIC));
                        Assert::IsFalse(IsRowVisible(row, SM_MODE_DAYI));
                        Assert::IsFalse(IsRowVisible(row, SM_MODE_ARRAY));
                        Assert::IsFalse(IsRowVisible(row, SM_MODE_PHONETIC));
                    }
                    // 行列的四碼自動上字和重碼選字方式維持原有的顯示範圍。
                    if (row.id == CTRL_ARRAY_AUTO_COMMIT)
                        Assert::IsTrue(IsRowVisible(row, SM_MODE_ARRAY) && !IsRowVisible(row, SM_MODE_GENERIC));
                    if (row.id == CTRL_PRESELECT_CANDIDATE)
                        Assert::IsTrue(IsRowVisible(row, SM_MODE_GENERIC) && IsRowVisible(row, SM_MODE_ARRAY));
                }
            }
            Assert::AreEqual(1, found);
        }

        TEST_METHOD(Issue161_FullCodeSnapshotAndToggle)
        {
            const BOOL saved = CConfig::GetFullCodeAutoCommit();
            CConfig::SetFullCodeAutoCommit(TRUE);
            auto snap = SettingsModel::LoadFromConfig();
            Assert::AreEqual((BOOL)TRUE, snap.fullCodeAutoCommit);
            SettingsModel::SyncToggleToSnapshot(snap, CTRL_FULL_CODE_AUTO_COMMIT, false);
            Assert::AreEqual((BOOL)FALSE, snap.fullCodeAutoCommit);
            SettingsModel::ApplyToConfig(snap);
            Assert::IsFalse(CConfig::GetFullCodeAutoCommit());
            SettingsModel::SyncToggleToSnapshot(snap, CTRL_FULL_CODE_AUTO_COMMIT, true);
            SettingsModel::ApplyToConfig(snap);
            Assert::IsTrue(CConfig::GetFullCodeAutoCommit());
            CConfig::SetFullCodeAutoCommit(saved);
        }

        TEST_METHOD(Issue161_FullCodeHintWhenMaxCodesIsTooSmall)
        {
            WCHAR hint[64] = L"x";
            // 組字區最大長度足夠時不顯示提示。
            Assert::IsFalse(SettingsModel::FullCodeHint(4, 3, hint, _countof(hint)));
            Assert::AreEqual(L'\0', hint[0]);
            Assert::IsFalse(SettingsModel::FullCodeHint(3, 3, hint, _countof(hint)));
            // 找不到碼表或碼表沒有字碼時不顯示提示。
            Assert::IsFalse(SettingsModel::FullCodeHint(1, 0, hint, _countof(hint)));
            // 組字區最大長度小於碼表的最長字碼時顯示提示，並寫出碼表的最長字碼。
            Assert::IsTrue(SettingsModel::FullCodeHint(2, 3, hint, _countof(hint)));
            Assert::IsNotNull(wcsstr(hint, L"3 碼"));
            Assert::IsNotNull(wcsstr(hint, L"組字區最大長度"));
            Assert::IsFalse(SettingsModel::FullCodeHint(2, 3, nullptr, 0));
        }

        TEST_METHOD(Issue161_TableMaxCodeLengthFromFile)
        {
            WCHAR tmp[MAX_PATH];
            GetTempPathW(MAX_PATH, tmp);
            const std::wstring path = std::wstring(tmp) + L"dime_issue161_maxcode.cin";
            // 轉換後的自建碼表是 UTF-16LE，字碼有引號。
            const wchar_t content[] = L"\xFEFF%gen_inp\r\n%chardef begin\r\n\"ab\"\t\"短\"\r\n\"abc\"\t\"甲\"\r\n%chardef end\r\n";
            HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            Assert::IsTrue(h != INVALID_HANDLE_VALUE);
            DWORD written = 0;
            WriteFile(h, content, (DWORD)(wcslen(content) * sizeof(WCHAR)), &written, nullptr);
            CloseHandle(h);
            const UINT length = SettingsModel::TableMaxCodeLength(path.c_str());
            DeleteFileW(path.c_str());
            Assert::AreEqual(3u, length);
            // 找不到碼表時回傳 0。
            Assert::AreEqual(0u, SettingsModel::TableMaxCodeLength(path.c_str()));
            Assert::AreEqual(0u, SettingsModel::TableMaxCodeLength(nullptr));
        }

        TEST_METHOD(GetModeBitmask_ReturnsCorrectValues)
        {
            Assert::AreEqual(SM_MODE_DAYI, SettingsModel::GetModeBitmask(IME_MODE::IME_MODE_DAYI));
            Assert::AreEqual(SM_MODE_ARRAY, SettingsModel::GetModeBitmask(IME_MODE::IME_MODE_ARRAY));
            Assert::AreEqual(SM_MODE_PHONETIC, SettingsModel::GetModeBitmask(IME_MODE::IME_MODE_PHONETIC));
            Assert::AreEqual(SM_MODE_GENERIC, SettingsModel::GetModeBitmask(IME_MODE::IME_MODE_GENERIC));
            Assert::AreEqual(0, SettingsModel::GetModeBitmask(IME_MODE::IME_MODE_NONE));
        }

    };

    // ============================================================================
    // ValidateLineTest — UT_VL_*
    // ============================================================================
    TEST_CLASS(ValidateLineTest)
    {
    public:
        // UT_VL_01: valid two-token line passes all levels
        TEST_METHOD(UT_VL_01_ValidateLine_TwoTokens_Pass)
        {
            const wchar_t* line = L"roc 語";
            auto v = SettingsModel::ValidateLine(line, (int)wcslen(line),
                IME_MODE::IME_MODE_DAYI, 4);
            Assert::IsTrue(v.valid);
            Assert::IsTrue(v.errors.empty());
        }

        // UT_VL_02: three tokens → Format error
        TEST_METHOD(UT_VL_02_ValidateLine_ThreeTokens_FormatError)
        {
            const wchar_t* line = L"roc 語 fdfdafds";
            auto v = SettingsModel::ValidateLine(line, (int)wcslen(line),
                IME_MODE::IME_MODE_DAYI, 4);
            Assert::IsFalse(v.valid);
            Assert::IsTrue(v.errors.size() == 1);
            Assert::IsTrue(v.errors[0].error == SettingsModel::LineError::Format);
        }

        // UT_VL_03: key longer than maxCodes → KeyTooLong
        TEST_METHOD(UT_VL_03_ValidateLine_KeyTooLong)
        {
            const wchar_t* line = L"LONGKEY12345 語";  // 12-char key, maxCodes=4
            auto v = SettingsModel::ValidateLine(line, (int)wcslen(line),
                IME_MODE::IME_MODE_DAYI, 4);
            Assert::IsFalse(v.valid);
            Assert::IsTrue(v.errors.size() == 1);
            Assert::IsTrue(v.errors[0].error == SettingsModel::LineError::KeyTooLong);
        }

        // UT_VL_04: trimmed length > MAX_TABLE_LINE_LENGTH (1024) → Level-0 hard cap
        TEST_METHOD(UT_VL_04_ValidateLine_LengthCap)
        {
            std::wstring line(1025, L'a');  // no whitespace → trimmed len 1025 > 1024
            auto v = SettingsModel::ValidateLine(line.c_str(), (int)line.size(),
                IME_MODE::IME_MODE_DAYI, 4);
            Assert::IsFalse(v.valid);
            Assert::IsTrue(v.errors.size() == 1);
            Assert::IsTrue(v.errors[0].error == SettingsModel::LineError::Format);
        }

        // UT_VL_05: single token, no whitespace separator → Format error
        TEST_METHOD(UT_VL_05_ValidateLine_NoSeparator)
        {
            const wchar_t* line = L"fff";
            auto v = SettingsModel::ValidateLine(line, (int)wcslen(line),
                IME_MODE::IME_MODE_DAYI, 4);
            Assert::IsFalse(v.valid);
            Assert::IsTrue(v.errors.size() == 1);
            Assert::IsTrue(v.errors[0].error == SettingsModel::LineError::Format);
        }

        // UT_VL_06: U+4E2D (中) as PHONETIC key char — outside '!'..'~' → InvalidChar
        TEST_METHOD(UT_VL_06_ValidateLine_PerCharInvalid_Phonetic)
        {
            const wchar_t* line = L"中 abc";
            auto v = SettingsModel::ValidateLine(line, (int)wcslen(line),
                IME_MODE::IME_MODE_PHONETIC, 64);
            Assert::IsFalse(v.valid);
            Assert::IsFalse(v.errors.empty());
            Assert::IsTrue(v.errors[0].error == SettingsModel::LineError::InvalidChar);
        }
    };

    // ============================================================================
    // LoadTextFileTest — UT_LT_*
    // ============================================================================
    TEST_CLASS(LoadTextFileTest)
    {
        static std::wstring WriteTempBinaryFile(const wchar_t* suffix, const BYTE* data, DWORD len)
        {
            WCHAR tmp[MAX_PATH];
            GetTempPathW(MAX_PATH, tmp);
            std::wstring path = std::wstring(tmp) + L"dime_lt_" + suffix + L".txt";
            HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (h != INVALID_HANDLE_VALUE) {
                DWORD written = 0;
                WriteFile(h, data, len, &written, nullptr);
                CloseHandle(h);
            }
            return path;
        }

    public:
        // UT_LT_01: UTF-16LE BOM file — BOM stripped, content decoded correctly
        TEST_METHOD(UT_LT_01_LoadTextFile_Utf16BOM)
        {
            // "roc\r\n" encoded as UTF-16LE with BOM (FF FE)
            BYTE bytes[] = { 0xFF,0xFE, 0x72,0x00,0x6F,0x00,0x63,0x00,0x0D,0x00,0x0A,0x00 };
            std::wstring path = WriteTempBinaryFile(L"lt01", bytes, sizeof(bytes));

            size_t outLen = 0;
            LPWSTR result = SettingsModel::LoadTextFileAsUtf16(path.c_str(), &outLen);
            DeleteFileW(path.c_str());

            Assert::IsNotNull(result);
            Assert::AreEqual((size_t)5, outLen);  // r o c \r \n
            Assert::AreEqual(L'r', result[0]);
            Assert::AreEqual(L'o', result[1]);
            Assert::AreEqual(L'c', result[2]);
            delete[] result;
        }

        // UT_LT_02: UTF-8 BOM file — BOM stripped, decoded as UTF-8
        TEST_METHOD(UT_LT_02_LoadTextFile_Utf8BOM)
        {
            // UTF-8 BOM (EF BB BF) + "roc\r\n"
            BYTE bytes[] = { 0xEF,0xBB,0xBF, 0x72,0x6F,0x63,0x0D,0x0A };
            std::wstring path = WriteTempBinaryFile(L"lt02", bytes, sizeof(bytes));

            size_t outLen = 0;
            LPWSTR result = SettingsModel::LoadTextFileAsUtf16(path.c_str(), &outLen);
            DeleteFileW(path.c_str());

            Assert::IsNotNull(result);
            Assert::AreEqual((size_t)5, outLen);  // r o c \r \n
            Assert::AreEqual(L'r', result[0]);
            delete[] result;
        }

        // UT_LT_03: UTF-8 without BOM — strict sniff (MB_ERR_INVALID_CHARS) succeeds
        TEST_METHOD(UT_LT_03_LoadTextFile_Utf8NoBOM)
        {
            // "roc\r\n" as plain UTF-8, no BOM
            BYTE bytes[] = { 0x72,0x6F,0x63,0x0D,0x0A };
            std::wstring path = WriteTempBinaryFile(L"lt03", bytes, sizeof(bytes));

            size_t outLen = 0;
            LPWSTR result = SettingsModel::LoadTextFileAsUtf16(path.c_str(), &outLen);
            DeleteFileW(path.c_str());

            Assert::IsNotNull(result);
            Assert::AreEqual((size_t)5, outLen);
            Assert::AreEqual(L'r', result[0]);
            delete[] result;
        }

        // UT_LT_04: byte invalid for UTF-8 → CP_ACP fallback; ASCII prefix preserved
        // 0x80 fails MB_ERR_INVALID_CHARS for UTF-8.  On CP1252 (GitHub Actions runner)
        // it maps to U+20AC; on CP950 it is treated as a lone invalid byte.  Either
        // way the loader must return non-null with 'a' and ' ' at positions 0 and 1.
        TEST_METHOD(UT_LT_04_LoadTextFile_CP_ACP_Fallback)
        {
            BYTE bytes[] = { 0x61, 0x20, 0x80, 0x0D, 0x0A };  // "a " + 0x80 + CRLF
            std::wstring path = WriteTempBinaryFile(L"lt04", bytes, sizeof(bytes));

            size_t outLen = 0;
            LPWSTR result = SettingsModel::LoadTextFileAsUtf16(path.c_str(), &outLen);
            DeleteFileW(path.c_str());

            Assert::IsNotNull(result);
            Assert::IsTrue(outLen >= 2);
            Assert::AreEqual(L'a', result[0]);
            Assert::AreEqual(L' ', result[1]);
            delete[] result;
        }
        TEST_METHOD(UT_LT_05_LoadTextFile_Utf16BE_BOM)
        {
            BYTE bytes[] = { 0xFE,0xFF, 0x00,0x72, 0x00,0x6F, 0x00,0x63 };
            std::wstring path = WriteTempBinaryFile(L"lt05", bytes, sizeof(bytes));

            size_t outLen = 0;
            LPWSTR result = SettingsModel::LoadTextFileAsUtf16(path.c_str(), &outLen);
            DeleteFileW(path.c_str());

            Assert::IsNotNull(result);
            Assert::AreEqual((size_t)3, outLen);
            Assert::AreEqual(L'r', result[0]);
            Assert::AreEqual(L'o', result[1]);
            Assert::AreEqual(L'c', result[2]);
            delete[] result;
        }
    };

    // ============================================================================
    // ValidateBufferTest — UT_VB_*
    // Inline equivalent of file-static ValidateCustomTableBuffer (SettingsWindow.cpp).
    // ============================================================================
    TEST_CLASS(ValidateBufferTest)
    {
        struct BufferResult { int errorCount; int firstErrLine; };

        static BufferResult RunBufferValidation(const wchar_t* buf, IME_MODE mode, UINT maxCodes)
        {
            BufferResult r = { 0, -1 };
            if (!buf) return r;
            int lineNo = 0;
            const wchar_t* p = buf;
            while (*p) {
                ++lineNo;
                const wchar_t* eol = p;
                while (*eol && *eol != L'\n') ++eol;
                int lineLen = (int)(eol - p);
                if (lineLen > 0 && p[lineLen - 1] == L'\r') --lineLen;
                auto v = SettingsModel::ValidateLine(p, lineLen, mode, maxCodes);
                if (!v.valid) {
                    ++r.errorCount;
                    if (r.firstErrLine < 0) r.firstErrLine = lineNo;
                }
                p = eol;
                if (*p == L'\n') ++p;
            }
            return r;
        }

    public:
        // UT_VB_01: 2000 valid + 50 KeyTooLong lines → 50 errors, first at line 2001
        TEST_METHOD(UT_VB_01_ValidateCustomTableBuffer_FirstError)
        {
            std::wstring buf;
            buf.reserve(2050 * 16);
            for (int i = 0; i < 2000; ++i)
                buf += L"roc 語\n";
            for (int i = 0; i < 50; ++i)
                buf += L"BADBADBADBAD 語\n";  // 12-char key > maxCodes=4

            auto r = RunBufferValidation(buf.c_str(), IME_MODE::IME_MODE_DAYI, 4);
            Assert::AreEqual(50, r.errorCount);
            Assert::AreEqual(2001, r.firstErrLine);
        }

        // UT_VB_02: 200 valid + 1 KeyTooLong line → 1 error at line 201
        TEST_METHOD(UT_VB_02_ValidateCustomTableBuffer_DeepError)
        {
            std::wstring buf;
            buf.reserve(202 * 12);
            for (int i = 0; i < 200; ++i)
                buf += L"a 中\n";
            buf += L"BADBADBADBAD 中\n";  // 12-char key > maxCodes=4

            auto r = RunBufferValidation(buf.c_str(), IME_MODE::IME_MODE_DAYI, 4);
            Assert::AreEqual(1, r.errorCount);
            Assert::AreEqual(201, r.firstErrLine);
        }
    };

    TEST_CLASS(CustomTablePairSaveTest)
    {
        static std::wstring TempPath(const wchar_t* suffix)
        {
            WCHAR folder[MAX_PATH] = {};
            GetTempPathW(_countof(folder), folder);
            return std::wstring(folder) + L"dime_atomic_" + std::to_wstring(GetCurrentProcessId()) + L"_" + suffix;
        }

        static void WriteBytes(const std::wstring& path, const std::vector<BYTE>& bytes)
        {
            HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                FILE_ATTRIBUTE_NORMAL, nullptr);
            Assert::IsTrue(file != INVALID_HANDLE_VALUE, L"Could not create a test file");
            DWORD written = 0;
            const BOOL good = WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr);
            CloseHandle(file);
            Assert::IsTrue(good && written == bytes.size(), L"Could not write a test file");
        }

        static std::vector<BYTE> ReadBytes(const std::wstring& path)
        {
            HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            Assert::IsTrue(file != INVALID_HANDLE_VALUE, L"Could not read a test file");
            const DWORD size = GetFileSize(file, nullptr);
            std::vector<BYTE> bytes(size);
            DWORD read = 0;
            const BOOL good = ReadFile(file, bytes.data(), size, &read, nullptr);
            CloseHandle(file);
            Assert::IsTrue(good && read == size, L"Could not read all test bytes");
            return bytes;
        }

        static std::wstring ReadText(const std::wstring& path)
        {
            const std::vector<BYTE> bytes = ReadBytes(path);
            Assert::IsTrue(bytes.size() >= sizeof(WCHAR) && bytes.size() % sizeof(WCHAR) == 0,
                L"The test file must contain UTF-16 data");
            return std::wstring(reinterpret_cast<const WCHAR*>(bytes.data() + sizeof(WCHAR)),
                (bytes.size() - sizeof(WCHAR)) / sizeof(WCHAR));
        }

    public:
        TEST_METHOD(SaveCustomTableFiles_RetainsPairWhenCINReplacementFails)
        {
            const std::wstring txt = TempPath(L"custom.txt");
            const std::wstring cin = TempPath(L"custom.cin");
            const std::vector<BYTE> oldTxt = { 0xFF, 0xFE, 'o', 0, 'l', 0, 'd', 0 };
            const std::vector<BYTE> oldCin = { 0xFF, 0xFE, 'o', 0, 'l', 0, 'd', 0 };
            WriteBytes(txt, oldTxt);
            WriteBytes(cin, oldCin);
            HANDLE lock = CreateFileW(cin.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            Assert::IsTrue(lock != INVALID_HANDLE_VALUE, L"Could not lock the old CIN file");

            const BOOL saved = SettingsModel::SaveCustomTableFiles(txt.c_str(), cin.c_str(), L"b\t\x4E2D\r\n", 5);
            CloseHandle(lock);

            Assert::IsFalse(saved, L"The locked CIN file must make the pair save fail");
            Assert::IsTrue(ReadBytes(txt) == oldTxt, L"The old TXT file must be restored");
            Assert::IsTrue(ReadBytes(cin) == oldCin, L"The old CIN file must stay intact");
            DeleteFileW(txt.c_str());
            DeleteFileW(cin.c_str());
        }

        TEST_METHOD(SaveCustomTableFiles_KeepsTextWhenTableFolderIsMissing)
        {
            const std::wstring folder = TempPath(L"missing-table-folder");
            CreateDirectoryW(folder.c_str(), nullptr);
            const std::wstring txt = folder + L"\\custom.txt";
            const std::wstring cin = folder + L"\\missing\\custom.cin";
            const std::vector<BYTE> oldTxt = { 0xFF, 0xFE, 'o', 0, 'l', 0, 'd', 0 };
            WriteBytes(txt, oldTxt);

            const BOOL saved = SettingsModel::SaveCustomTableFiles(txt.c_str(), cin.c_str(), L"a\t\x4E2D\r\n", 5);

            Assert::IsFalse(saved, L"A missing table folder must make the pair save fail");
            Assert::IsTrue(ReadBytes(txt) == oldTxt, L"A failed pair save must keep the old TXT file");
            WIN32_FIND_DATAW entry = {};
            HANDLE find = FindFirstFileW((folder + L"\\DCT*.tmp").c_str(), &entry);
            Assert::IsTrue(find == INVALID_HANDLE_VALUE, L"A failed pair save must remove its temporary TXT file");
            if (find != INVALID_HANDLE_VALUE) FindClose(find);
            DeleteFileW(txt.c_str());
            RemoveDirectoryW(folder.c_str());
        }

        TEST_METHOD(SaveCustomTableFiles_SkipsLineWithoutValue)
        {
            const std::wstring txt = TempPath(L"skipped-line.txt");
            const std::wstring cin = TempPath(L"skipped-line.cin");
            DeleteFileW(txt.c_str());
            DeleteFileW(cin.c_str());
            const WCHAR input[] = L"a\t\x4E2D\r\nno-value\r\n";

            const BOOL saved = SettingsModel::SaveCustomTableFiles(txt.c_str(), cin.c_str(), input, _countof(input) - 1);

            Assert::IsTrue(saved, L"A line without a value must not fail the pair save");
            Assert::AreEqual(std::wstring(input), ReadText(txt), L"The TXT file must keep both input lines");
            const std::wstring cinText = ReadText(cin);
            Assert::IsTrue(cinText.find(L"\"a\"\t\"\x4E2D\"") != std::wstring::npos,
                L"The CIN file must contain the valid table entry");
            Assert::IsTrue(cinText.find(L"no-value") == std::wstring::npos,
                L"The CIN file must skip the line without a value");
            DeleteFileW(txt.c_str());
            DeleteFileW(cin.c_str());
        }

        TEST_METHOD(SaveCustomTableFiles_CreatesPairWhenNoEarlierFilesExist)
        {
            const std::wstring txt = TempPath(L"new-pair.txt");
            const std::wstring cin = TempPath(L"new-pair.cin");
            DeleteFileW(txt.c_str());
            DeleteFileW(cin.c_str());
            const BOOL saved = SettingsModel::SaveCustomTableFiles(txt.c_str(), cin.c_str(), L"a\t中\r\n", 5);

            Assert::IsTrue(saved, L"The pair save must create TXT and CIN files when neither exists");
            Assert::IsTrue(GetFileAttributesW(txt.c_str()) != INVALID_FILE_ATTRIBUTES,
                L"The TXT file must be created");
            Assert::IsTrue(GetFileAttributesW(cin.c_str()) != INVALID_FILE_ATTRIBUTES,
                L"The CIN file must be created");
            DeleteFileW(txt.c_str());
            DeleteFileW(cin.c_str());
        }
        TEST_METHOD(WriteCustomTableExport_RetainsDestinationWhenReplaceFails)
        {
            const std::wstring destination = TempPath(L"export.txt");
            const std::vector<BYTE> original = { 0xFF, 0xFE, 'o', 0, 'l', 0, 'd', 0 };
            WriteBytes(destination, original);
            HANDLE lock = CreateFileW(destination.c_str(), GENERIC_READ,
                FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            Assert::IsTrue(lock != INVALID_HANDLE_VALUE, L"Could not lock the export file");

            const BOOL saved = SettingsModel::WriteCustomTableExport(destination.c_str(), L"new", 3);
            CloseHandle(lock);

            Assert::IsFalse(saved, L"The locked destination must make export fail");
            Assert::IsTrue(ReadBytes(destination) == original, L"A failed export must retain the old destination");
            DeleteFileW(destination.c_str());
        }

        TEST_METHOD(CopyCustomTableExport_PreservesReplaceError)
        {
            WCHAR appData[MAX_PATH] = {};
            WCHAR source[MAX_PATH] = {};
            Assert::IsTrue(SHGetSpecialFolderPathW(nullptr, appData, CSIDL_APPDATA, TRUE),
                L"Could not get the test APPDATA folder");
            StringCchPrintfW(source, _countof(source), L"%s\\DIME\\DAYI-Custom.txt", appData);
            WCHAR dimeFolder[MAX_PATH] = {};
            StringCchPrintfW(dimeFolder, _countof(dimeFolder), L"%s\\DIME", appData);
            if (!CreateDirectoryW(dimeFolder, nullptr))
                Assert::AreEqual((DWORD)ERROR_ALREADY_EXISTS, GetLastError(), L"Could not create DIME test folder");
            WriteBytes(source, { 0xFF, 0xFE, 'n', 0, 'e', 0, 'w', 0 });

            const std::wstring destination = TempPath(L"copy-export.txt");
            const std::vector<BYTE> original = { 0xFF, 0xFE, 'o', 0, 'l', 0, 'd', 0 };
            WriteBytes(destination, original);
            HANDLE lock = CreateFileW(destination.c_str(), GENERIC_READ,
                FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                FILE_ATTRIBUTE_NORMAL, nullptr);
            Assert::IsTrue(lock != INVALID_HANDLE_VALUE, L"Could not lock the export file");

            const BOOL saved = SettingsModel::CopyCustomTableExport(IME_MODE::IME_MODE_DAYI,
                destination.c_str());
            const DWORD error = GetLastError();
            CloseHandle(lock);

            Assert::IsFalse(saved, L"The locked destination must make export fail");
            Assert::AreNotEqual((DWORD)ERROR_SUCCESS, error,
                L"The copy export must preserve the replacement error");
            Assert::IsTrue(ReadBytes(destination) == original,
                L"A failed copy export must retain the old destination");
            DeleteFileW(source);
            DeleteFileW(destination.c_str());
        }
    };
}
