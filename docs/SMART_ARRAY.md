# Array 30 short codes and symbols in Smart Selection

**Status** — All 714 tests passed in the x64 Release build.

## Goal

In Smart Selection (智慧選字), show the candidate list for Array 30 short codes and symbol groups. Let the user select an entry and continue composing the same sentence. Keep that choice fixed when the engine recalculates neighboring words.

Keep the ordinary smart candidate list hidden until the user presses ↓. Preserve manual selection (手動選字), contextual preselection (聯想預選), Array 40, and the other input methods.

## Reproduction before the fix

The Windows VM test used Array 30, the standard short-code table, and a fresh WPF editor. In manual mode, the digit selected the expected character. In smart mode, the digit left the input code on screen. Enter then converted the ordinary code.

| Keys | Manual selection | Previous smart display after the digit | Previous result after Enter | Required smart result before Enter |
|---|---|---|---|---|
| `a2` | 到 | `1-` | 一 | 到 |
| `a0` | 要 | `1-` | 一 | 要 |
| `aa2` | 元 | `1-1-` | 二 | 元 |
| `aa7` | 次 | `1-1-` | 二 | 次 |

The last column shows text that remains editable in the composition. The VM tests also confirmed the first entries in the standard `w1` and `hg0` groups.

## Input rules

| Input | Candidate list | Action |
|---|---|---|
| One or two Array 30 roots with valid short codes | Show the matching row from the active short-code table. | A selection digit or click inserts the chosen entry into the composition. |
| Another valid root | Replace the row after the second root. Hide it after the third. | Continue the original code. Do not accept the highlighted shortcut. |
| `w` + digit or `hg` + digit | Replace any short-code row with the symbol or radical group. | The first digit completes the group code. A subsequent selection chooses an entry. |
| Ordinary code followed by Space | Use the existing smart conversion path. | Look up the complete code. Do not accept a short-code slot merely because the list is visible. |
| ↓ on an existing smart unit | Show the existing correction menu. | Edit the target unit or phrase. Do not insert a second copy. |

### Digit priority

1. If the user has opened a symbol group or a correction menu, apply its existing selection rules.
2. While the user enters roots, check the existing Array escape rules before interpreting a digit as a short-code slot.
3. For a short-code row, preserve the table positions `1 2 3 4 5 6 7 8 9 0`. Digit `0` selects slot ten.
4. If no special rule applies, continue normal key processing. Preserve the existing numeric keypad setting and modifier rules.

For example, `w1` opens a symbol group even though slot 1 of the `w` row contains 女. The first two entries in the standard `w1` group are ， and 、. The standard `hg0` group starts with ⼀ (U+2F00). Check the active table and character filter before showing a group.

The symbol ⎔ (U+2394) marks an empty slot in [Array-shortcode.cin](../installer/Array-shortcode.cin). Never insert it, learn it, or move later entries to fill the gap. In the `aa` row, slots 4 through 6 are empty. Slot 7 must still select 次. Suppress a row with no selectable entries, such as the standard `hg` row. Keep the prefix available for the next digit.

## Implementation

### 1. Separate the list from automatic composition

[KeyHandler.cpp](../src/KeyHandler.cpp) skips incremental lookup when `PreselectCandidate == 2`. [CompositionProcessorEngine.cpp](../src/CompositionProcessorEngine.cpp) currently reads Array short codes during incremental lookup. This explains the missing digit assignments.

Request only the Array 30 short-code row while the user enters one or two valid roots. Reuse the active table and its existing fallback. Exclude wildcard, phrase, and completed symbol queries. Preserve four-code automatic input and special-code checks.

Keep “Compose while typing” (打字時同步組字) and “Show associated phrases” (提示聯想字詞) disabled in smart mode. The lists work independently of the saved `AutoCompose` value. Do not add a setting or change any INI value.

### 2. Identify what the list selects

Keep the list purpose explicit. The short-code row and symbol group select **new input**. The ↓ menu corrects **existing input**. Visibility alone cannot distinguish them.

- Preserve the escape check in [KeyProcesser.cpp](../src/KeyProcesser.cpp). A visible short-code row must not block `IsEscapeInputChar`.
- Dispatch digit and mouse selections by list purpose before the generic conversion path in [CandidateHandler.cpp](../src/CandidateHandler.cpp). With a nonempty buffer, that path can call `_smart.choose()` or `_CommitSmart()`. Neither operation inserts a new shortcut.
- Clear the list purpose when the code changes, the list closes, or the composition ends. Ignore a delayed selection from an obsolete list.

### 3. Insert and lock the selected entry

1. Validate the selected slot. Copy its text before clearing the candidate list.
2. Create one `Smart::Unit` for the selection. Set `initial` and `selected` consistently with its stored candidates. Set `locked = true`.
3. Use [Smart::Buffer::append](../src/SmartBuffer.h) at the current insertion point. Preserve the text on both sides. Never replace the preceding unit.
4. Clear only the pending code and its list. Keep the current composition active.
5. Run [Smart::reconsider](../src/SmartSelection.h) and render the updated composition. Keep the selected value fixed. Permit changes to unlocked neighbors when the language model supports them.
6. Resume ordinary smart input. Apply the existing buffer limit and commit rules. Do not open the associated phrase list.

Keep the candidate slot number separate from the index in the stored unit. A compacted candidate vector can have different indexes from the original ten-slot row.

### 4. Distinguish context from learning

The existing graph restricts a locked unit to its selected value. That value can still affect the scores of neighboring words. A symbol without a matching language-model entry must remain visible and unchanged. Do not assume that every symbol provides useful bigram evidence.

**Approved learning policy.** After a successful commit, learn word and bigram frequencies from deliberate short-code selections. Never change the original digit assignments or candidate order. Do not store a shortcut as a correction to a full input code.

Identify symbol selections by their input group, including radicals and characters such as 兛 selected from `w6`. Exclude them from persistent word and bigram learning. Keep them locked in the active composition. Preserve the existing restrictions for protected fields and read-only databases. No database schema change is required.

## Acceptance tests

Use the same tables and settings to compare builds.

| Case | Expected result |
|---|---|
| Replay the four reproduction cases | Each digit selects the expected character. The application receives no final commit until the user commits the composition. |
| Enter `a`, `aa`, then a third valid root. Press Backspace. | The row changes, disappears, then returns for `aa`. No character is inserted automatically. |
| Select an empty slot, then test `aa7` in a fresh sequence | No placeholder enters the composition. Earlier text survives. Slot 7 still selects 次. |
| Type `w1` and `hg0` with the standard tables and a compatible scope | The group opens. The prefix digit does not select a shortcut. Selecting an entry keeps the sentence editable. |
| Select a shortcut after existing text and in the middle of a sentence | Insert exactly one unit at the caret. Preserve both neighboring units and any earlier locks. |
| Use a fixed test dictionary where a selected character changes the best adjacent word | Recalculate the unlocked neighbor. Verify that a higher score cannot replace the selected character. Repeat after more input and Backspace. |
| Open ↓ after a selection, then correct it explicitly | The correction applies to the target unit. No duplicate character appears. |
| Commit, cancel, or switch to English | Preserve the existing smart commit and cancellation rules. Shift and Ctrl+Space commit completed units once. |
| Compare saved `AutoCompose` values 0 and 1 | Smart short codes work in both cases. Switching back restores the previous behavior and settings. |
| Test normal Space conversion, wildcard lookup, phrase input, and four-code automatic input | Each follows its existing path. Short-code hints never force a selection. |
| Compare manual selection, contextual preselection, Array 40, Dayi, Phonetic, and custom input | Existing key assignments, list visibility, and output remain unchanged. |

## VM results

The WPF editor confirmed all four reproduction cases. With horizontal candidates, Space hid the list and converted a to 一 and aa to 二. The third root hid the row. Backspace restored it. The sequence a2w11aa7 produced 到，次. Inserting aa7 between 到 and 元 produced 到次元. Pressing ↓ and then 1 after a2 changed 到 to 一.

Both layouts accepted a simulated mouse click on the first entry. Typing aa7 next produced 一次. The empty slot in a2aa4 left 到 intact. The horizontal test used AutoCompose = 1. The vertical test used AutoCompose = 0. Each test restored the original settings.

The automated tests cover slot positions, insertion, learning restrictions, and independent counts for different bigrams. The VM checks did not cover all wildcard and four-code paths. In Notepad, the sequence a2aa2aa7a0 produced 到元次要. After three left arrows, ↓ opened the correction list. Esc closed the list. Enter committed the original text.

In the WPF editor, both candidate layouts followed the caret at the first, middle, and last characters. The horizontal list also followed the caret after 天 in the phonetic composition 天氣天氣.

## 2026-12-22 Rust 第 4 階段跨程式複測

Excel 儲存格內的更正清單有時停在儲存格右緣。其餘五個輸入位置的清單均隨游標移動。六個位置的四組簡碼都能選出預期的字。

測試使用以 `3a40d54` 為基礎的工作副本、x64 Release、`DimeRustSession=true`、行列 30 和智慧選字。測試 DLL 的 SHA-256 為 `50CA351A36901B8465AF2968C22AD36C252527A280E6930801AEF9DDC7A5699D`。橫排使用 `AutoCompose=1`，直排使用 `AutoCompose=0`。

| 輸入位置 | `a2 / a0 / aa2 / aa7` | 更正清單定位及觀察結果 |
|---|---|---|
| Windows 記事本 | 到、要、元、次 | 兩種排列均跟隨游標。按 Esc 關閉清單，再按 Enter，只輸入一次「到元次要」。 |
| Notepad++ | 到、要、元、次 | 兩種排列均跟隨游標。組字時部分字形顯示為方框，切換至英數模式後確認上字結果。 |
| 7-Zip 網址列 | 到、要、元、次 | 兩種排列均跟隨游標。用 Ctrl+Space 測試上字，未執行網址列內容。 |
| LibreOffice Writer | 到、要、元、次 | 兩種排列的清單均隨更正位置移動。 |
| Excel 365 儲存格 | 到、要、元、次 | 部分測試中清單未跟隨游標。詳見下方重現步驟。 |
| Excel 365 資料編輯列 | 到、要、元、次 | 兩種排列均跟隨游標。停用 Excel 自動完成並逐次改用空白儲存格後，16 次讀回的值均符合預期。 |

另測第三碼隱藏清單、Backspace 恢復清單、空白欄位、滑鼠選字、`w1`、`hg0`、句中插入及更正。記事本另測萬用字元、詞組、手動選字、聯想預選及行列 40。行列 30 Big5 開啟四碼自動上字後，`aaax` 輸入「貳」，再按一次空白鍵仍為「貳」。本次未在每個程式逐一比較大易、注音及自建輸入法。

### Excel 儲存格內的更正清單

1. 將 A 欄欄寬設為 28。在空白的 A1 按 F2。
2. 輸入 `a2aa2aa7a0`，確認組字區顯示「到元次要」。
3. 按 ↓，記錄清單左緣的位置。按 Esc 關閉清單，再按 ←。逐字重複，直到反白「到」。
4. 將欄寬改為 12，再測兩種排列。

欄寬為 28 時，橫排清單在四個位置的 X 座標均為 226。直排依序為 88、73、58、43。欄寬為 12 時，兩種排列均固定在 114。資料編輯列的兩種排列均依序為 291、276、261、246。數值單位為測試畫面的像素。各次均能正確輸入「到元次要」。用 `3a40d54` 的 C++ 參考版重測儲存格，兩種欄寬、兩種排列及四個更正位置的 16 組座標全部相同。參考版已有此定位問題。

### 自動測試及參考畫面

x64 Release 的 715 項測試全部通過，測試名稱與第 4 階段的清單一致，未見跳過測試的紀錄。WPF 編輯器交叉測試橫排、直排及兩種 `AutoCompose` 設定，每組記錄 22 個狀態。

跨程式測試後，四張更正清單畫面中的「一次」與「到元」順序和參考版不同。還原測試前的 `Phrase.db` 後，重測的 88 張畫面與 C++ 參考版逐位元組相同，文字與游標紀錄也一致。
