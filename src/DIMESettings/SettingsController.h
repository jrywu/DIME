// SettingsController.h — Data binding layer for the modernized settings UI
//
// This header defines:
//   - SettingsControlId: logical control identifiers (the binding key)
//   - SidebarItemDef: sidebar items
//   - SettingsSnapshot: flat struct bridging CConfig ↔ UI
//   - SettingsModel: pure functions for binding, hitTest, scroll
//
// Layout (labels, descriptions, visibility, icons) lives in SettingsPageLayout.h.
// No HWND, no GDI, no Win32 messages. Fully unit-testable.

#pragma once

#include <windows.h>
#include <string>
#include <vector>
#include "SettingsKeys.h"
#include "..\BaseStructure.h"

class CCompositionProcessorEngine;

// ============================================================================
// Logical control IDs (not Win32 control IDs)
// ============================================================================
enum SettingsControlId {
    CTRL_NONE = 0,
    CTRL_FONT_NAME = 1,
    CTRL_FONT_SIZE,
    CTRL_FONT_CHOOSE,
    CTRL_COLOR_MODE,
    CTRL_COLOR_FR,
    CTRL_COLOR_SEFR,
    CTRL_COLOR_BG,
    CTRL_COLOR_PHRASE,
    CTRL_COLOR_NU,
    CTRL_COLOR_SEBG,
    CTRL_SHOW_NOTIFY,
    CTRL_RESTORE_DEFAULT,

    CTRL_ARRAY_SCOPE,
    CTRL_CHARSET_SCOPE,
    CTRL_NUMERIC_PAD,
    CTRL_SHIFT_ENGLISH_DIGIT_MODE,
    CTRL_SHIFT_ENGLISH_PUNCTUATION_MODE,
    CTRL_PHONETIC_KB,
    CTRL_MAX_CODES,

    CTRL_ARROW_KEY_SW_PAGES,
    CTRL_SPACE_AS_PAGEDOWN,
    CTRL_SPACE_AS_FIRST_CAND,
    CTRL_AUTO_COMPOSE,
    CTRL_CLEAR_ON_BEEP,
    CTRL_MAKE_PHRASE,
    CTRL_SMART_BUFFER,
    CTRL_PHONETIC_PUNCTUATION,
    CTRL_PRESELECT_CANDIDATE,
    CTRL_HORIZONTAL_CANDIDATE,
    CTRL_CUSTOM_TABLE_PRIORITY,

    CTRL_DO_BEEP,
    CTRL_DO_BEEP_NOTIFY,
    CTRL_DO_BEEP_CANDI,

    CTRL_IME_SHIFT_MODE,
    CTRL_DOUBLE_SINGLE_BYTE,
    CTRL_KEYBOARD_OPEN_CLOSE,
    CTRL_OUTPUT_CHT_CHS,
    CTRL_REVERSE_CONVERSION,

    CTRL_DAYI_ARTICLE,
    CTRL_DAYI_TWO_CODE,
    CTRL_DAYI_LIVE_LIST,
    CTRL_EMOJI_CANDIDATE,
    CTRL_ARRAY_FORCE_SP,
    CTRL_ARRAY_NOTIFY_SP,
    CTRL_ARRAY_SINGLE_QUOTE,
    CTRL_ARRAY_AUTO_COMMIT,
    CTRL_FULL_CODE_AUTO_COMMIT,
    CTRL_GENERIC_TABLE,
    CTRL_BIG5_FILTER,

    // Composite / special controls
    CTRL_COLOR_GRID,           // 3x2 color swatch grid (expandable child of CTRL_COLOR_MODE)
    CTRL_CANDIDATE_PREVIEW,    // candidate + notify window preview (RowType::CandidatePreview)

    CTRL_COUNT,

    // ── 自建詞庫 page controls ──────────────────────────────────────────────
    CTRL_CUSTOM_TABLE_EDITOR  = 200,   // RichEdit area (RowType::RichEditor)
    CTRL_CUSTOM_TABLE_SAVE    = 201,   // [儲存] button
    CTRL_CUSTOM_TABLE_EXPORT  = 202,   // [匯出] button
    CTRL_CUSTOM_TABLE_IMPORT  = 203,   // [匯入] button

    // ── 載入碼表 page controls ──────────────────────────────────────────────
    CTRL_LOAD_DAYI_MAIN       = 300,
    CTRL_LOAD_ARRAY_MAIN      = 301,
    CTRL_LOAD_ARRAY_EXPAND    = 302,   // expandable group header
    CTRL_LOAD_ARRAY_SP        = 303,
    CTRL_LOAD_ARRAY_SC        = 304,
    CTRL_LOAD_ARRAY_EXT_B     = 305,
    CTRL_LOAD_ARRAY_EXT_CD    = 306,
    CTRL_LOAD_ARRAY_EXT_E_TO_J   = 307,
    CTRL_LOAD_ARRAY40         = 308,
    CTRL_LOAD_ARRAY_PHRASE    = 309,
    CTRL_LOAD_PHONETIC_MAIN   = 310,
    CTRL_LOAD_GENERIC_MAIN    = 311,
    CTRL_LOAD_ASSOC_PHRASE    = 312,
    CTRL_LOAD_CANGJIE_MAIN    = 313,

    // ── 備份與還原 page controls ────────────────────────────────────────────
    CTRL_BACKUP               = 400,
    CTRL_RESTORE              = 401,
    CTRL_MERGE                = 402,
};

// ============================================================================
// Sidebar item definition
// ============================================================================
struct SidebarItemDef {
    const wchar_t* label;
    int iconResourceId;   // Icon resource ID (IDI_xxx), 0 = use iconGlyph, -1 = separator
    wchar_t iconGlyph;    // Segoe MDL2 Assets codepoint (0 = no icon)
};

// ============================================================================
// Settings snapshot — flat struct mirroring CConfig 1:1
// ============================================================================
struct SettingsSnapshot {
    UINT fontSize;
    UINT fontWeight;
    BOOL fontItalic;
    wchar_t fontFaceName[LF_FACESIZE];
    int colorMode;  // IME_COLOR_MODE as int
    COLORREF itemColor, phraseColor, numberColor;
    COLORREF itemBGColor, selectedColor, selectedBGColor;
    BOOL autoCompose;
    BOOL clearOnBeep;
    BOOL doBeep;
    BOOL doBeepNotify;
    BOOL doBeepOnCandi;
    BOOL makePhrase;
    int smartBufferMode;
    BOOL phoneticPunctuation;
    int preselectCandidate;
    BOOL horizontalCandidate;
    BOOL customTablePriority;
    BOOL arrowKeySWPages;
    BOOL spaceAsPageDown;
    BOOL spaceAsFirstCandSelkey;
    BOOL showNotifyDesktop;
    BOOL arrayNotifySP;
    BOOL arrayForceSP;
    BOOL arraySingleQuoteCustomPhrase;
    BOOL arrayAutoCommit;
    BOOL fullCodeAutoCommit;
    wchar_t genericTable[64];   // 自建輸入法選用的詞庫碼表。空字串表示 Generic.cin。
    BOOL dayiArticleMode;
    BOOL emojiCandidate;
    BOOL dayiTwoCode;
    BOOL dayiTwoCodeLiveList;
    BOOL doHanConvert;
    BOOL activatedKeyboardMode;
    int charsetScope;
    UINT maxCodes;
    int arrayScope;       // ARRAY_SCOPE as int
    int numericPad;       // NUMERIC_PAD as int
    int phoneticKeyboardLayout;  // PHONETIC_KEYBOARD_LAYOUT as int
    int imeShiftMode;     // IME_SHIFT_MODE as int
    int doubleSingleByteMode;    // DOUBLE_SINGLE_BYTE_MODE as int
    int shiftEnglishDigitMode;   // IME_SHIFT_ENGLISH_DIGIT_MODE as int
    int shiftEnglishPunctuationMode;
    int reverseConversionIndex;
};

// ============================================================================
// SettingsModel — pure functions, no HWND
// ============================================================================
class SettingsModel {
public:
    // --- IME mode bitmask (pure function) ---
    static int  GetModeBitmask(IME_MODE mode);

    // --- Sidebar hitTest (pure function) ---
    static int SidebarHitTest(int y, int itemHeight, int itemCount);

    // --- Scroll computation (pure functions) ---
    static int ComputeScrollRange(int contentHeight, int viewportHeight);
    static int ClampScrollPos(int pos, int maxScroll);

    // --- IME mode string conversion (pure functions) ---
    static const wchar_t* ImeModeToString(IME_MODE mode);
    static IME_MODE StringToImeMode(const wchar_t* str);

    // --- Settings snapshot (CConfig bridge) ---
    static SettingsSnapshot LoadFromConfig();
    static void ApplyToConfig(const SettingsSnapshot& snap);

    // --- Does the option have an effect with the current settings? ---
    // The settings page hides an option that does not apply. Add new rules here.
    // Rows of another IME are already excluded by LayoutRow::visibleModes.
    static bool OptionApplies(SettingsControlId id, const SettingsSnapshot& s);

    // --- Toggle dispatch (maps control ID → snapshot field) ---
    static void SyncToggleToSnapshot(SettingsSnapshot& s, SettingsControlId id, bool isOn);

    // --- Custom table line validation (pure logic, no HWND) ---
    // Matches CConfig::ValidateCustomTableLines 3-level checking exactly:
    //   Level 1: Format (regex: key + whitespace + value)
    //   Level 2: Key too long
    //   Level 3: Invalid char(s) in key — may report MULTIPLE errors per line
    enum class LineError { None, Format, KeyTooLong, InvalidChar };
    struct LineErrorEntry {
        LineError error;
        int errorStart;  // char offset within line
        int errorLen;     // chars to highlight
    };
    struct LineValidation {
        bool valid;
        std::vector<LineErrorEntry> errors;  // empty = valid line
    };
    static LineValidation ValidateLine(const wchar_t* line, int len, IME_MODE mode, UINT maxCodes,
        CCompositionProcessorEngine* pEngine = nullptr);

    // --- Composition engine lifecycle (for custom table validation) ---
    static CCompositionProcessorEngine* CreateEngine(IME_MODE mode);
    static void DestroyEngine(CCompositionProcessorEngine*& pEngine);

    // --- Custom table file paths ---
    static bool SaveCustomTable(IME_MODE mode, LPCWSTR text, size_t length, size_t* uncheckedComments = nullptr);
    // Complete or undo a save of a custom table that was interrupted.
    static void RecoverCustomTables();
    static void GetCustomTableTxtPath(IME_MODE mode, WCHAR* out, DWORD cch);
    static void GetCustomTableCINPath(IME_MODE mode, WCHAR* out, DWORD cch);

    // --- Encoding-aware text loader (issue #130) ---
    // Reads a text file from disk and decodes it to UTF-16LE in a freshly
    // allocated buffer. Detection order: UTF-16LE/BE BOM → UTF-8 BOM →
    // UTF-8 sniff (MultiByteToWideChar with MB_ERR_INVALID_CHARS) → CP_ACP
    // fallback (CP950/Big5 on zh-TW Windows). BOM is stripped from the
    // returned buffer. Caller frees with delete[]. *outLen receives wchar
    // count (excluding NUL terminator). Returns nullptr on failure.
    static LPWSTR LoadTextFileAsUtf16(LPCWSTR path, size_t* outLen);

    // --- Sidebar index ↔ IME mode ---
    static IME_MODE IndexToMode(int index);
    static int ModeToIndex(IME_MODE mode);

    // --- Combo selection → snapshot field mapping ---
    static void SyncComboToSnapshot(SettingsSnapshot& s, SettingsControlId id, int sel);

    // --- CTRL_MAX_CODES text → snapshot ---
    static bool ParseMaxCodes(const wchar_t* text, UINT& outVal);

    // --- Load table control ID → CIN file suffix ---
    static const wchar_t* GetLoadTableSuffix(SettingsControlId id);

    // --- 自建輸入法的碼表 ---
    struct TableChoice { std::wstring table, label; };
    // 已有專屬輸入法的碼表不列入自建輸入法的選項。code 是輸入法的代號。
    static bool HasOwnInputMethod(const std::wstring& code);
    // 第一項是使用者的 Generic.cin，table 是空字串。其他項目是詞庫中有資料列的碼表。
    // 選用的碼表不在詞庫中時，也列在最後，並註明原因。readable 是 false 表示無法讀取詞庫。
    static std::vector<TableChoice> GenericTables(const std::wstring& chosen, bool* readable = nullptr);
    // 選用碼表後，組字區最大長度至少等於最長的字碼。不縮短使用者設定的長度。
    static UINT MaxCodesFor(UINT maxCodes, UINT tableMaxCodeLength);

    // --- 滿碼自動上字 (issue #161) ---
    // 回傳碼表檔的最長字碼。big5 為 true 時，只計算 Big5 篩選後留下的列，與輸入法相同。找不到檔案或沒有 %chardef 區段時回傳 0。
    static UINT TableMaxCodeLength(LPCWSTR path, bool big5 = false);
    // 回傳自建輸入法主碼表的最長字碼。碼表檔沒有變更時沿用上次的結果。
    static UINT GenericTableMaxCodeLength(bool big5);
    // 組字區最大長度小於碼表的最長字碼時，寫入提示文字並回傳 true。
    static bool FullCodeHint(UINT maxCodes, UINT tableMaxCodeLength, _Out_writes_(count) wchar_t* text, size_t count);
};
