// SettingsModel.cpp — Implementation of the pure data layer for modernized settings UI
//
// All functions here are pure (no HWND, no GDI) and fully unit-testable.

#include <windows.h>
#include "..\CustomTableSave.h"
#include <ole2.h>
#include <olectl.h>
#include <strsafe.h>
#include <shlobj.h>
#include <sys/stat.h>
#include "..\define.h"
#include "..\BaseStructure.h"
#include "..\Globals.h"
#include "..\Config.h"
#include "..\resource.h"
#include "..\CompositionProcessorEngine.h"
#include "..\TableDictionaryEngine.h"
#include "..\TableDatabase.h"
#include "InputTableNames.h"
#include "SettingsController.h"
#include "SettingsPageLayout.h"

// ============================================================================
// IME mode bitmask
// ============================================================================

int SettingsModel::GetModeBitmask(IME_MODE mode)
{
    switch (mode) {
    case IME_MODE::IME_MODE_DAYI:     return SM_MODE_DAYI;
    case IME_MODE::IME_MODE_ARRAY:    return SM_MODE_ARRAY;
    case IME_MODE::IME_MODE_PHONETIC: return SM_MODE_PHONETIC;
    case IME_MODE::IME_MODE_GENERIC:  return SM_MODE_GENERIC;
    case IME_MODE::IME_MODE_CANGJIE:  return SM_MODE_CANGJIE;
    default: return 0;
    }
}

// ============================================================================
// Sidebar hitTest
// ============================================================================

int SettingsModel::SidebarHitTest(int y, int itemHeight, int itemCount)
{
    if (y < 0 || itemHeight <= 0 || itemCount <= 0) return -1;
    int index = y / itemHeight;
    if (index >= itemCount) return -1;
    return index;
}

// ============================================================================
// Scroll computation
// ============================================================================

int SettingsModel::ComputeScrollRange(int contentHeight, int viewportHeight)
{
    if (contentHeight <= viewportHeight) return 0;
    return contentHeight - viewportHeight;
}

int SettingsModel::ClampScrollPos(int pos, int maxScroll)
{
    if (pos < 0) return 0;
    if (maxScroll < 0) maxScroll = 0;
    if (pos > maxScroll) return maxScroll;
    return pos;
}

// ============================================================================
// IME mode string conversion
// ============================================================================

const wchar_t* SettingsModel::ImeModeToString(IME_MODE mode)
{
    switch (mode) {
    case IME_MODE::IME_MODE_DAYI:     return ImeModeStrings::Dayi;
    case IME_MODE::IME_MODE_ARRAY:    return ImeModeStrings::Array;
    case IME_MODE::IME_MODE_PHONETIC: return ImeModeStrings::Phonetic;
    case IME_MODE::IME_MODE_GENERIC:  return ImeModeStrings::Generic;
    case IME_MODE::IME_MODE_CANGJIE:  return ImeModeStrings::Cangjie;
    default: return nullptr;
    }
}

IME_MODE SettingsModel::StringToImeMode(const wchar_t* str)
{
    if (!str) return IME_MODE::IME_MODE_NONE;
    if (_wcsicmp(str, ImeModeStrings::Dayi) == 0)     return IME_MODE::IME_MODE_DAYI;
    if (_wcsicmp(str, ImeModeStrings::Array) == 0)    return IME_MODE::IME_MODE_ARRAY;
    if (_wcsicmp(str, ImeModeStrings::Phonetic) == 0) return IME_MODE::IME_MODE_PHONETIC;
    if (_wcsicmp(str, ImeModeStrings::Generic) == 0)  return IME_MODE::IME_MODE_GENERIC;
    if (_wcsicmp(str, ImeModeStrings::Cangjie) == 0)  return IME_MODE::IME_MODE_CANGJIE;
    return IME_MODE::IME_MODE_NONE;
}

// ============================================================================
// Settings snapshot — CConfig bridge
// ============================================================================

SettingsSnapshot SettingsModel::LoadFromConfig()
{
    SettingsSnapshot snap = {};

    snap.fontSize      = CConfig::GetFontSize();
    snap.fontWeight     = CConfig::GetFontWeight();
    snap.fontItalic     = CConfig::GetFontItalic();
    StringCchCopyW(snap.fontFaceName, LF_FACESIZE, CConfig::GetFontFaceName());
    snap.colorMode      = (int)CConfig::GetColorMode();

    // Load effective palette colors (respects system dark/light mode).
    // Caller must call CConfig::LoadColorsForMode() before this if needed.
    {
        const ColorInfo* clrs = CConfig::GetColors();
        snap.itemColor       = clrs[0].color;
        snap.selectedColor   = clrs[1].color;
        snap.itemBGColor     = clrs[2].color;
        snap.phraseColor     = clrs[3].color;
        snap.numberColor     = clrs[4].color;
        snap.selectedBGColor = clrs[5].color;
    }

    snap.autoCompose             = CConfig::GetAutoCompose();
    snap.clearOnBeep             = CConfig::GetClearOnBeep();
    snap.doBeep                  = CConfig::GetDoBeep();
    snap.doBeepNotify            = CConfig::GetDoBeepNotify();
    snap.doBeepOnCandi           = CConfig::GetDoBeepOnCandi();
    snap.makePhrase              = CConfig::GetMakePhrase();
    snap.phoneticPunctuation = CConfig::GetPhoneticPunctuation();
    snap.smartBufferMode = CConfig::GetSmartBufferMode();
    snap.preselectCandidate              = CConfig::GetPreselectCandidate();
    snap.horizontalCandidate              = CConfig::GetHorizontalCandidate();
    snap.customTablePriority     = CConfig::getCustomTablePriority();
    snap.arrowKeySWPages         = CConfig::GetArrowKeySWPages();
    snap.spaceAsPageDown         = CConfig::GetSpaceAsPageDown();
    snap.spaceAsFirstCandSelkey  = CConfig::GetSpaceAsFirstCaniSelkey();
    snap.showNotifyDesktop       = CConfig::GetShowNotifyDesktop();
    snap.arrayNotifySP           = CConfig::GetArrayNotifySP();
    snap.arrayForceSP            = CConfig::GetArrayForceSP();
    snap.arraySingleQuoteCustomPhrase = CConfig::GetArraySingleQuoteCustomPhrase();
    snap.arrayAutoCommit = CConfig::GetArrayAutoCommit();
    snap.fullCodeAutoCommit = CConfig::GetFullCodeAutoCommit();
    StringCchCopyW(snap.genericTable, _countof(snap.genericTable), CConfig::GetGenericTable().c_str());
    snap.dayiArticleMode         = CConfig::getDayiArticleMode();
    snap.emojiCandidate          = CConfig::GetEmojiCandidate();
    snap.dayiTwoCode             = CConfig::GetDayiTwoCode();
    snap.dayiTwoCodeLiveList     = CConfig::GetDayiTwoCodeLiveList();
    snap.doHanConvert            = CConfig::GetDoHanConvert();
    snap.activatedKeyboardMode   = CConfig::GetActivatedKeyboardMode();
    snap.charsetScope            = CConfig::GetCharsetScope();
    snap.maxCodes                = CConfig::GetMaxCodes();
    snap.arrayScope              = (int)CConfig::GetArrayScope();
    snap.numericPad              = (int)CConfig::GetNumericPad();
    snap.phoneticKeyboardLayout  = (int)CConfig::getPhoneticKeyboardLayout();
    snap.imeShiftMode            = (int)CConfig::GetIMEShiftMode();
    snap.doubleSingleByteMode    = (int)CConfig::GetDoubleSingleByteMode();
    snap.shiftEnglishDigitMode   = (int)CConfig::GetShiftEnglishDigitMode();
    snap.shiftEnglishPunctuationMode   = (int)CConfig::GetShiftEnglishPunctuationMode();

    snap.reverseConversionIndex  = 0; // default; UI populates from reverse conversion list

    return snap;
}

void SettingsModel::ApplyToConfig(const SettingsSnapshot& snap)
{
    CConfig::SetFontSize(snap.fontSize);
    CConfig::SetFontWeight(snap.fontWeight);
    CConfig::SetFontItalic(snap.fontItalic);
    CConfig::SetFontFaceName(const_cast<WCHAR*>(snap.fontFaceName));
    CConfig::SetColorMode((IME_COLOR_MODE)snap.colorMode);

    // Do NOT write palette colors here — snapshot holds effective colors
    // (may be light/dark/system palette), not custom palette values.
    // Custom palette is only written via SaveColorsForMode() when the user
    // explicitly changes a color swatch in CUSTOM mode.

    CConfig::SetAutoCompose(snap.autoCompose);
    CConfig::SetClearOnBeep(snap.clearOnBeep);
    CConfig::SetDoBeep(snap.doBeep);
    CConfig::SetDoBeepNotify(snap.doBeepNotify);
    CConfig::SetDoBeepOnCandi(snap.doBeepOnCandi);
    CConfig::SetMakePhrase(snap.makePhrase);
    CConfig::SetSmartBufferMode(snap.smartBufferMode);
    CConfig::SetPhoneticPunctuation(snap.phoneticPunctuation);
    CConfig::SetPreselectCandidate(snap.preselectCandidate);
    CConfig::SetHorizontalCandidate(snap.horizontalCandidate);
    CConfig::setCustomTablePriority(snap.customTablePriority);
    CConfig::SetArrowKeySWPages(snap.arrowKeySWPages);
    CConfig::SetSpaceAsPageDown(snap.spaceAsPageDown);
    CConfig::SetSpaceAsFirstCaniSelkey(snap.spaceAsFirstCandSelkey);
    CConfig::SetShowNotifyDesktop(snap.showNotifyDesktop);
    CConfig::SetArrayNotifySP(snap.arrayNotifySP);
    CConfig::SetArrayForceSP(snap.arrayForceSP);
    CConfig::SetArraySingleQuoteCustomPhrase(snap.arraySingleQuoteCustomPhrase);
    CConfig::SetArrayAutoCommit(snap.arrayAutoCommit);
    CConfig::SetFullCodeAutoCommit(snap.fullCodeAutoCommit);
    CConfig::SetGenericTable(snap.genericTable);
    CConfig::setDayiArticleMode(snap.dayiArticleMode);
    CConfig::SetEmojiCandidate(snap.emojiCandidate);
    CConfig::SetDayiTwoCode(snap.dayiTwoCode);
    CConfig::SetDayiTwoCodeLiveList(snap.dayiTwoCodeLiveList);
    CConfig::SetDoHanConvert(snap.doHanConvert);
    CConfig::SetActivatedKeyboardMode(snap.activatedKeyboardMode);
    CConfig::SetCharsetScope(snap.charsetScope);
    CConfig::SetMaxCodes(snap.maxCodes);
    CConfig::SetArrayScope((ARRAY_SCOPE)snap.arrayScope);
    CConfig::SetNumericPad((NUMERIC_PAD)snap.numericPad);
    CConfig::setPhoneticKeyboardLayout((PHONETIC_KEYBOARD_LAYOUT)snap.phoneticKeyboardLayout);
    CConfig::SetIMEShiftMode((IME_SHIFT_MODE)snap.imeShiftMode);
    CConfig::SetDoubleSingleByteMode((DOUBLE_SINGLE_BYTE_MODE)snap.doubleSingleByteMode);
    CConfig::SetShiftEnglishDigitMode((IME_SHIFT_ENGLISH_DIGIT_MODE)snap.shiftEnglishDigitMode);
    CConfig::SetShiftEnglishPunctuationMode((IME_SHIFT_ENGLISH_PUNCTUATION_MODE)snap.shiftEnglishPunctuationMode);
}

bool SettingsModel::OptionApplies(SettingsControlId id, const SettingsSnapshot& s)
{
    const bool smart = s.preselectCandidate == 2;   // 智慧選字
    const bool big5 = CConfig::IsArrayBig5(static_cast<ARRAY_SCOPE>(s.arrayScope));
    const bool array40 = static_cast<ARRAY_SCOPE>(s.arrayScope) == ARRAY_SCOPE::ARRAY40_BIG5;
    if (id == CTRL_EMOJI_CANDIDATE) return CConfig::HasEmoji();
    if (id == CTRL_DAYI_TWO_CODE) return CConfig::HasTwoCodeMode();
    if (id == CTRL_GENERIC_TABLE) return CConfig::HasTwoCodeMode();    // 只有 Rust 核心的建置能讀取詞庫的碼表。
    if (id == CTRL_DAYI_LIVE_LIST) return CConfig::HasTwoCodeMode() && s.dayiTwoCode;
    // 二碼模式有自己的按鍵和選字規則。其他輸入法的 dayiTwoCode 一律是 FALSE。
    if (CConfig::HasTwoCodeMode() && s.dayiTwoCode)
        switch (id) {
        case CTRL_SMART_BUFFER:       return true;
        case CTRL_PRESELECT_CANDIDATE:
        case CTRL_AUTO_COMPOSE:
        case CTRL_MAKE_PHRASE:
        case CTRL_MAX_CODES:
        case CTRL_NUMERIC_PAD:
        case CTRL_ARROW_KEY_SW_PAGES:
        case CTRL_SPACE_AS_PAGEDOWN:
        case CTRL_CLEAR_ON_BEEP:
        case CTRL_CUSTOM_TABLE_PRIORITY:
        case CTRL_SHIFT_ENGLISH_DIGIT_MODE:
        case CTRL_SHIFT_ENGLISH_PUNCTUATION_MODE:
        case CTRL_REVERSE_CONVERSION:
        case CTRL_DO_BEEP_CANDI:
        case CTRL_DAYI_ARTICLE:       return false;
        default:                      break;
        }
    switch (id) {
    case CTRL_SMART_BUFFER:       return smart;
    case CTRL_AUTO_COMPOSE:
    case CTRL_MAKE_PHRASE:
    case CTRL_REVERSE_CONVERSION: return !smart;    // 智慧選字的組字區不顯示反查的字根。
    case CTRL_ARRAY_AUTO_COMMIT:  return big5;
    // 行列40沒有 ' 查詞鍵，也沒有特別碼提示。
    case CTRL_ARRAY_SINGLE_QUOTE: return !array40 && !(big5 && s.arrayAutoCommit);
    case CTRL_ARRAY_NOTIFY_SP:    return !array40;
    default:                      return true;
    }
}

void SettingsModel::SyncToggleToSnapshot(SettingsSnapshot& s, SettingsControlId id, bool isOn)
{
    switch (id) {
    case CTRL_DO_BEEP:             s.doBeep = isOn; break;
    case CTRL_DO_BEEP_NOTIFY:      s.doBeepNotify = isOn; break;
    case CTRL_DO_BEEP_CANDI:       s.doBeepOnCandi = isOn; break;
    case CTRL_SHOW_NOTIFY:         s.showNotifyDesktop = isOn; break;
    case CTRL_AUTO_COMPOSE:        s.autoCompose = isOn; break;
    case CTRL_CLEAR_ON_BEEP:       s.clearOnBeep = isOn; break;
    case CTRL_MAKE_PHRASE:         s.makePhrase = isOn; break;
    case CTRL_PHONETIC_PUNCTUATION: s.phoneticPunctuation = isOn; break;
    case CTRL_HORIZONTAL_CANDIDATE:         s.horizontalCandidate = isOn; break;
    case CTRL_CUSTOM_TABLE_PRIORITY: s.customTablePriority = isOn; break;
    case CTRL_ARROW_KEY_SW_PAGES:  s.arrowKeySWPages = isOn; break;
    case CTRL_SPACE_AS_PAGEDOWN:   s.spaceAsPageDown = isOn; break;
    case CTRL_SPACE_AS_FIRST_CAND: s.spaceAsFirstCandSelkey = isOn; break;
    case CTRL_KEYBOARD_OPEN_CLOSE: s.activatedKeyboardMode = isOn; break;
    case CTRL_OUTPUT_CHT_CHS:      s.doHanConvert = isOn; break;
    case CTRL_DAYI_ARTICLE:        s.dayiArticleMode = isOn; break;
    case CTRL_EMOJI_CANDIDATE:     s.emojiCandidate = isOn; break;
    case CTRL_DAYI_TWO_CODE:       s.dayiTwoCode = isOn; break;
    case CTRL_DAYI_LIVE_LIST:      s.dayiTwoCodeLiveList = isOn; break;
    case CTRL_ARRAY_FORCE_SP:      s.arrayForceSP = isOn; break;
    case CTRL_ARRAY_NOTIFY_SP:     s.arrayNotifySP = isOn; break;
    case CTRL_ARRAY_SINGLE_QUOTE:  s.arraySingleQuoteCustomPhrase = isOn; break;
    case CTRL_ARRAY_AUTO_COMMIT:  s.arrayAutoCommit = isOn; break;
    case CTRL_FULL_CODE_AUTO_COMMIT: s.fullCodeAutoCommit = isOn; break;
    default: break;
    }
}

SettingsModel::LineValidation SettingsModel::ValidateLine(const wchar_t* line, int len, IME_MODE mode, UINT maxCodes,
    CCompositionProcessorEngine* pEngine)
{
    // Matches CConfig::ValidateCustomTableLines per-line logic exactly.
    // 3 levels: Format → KeyTooLong → InvalidChar (may report multiple chars)
    LineValidation v = { true, {} };
    if (!line || len <= 0) return v;

    CustomTableSave::CustomRow row{};
    const bool valid = row.Parse(line, len, false);
    if (row.key == row.end) return v;
    const int s = int(row.key - line);
    const int count = int(row.end - row.key);
    if (!valid || count > MAX_TABLE_LINE_LENGTH) {
        v.valid = false;
        v.errors.push_back({ LineError::Format, s, count });
        return v;
    }
    std::wstring key(row.key, row.keyEnd);

    // Level 2: Check key length
    UINT maxKeyLength = (mode == IME_MODE::IME_MODE_PHONETIC) ? MAX_KEY_LENGTH : maxCodes;
    if (key.length() > maxKeyLength)
    {
        // Key too long — mark entire key
        v.valid = false;
        v.errors.push_back({ LineError::KeyTooLong, s, (int)key.length() });
        return v; // Skip character validation if key already too long (same as original)
    }

    // Level 3: Validate each character in key
    int keyStart = s;

    if (mode == IME_MODE::IME_MODE_PHONETIC)
    {
        for (size_t i = 0; i < key.length(); ++i)
        {
            WCHAR c = key[i];
            // Validate: printable ASCII excluding space, AND cannot be '*' or '?'
            if (!(c >= L'!' && c <= L'~') || (c == L'*' || c == L'?'))
            {
                v.valid = false;
                v.errors.push_back({ LineError::InvalidChar, keyStart + (int)i, 1 });
            }
        }
    }
    else
    {
        // Quick accept: if the key contains only ASCII letters, skip char-by-char validation
        bool allAsciiLetters = true;
        for (WCHAR c : key) {
            WCHAR cu = towupper(c);
            if (!(cu >= L'A' && cu <= L'Z')) {
                allAsciiLetters = false;
                break;
            }
        }

        if (!allAsciiLetters)
        {
            // Validate each character with composition engine if available
            for (size_t i = 0; i < key.length(); ++i)
            {
                WCHAR c = key[i];
                BOOL ok = FALSE;

                if (pEngine)
                {
                    // Use engine's full validation logic (authoritative)
                    ok = pEngine->ValidateCompositionKeyCharFull(c) ? TRUE : FALSE;
                }
                else
                {
                    // Fallback: basic range check same as inline ValidateCompositionKeyChar
                    WCHAR cu = towupper(c);
                    ok = (cu >= 32 && cu <= 32 + MAX_RADICAL) ? TRUE : FALSE;
                }

                if (!ok)
                {
                    v.valid = false;
                    v.errors.push_back({ LineError::InvalidChar, keyStart + (int)i, 1 });
                }
            }
        }
    }
    return v;
}

// ============================================================================
// Composition engine lifecycle
// ============================================================================

CCompositionProcessorEngine* SettingsModel::CreateEngine(IME_MODE mode)
{
    auto* pEngine = new (std::nothrow) CCompositionProcessorEngine(nullptr);
    if (pEngine) {
        pEngine->SetupDictionaryFile(mode);
        pEngine->SetupConfiguration(mode);
        pEngine->SetupKeystroke(mode);
    }
    return pEngine;
}

void SettingsModel::DestroyEngine(CCompositionProcessorEngine*& pEngine)
{
    if (pEngine) {
        delete pEngine;
        pEngine = nullptr;
    }
}

// ============================================================================
// Custom table file paths
// ============================================================================

bool SettingsModel::SaveCustomTable(IME_MODE mode, LPCWSTR text, size_t length, size_t* uncheckedComments)
{
    WCHAR txtPath[MAX_PATH] = {}, cinPath[MAX_PATH] = {};
    GetCustomTableTxtPath(mode, txtPath, MAX_PATH);
    GetCustomTableCINPath(mode, cinPath, MAX_PATH);
    return CustomTableSave::Save(txtPath, cinPath, text, length, Global::MAX_CIN_FILE_SIZE, uncheckedComments);
}

void SettingsModel::RecoverCustomTables()
{
    for (const auto mode : { IME_MODE::IME_MODE_DAYI, IME_MODE::IME_MODE_ARRAY, IME_MODE::IME_MODE_PHONETIC, IME_MODE::IME_MODE_CANGJIE,
        IME_MODE::IME_MODE_GENERIC })
    {
        WCHAR txtPath[MAX_PATH] = {}, cinPath[MAX_PATH] = {};
        GetCustomTableTxtPath(mode, txtPath, MAX_PATH);
        GetCustomTableCINPath(mode, cinPath, MAX_PATH);
        if (*txtPath && *cinPath) CustomTableSave::RecoverPair(txtPath, cinPath);
    }
}

void SettingsModel::GetCustomTableTxtPath(IME_MODE mode, WCHAR* out, DWORD cch)
{
    WCHAR appData[MAX_PATH] = {};
    if (!SHGetSpecialFolderPathW(nullptr, appData, CSIDL_APPDATA, TRUE)) { *out = 0; return; }
    const wchar_t* suffix;
    switch (mode) {
    case IME_MODE::IME_MODE_DAYI:     suffix = L"\\DIME\\DAYI-Custom.txt";     break;
    case IME_MODE::IME_MODE_ARRAY:    suffix = L"\\DIME\\ARRAY-Custom.txt";    break;
    case IME_MODE::IME_MODE_PHONETIC: suffix = L"\\DIME\\PHONETIC-Custom.txt"; break;
    case IME_MODE::IME_MODE_CANGJIE:  suffix = L"\\DIME\\CANGJIE-Custom.txt";  break;
    default:                          suffix = L"\\DIME\\GENERIC-Custom.txt";  break;
    }
    if (FAILED(StringCchPrintfW(out, cch, L"%s%s", appData, suffix))) *out = 0;
}

void SettingsModel::GetCustomTableCINPath(IME_MODE mode, WCHAR* out, DWORD cch)
{
    WCHAR appData[MAX_PATH] = {};
    if (!SHGetSpecialFolderPathW(nullptr, appData, CSIDL_APPDATA, TRUE)) { *out = 0; return; }
    const wchar_t* suffix;
    switch (mode) {
    case IME_MODE::IME_MODE_DAYI:     suffix = L"\\DIME\\DAYI-Custom.cin";     break;
    case IME_MODE::IME_MODE_ARRAY:    suffix = L"\\DIME\\ARRAY-Custom.cin";    break;
    case IME_MODE::IME_MODE_PHONETIC: suffix = L"\\DIME\\PHONETIC-Custom.cin"; break;
    case IME_MODE::IME_MODE_CANGJIE:  suffix = L"\\DIME\\CANGJIE-Custom.cin";  break;
    default:                          suffix = L"\\DIME\\GENERIC-Custom.cin";  break;
    }
    if (FAILED(StringCchPrintfW(out, cch, L"%s%s", appData, suffix))) *out = 0;
}

// ============================================================================
// Encoding-aware text loader (issue #130)
// ============================================================================
// The legacy ImportCustomTable / initial-load path read raw bytes straight
// into a WCHAR[] buffer with no encoding conversion. For ANSI/Big5/UTF-8
// sources the bytes reinterpreted to wide chars with zero whitespace, which
// in turn fed the format-checker regex catastrophic input. This helper
// detects encoding and returns a real UTF-16LE wide string.
LPWSTR SettingsModel::LoadTextFileAsUtf16(LPCWSTR path, size_t* outLen)
{
    if (outLen) *outLen = 0;
    if (!path) return nullptr;

    HANDLE hFile = CreateFileW(path, GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
        OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) return nullptr;

    LARGE_INTEGER size{};
    if (!GetFileSizeEx(hFile, &size) || size.QuadPart > INT_MAX) {
        CloseHandle(hFile);
        return nullptr;
    }
    const DWORD dwSize = DWORD(size.QuadPart);
    if (dwSize == 0) {
        CloseHandle(hFile);
        // Empty file → return a valid 1-wchar NUL buffer so callers can
        // SetWindowTextW(L"") rather than blank-on-failure.
        LPWSTR empty = new (std::nothrow) WCHAR[1];
        if (empty) empty[0] = 0;
        return empty;
    }

    BYTE* raw = new (std::nothrow) BYTE[dwSize];
    if (!raw) { CloseHandle(hFile); return nullptr; }
    DWORD dwRead = 0;
    if (!ReadFile(hFile, raw, dwSize, &dwRead, nullptr) || dwRead != dwSize) {
        delete[] raw;
        CloseHandle(hFile);
        return nullptr;
    }
    CloseHandle(hFile);

    // ---- Detect BOM ----
    // UTF-16LE BOM: FF FE
    if (dwRead >= 2 && raw[0] == 0xFF && raw[1] == 0xFE) {
        if (dwRead % 2) { delete[] raw; return nullptr; }
        size_t bytes = dwRead - 2;
        size_t wlen = bytes / sizeof(WCHAR);
        LPWSTR out = new (std::nothrow) WCHAR[wlen + 1];
        if (!out) { delete[] raw; return nullptr; }
        memcpy(out, raw + 2, wlen * sizeof(WCHAR));
        if (wmemchr(out, 0, wlen)) { delete[] out; delete[] raw; return nullptr; }
        out[wlen] = 0;
        delete[] raw;
        if (outLen) *outLen = wlen;
        return out;
    }
    // UTF-16BE BOM: FE FF — byte-swap into LE
    if (dwRead >= 2 && raw[0] == 0xFE && raw[1] == 0xFF) {
        if (dwRead % 2) { delete[] raw; return nullptr; }
        size_t bytes = dwRead - 2;
        size_t wlen = bytes / sizeof(WCHAR);
        LPWSTR out = new (std::nothrow) WCHAR[wlen + 1];
        if (!out) { delete[] raw; return nullptr; }
        for (size_t i = 0; i < wlen; ++i) {
            BYTE hi = raw[2 + i * 2];
            BYTE lo = raw[2 + i * 2 + 1];
            out[i] = (WCHAR)((hi << 8) | lo);
        }
        if (wmemchr(out, 0, wlen)) { delete[] out; delete[] raw; return nullptr; }
        out[wlen] = 0;
        delete[] raw;
        if (outLen) *outLen = wlen;
        return out;
    }

    // UTF-8 BOM: EF BB BF — strip and decode as UTF-8
    BYTE* utf8Start = raw;
    DWORD utf8Bytes = dwRead;
    if (dwRead >= 3 && raw[0] == 0xEF && raw[1] == 0xBB && raw[2] == 0xBF) {
        utf8Start = raw + 3;
        utf8Bytes = dwRead - 3;
    }

    // Try strict UTF-8 first (catches any UTF-8 file, with or without BOM).
    int wcharsNeeded = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
        (LPCCH)utf8Start, (int)utf8Bytes, nullptr, 0);
    UINT useCp = CP_UTF8;
    DWORD useFlags = MB_ERR_INVALID_CHARS;
    if (wcharsNeeded == 0) {
        // Not valid UTF-8 → fall back to system ANSI codepage (CP950 on zh-TW).
        useCp = CP_ACP;
        useFlags = 0;
        wcharsNeeded = MultiByteToWideChar(CP_ACP, 0,
            (LPCCH)utf8Start, (int)utf8Bytes, nullptr, 0);
    }
    if (wcharsNeeded <= 0) {
        delete[] raw;
        return nullptr;
    }

    LPWSTR out = new (std::nothrow) WCHAR[wcharsNeeded + 1];
    if (!out) { delete[] raw; return nullptr; }
    int wlen = MultiByteToWideChar(useCp, useFlags,
        (LPCCH)utf8Start, (int)utf8Bytes, out, wcharsNeeded);
    if (wlen != wcharsNeeded || wmemchr(out, 0, wlen)) { delete[] out; delete[] raw; return nullptr; }
    out[wlen] = 0;
    delete[] raw;
    if (outLen) *outLen = (size_t)wlen;
    return out;
}

// ============================================================================
// Sidebar index ↔ IME mode
// ============================================================================

IME_MODE SettingsModel::IndexToMode(int index)
{
    switch (index) {
    case 0: return IME_MODE::IME_MODE_DAYI;
    case 1: return IME_MODE::IME_MODE_ARRAY;
    case 2: return IME_MODE::IME_MODE_PHONETIC;
    case 3: return IME_MODE::IME_MODE_CANGJIE;
    case 4: return IME_MODE::IME_MODE_GENERIC;
    default: return IME_MODE::IME_MODE_DAYI;
    }
}

int SettingsModel::ModeToIndex(IME_MODE mode)
{
    switch (mode) {
    case IME_MODE::IME_MODE_DAYI:     return 0;
    case IME_MODE::IME_MODE_ARRAY:    return 1;
    case IME_MODE::IME_MODE_PHONETIC: return 2;
    case IME_MODE::IME_MODE_CANGJIE:  return 3;
    case IME_MODE::IME_MODE_GENERIC:  return 4;
    default: return 0;
    }
}

// ============================================================================
// Combo selection → snapshot field mapping
// ============================================================================

void SettingsModel::SyncComboToSnapshot(SettingsSnapshot& s, SettingsControlId id, int sel)
{
    switch (id) {
    case CTRL_SMART_BUFFER:        s.smartBufferMode = sel; break;
    case CTRL_PRESELECT_CANDIDATE: s.preselectCandidate = sel; break;
    case CTRL_CHARSET_SCOPE:       s.charsetScope = sel; break;
    case CTRL_NUMERIC_PAD:         s.numericPad = sel; break;
    case CTRL_PHONETIC_KB:         s.phoneticKeyboardLayout = sel; break;
    case CTRL_IME_SHIFT_MODE:      s.imeShiftMode = sel; break;
    case CTRL_DOUBLE_SINGLE_BYTE:        s.doubleSingleByteMode = sel; break;
    case CTRL_SHIFT_ENGLISH_DIGIT_MODE:  s.shiftEnglishDigitMode = sel; break;
    case CTRL_SHIFT_ENGLISH_PUNCTUATION_MODE:  s.shiftEnglishPunctuationMode = sel; break;
    case CTRL_KEYBOARD_OPEN_CLOSE: s.activatedKeyboardMode = (sel == 0); break;
    case CTRL_OUTPUT_CHT_CHS:      s.doHanConvert = (sel == 1); break;
    default: break;
    }
}

// ============================================================================
// CTRL_MAX_CODES text → value
// ============================================================================

bool SettingsModel::ParseMaxCodes(const wchar_t* text, UINT& outVal)
{
    if (!text) return false;
    UINT val = (UINT)_wtoi(text);
    if (val >= 1 && val <= 20) {
        outVal = val;
        return true;
    }
    return false;
}

// ============================================================================
// Load table control ID → CIN file suffix
// ============================================================================

const wchar_t* SettingsModel::GetLoadTableSuffix(SettingsControlId id)
{
    switch (id) {
    case CTRL_LOAD_DAYI_MAIN:     return L"\\DIME\\Dayi.cin";
    case CTRL_LOAD_ARRAY_MAIN:    return L"\\DIME\\Array.cin";
    case CTRL_LOAD_PHONETIC_MAIN: return L"\\DIME\\Phone.cin";
    case CTRL_LOAD_CANGJIE_MAIN:  return L"\\DIME\\Cangjie.cin";
    case CTRL_LOAD_GENERIC_MAIN:  return L"\\DIME\\Generic.cin";
    case CTRL_LOAD_ASSOC_PHRASE:   return L"\\DIME\\Phrase.cin";
    case CTRL_LOAD_ARRAY_SP:      return L"\\DIME\\Array-special.cin";
    case CTRL_LOAD_ARRAY_SC:      return L"\\DIME\\Array-shortcode.cin";
    case CTRL_LOAD_ARRAY_EXT_B:   return L"\\DIME\\Array-Ext-B.cin";
    case CTRL_LOAD_ARRAY_EXT_CD:  return L"\\DIME\\Array-Ext-CD.cin";
    case CTRL_LOAD_ARRAY_EXT_E_TO_J: return L"\\DIME\\Array-Ext-EF.cin";
    case CTRL_LOAD_ARRAY40:       return L"\\DIME\\Array40.cin";
    case CTRL_LOAD_ARRAY_PHRASE:   return L"\\DIME\\Array-Phrase.cin";
    default: return nullptr;
    }
}

// ============================================================================
// 自建輸入法的碼表
// ============================================================================

bool SettingsModel::HasOwnInputMethod(const std::wstring& code)
{
    for (const wchar_t* own : { L"dayi", L"array", L"array40", L"array_shortcode", L"array_special", L"phonetic", L"cj" })
        if (code == own) return true;
    return false;
}

std::vector<SettingsModel::TableChoice> SettingsModel::GenericTables(const std::wstring& chosen, bool* readable)
{
    std::vector<TableChoice> choices{ { L"", L"自建碼表（Generic.cin）" } };
    std::vector<CTableDatabase::Input> tables;
    CTableDatabase database;
    const bool read = database.InputTables(tables);
    if (readable) *readable = read;
    for (const auto& one : tables)
    {
        if (HasOwnInputMethod(one.code)) continue;
        std::wstring name = one.name.empty() ? InputTableName(one.table) : one.name;
        if (name.empty()) name = one.table;
        choices.push_back({ one.table, name });
    }
    // 名稱相同時，加上資料表的名稱以便分辨。
    const auto listed = choices;
    for (auto& choice : choices)
        for (const auto& other : listed)
            if (other.table != choice.table && other.label == choice.label)
            {
                choice.label += L"（" + choice.table + L"）";
                break;
            }
    bool found = chosen.empty();
    for (const auto& choice : choices) found = found || choice.table == chosen;
    if (!found)
    {
        const std::wstring name = InputTableName(chosen);
        choices.push_back({ chosen, (name.empty() ? chosen : name) + (read ? L"（找不到）" : L"（無法讀取）") });
    }
    return choices;
}

UINT SettingsModel::MaxCodesFor(UINT maxCodes, UINT tableMaxCodeLength)
{
    return max(maxCodes, min(tableMaxCodeLength, UINT(MAX_CODES)));
}

// ============================================================================
// 滿碼自動上字 (issue #161)
// ============================================================================

UINT SettingsModel::TableMaxCodeLength(LPCWSTR path, bool big5)
{
    if (big5)
    {
        CFile file;
        if (!path || !file.CreateFile(path, GENERIC_READ, OPEN_EXISTING, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE)) return 0;
        CMemoryFile rows(&file);
        const WCHAR* const text = rows.GetReadBufferPointer();
        return text ? CTableDictionaryEngine::MaxCodeLength(text, rows.GetFileSize() / sizeof(WCHAR)) : 0;
    }
    size_t length = 0;
    LPWSTR text = LoadTextFileAsUtf16(path, &length);
    if (!text) return 0;
    const UINT maxCodeLength = CTableDictionaryEngine::MaxCodeLength(text, length);
    delete[] text;
    return maxCodeLength;
}

UINT SettingsModel::GenericTableMaxCodeLength(bool big5)
{
    static FILETIME cachedTime = {};
    static DWORD cachedSize = 0;
    static UINT cachedLength = 0;
    static bool cached = false, cachedBig5 = false;

    WCHAR appData[MAX_PATH] = {}, path[MAX_PATH] = {};
    SHGetSpecialFolderPathW(nullptr, appData, CSIDL_APPDATA, TRUE);
    StringCchPrintfW(path, _countof(path), L"%s%s", appData, GetLoadTableSuffix(CTRL_LOAD_GENERIC_MAIN));

    WIN32_FILE_ATTRIBUTE_DATA info = {};
    if (!GetFileAttributesExW(path, GetFileExInfoStandard, &info))
    {
        cached = false;
        return 0;
    }
    // 設定頁面每次重繪都會查詢。碼表檔沒有變更時不重新讀檔。
    if (cached && cachedBig5 == big5 && CompareFileTime(&cachedTime, &info.ftLastWriteTime) == 0 && cachedSize == info.nFileSizeLow)
        return cachedLength;
    cachedLength = TableMaxCodeLength(path, big5);
    cachedBig5 = big5;
    cachedTime = info.ftLastWriteTime;
    cachedSize = info.nFileSizeLow;
    cached = true;
    return cachedLength;
}

bool SettingsModel::FullCodeHint(UINT maxCodes, UINT tableMaxCodeLength, _Out_writes_(count) wchar_t* text, size_t count)
{
    if (!text || !count) return false;
    text[0] = L'\0';
    if (tableMaxCodeLength == 0 || maxCodes >= tableMaxCodeLength) return false;
    return SUCCEEDED(StringCchPrintfW(text, count,
        L"組字區最大長度小於碼表的最長字碼（%u 碼），無法自動上字。", tableMaxCodeLength));
}
