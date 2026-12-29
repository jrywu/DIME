// CLI.cpp — Headless CLI implementation for DIMESettings.exe
//
// See CLI.h for public API documentation.

#include "framework.h"
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <strsafe.h>
#include <objbase.h>    // StringFromCLSID, CLSIDFromString
#include "CLI.h"
#include "..\define.h"
#include "..\Config.h"
#include "..\Globals.h"
#include "..\CompositionProcessorEngine.h"
#include "..\TableDatabase.h"
#include "SettingsController.h"
#include "Backup.h"
#include <io.h>         // _write

// ---------------------------------------------------------------------------
// Key registry
// ---------------------------------------------------------------------------

static const KeyInfo g_keyRegistry[] =
{
    // Boolean keys
    { L"AutoCompose",                  BOOL_T,   0,   1,   CLI_MASK_ALL       },
    { L"SpaceAsPageDown",              BOOL_T,   0,   1,   CLI_MASK_ALL       },
    { L"SpaceAsFirstCandSelkey",       BOOL_T,   0,   1,   CLI_MASK_GENERIC   },
    { L"ArrowKeySWPages",              BOOL_T,   0,   1,   CLI_MASK_ALL       },
    { L"ClearOnBeep",                  BOOL_T,   0,   1,   CLI_MASK_ALL       },
    { L"DoBeep",                       BOOL_T,   0,   1,   CLI_MASK_ALL       },
    { L"DoBeepNotify",                 BOOL_T,   0,   1,   CLI_MASK_ALL       },
    { L"DoBeepOnCandi",                BOOL_T,   0,   1,   CLI_MASK_DAYI      },
    { L"ActivatedKeyboardMode",        BOOL_T,   0,   1,   CLI_MASK_ALL       },
    { L"MakePhrase",                   BOOL_T,   0,   1,   CLI_MASK_ALL       },
    { L"EmojiCandidate",               BOOL_T,   0,   1,   CLI_MASK_ALL       },
    { L"PhoneticPunctuation",         BOOL_T,   0,   1,   CLI_MASK_PHONETIC  },
    { L"SmartBufferMode",              INT_T,    0,   3,   CLI_MASK_ALL       },
    { L"PreselectCandidate",            INT_T,    0,   2,   CLI_MASK_ALL       },
    { L"HorizontalCandidate",                   BOOL_T,   0,   1,   CLI_MASK_ALL       },
    { L"ShowNotifyDesktop",            BOOL_T,   0,   1,   CLI_MASK_ALL       },
    { L"DoHanConvert",                 BOOL_T,   0,   1,   CLI_MASK_ALL       },
    { L"FontItalic",                   BOOL_T,   0,   1,   CLI_MASK_ALL       },
    { L"CustomTablePriority",          BOOL_T,   0,   1,   CLI_MASK_ALL       },
    { L"DayiArticleMode",              BOOL_T,   0,   1,   CLI_MASK_DAYI      },
    { L"DayiTwoCode",                  BOOL_T,   0,   1,   CLI_MASK_DAYI      },
    { L"DayiTwoCodeLiveList",          BOOL_T,   0,   1,   CLI_MASK_DAYI      },
    { L"ArrayForceSP",                 BOOL_T,   0,   1,   CLI_MASK_ARRAY     },
    { L"ArrayNotifySP",                BOOL_T,   0,   1,   CLI_MASK_ARRAY     },
    { L"ArraySingleQuoteCustomPhrase", BOOL_T,   0,   1,   CLI_MASK_ARRAY     },
    { L"ArrayAutoCommit", BOOL_T,   0,   1,   CLI_MASK_ARRAY     },
    { L"FullCodeAutoCommit",           BOOL_T,   0,   1,   CLI_MASK_GENERIC   },
    { L"Big5Filter",                   INT_T,    0,   3,   CLI_MASK_NOT_ARRAY },
    // Integer / enum keys
    { L"MaxCodes",                     INT_T,    1,  20,   CLI_MASK_ALL       },
    { L"FontSize",                     INT_T,    8,  72,   CLI_MASK_ALL       },
    { L"FontWeight",                   INT_T,  100, 900,   CLI_MASK_ALL       },
    { L"IMEShiftMode",                 INT_T,    0,   3,   CLI_MASK_ALL       },
    { L"DoubleSingleByteMode",         INT_T,    0,   2,   CLI_MASK_ALL       },
    { L"ShiftEnglishDigitMode",        INT_T,    0,   2,   CLI_MASK_ALL       },
    { L"ShiftEnglishPunctuationMode",        INT_T,    0,   2,   CLI_MASK_ALL       },
    { L"ColorMode",                    INT_T,    0,   3,   CLI_MASK_ALL       },
    { L"NumericPad",                   INT_T,    0,   2,   CLI_MASK_ALL       },
    { L"ArrayScope",                   INT_T,    0,   5,   CLI_MASK_ARRAY     },
    { L"PhoneticKeyboardLayout",       INT_T,    0,   1,   CLI_MASK_PHONETIC  },
    // String keys
    { L"FontFaceName",                 STRING_T, 0,   0,   CLI_MASK_ALL       },
    { L"GenericTable",                 STRING_T, 0,   0,   CLI_MASK_GENERIC   },
    { L"ReverseConversionDescription", STRING_T, 0,   0,   CLI_MASK_ALL       },
    { L"ReverseConversionCLSID",       CLSID_T,  0,   0,   CLI_MASK_ALL       },
    { L"ReverseConversionGUIDProfile", CLSID_T,  0,   0,   CLI_MASK_ALL       },
    // Custom-palette color keys (ColorMode=3)
    { L"ItemColor",                    COLOR_T,  0,   0,   CLI_MASK_ALL       },
    { L"PhraseColor",                  COLOR_T,  0,   0,   CLI_MASK_ALL       },
    { L"NumberColor",                  COLOR_T,  0,   0,   CLI_MASK_ALL       },
    { L"ItemBGColor",                  COLOR_T,  0,   0,   CLI_MASK_ALL       },
    { L"SelectedItemColor",            COLOR_T,  0,   0,   CLI_MASK_ALL       },
    { L"SelectedBGItemColor",          COLOR_T,  0,   0,   CLI_MASK_ALL       },
    // Light-palette color keys (ColorMode=1)
    { L"LightItemColor",               COLOR_T,  0,   0,   CLI_MASK_ALL       },
    { L"LightPhraseColor",             COLOR_T,  0,   0,   CLI_MASK_ALL       },
    { L"LightNumberColor",             COLOR_T,  0,   0,   CLI_MASK_ALL       },
    { L"LightItemBGColor",             COLOR_T,  0,   0,   CLI_MASK_ALL       },
    { L"LightSelectedItemColor",       COLOR_T,  0,   0,   CLI_MASK_ALL       },
    { L"LightSelectedBGItemColor",     COLOR_T,  0,   0,   CLI_MASK_ALL       },
    // Dark-palette color keys (ColorMode=2)
    { L"DarkItemColor",                COLOR_T,  0,   0,   CLI_MASK_ALL       },
    { L"DarkPhraseColor",              COLOR_T,  0,   0,   CLI_MASK_ALL       },
    { L"DarkNumberColor",              COLOR_T,  0,   0,   CLI_MASK_ALL       },
    { L"DarkItemBGColor",              COLOR_T,  0,   0,   CLI_MASK_ALL       },
    { L"DarkSelectedItemColor",        COLOR_T,  0,   0,   CLI_MASK_ALL       },
    { L"DarkSelectedBGItemColor",      COLOR_T,  0,   0,   CLI_MASK_ALL       },
};

static const int g_keyCount = (int)(sizeof(g_keyRegistry) / sizeof(g_keyRegistry[0]));

// ---------------------------------------------------------------------------
// Internal helpers
// ---------------------------------------------------------------------------

// Find a key entry by name (case-insensitive).
static const KeyInfo* FindKey(const wchar_t* name)
{
    for (int i = 0; i < g_keyCount; i++)
        if (_wcsicmp(g_keyRegistry[i].name, name) == 0)
            return &g_keyRegistry[i];
    return nullptr;
}

// Returns true when the key is applicable to the given IME mode.
static bool KeyApplicableToMode(const KeyInfo* ki, IME_MODE mode)
{
    int bit = 0;
    switch (mode)
    {
    case IME_MODE::IME_MODE_DAYI:     bit = CLI_MASK_DAYI;     break;
    case IME_MODE::IME_MODE_ARRAY:    bit = CLI_MASK_ARRAY;    break;
    case IME_MODE::IME_MODE_PHONETIC: bit = CLI_MASK_PHONETIC; break;
    case IME_MODE::IME_MODE_GENERIC:  bit = CLI_MASK_GENERIC;  break;
    case IME_MODE::IME_MODE_CANGJIE:  bit = CLI_MASK_CANGJIE;  break;
    default: return false;
    }
    return (ki->modeMask & bit) != 0;
}

// Returns a short string identifier for the mode (for error messages).
static const wchar_t* ModeName(IME_MODE mode)
{
    switch (mode)
    {
    case IME_MODE::IME_MODE_DAYI:     return L"dayi";
    case IME_MODE::IME_MODE_ARRAY:    return L"array";
    case IME_MODE::IME_MODE_PHONETIC: return L"phonetic";
    case IME_MODE::IME_MODE_GENERIC:  return L"generic";
    case IME_MODE::IME_MODE_CANGJIE:  return L"cangjie";
    default:                          return L"(none)";
    }
}

// Build %APPDATA%\DIME path into buf.
static void GetDimePath(WCHAR* buf, int bufLen)
{
    WCHAR appData[MAX_PATH] = {};
    SHGetSpecialFolderPath(NULL, appData, CSIDL_APPDATA, FALSE);
    StringCchPrintfW(buf, bufLen, L"%s\\DIME", appData);
}

// A user who has not used DIME yet has no folder for the tables.
static void MakeDimeFolder()
{
    WCHAR dimePath[MAX_PATH];
    GetDimePath(dimePath, MAX_PATH);
    CreateDirectoryW(dimePath, nullptr);
}

// Build the path for the mode-specific custom table file.
static void GetCustomTablePath(IME_MODE mode, WCHAR* buf, int bufLen)
{
    WCHAR dimePath[MAX_PATH];
    GetDimePath(dimePath, MAX_PATH);
    const wchar_t* prefix = L"GENERIC";
    switch (mode)
    {
    case IME_MODE::IME_MODE_DAYI:     prefix = L"DAYI";     break;
    case IME_MODE::IME_MODE_ARRAY:    prefix = L"ARRAY";    break;
    case IME_MODE::IME_MODE_PHONETIC: prefix = L"PHONETIC"; break;
    case IME_MODE::IME_MODE_CANGJIE:  prefix = L"CANGJIE";  break;
    default: break;
    }
    StringCchPrintfW(buf, bufLen, L"%s\\%s-CUSTOM.txt", dimePath, prefix);
}

// Parse a hex colour string ("0xRRGGBB" or "RRGGBB") into a COLORREF.
// Returns false if the string cannot be parsed.
static bool ParseColorValue(const wchar_t* str, COLORREF& out)
{
    if (!str || str[0] == L'\0') return false;

    const wchar_t* p = str;
    if (p[0] == L'0' && (p[1] == L'x' || p[1] == L'X'))
        p += 2;

    wchar_t* end = nullptr;
    unsigned long val = wcstoul(p, &end, 16);
    if (end == p || *end != L'\0') return false;
    out = (COLORREF)val;
    return true;
}

// ---------------------------------------------------------------------------
// Read current value of a key into outBuf (config must already be loaded).
// Returns true on success.
// ---------------------------------------------------------------------------
static bool GetKeyValue(const KeyInfo* ki, WCHAR* outBuf, int bufLen)
{
    const wchar_t* n = ki->name;

    // --- Boolean ---
    if (_wcsicmp(n, L"AutoCompose") == 0)
        StringCchPrintfW(outBuf, bufLen, L"%d", CConfig::GetAutoCompose() ? 1 : 0);
    else if (_wcsicmp(n, L"SpaceAsPageDown") == 0)
        StringCchPrintfW(outBuf, bufLen, L"%d", CConfig::GetSpaceAsPageDown() ? 1 : 0);
    else if (_wcsicmp(n, L"SpaceAsFirstCandSelkey") == 0)
        StringCchPrintfW(outBuf, bufLen, L"%d", CConfig::GetSpaceAsFirstCaniSelkey() ? 1 : 0);
    else if (_wcsicmp(n, L"ArrowKeySWPages") == 0)
        StringCchPrintfW(outBuf, bufLen, L"%d", CConfig::GetArrowKeySWPages() ? 1 : 0);
    else if (_wcsicmp(n, L"ClearOnBeep") == 0)
        StringCchPrintfW(outBuf, bufLen, L"%d", CConfig::GetClearOnBeep() ? 1 : 0);
    else if (_wcsicmp(n, L"DoBeep") == 0)
        StringCchPrintfW(outBuf, bufLen, L"%d", CConfig::GetDoBeep() ? 1 : 0);
    else if (_wcsicmp(n, L"DoBeepNotify") == 0)
        StringCchPrintfW(outBuf, bufLen, L"%d", CConfig::GetDoBeepNotify() ? 1 : 0);
    else if (_wcsicmp(n, L"DoBeepOnCandi") == 0)
        StringCchPrintfW(outBuf, bufLen, L"%d", CConfig::GetDoBeepOnCandi() ? 1 : 0);
    else if (_wcsicmp(n, L"ActivatedKeyboardMode") == 0)
        StringCchPrintfW(outBuf, bufLen, L"%d", CConfig::GetActivatedKeyboardMode() ? 1 : 0);
    else if (_wcsicmp(n, L"MakePhrase") == 0)
        StringCchPrintfW(outBuf, bufLen, L"%d", CConfig::GetMakePhrase() ? 1 : 0);
    else if (_wcsicmp(n, L"SmartBufferMode") == 0)
        StringCchPrintfW(outBuf, bufLen, L"%d", CConfig::GetSmartBufferMode());
    else if (_wcsicmp(n, L"PhoneticPunctuation") == 0)
        StringCchPrintfW(outBuf, bufLen, L"%d", CConfig::GetPhoneticPunctuation() ? 1 : 0);
    else if (_wcsicmp(n, L"PreselectCandidate") == 0)
        StringCchPrintfW(outBuf, bufLen, L"%d", CConfig::GetPreselectCandidate());
    else if (_wcsicmp(n, L"HorizontalCandidate") == 0)
        StringCchPrintfW(outBuf, bufLen, L"%d", CConfig::GetHorizontalCandidate() ? 1 : 0);
    else if (_wcsicmp(n, L"ShowNotifyDesktop") == 0)
        StringCchPrintfW(outBuf, bufLen, L"%d", CConfig::GetShowNotifyDesktop() ? 1 : 0);
    else if (_wcsicmp(n, L"DoHanConvert") == 0)
        StringCchPrintfW(outBuf, bufLen, L"%d", CConfig::GetDoHanConvert() ? 1 : 0);
    else if (_wcsicmp(n, L"FontItalic") == 0)
        StringCchPrintfW(outBuf, bufLen, L"%d", CConfig::GetFontItalic() ? 1 : 0);
    else if (_wcsicmp(n, L"CustomTablePriority") == 0)
        StringCchPrintfW(outBuf, bufLen, L"%d", CConfig::getCustomTablePriority() ? 1 : 0);
    else if (_wcsicmp(n, L"DayiArticleMode") == 0)
        StringCchPrintfW(outBuf, bufLen, L"%d", CConfig::getDayiArticleMode() ? 1 : 0);
    else if (_wcsicmp(n, L"EmojiCandidate") == 0)
        StringCchPrintfW(outBuf, bufLen, L"%d", CConfig::GetEmojiCandidate() ? 1 : 0);
    else if (_wcsicmp(n, L"DayiTwoCode") == 0)
        StringCchPrintfW(outBuf, bufLen, L"%d", CConfig::GetDayiTwoCode() ? 1 : 0);
    else if (_wcsicmp(n, L"DayiTwoCodeLiveList") == 0)
        StringCchPrintfW(outBuf, bufLen, L"%d", CConfig::GetDayiTwoCodeLiveList() ? 1 : 0);
    else if (_wcsicmp(n, L"ArrayForceSP") == 0)
        StringCchPrintfW(outBuf, bufLen, L"%d", CConfig::GetArrayForceSP() ? 1 : 0);
    else if (_wcsicmp(n, L"ArrayNotifySP") == 0)
        StringCchPrintfW(outBuf, bufLen, L"%d", CConfig::GetArrayNotifySP() ? 1 : 0);
    else if (_wcsicmp(n, L"ArraySingleQuoteCustomPhrase") == 0)
        StringCchPrintfW(outBuf, bufLen, L"%d", CConfig::GetArraySingleQuoteCustomPhrase() ? 1 : 0);
    else if (_wcsicmp(n, L"ArrayAutoCommit") == 0)
        StringCchPrintfW(outBuf, bufLen, L"%d", CConfig::GetArrayAutoCommit() ? 1 : 0);
    else if (_wcsicmp(n, L"FullCodeAutoCommit") == 0)
        StringCchPrintfW(outBuf, bufLen, L"%d", CConfig::GetFullCodeAutoCommit() ? 1 : 0);
    else if (_wcsicmp(n, L"GenericTable") == 0)
        StringCchCopyW(outBuf, bufLen, CConfig::GetGenericTable().c_str());
    else if (_wcsicmp(n, L"Big5Filter") == 0)
        StringCchPrintfW(outBuf, bufLen, L"%d", CConfig::StoredCharsetScope(CConfig::GetIMEMode()));
    // --- Integer / enum ---
    else if (_wcsicmp(n, L"MaxCodes") == 0)
        StringCchPrintfW(outBuf, bufLen, L"%u", CConfig::GetMaxCodes());
    else if (_wcsicmp(n, L"FontSize") == 0)
        StringCchPrintfW(outBuf, bufLen, L"%u", CConfig::GetFontSize());
    else if (_wcsicmp(n, L"FontWeight") == 0)
        StringCchPrintfW(outBuf, bufLen, L"%u", CConfig::GetFontWeight());
    else if (_wcsicmp(n, L"IMEShiftMode") == 0)
        StringCchPrintfW(outBuf, bufLen, L"%d", (int)CConfig::GetIMEShiftMode());
    else if (_wcsicmp(n, L"DoubleSingleByteMode") == 0)
        StringCchPrintfW(outBuf, bufLen, L"%d", (int)CConfig::GetDoubleSingleByteMode());
    else if (_wcsicmp(n, L"ShiftEnglishDigitMode") == 0)
        StringCchPrintfW(outBuf, bufLen, L"%d", (int)CConfig::GetShiftEnglishDigitMode());
    else if (_wcsicmp(n, L"ShiftEnglishPunctuationMode") == 0)
        StringCchPrintfW(outBuf, bufLen, L"%d", (int)CConfig::GetShiftEnglishPunctuationMode());
    else if (_wcsicmp(n, L"ColorMode") == 0)
        StringCchPrintfW(outBuf, bufLen, L"%d", (int)CConfig::GetColorMode());
    else if (_wcsicmp(n, L"NumericPad") == 0)
        StringCchPrintfW(outBuf, bufLen, L"%d", (int)CConfig::GetNumericPad());
    else if (_wcsicmp(n, L"ArrayScope") == 0)
        StringCchPrintfW(outBuf, bufLen, L"%d", (int)CConfig::GetArrayScope());
    else if (_wcsicmp(n, L"PhoneticKeyboardLayout") == 0)
        StringCchPrintfW(outBuf, bufLen, L"%d", (int)CConfig::getPhoneticKeyboardLayout());
    // --- String ---
    else if (_wcsicmp(n, L"FontFaceName") == 0)
        StringCchCopyW(outBuf, bufLen, CConfig::GetFontFaceName());
    else if (_wcsicmp(n, L"ReverseConversionDescription") == 0)
    {
        WCHAR* desc = CConfig::GetReverseConversionDescription();
        StringCchCopyW(outBuf, bufLen, desc ? desc : L"");
    }
    // --- CLSID / GUID ---
    else if (_wcsicmp(n, L"ReverseConversionCLSID") == 0)
    {
        BSTR bstr = nullptr;
        if (SUCCEEDED(StringFromCLSID(CConfig::GetReverseConverstionCLSID(), &bstr)) && bstr)
        {
            StringCchCopyW(outBuf, bufLen, bstr);
            CoTaskMemFree(bstr);
        }
        else
            StringCchCopyW(outBuf, bufLen, L"");
    }
    else if (_wcsicmp(n, L"ReverseConversionGUIDProfile") == 0)
    {
        BSTR bstr = nullptr;
        if (SUCCEEDED(StringFromCLSID(CConfig::GetReverseConversionGUIDProfile(), &bstr)) && bstr)
        {
            StringCchCopyW(outBuf, bufLen, bstr);
            CoTaskMemFree(bstr);
        }
        else
            StringCchCopyW(outBuf, bufLen, L"");
    }
    // --- Colour keys ---
    else if (_wcsicmp(n, L"ItemColor") == 0)
        StringCchPrintfW(outBuf, bufLen, L"0x%06X", CConfig::GetItemColor());
    else if (_wcsicmp(n, L"PhraseColor") == 0)
        StringCchPrintfW(outBuf, bufLen, L"0x%06X", CConfig::GetPhraseColor());
    else if (_wcsicmp(n, L"NumberColor") == 0)
        StringCchPrintfW(outBuf, bufLen, L"0x%06X", CConfig::GetNumberColor());
    else if (_wcsicmp(n, L"ItemBGColor") == 0)
        StringCchPrintfW(outBuf, bufLen, L"0x%06X", CConfig::GetItemBGColor());
    else if (_wcsicmp(n, L"SelectedItemColor") == 0)
        StringCchPrintfW(outBuf, bufLen, L"0x%06X", CConfig::GetSelectedColor());
    else if (_wcsicmp(n, L"SelectedBGItemColor") == 0)
        StringCchPrintfW(outBuf, bufLen, L"0x%06X", CConfig::GetSelectedBGColor());
    else if (_wcsicmp(n, L"LightItemColor") == 0)
        StringCchPrintfW(outBuf, bufLen, L"0x%06X", CConfig::GetLightItemColor());
    else if (_wcsicmp(n, L"LightPhraseColor") == 0)
        StringCchPrintfW(outBuf, bufLen, L"0x%06X", CConfig::GetLightPhraseColor());
    else if (_wcsicmp(n, L"LightNumberColor") == 0)
        StringCchPrintfW(outBuf, bufLen, L"0x%06X", CConfig::GetLightNumberColor());
    else if (_wcsicmp(n, L"LightItemBGColor") == 0)
        StringCchPrintfW(outBuf, bufLen, L"0x%06X", CConfig::GetLightItemBGColor());
    else if (_wcsicmp(n, L"LightSelectedItemColor") == 0)
        StringCchPrintfW(outBuf, bufLen, L"0x%06X", CConfig::GetLightSelectedColor());
    else if (_wcsicmp(n, L"LightSelectedBGItemColor") == 0)
        StringCchPrintfW(outBuf, bufLen, L"0x%06X", CConfig::GetLightSelectedBGColor());
    else if (_wcsicmp(n, L"DarkItemColor") == 0)
        StringCchPrintfW(outBuf, bufLen, L"0x%06X", CConfig::GetDarkItemColor());
    else if (_wcsicmp(n, L"DarkPhraseColor") == 0)
        StringCchPrintfW(outBuf, bufLen, L"0x%06X", CConfig::GetDarkPhraseColor());
    else if (_wcsicmp(n, L"DarkNumberColor") == 0)
        StringCchPrintfW(outBuf, bufLen, L"0x%06X", CConfig::GetDarkNumberColor());
    else if (_wcsicmp(n, L"DarkItemBGColor") == 0)
        StringCchPrintfW(outBuf, bufLen, L"0x%06X", CConfig::GetDarkItemBGColor());
    else if (_wcsicmp(n, L"DarkSelectedItemColor") == 0)
        StringCchPrintfW(outBuf, bufLen, L"0x%06X", CConfig::GetDarkSelectedColor());
    else if (_wcsicmp(n, L"DarkSelectedBGItemColor") == 0)
        StringCchPrintfW(outBuf, bufLen, L"0x%06X", CConfig::GetDarkSelectedBGColor());
    else
        return false;

    return true;
}

// ---------------------------------------------------------------------------
// Apply a key=value string pair to the in-memory config.
// Config must already be loaded before calling.
// Returns 0 on success, 1 on invalid value, 2 on allocation failure.
// ---------------------------------------------------------------------------
static int ApplyKeyValue(const KeyInfo* ki, const wchar_t* valueStr, FILE* err)
{
    const wchar_t* n = ki->name;

    if (ki->type == BOOL_T || ki->type == INT_T)
    {
        wchar_t* end = nullptr;
        long v = wcstol(valueStr, &end, 10);
        if (end == valueStr || *end != L'\0')
        {
            fwprintf_s(err, L"Error: value '%s' is not a valid integer.\n", valueStr);
            return 1;
        }
        const int maxValue = _wcsicmp(n, L"Big5Filter") == 0 && CConfig::GetIMEMode() != IME_MODE::IME_MODE_PHONETIC
            ? 1 : ki->maxVal;
        if (v < ki->minVal || v > maxValue)
        {
            fwprintf_s(err, L"Error: value %ld is out of range [%d, %d] for key '%s'.\n",
                v, ki->minVal, maxValue, ki->name);
            return 1;
        }
        // Apply to in-memory config
        if      (_wcsicmp(n, L"AutoCompose") == 0)              CConfig::SetAutoCompose((BOOL)v);
        else if (_wcsicmp(n, L"SpaceAsPageDown") == 0)          CConfig::SetSpaceAsPageDown((BOOL)v);
        else if (_wcsicmp(n, L"SpaceAsFirstCandSelkey") == 0)   CConfig::SetSpaceAsFirstCaniSelkey((BOOL)v);
        else if (_wcsicmp(n, L"ArrowKeySWPages") == 0)          CConfig::SetArrowKeySWPages((BOOL)v);
        else if (_wcsicmp(n, L"ClearOnBeep") == 0)              CConfig::SetClearOnBeep((BOOL)v);
        else if (_wcsicmp(n, L"DoBeep") == 0)                   CConfig::SetDoBeep((BOOL)v);
        else if (_wcsicmp(n, L"DoBeepNotify") == 0)             CConfig::SetDoBeepNotify((BOOL)v);
        else if (_wcsicmp(n, L"DoBeepOnCandi") == 0)            CConfig::SetDoBeepOnCandi((BOOL)v);
        else if (_wcsicmp(n, L"ActivatedKeyboardMode") == 0)    CConfig::SetActivatedKeyboardMode((BOOL)v);
        else if (_wcsicmp(n, L"MakePhrase") == 0)               CConfig::SetMakePhrase((BOOL)v);
        else if (_wcsicmp(n, L"SmartBufferMode") == 0)           CConfig::SetSmartBufferMode(v);
        else if (_wcsicmp(n, L"PhoneticPunctuation") == 0)     CConfig::SetPhoneticPunctuation((BOOL)v);
        else if (_wcsicmp(n, L"PreselectCandidate") == 0)               CConfig::SetPreselectCandidate(v);
        else if (_wcsicmp(n, L"HorizontalCandidate") == 0)               CConfig::SetHorizontalCandidate((BOOL)v);
        else if (_wcsicmp(n, L"ShowNotifyDesktop") == 0)        CConfig::SetShowNotifyDesktop((BOOL)v);
        else if (_wcsicmp(n, L"DoHanConvert") == 0)             CConfig::SetDoHanConvert((BOOL)v);
        else if (_wcsicmp(n, L"FontItalic") == 0)               CConfig::SetFontItalic((BOOL)v);
        else if (_wcsicmp(n, L"CustomTablePriority") == 0)      CConfig::setCustomTablePriority((BOOL)v);
        else if (_wcsicmp(n, L"DayiArticleMode") == 0)          CConfig::setDayiArticleMode((BOOL)v);
        else if (_wcsicmp(n, L"EmojiCandidate") == 0)           CConfig::SetEmojiCandidate((BOOL)v);
        else if (_wcsicmp(n, L"DayiTwoCode") == 0)              CConfig::SetDayiTwoCode((BOOL)v);
        else if (_wcsicmp(n, L"DayiTwoCodeLiveList") == 0)      CConfig::SetDayiTwoCodeLiveList((BOOL)v);
        else if (_wcsicmp(n, L"ArrayForceSP") == 0)             CConfig::SetArrayForceSP((BOOL)v);
        else if (_wcsicmp(n, L"ArrayNotifySP") == 0)            CConfig::SetArrayNotifySP((BOOL)v);
        else if (_wcsicmp(n, L"ArraySingleQuoteCustomPhrase") == 0) CConfig::SetArraySingleQuoteCustomPhrase((BOOL)v);
        else if (_wcsicmp(n, L"ArrayAutoCommit") == 0) CConfig::SetArrayAutoCommit((BOOL)v);
        else if (_wcsicmp(n, L"FullCodeAutoCommit") == 0)       CConfig::SetFullCodeAutoCommit((BOOL)v);
        else if (_wcsicmp(n, L"Big5Filter") == 0)               CConfig::LoadCharsetScope(CConfig::GetIMEMode(), (int)v);
        else if (_wcsicmp(n, L"MaxCodes") == 0)                 CConfig::SetMaxCodes((UINT)v);
        else if (_wcsicmp(n, L"FontSize") == 0)                 CConfig::SetFontSize((UINT)v);
        else if (_wcsicmp(n, L"FontWeight") == 0)               CConfig::SetFontWeight((UINT)v);
        else if (_wcsicmp(n, L"IMEShiftMode") == 0)             CConfig::SetIMEShiftMode((IME_SHIFT_MODE)v);
        else if (_wcsicmp(n, L"DoubleSingleByteMode") == 0)     CConfig::SetDoubleSingleByteMode((DOUBLE_SINGLE_BYTE_MODE)v);
        else if (_wcsicmp(n, L"ShiftEnglishDigitMode") == 0)    CConfig::SetShiftEnglishDigitMode((IME_SHIFT_ENGLISH_DIGIT_MODE)v);
        else if (_wcsicmp(n, L"ShiftEnglishPunctuationMode") == 0)    CConfig::SetShiftEnglishPunctuationMode((IME_SHIFT_ENGLISH_PUNCTUATION_MODE)v);
        else if (_wcsicmp(n, L"ColorMode") == 0)                CConfig::SetColorMode((IME_COLOR_MODE)v);
        else if (_wcsicmp(n, L"NumericPad") == 0)               CConfig::SetNumericPad((NUMERIC_PAD)v);
        else if (_wcsicmp(n, L"ArrayScope") == 0)               CConfig::SetArrayScope((ARRAY_SCOPE)v);
        else if (_wcsicmp(n, L"PhoneticKeyboardLayout") == 0)   CConfig::setPhoneticKeyboardLayout((PHONETIC_KEYBOARD_LAYOUT)v);
        else return 1; // should not reach here
    }
    else if (ki->type == COLOR_T)
    {
        COLORREF c = 0;
        if (!ParseColorValue(valueStr, c))
        {
            fwprintf_s(err, L"Error: '%s' is not a valid hex colour (e.g. 0xRRGGBB).\n", valueStr);
            return 1;
        }
        if      (_wcsicmp(n, L"ItemColor") == 0)               CConfig::SetItemColor(c);
        else if (_wcsicmp(n, L"PhraseColor") == 0)             CConfig::SetPhraseColor(c);
        else if (_wcsicmp(n, L"NumberColor") == 0)             CConfig::SetNumberColor(c);
        else if (_wcsicmp(n, L"ItemBGColor") == 0)             CConfig::SetItemBGColor(c);
        else if (_wcsicmp(n, L"SelectedItemColor") == 0)       CConfig::SetSelectedColor(c);
        else if (_wcsicmp(n, L"SelectedBGItemColor") == 0)     CConfig::SetSelectedBGColor(c);
        else if (_wcsicmp(n, L"LightItemColor") == 0)          CConfig::SetLightItemColor(c);
        else if (_wcsicmp(n, L"LightPhraseColor") == 0)        CConfig::SetLightPhraseColor(c);
        else if (_wcsicmp(n, L"LightNumberColor") == 0)        CConfig::SetLightNumberColor(c);
        else if (_wcsicmp(n, L"LightItemBGColor") == 0)        CConfig::SetLightItemBGColor(c);
        else if (_wcsicmp(n, L"LightSelectedItemColor") == 0)  CConfig::SetLightSelectedColor(c);
        else if (_wcsicmp(n, L"LightSelectedBGItemColor") == 0)CConfig::SetLightSelectedBGColor(c);
        else if (_wcsicmp(n, L"DarkItemColor") == 0)           CConfig::SetDarkItemColor(c);
        else if (_wcsicmp(n, L"DarkPhraseColor") == 0)         CConfig::SetDarkPhraseColor(c);
        else if (_wcsicmp(n, L"DarkNumberColor") == 0)         CConfig::SetDarkNumberColor(c);
        else if (_wcsicmp(n, L"DarkItemBGColor") == 0)         CConfig::SetDarkItemBGColor(c);
        else if (_wcsicmp(n, L"DarkSelectedItemColor") == 0)   CConfig::SetDarkSelectedColor(c);
        else if (_wcsicmp(n, L"DarkSelectedBGItemColor") == 0) CConfig::SetDarkSelectedBGColor(c);
        else return 1;
    }
    else if (ki->type == STRING_T)
    {
        if (_wcsicmp(n, L"FontFaceName") == 0)
        {
            WCHAR buf[LF_FACESIZE] = {};
            StringCchCopyW(buf, LF_FACESIZE, valueStr);
            CConfig::SetFontFaceName(buf);
        }
        else if (_wcsicmp(n, L"GenericTable") == 0)
        {
            // 空字串表示使用者的 Generic.cin。
            bool readable = true;
            const auto choices = SettingsModel::GenericTables(L"", &readable);
            const SettingsModel::TableChoice* chosen = nullptr;
            for (const auto& choice : choices)
                if (_wcsicmp(choice.table.c_str(), valueStr) == 0) chosen = &choice;
            if (!chosen)
            {
                if (!readable)
                {
                    fwprintf_s(err, L"Error: cannot read lime.db.\n");
                    return 2;
                }
                fwprintf_s(err, L"Error: '%s' is not a table for this key. Use an empty value for Generic.cin", valueStr);
                for (const auto& choice : choices)
                    if (!choice.table.empty()) fwprintf_s(err, L", or %s", choice.table.c_str());
                fwprintf_s(err, L".\n");
                return 1;
            }
            CConfig::SetGenericTable(chosen->table.c_str());
            if (!chosen->table.empty())
            {
                // 和設定視窗相同，組字區最大長度至少等於最長的字碼。
                CTableDatabase database;
                CTableDatabase::Choice table;
                if (database.Choose(chosen->table, table) == 1)
                    CConfig::SetMaxCodes(SettingsModel::MaxCodesFor(CConfig::GetMaxCodes(), table.longest));
            }
        }
        else if (_wcsicmp(n, L"ReverseConversionDescription") == 0)
        {
            size_t len = wcslen(valueStr) + 1;
            WCHAR* p = new (std::nothrow) WCHAR[len];
            if (!p) return 2;
            StringCchCopyW(p, len, valueStr);
            // Free previous description before overwriting (plug pre-existing leak).
            WCHAR* old = CConfig::GetReverseConversionDescription();
            if (old) delete[] old;
            CConfig::SetReverseConversionDescription(p);
            CConfig::SetReloadReverseConversion(TRUE);
        }
        else return 1;
    }
    else if (ki->type == CLSID_T)
    {
        CLSID clsid = CLSID_NULL;
        if (wcslen(valueStr) > 0)
        {
            HRESULT hr = CLSIDFromString(valueStr, &clsid);
            if (FAILED(hr))
            {
                fwprintf_s(err, L"Error: '%s' is not a valid GUID.\n", valueStr);
                return 1;
            }
        }
        if (_wcsicmp(n, L"ReverseConversionCLSID") == 0)
        {
            CConfig::SetReverseConverstionCLSID(clsid);
            CConfig::SetReloadReverseConversion(TRUE);
        }
        else if (_wcsicmp(n, L"ReverseConversionGUIDProfile") == 0)
        {
            CConfig::SetReverseConversionGUIDProfile(clsid);
            CConfig::SetReloadReverseConversion(TRUE);
        }
        else return 1;
    }
    return 0;
}

// ---------------------------------------------------------------------------
// Command: --help / -h
// ---------------------------------------------------------------------------
static int HandleHelp(FILE* out)
{
    fwprintf_s(out,
        L"DIMESettings.exe [--mode <mode>] <command> [options]\n"
        L"\n"
        L"GUI launch:\n"
        L"  (no arguments)                    Open settings UI (default: dayi tab)\n"
        L"  --mode <mode>                     Open settings UI to specific IME tab\n"
        L"  --reset-ui                        Reset window position/size to defaults\n"
        L"\n"
        L"Modes:\n"
        L"  dayi, array, phonetic, generic, cangjie\n"
        L"\n"
        L"CLI commands:\n"
        L"  --help, -h                        Show this help message\n"
        L"  --list-modes                      List available IME modes\n"
        L"  --list-keys                       List all keys for the selected mode\n"
        L"  --get <key>                       Get the value of a setting key\n"
        L"  --get-all                         Get all settings for the selected mode\n"
        L"  --set <key> <value> [--set ...]   Set one or more settings\n"
        L"  --reset                           Reset all settings to defaults\n"
        L"  --import-custom <file>            Import a custom phrase table\n"
        L"                                    (pre-flights through the same format\n"
        L"                                     checker the GUI uses; see --no-validate)\n"
        L"  --export-custom <file>            Export the custom phrase table\n"
        L"  --load-main <file>                Load a main dictionary (.cin)\n"
        L"  --load-phrase <file>              Load a phrase dictionary (.cin)\n"
        L"  --load-array <table> <file>       Load an Array supplementary table\n"
        L"                                    tables: sp, sc, ext-b, ext-cd,\n"
        L"                                            ext-efg, array40, phrase\n"
        L"  --backup <file>                   Back up the phrase database, tables, and\n"
        L"                                    settings of the user. No --mode.\n"
        L"  --restore <file>                  Restore a backup of DIME, or merge a backup\n"
        L"                                    of LIME, without a question. The\n"
        L"                                    current data goes to a safety backup first.\n"
        L"                                    Close the settings window before.\n"
        L"  --merge <file>                    Add the phrases, the learning, and the tables\n"
        L"                                    of a backup of DIME or LIME to the current\n"
        L"                                    data, without a question. All current data\n"
        L"                                    and settings stay. The current data goes to\n"
        L"                                    a safety backup first. Close the settings\n"
        L"                                    window before.\n"
        L"\n"
        L"Options:\n"
        L"  --json                            Output in JSON format\n"
        L"  --silent                          Suppress all output\n"
        L"  --no-validate                     Skip pre-flight format check on\n"
        L"                                    --import-custom (use with care)\n"
        L"\n"
        L"Exit codes: 0=success, 1=invalid argument, 2=I/O error,\n"
        L"            3=semantic error (key not applicable, or\n"
        L"              --import-custom format validation failure, or\n"
        L"              --restore or --merge file not accepted)\n"
        L"\n"
        L"Examples:\n"
        L"  DIMESettings.exe                                    (open UI, dayi tab)\n"
        L"  DIMESettings.exe --mode array                       (open UI, array tab)\n"
        L"  DIMESettings.exe --reset-ui --mode phonetic         (reset window, phonetic tab)\n"
        L"  DIMESettings.exe --mode dayi --get FontSize\n"
        L"  DIMESettings.exe --mode array --set ColorMode 2 --set FontSize 16\n"
        L"  DIMESettings.exe --mode phonetic --get-all --json\n"
        L"  DIMESettings.exe --mode dayi --reset\n"
    );
    return 0;
}

// ---------------------------------------------------------------------------
// Command: --list-modes
// ---------------------------------------------------------------------------
static int HandleListModes(const CLIArgs& args, FILE* out)
{
    if (args.jsonOutput)
        fwprintf_s(out, L"[\"dayi\",\"array\",\"phonetic\",\"generic\",\"cangjie\"]\n");
    else
        fwprintf_s(out, L"dayi\narray\nphonetic\ngeneric\ncangjie\n");
    return 0;
}

// ---------------------------------------------------------------------------
// Command: --list-keys
// ---------------------------------------------------------------------------
static bool ReadSettings(IME_MODE mode, FILE* err)
{
    bool loaded = false;
    CConfig::LoadConfig(mode, &loaded);
    if (!loaded) fwprintf_s(err, L"Error: cannot read the settings file.\n");
    return loaded;
}

static int HandleListKeys(const CLIArgs& args, FILE* out, FILE* err)
{
    if (!ReadSettings(args.mode, err)) return 2;
    int bit = 0;
    switch (args.mode)
    {
    case IME_MODE::IME_MODE_DAYI:     bit = CLI_MASK_DAYI;     break;
    case IME_MODE::IME_MODE_ARRAY:    bit = CLI_MASK_ARRAY;    break;
    case IME_MODE::IME_MODE_PHONETIC: bit = CLI_MASK_PHONETIC; break;
    case IME_MODE::IME_MODE_GENERIC:  bit = CLI_MASK_GENERIC;  break;
    case IME_MODE::IME_MODE_CANGJIE:  bit = CLI_MASK_CANGJIE;  break;
    default:
        fwprintf_s(err, L"Error: invalid mode.\n");
        return 1;
    }

    WCHAR valBuf[512];
    if (args.jsonOutput)
    {
        fwprintf_s(out, L"{\n  \"mode\": \"%s\",\n  \"keys\": [\n", ModeName(args.mode));
        bool first = true;
        for (int i = 0; i < g_keyCount; i++)
        {
            const KeyInfo& ki = g_keyRegistry[i];
            if (!(ki.modeMask & bit)) continue;
            if (!GetKeyValue(&ki, valBuf, 512)) continue;
            if (!first) fwprintf_s(out, L",\n");
            first = false;
            fwprintf_s(out, L"    {\"key\":\"%s\",\"value\":\"%s\"}",
                ki.name, valBuf);
        }
        fwprintf_s(out, L"\n  ]\n}\n");
    }
    else
    {
        for (int i = 0; i < g_keyCount; i++)
        {
            const KeyInfo& ki = g_keyRegistry[i];
            if (!(ki.modeMask & bit)) continue;
            if (!GetKeyValue(&ki, valBuf, 512)) continue;
            fwprintf_s(out, L"%s=%s\n", ki.name, valBuf);
        }
    }
    return 0;
}

// ---------------------------------------------------------------------------
// Command: --get
// ---------------------------------------------------------------------------
static int HandleGet(const CLIArgs& args, FILE* out, FILE* err)
{
    if (!ReadSettings(args.mode, err)) return 2;
    const KeyInfo* ki = FindKey(args.getKey);
    if (!ki)
    {
        fwprintf_s(err, L"Error: unknown key '%s'. Use --list-keys to see valid keys.\n",
            args.getKey);
        return 1;
    }
    if (!KeyApplicableToMode(ki, args.mode))
    {
        fwprintf_s(err, L"Error: key '%s' is not applicable to mode '%s'.\n",
            args.getKey, ModeName(args.mode));
        return 3;
    }
    WCHAR valBuf[512] = {};
    if (!GetKeyValue(ki, valBuf, 512))
    {
        fwprintf_s(err, L"Error: failed to read key '%s'.\n", args.getKey);
        return 2;
    }
    if (args.jsonOutput)
        fwprintf_s(out, L"{\"%s\":\"%s\"}\n", ki->name, valBuf);
    else
        fwprintf_s(out, L"%s=%s\n", ki->name, valBuf);
    return 0;
}

// ---------------------------------------------------------------------------
// Command: --get-all
// ---------------------------------------------------------------------------
static int HandleGetAll(const CLIArgs& args, FILE* out, FILE* err)
{
    if (!ReadSettings(args.mode, err)) return 2;
    int bit = 0;
    switch (args.mode)
    {
    case IME_MODE::IME_MODE_DAYI:     bit = CLI_MASK_DAYI;     break;
    case IME_MODE::IME_MODE_ARRAY:    bit = CLI_MASK_ARRAY;    break;
    case IME_MODE::IME_MODE_PHONETIC: bit = CLI_MASK_PHONETIC; break;
    case IME_MODE::IME_MODE_GENERIC:  bit = CLI_MASK_GENERIC;  break;
    case IME_MODE::IME_MODE_CANGJIE:  bit = CLI_MASK_CANGJIE;  break;
    default:
        fwprintf_s(err, L"Error: invalid mode.\n");
        return 1;
    }

    WCHAR valBuf[512];
    if (args.jsonOutput)
    {
        fwprintf_s(out, L"{\n  \"mode\": \"%s\"", ModeName(args.mode));
        for (int i = 0; i < g_keyCount; i++)
        {
            const KeyInfo& ki = g_keyRegistry[i];
            if (!(ki.modeMask & bit)) continue;
            if (!GetKeyValue(&ki, valBuf, 512)) continue;
            // Quote all values in JSON for simplicity
            fwprintf_s(out, L",\n  \"%s\": \"%s\"", ki.name, valBuf);
        }
        fwprintf_s(out, L"\n}\n");
    }
    else
    {
        for (int i = 0; i < g_keyCount; i++)
        {
            const KeyInfo& ki = g_keyRegistry[i];
            if (!(ki.modeMask & bit)) continue;
            if (!GetKeyValue(&ki, valBuf, 512)) continue;
            fwprintf_s(out, L"%s=%s\n", ki.name, valBuf);
        }
    }
    return 0;
}

// ---------------------------------------------------------------------------
// Command: --set
// ---------------------------------------------------------------------------
// An error leaves the old settings file as it was.
static int SaveConfig(IME_MODE mode, FILE* err)
{
    if (CConfig::WriteConfig(mode, FALSE)) return 0;
    fwprintf_s(err, L"Error: failed to write the settings file (error %lu)\n", GetLastError());
    return 2;
}

static int HandleSet(const CLIArgs& args, FILE* out, FILE* err)
{
    const ProfileFiles::Lock lock;
    if (!lock.Owned()) {
        fwprintf_s(err, L"Error: settings are busy.\n");
        return 2;
    }
    if (!ReadSettings(args.mode, err)) return 2;

    // Validate all pairs first, then apply, so we don't partially update on error.
    for (int i = 0; i < args.setCount; i++)
    {
        const KeyInfo* ki = FindKey(args.setPairs[i].key);
        if (!ki)
        {
            fwprintf_s(err, L"Error: unknown key '%s'.\n", args.setPairs[i].key);
            return 1;
        }
        if (!KeyApplicableToMode(ki, args.mode))
        {
            fwprintf_s(err, L"Error: key '%s' is not applicable to mode '%s'.\n",
                args.setPairs[i].key, ModeName(args.mode));
            return 3;
        }
    }

    for (int i = 0; i < args.setCount; i++)
    {
        const KeyInfo* ki = FindKey(args.setPairs[i].key);
        int rc = ApplyKeyValue(ki, args.setPairs[i].value, err);
        if (rc != 0) return rc;
    }

    // Write config (FALSE = skip concurrent-modification check)
    return SaveConfig(args.mode, err);
}

// ---------------------------------------------------------------------------
// Command: --reset  (restore defaults then save)
// ---------------------------------------------------------------------------
static int HandleReset(const CLIArgs& args, FILE* out, FILE* err)
{
    const ProfileFiles::Lock lock;
    if (!lock.Owned()) {
        fwprintf_s(err, L"Error: settings are busy.\n");
        return 2;
    }
    // LoadConfig sets up the INI file path via SetIMEMode.
    // We must call it before WriteConfig so the path is known.
    // The file may be read into in-memory state here, but ResetAllDefaults()
    // immediately overwrites every field with its initial default value, so
    // any previously loaded values (e.g. FontSize=30) are discarded.
    if (!ReadSettings(args.mode, err)) return 2;
    CConfig::ResetAllDefaults(args.mode);
    return SaveConfig(args.mode, err);
}

// ---------------------------------------------------------------------------
// Command: --import-custom <file>
// Mirrors the GUI Save pipeline end-to-end:
//   1. Load + decode source via SettingsModel::LoadTextFileAsUtf16 (handles
//      UTF-16/UTF-8/CP_ACP/Big5).
//   2. Pre-flight every line through SettingsModel::ValidateLine (same format
//      checker the GUI uses). Abort with exit 3 on any failure unless
//      --no-validate is passed.
//   3. Save both files in one transaction.
// Exit codes: 0 success, 2 I/O / parser failure, 3 validation failure.
// ---------------------------------------------------------------------------
static int HandleImportCustom(const CLIArgs& args, FILE* out, FILE* err)
{
    UNREFERENCED_PARAMETER(out);

    // Verify the source file exists before doing any work.
    if (!PathFileExistsW(args.filePath))
    {
        fwprintf_s(err, L"Error: file not found: %s\n", args.filePath);
        return 2;
    }

    // ---- Stage 1: load + decode (encoding detection) ---------------------
    size_t wlen = 0;
    LPWSTR text = SettingsModel::LoadTextFileAsUtf16(args.filePath, &wlen);
    if (!text)
    {
        fwprintf_s(err, L"Error: could not read or decode file: %s\n", args.filePath);
        return 2;
    }

    // ---- Stage 2: validate (skippable via --no-validate) -----------------
    if (!args.noValidate)
    {
        if (!ReadSettings(args.mode, err)) { delete[] text; return 2; }
        // Same factory the GUI uses → identical Level-3 per-IME char validation.
        CCompositionProcessorEngine* pEngine = SettingsModel::CreateEngine(args.mode);

        UINT maxCodes = CConfig::GetMaxCodes();

        const int MAX_REPORT = 20;
        int errCount = 0;
        int lineNo = 0;
        const wchar_t* p = text;
        const wchar_t* lineStart = p;
        const wchar_t* endBuf = text + wlen;

        while (p <= endBuf)
        {
            if (p == endBuf || *p == L'\n')
            {
                ++lineNo;
                int len = (int)(p - lineStart);
                if (len > 0 && lineStart[len - 1] == L'\r') --len;

                auto v = SettingsModel::ValidateLine(lineStart, len, args.mode, maxCodes, pEngine);
                if (!v.valid)
                {
                    if (errCount < MAX_REPORT)
                    {
                        const wchar_t* errKind = L"format";
                        if (!v.errors.empty())
                        {
                            switch (v.errors[0].error)
                            {
                            case SettingsModel::LineError::Format:      errKind = L"format";       break;
                            case SettingsModel::LineError::KeyTooLong:  errKind = L"key too long"; break;
                            case SettingsModel::LineError::InvalidChar: errKind = L"invalid char"; break;
                            default: break;
                            }
                        }
                        fwprintf_s(err, L"Line %d: %s error\n", lineNo, errKind);
                    }
                    ++errCount;
                }

                if (p == endBuf) break;
                lineStart = p + 1;
            }
            ++p;
        }

        SettingsModel::DestroyEngine(pEngine);

        if (errCount > 0)
        {
            if (errCount > MAX_REPORT)
                fwprintf_s(err, L"  (+ %d more error(s) suppressed)\n", errCount - MAX_REPORT);
            fwprintf_s(err, L"\nValidation failed: %d invalid line(s). Import aborted.\n", errCount);
            delete[] text;
            return 3;
        }
    }

    MakeDimeFolder();
    size_t comments = 0;
    const bool saved = SettingsModel::SaveCustomTable(args.mode, text, wlen, args.noValidate ? &comments : nullptr);
    const DWORD error = GetLastError();
    delete[] text;
    if (saved) {
        if (comments) fwprintf_s(err, L"Warning: saved %zu line(s) without a value as CIN comments.\n", comments);
        return 0;
    }
    fwprintf_s(err, L"Error: cannot save both dictionary files (error %lu). Check NTFS transaction support, free space and write access. Keep the import file and retry.\n", error);
    return 2;
}

// ---------------------------------------------------------------------------
// Command: --export-custom <file>
// ---------------------------------------------------------------------------
static int HandleExportCustom(const CLIArgs& args, FILE* out, FILE* err)
{
    WCHAR srcPath[MAX_PATH];
    GetCustomTablePath(args.mode, srcPath, MAX_PATH);

    if (!PathFileExistsW(srcPath))
    {
        fwprintf_s(err, L"Error: no custom table found for mode '%s'.\n", ModeName(args.mode));
        return 2;
    }
    if (!CopyFileW(srcPath, args.filePath, FALSE))
    {
        fwprintf_s(err, L"Error: could not write to %s (error %lu)\n",
            args.filePath, GetLastError());
        return 2;
    }
    return 0;
}

// ---------------------------------------------------------------------------
// Command: --load-main <file>
// ---------------------------------------------------------------------------
static int HandleLoadMain(const CLIArgs& args, FILE* out, FILE* err)
{
    if (!PathFileExistsW(args.filePath))
    {
        fwprintf_s(err, L"Error: file not found: %s\n", args.filePath);
        return 2;
    }

    WCHAR dimePath[MAX_PATH];
    GetDimePath(dimePath, MAX_PATH);
    WCHAR destPath[MAX_PATH];

    switch (args.mode)
    {
    case IME_MODE::IME_MODE_DAYI:
        StringCchPrintfW(destPath, MAX_PATH, L"%s\\Dayi.cin", dimePath); break;
    case IME_MODE::IME_MODE_ARRAY:
        StringCchPrintfW(destPath, MAX_PATH, L"%s\\Array.cin", dimePath); break;
    case IME_MODE::IME_MODE_PHONETIC:
        StringCchPrintfW(destPath, MAX_PATH, L"%s\\Phone.cin", dimePath); break;
    case IME_MODE::IME_MODE_GENERIC:
        StringCchPrintfW(destPath, MAX_PATH, L"%s\\Generic.cin", dimePath); break;
    case IME_MODE::IME_MODE_CANGJIE:
        StringCchPrintfW(destPath, MAX_PATH, L"%s\\Cangjie.cin", dimePath); break;
    default:
        fwprintf_s(err, L"Error: invalid mode for --load-main.\n");
        return 1;
    }

    if (!CConfig::TableHasCodes(args.filePath))
    {
        fwprintf_s(err, L"Error: the table has no codes, or it is not readable: %s\n", args.filePath);
        return 2;
    }

    MakeDimeFolder();
    if (!CConfig::parseCINFile(args.filePath, destPath, FALSE, TRUE))
    {
        fwprintf_s(err, L"Error: failed to load main table from %s\n", args.filePath);
        return 2;
    }
    return 0;
}

// ---------------------------------------------------------------------------
// Command: --load-phrase <file>
// ---------------------------------------------------------------------------
static int HandleLoadPhrase(const CLIArgs& args, FILE* out, FILE* err)
{
    if (!PathFileExistsW(args.filePath))
    {
        fwprintf_s(err, L"Error: file not found: %s\n", args.filePath);
        return 2;
    }

    WCHAR dimePath[MAX_PATH];
    GetDimePath(dimePath, MAX_PATH);
    WCHAR destPath[MAX_PATH];
    StringCchPrintfW(destPath, MAX_PATH, L"%s\\Phrase.cin", dimePath);

    if (!CConfig::TableHasCodes(args.filePath))
    {
        fwprintf_s(err, L"Error: the table has no codes, or it is not readable: %s\n", args.filePath);
        return 2;
    }

    MakeDimeFolder();
    if (!CConfig::parseCINFile(args.filePath, destPath, FALSE, TRUE))
    {
        fwprintf_s(err, L"Error: failed to load phrase table from %s\n", args.filePath);
        return 2;
    }
    return 0;
}

// ---------------------------------------------------------------------------
// Command: --load-array <table-name>
// ---------------------------------------------------------------------------
static int HandleLoadArray(const CLIArgs& args, FILE* out, FILE* err)
{
    WCHAR dimePath[MAX_PATH];
    GetDimePath(dimePath, MAX_PATH);
    WCHAR destPath[MAX_PATH];

    switch (args.arrayTable)
    {
    case CLI_TABLE_SP:
        StringCchPrintfW(destPath, MAX_PATH, L"%s\\Array-special.cin", dimePath); break;
    case CLI_TABLE_SC:
        StringCchPrintfW(destPath, MAX_PATH, L"%s\\Array-shortcode.cin", dimePath); break;
    case CLI_TABLE_EXT_B:
        StringCchPrintfW(destPath, MAX_PATH, L"%s\\Array-Ext-B.cin", dimePath); break;
    case CLI_TABLE_EXT_CD:
        StringCchPrintfW(destPath, MAX_PATH, L"%s\\Array-Ext-CD.cin", dimePath); break;
    case CLI_TABLE_EXT_EFG:
        StringCchPrintfW(destPath, MAX_PATH, L"%s\\Array-Ext-EF.cin", dimePath); break;
    case CLI_TABLE_ARRAY40:
        StringCchPrintfW(destPath, MAX_PATH, L"%s\\Array40.cin", dimePath); break;
    case CLI_TABLE_PHRASE:
        StringCchPrintfW(destPath, MAX_PATH, L"%s\\Array-Phrase.cin", dimePath); break;
    default:
        fwprintf_s(err, L"Error: invalid --load-array table.\n");
        return 1;
    }

    // --load-array receives a source file path in args.filePath
    if (!PathFileExistsW(args.filePath))
    {
        fwprintf_s(err, L"Error: file not found: %s\n", args.filePath);
        return 2;
    }

    if (!CConfig::TableHasCodes(args.filePath))
    {
        fwprintf_s(err, L"Error: the table has no codes, or it is not readable: %s\n", args.filePath);
        return 2;
    }

    MakeDimeFolder();
    if (!CConfig::parseCINFile(args.filePath, destPath, FALSE, TRUE))
    {
        fwprintf_s(err, L"Error: failed to load array table from %s\n", args.filePath);
        return 2;
    }
    return 0;
}

// ---------------------------------------------------------------------------
// Commands: --backup <file>, --restore <file>, --merge <file>
// ---------------------------------------------------------------------------
#ifdef DIME_BACKUP
static const wchar_t* BackupCodeName(Backup::Code code)
{
    static const wchar_t* const names[] = { L"ok", L"busy", L"no-database", L"io-error", L"disk-full",
        L"not-a-backup", L"damaged", L"newer-version", L"unsafe", L"too-large", L"other-schema",
        L"database-busy", L"database-error", L"live-file", L"upgrade-failed", L"live-database", L"read-only" };
    if (code == Backup::Code::Updating) return L"updating";
    if (code == Backup::Code::Argument) return L"wrong-argument";
    const auto index = static_cast<size_t>(code);
    return index < _countof(names) ? names[index] : L"internal-error";
}

static int BackupExitCode(Backup::Code code)
{
    switch (code)
    {
    case Backup::Code::Ok:
        return 0;
    case Backup::Code::NotBackup: case Backup::Code::Damaged: case Backup::Code::Newer:
    case Backup::Code::Unsafe: case Backup::Code::TooLarge: case Backup::Code::OtherSchema:
        return 3;
    case Backup::Code::LivePath:
        return 1;
    default:
        return 2;
    }
}

// JSON needs no code page, because all other characters become \\uXXXX.
static std::wstring JsonText(const std::wstring& text)
{
    std::wstring result;
    for (wchar_t c : text)
    {
        if (c == L'"' || c == L'\\') { result += L'\\'; result += c; }
        else if (c < 0x20 || c > 0x7E) { WCHAR code[8]; swprintf_s(code, L"\\u%04x", c); result += code; }
        else result += c;
    }
    return result;
}

// Paths can contain Chinese characters. The C locale of the program cannot write them with fwprintf.
static void WriteText(FILE* out, const std::wstring& text)
{
    const UINT codePage = GetConsoleOutputCP() ? GetConsoleOutputCP() : CP_ACP;
    const int length = static_cast<int>(text.size());
    const int size = WideCharToMultiByte(codePage, 0, text.c_str(), length, nullptr, 0, nullptr, nullptr);
    std::string bytes(size, '\0');
    WideCharToMultiByte(codePage, 0, text.c_str(), length, &bytes[0], size, nullptr, nullptr);
    fflush(out);
    _write(_fileno(out), bytes.data(), size);
}

// One line for each item. The text output and the JSON output have the same content.
// The JSON output of a restore or a merge also has the text of the settings window.
static int PrintBackupResult(const CLIArgs& args, Backup::Code code, const Backup::Entries& entries, FILE* out, FILE* err,
    const std::wstring& message = {})
{
    static const wchar_t* const parts[] = { L"database", L"table", L"settings", L"safety-backup", L"package", L"rows" };
    static const wchar_t* const states[] = { L"done", L"failed", L"kept", L"ignored", L"supplied", L"absent", L"partial" };
    const wchar_t* result = code != Backup::Code::Ok ? BackupCodeName(code) : !Backup::complete(entries) ? L"incomplete" :
        Backup::partial(entries) ? L"partial" : L"ok";
    std::wstring text;
    if (args.jsonOutput) text = std::wstring(L"{\"result\":\"") + result + L"\",\"items\":[";
    bool first = true;
    for (const auto& entry : entries)
    {
        const auto* part = parts[static_cast<size_t>(entry.part)];
        const auto* state = states[static_cast<size_t>(entry.status)];
        if (args.jsonOutput)
            text += std::wstring(first ? L"" : L",") + L"{\"part\":\"" + part + L"\",\"status\":\"" + state +
                L"\",\"name\":\"" + JsonText(entry.name) + L"\",\"detail\":\"" + JsonText(entry.detail) + L"\"}";
        else
            text += std::wstring(part) + L"=" + state + L" " + entry.name +
                (entry.detail.empty() ? L"" : L" (" + entry.detail + L")") + L"\n";
        first = false;
    }
    WriteText(out, text + (!args.jsonOutput ? std::wstring(L"result=") + result + L"\n" :
        message.empty() ? L"]}\n" : L"],\"message\":\"" + JsonText(message) + L"\"}\n"));
    if (code != Backup::Code::Ok) fwprintf_s(err, L"Error: %s.\n", result);
    return code == Backup::Code::Ok && !Backup::complete(entries) ? 2 : BackupExitCode(code);
}

static int HandleBackup(const CLIArgs& args, FILE* out, FILE* err)
{
    Backup::Entries entries;
    const auto code = Backup::create(args.filePath, entries);
    return PrintBackupResult(args, code, entries, out, err);
}

static int HandleRestore(const CLIArgs& args, FILE* out, FILE* err)
{
    const bool merging = args.command == CLI_MERGE;
    // An open settings window keeps its values and would write them over the restored settings.
    // The mutex also prevents a new window until this command ends.
    HANDLE window = CreateMutexW(nullptr, FALSE, DIME_SETTINGS_INSTANCE_MUTEX_NAME);
    if (!window || GetLastError() == ERROR_ALREADY_EXISTS)
    {
        if (window) CloseHandle(window);
        WriteText(out, args.jsonOutput ? L"{\"result\":\"settings-open\",\"items\":[]}\n" : L"result=settings-open\n");
        fwprintf_s(err, L"Error: settings-open. Close the DIME settings window or the other restore or merge, then try again.\n");
        return 2;
    }
    Backup::Entries content, entries;
    Backup::Package package;
    auto code = package.open(args.filePath, content);
    const bool opened = code == Backup::Code::Ok;
    if (opened) code = merging ? package.merge(entries) : package.apply(entries);
    // An older backup brings its old model. A failure keeps the restored data usable, and DIME tries again.
    if (opened && code == Backup::Code::Ok) Backup::upgrade();
    CloseHandle(window);
    return PrintBackupResult(args, code, opened ? entries : content, out, err,
        code == Backup::Code::Ok ? (merging ? Backup::mergeText(entries) : Backup::resultText(entries)) :
            (merging ? Backup::mergeErrorText(code, content) : Backup::errorText(code, content)) + Backup::safetyText(entries, false, merging));
}
#else
static int BackupMissing(FILE* err)
{
    fwprintf_s(err, L"Error: this build has no backup and restore.\n");
    return 1;
}
static int HandleBackup(const CLIArgs&, FILE*, FILE* err)  { return BackupMissing(err); }
static int HandleRestore(const CLIArgs&, FILE*, FILE* err) { return BackupMissing(err); }
#endif

// ---------------------------------------------------------------------------
// ParseCLIArgs — public
// ---------------------------------------------------------------------------
bool ParseCLIArgs(_In_ const wchar_t* cmdLine, _Out_ CLIArgs& args, _In_ FILE* err)
{
    ZeroMemory(&args, sizeof(args));
    args.command    = CLI_NONE;
    args.mode       = IME_MODE::IME_MODE_NONE;
    args.hasMode    = FALSE;
    args.jsonOutput = FALSE;
    args.silent     = FALSE;
    args.setCount   = 0;
    args.arrayTable = CLI_TABLE_NONE;

    int    argc = 0;
    LPWSTR* argv = CommandLineToArgvW(cmdLine, &argc);
    if (!argv) return false;

    bool ok = true;
    for (int i = 0; i < argc && ok; i++)
    {
        const wchar_t* arg = argv[i];

        if (_wcsicmp(arg, L"--mode") == 0)
        {
            if (i + 1 >= argc) { fwprintf_s(err, L"Error: --mode requires an argument.\n"); ok = false; break; }
            i++;
            const wchar_t* m = argv[i];
            if      (_wcsicmp(m, L"dayi")     == 0) args.mode = IME_MODE::IME_MODE_DAYI;
            else if (_wcsicmp(m, L"array")    == 0) args.mode = IME_MODE::IME_MODE_ARRAY;
            else if (_wcsicmp(m, L"phonetic") == 0) args.mode = IME_MODE::IME_MODE_PHONETIC;
            else if (_wcsicmp(m, L"generic")  == 0) args.mode = IME_MODE::IME_MODE_GENERIC;
            else if (_wcsicmp(m, L"cangjie")  == 0) args.mode = IME_MODE::IME_MODE_CANGJIE;
            else { fwprintf_s(err, L"Error: unknown mode '%s'.\n", m); ok = false; break; }
            args.hasMode = TRUE;
        }
        else if (_wcsicmp(arg, L"--json")        == 0) args.jsonOutput = TRUE;
        else if (_wcsicmp(arg, L"--silent")      == 0) args.silent     = TRUE;
        else if (_wcsicmp(arg, L"--no-validate") == 0) args.noValidate = TRUE;
        else if (_wcsicmp(arg, L"--list-modes")  == 0) args.command    = CLI_LIST_MODES;
        else if (_wcsicmp(arg, L"--list-keys")   == 0) args.command    = CLI_LIST_KEYS;
        else if (_wcsicmp(arg, L"--help") == 0 || _wcsicmp(arg, L"-h") == 0) args.command = CLI_HELP;
        else if (_wcsicmp(arg, L"--get-all")     == 0) args.command    = CLI_GET_ALL;
        else if (_wcsicmp(arg, L"--reset")       == 0) args.command    = CLI_RESET;
        else if (_wcsicmp(arg, L"--get") == 0)
        {
            if (i + 1 >= argc) { fwprintf_s(err, L"Error: --get requires a key name.\n"); ok = false; break; }
            i++;
            args.command = CLI_GET;
            StringCchCopyW(args.getKey, _countof(args.getKey), argv[i]);
        }
        else if (_wcsicmp(arg, L"--set") == 0)
        {
            if (i + 2 >= argc)
            { fwprintf_s(err, L"Error: --set requires a key and a value.\n"); ok = false; break; }
            if (args.setCount >= CLI_MAX_SET_PAIRS)
            { fwprintf_s(err, L"Error: too many --set pairs (max %d).\n", CLI_MAX_SET_PAIRS); ok = false; break; }
            i++;
            StringCchCopyW(args.setPairs[args.setCount].key,   _countof(args.setPairs[0].key),   argv[i]);
            i++;
            StringCchCopyW(args.setPairs[args.setCount].value, _countof(args.setPairs[0].value), argv[i]);
            args.setCount++;
            args.command = CLI_SET;
        }
        else if (_wcsicmp(arg, L"--import-custom") == 0)
        {
            if (i + 1 >= argc) { fwprintf_s(err, L"Error: --import-custom requires a file path.\n"); ok = false; break; }
            i++;
            args.command = CLI_IMPORT_CUSTOM;
            StringCchCopyW(args.filePath, MAX_PATH, argv[i]);
        }
        else if (_wcsicmp(arg, L"--export-custom") == 0)
        {
            if (i + 1 >= argc) { fwprintf_s(err, L"Error: --export-custom requires a file path.\n"); ok = false; break; }
            i++;
            args.command = CLI_EXPORT_CUSTOM;
            StringCchCopyW(args.filePath, MAX_PATH, argv[i]);
        }
        else if (_wcsicmp(arg, L"--load-main") == 0)
        {
            if (i + 1 >= argc) { fwprintf_s(err, L"Error: --load-main requires a file path.\n"); ok = false; break; }
            i++;
            args.command = CLI_LOAD_MAIN;
            StringCchCopyW(args.filePath, MAX_PATH, argv[i]);
        }
        else if (_wcsicmp(arg, L"--load-phrase") == 0)
        {
            if (i + 1 >= argc) { fwprintf_s(err, L"Error: --load-phrase requires a file path.\n"); ok = false; break; }
            i++;
            args.command = CLI_LOAD_PHRASE;
            StringCchCopyW(args.filePath, MAX_PATH, argv[i]);
        }
        else if (_wcsicmp(arg, L"--backup") == 0 || _wcsicmp(arg, L"--restore") == 0 || _wcsicmp(arg, L"--merge") == 0)
        {
            if (i + 1 >= argc) { fwprintf_s(err, L"Error: %s requires a file path.\n", arg); ok = false; break; }
            if (args.command != CLI_NONE) { fwprintf_s(err, L"Error: %s must be the only command.\n", arg); ok = false; break; }
            i++;
            args.command = _wcsicmp(arg, L"--backup") == 0 ? CLI_BACKUP : _wcsicmp(arg, L"--merge") == 0 ? CLI_MERGE : CLI_RESTORE;
            // A shortened path would name a different file.
            if (!argv[i][0] || FAILED(StringCchCopyW(args.filePath, MAX_PATH, argv[i])))
            { fwprintf_s(err, L"Error: the file path is empty or too long.\n"); ok = false; break; }
        }
        else if (_wcsicmp(arg, L"--load-array") == 0)
        {
            if (i + 2 >= argc)
            { fwprintf_s(err, L"Error: --load-array requires a table name and a file path.\n"); ok = false; break; }
            i++;
            const wchar_t* tbl = argv[i];
            if      (_wcsicmp(tbl, L"sp")      == 0) args.arrayTable = CLI_TABLE_SP;
            else if (_wcsicmp(tbl, L"sc")      == 0) args.arrayTable = CLI_TABLE_SC;
            else if (_wcsicmp(tbl, L"ext-b")   == 0) args.arrayTable = CLI_TABLE_EXT_B;
            else if (_wcsicmp(tbl, L"ext-cd")  == 0) args.arrayTable = CLI_TABLE_EXT_CD;
            else if (_wcsicmp(tbl, L"ext-efg") == 0) args.arrayTable = CLI_TABLE_EXT_EFG;
            else if (_wcsicmp(tbl, L"array40") == 0) args.arrayTable = CLI_TABLE_ARRAY40;
            else if (_wcsicmp(tbl, L"phrase")  == 0) args.arrayTable = CLI_TABLE_PHRASE;
            else { fwprintf_s(err, L"Error: unknown array table '%s'.\n", tbl); ok = false; break; }
            i++;
            args.command = CLI_LOAD_ARRAY;
            StringCchCopyW(args.filePath, MAX_PATH, argv[i]);
        }
        else
        {
            fwprintf_s(err, L"Error: unknown argument '%s'.\n", arg);
            ok = false;
        }
    }

    LocalFree(argv);
    return ok;
}

// ---------------------------------------------------------------------------
// RunCLI — public entry point
// ---------------------------------------------------------------------------
int RunCLI(_In_ const wchar_t* cmdLine, _In_ FILE* out)
{
    FILE* err = stderr;

    CLIArgs args;
    if (!ParseCLIArgs(cmdLine, args, err))
        return 1;

    if (args.command == CLI_NONE)
    {
        fwprintf_s(err, L"Error: no command specified. Use --help for usage.\n");
        return 1;
    }

    // --silent: send output to NUL
    FILE* nullFile = nullptr;
    if (args.silent)
    {
        _wfopen_s(&nullFile, L"NUL", L"w");
        out = nullFile ? nullFile : out;
    }

    if (args.command != CLI_LIST_MODES && args.command != CLI_HELP &&
        args.command != CLI_BACKUP && args.command != CLI_RESTORE && args.command != CLI_MERGE && !args.hasMode)
    {
        fwprintf_s(err, L"Error: --mode is required for this command.\n");
        if (nullFile) fclose(nullFile);
        return 1;
    }

    int rc = 0;
    switch (args.command)
    {
    case CLI_HELP:         rc = HandleHelp(out);                           break;
    case CLI_LIST_MODES:   rc = HandleListModes(args, out);               break;
    case CLI_LIST_KEYS:    rc = HandleListKeys(args, out, err);           break;
    case CLI_GET:          rc = HandleGet(args, out, err);                break;
    case CLI_GET_ALL:      rc = HandleGetAll(args, out, err);             break;
    case CLI_SET:          rc = HandleSet(args, out, err);                break;
    case CLI_RESET:        rc = HandleReset(args, out, err);              break;
    case CLI_IMPORT_CUSTOM:rc = HandleImportCustom(args, out, err);       break;
    case CLI_EXPORT_CUSTOM:rc = HandleExportCustom(args, out, err);       break;
    case CLI_LOAD_MAIN:    rc = HandleLoadMain(args, out, err);           break;
    case CLI_LOAD_PHRASE:  rc = HandleLoadPhrase(args, out, err);         break;
    case CLI_LOAD_ARRAY:   rc = HandleLoadArray(args, out, err);          break;
    case CLI_BACKUP:       rc = HandleBackup(args, out, err);             break;
    case CLI_RESTORE:
    case CLI_MERGE:        rc = HandleRestore(args, out, err);            break;
    default:               rc = 1;                                         break;
    }

    if (nullFile) fclose(nullFile);
    return rc;
}

// ---------------------------------------------------------------------------
// Unit-test shims (only compiled when DIME_UNIT_TESTING is defined)
// ---------------------------------------------------------------------------
#ifdef DIME_UNIT_TESTING
const KeyInfo* CLI_FindKey(const wchar_t* name)            { return FindKey(name); }
bool CLI_KeyApplicableToMode(const KeyInfo* ki, IME_MODE m){ return KeyApplicableToMode(ki, m); }
bool CLI_ParseColorValue(const wchar_t* str, COLORREF& out){ return ParseColorValue(str, out); }
int  CLI_GetKeyCount()                                      { return g_keyCount; }
const KeyInfo* CLI_GetKeyRegistry()                         { return g_keyRegistry; }
#endif
