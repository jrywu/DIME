// SettingsPageLayout.h — Declarative layout tree for DIMESettings
//
// Defines WHAT goes WHERE (like .rc for dialogs).
// The renderer walks this tree generically.
// Adding a setting = adding data here, not modifying C++ render code.

#pragma once

#include <windows.h>
#include "SettingsController.h"

// IME mode bitmask for control visibility
static const int SM_MODE_DAYI     = 0x1;
static const int SM_MODE_ARRAY    = 0x2;
static const int SM_MODE_PHONETIC = 0x4;
static const int SM_MODE_GENERIC  = 0x8;
static const int SM_MODE_CANGJIE  = 0x10;
static const int SM_MODE_ALL      = 0x1F;
static const int SM_MODE_NON_ARRAY = SM_MODE_DAYI | SM_MODE_PHONETIC | SM_MODE_GENERIC | SM_MODE_CANGJIE;
// 行列 always uses 5 keys, and a 注音 syllable has its own rule.
static const int SM_MODE_MAX_CODES = SM_MODE_DAYI | SM_MODE_GENERIC | SM_MODE_CANGJIE;

// ============================================================================
// Row type — how the renderer draws this row
// ============================================================================
enum class RowType {
    Toggle,       // label+desc (left) | "開啟"/"關閉" + toggle (right) | full-row click
    ComboBox,     // label+desc (left) | combo dropdown (right, fixed width)
    Edit,         // label+desc (left) | edit box (right, fixed width)
    ColorGrid,    // 3xN grid of color swatches inside expandable section
    Clickable,    // label+desc (left) | [button] (right) | button triggers action
    Button,       // label+desc (left) | [button] (right) | action row
    RichEditor,       // full-width multi-line rich-text editor (takes most of card height)
    CandidatePreview, // candidate + notify window preview (dynamic height based on font)
};

// ============================================================================
// Row action — what happens when the row or its control is activated
// ============================================================================
enum class RowAction {
    None,
    ToggleValue,       // Click toggles the snapshot boolean
    OpenFontDialog,    // [變更字型] button opens ChooseFontW
    OpenColorDialog,   // Click swatch opens ChooseColorW
    ExpandSection,     // ∨ — expand/collapse children in-place
    NavigateToCard,    // > — push sub-page (breadcrumb navigation)
    LoadTable,         // [載入] button opens file dialog to load .cin table
    SaveCustomTable,   // [儲存] button saves custom table from RichEdit
    ExportCustomTable, // [匯出] button exports custom table
    ImportCustomTable, // [匯入] button imports custom table
    ResetDefaults,     // [還原預設值] resets appearance to defaults
    BackupProfile,     // [備份] writes a .limedb file
    MergeProfile,      // [合併] adds a .limedb file to the present data
    RestoreProfile,    // [還原] restores a .limedb file
};

// ============================================================================
// Layout row — one row in the settings UI
// ============================================================================
struct LayoutRow {
    SettingsControlId id;           // Maps to ControlDef for label/desc/keyName/visibility
    RowType type;                   // How to render
    RowAction action;               // What happens on click/activate
    SettingsControlId expandParent; // CTRL_NONE = always visible
                                    // Otherwise: hidden until parent is expanded
    COLORREF iconColor;             // Fallback icon color (0 = use iconGlyph or no icon)
    const wchar_t* label;           // Primary display text
    const wchar_t* description;     // Secondary text (nullable)
    int visibleModes;               // Bitmask: SM_MODE_DAYI | SM_MODE_ARRAY etc.
    bool cardBreakBefore;           // true = start a new card before this row (default false)
    wchar_t iconGlyph;              // Segoe MDL2 Assets codepoint (0 = use iconColor fallback)
};

// ============================================================================
// Layout card — a group of rows, can be navigable (>) or expandable (∨)
// ============================================================================
struct LayoutCard {
    const wchar_t* title;           // Card header / category name
    const wchar_t* description;     // Brief description (shown in Level 1 row)
    RowAction action;               // NavigateToCard (>) or ExpandSection (∨)
    const LayoutRow* rows;          // Child rows (shown in sub-page or expanded in-place)
    int rowCount;                   // Number of child rows
    COLORREF iconColor;             // Fallback icon color (0 = use iconGlyph)
    wchar_t iconGlyph;              // Segoe MDL2 Assets codepoint (0 = use iconColor fallback)
    bool defaultExpanded;           // ExpandSection: true = start expanded
};

// ============================================================================
// Page types
// ============================================================================

// Get the IME mode settings page layout (Level 1 cards for a specific IME)
const LayoutCard* GetIMEPageLayout(int* count);

// Get the 載入碼表 page layout
const LayoutCard* GetLoadTablePageLayout(int* count);

// Get the 備份與還原 page layout. It is empty in a build without DIME_BACKUP.
const LayoutCard* GetBackupPageLayout(int* count);

// The first sidebar indexes are the IME pages. A separator follows them.
static const int SIDEBAR_IME_COUNT = 5;

// Sidebar indexes of the pages that do not belong to one IME
static const int SIDEBAR_LOAD_TABLE = 6;
static const int SIDEBAR_BACKUP = 7;

// Get the page of a sidebar index from SIDEBAR_LOAD_TABLE
inline const LayoutCard* GetCommonPageLayout(int sidebarIndex, int* count) {
    return sidebarIndex == SIDEBAR_BACKUP ? GetBackupPageLayout(count) : GetLoadTablePageLayout(count);
}

// Get the number of sidebar items (5 IME modes + separator + 載入碼表 + 備份與還原)
struct SidebarItemDef;  // forward decl
const SidebarItemDef* GetSidebarItems(int* count);

// Visibility check — replaces SettingsModel::IsControlVisible
inline bool IsRowVisible(const LayoutRow& row, int modeBitmask) {
    return (row.visibleModes & modeBitmask) != 0;
}

// The row belongs to this IME and its option applies to the current settings.
inline bool IsRowShown(const LayoutRow& row, int modeBitmask, const SettingsSnapshot& s) {
    // 行列 30 always shows the characters while the user types.
    if (row.id == CTRL_AUTO_COMPOSE && modeBitmask == SM_MODE_ARRAY &&
        static_cast<ARRAY_SCOPE>(s.arrayScope) != ARRAY_SCOPE::ARRAY40_BIG5) return false;
    return IsRowVisible(row, modeBitmask) && SettingsModel::OptionApplies(row.id, s);
}

// A card with no shown row is hidden.
inline bool IsCardShown(const LayoutCard& card, int modeBitmask, const SettingsSnapshot& s) {
    for (int r = 0; r < card.rowCount; r++)
        if (IsRowShown(card.rows[r], modeBitmask, s)) return true;
    return card.rowCount == 0;
}
