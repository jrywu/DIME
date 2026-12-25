# Dayi 二碼模式 in DIME

`LIME_CORE_DAYI2.md` in lime-core defines the behavior. This document describes how DIME and lime-core supply it.

## 1. Scope of the first version

- 二碼模式 is a setting of Dayi. The default is off.
- Not in this version: the repair of a missed key, the list of similar codes, and LIME.
- The mode needs the Rust core. The C++ core build does not show the setting and keeps the mode off. So there is no second implementation.

## 2. Core

| File | Work |
|---|---|
| `src/dayi.rs` | Lookup by `code3r`. Each character appears one time, at the position of its first row. |
| `src/dayi2.rs` | The fixed marks, the two-key code of a row, and the key rules. One function receives the state and the key, and returns the action. |
| `src/session.rs` | Deletion at the cursor, a cursor before the first character, and the phrase boundary. |
| `src/selection.rs` | A phrase does not cross a boundary. DIME asks for the fixed order, so the characters of a two-key unit keep the order of the table. |

New flags select these changes. Without the flags, 智慧選字 gives the same results as before.

## 3. States

| State | Values |
|---|---|
| Text | Empty, or one or more characters |
| Open code | None, or the first key |
| List | Visible or hidden |
| 即時選字 | On (default) or off |

## 4. Host

| Part | Work |
|---|---|
| `Config`, settings page, CLI | `DayiTwoCode` (default 0) and `DayiTwoCodeLiveList` (default 1). `OptionApplies()` hides the options that have no effect. |
| `CDayiTwoCode` in `DayiTwoCode.cpp` | Finds the candidates of a code. It reads the table `dayi` in `lime.db`. If the process cannot use this table, it keeps the rows of the Windows file in memory. It reads the symbols of `=` from the Windows file. |
| `CDIME` methods in `DayiTwoCode.cpp` | Get the action of a key from the core and do it. The text uses the buffer, the scoring, the learning, and the send path of 智慧選字. |
| `KeyEventSink.cpp` | One branch before the rules of the full-code mode. |

The mode reads the settings before the first key of a text. A change of the setting has no effect on a text that is not sent.

## 5. Decisions of the host

- The mode never reads a `Dayi.cin`. Characters that exist only in that file are not available.
- The candidates have the learning keys `#e/` and the two-key code. The learned choices of the full-code mode stay separate. A selected phrase is for all modes. See section 6.
- A selection does not move the insertion point. A selected phrase of two or more characters gets a phrase boundary on each side. A phrase that starts the text gets no boundary. The same rule applies to an emoji.
- The list starts on its first page after each change of the text or the cursor.
- A mark has no list. So the ten single keys give their marks when the character at the cursor is a mark.
- Shift+Space adds a blank. Windows sends it as a preserved key, so it does not go through the rules of `KeyEventSink.cpp`. With an open code, it gives only a sound. A list that Down opened ignores it.
- The operators of the keypad are text. They are not codes and not selection keys.
- `_DecideTwoKey` gives the core only the number of words of the page for a mark key, so a mark key does not select an emoji. See [EMOJI_CANDIDATES.md](EMOJI_CANDIDATES.md).
- Page Up and Page Down change the page. They do not open a hidden list.
- The game mode uses full codes, because it has no text that the user can edit.
- The Big5 setting of Dayi also applies to this mode.
- A password field gets the keys, in all input methods. DIME converts nothing, shows nothing, and learns nothing. See `_IsPasswordField` in `KeyHandler.cpp`. Shift+Space also goes to the application. The check finds a Win32 password field by its real class or its password character, because WinForms, Delphi and VB6 use their own class names. If the application refuses the check, DIME converts. The private window of a browser gives the input scope `IS_PRIVATE` for all fields. There, DIME converts and learns nothing. The password field of Edge also has this scope, but its context sets `GUID_COMPARTMENT_KEYBOARD_DISABLED` and `GUID_COMPARTMENT_EMPTYCONTEXT`. DIME uses the scope and these flags together.
- The visible list does not hold the mouse. The first click outside the list goes to the application.
- A click ends the text before the application gets the click, also when no list is visible. A click in the text removes only the open code, and the application moves the insertion point. See `_ClickHook` and `CClickEditSession` in `EndComposition.cpp`. In a page of Edge, a click in the text also ends the text, because Edge ends it.
- A key that can move the focus ends the text before the application gets the key. These keys are the keys with Ctrl or Alt, Tab, and the function keys, but only if DIME does not use them. See `_EndTextBeforeKey`. TSF does not give DIME the keys with Alt, or F10. A keyboard hook gets them, see `_AltKeyHook`.
- Edge needs these two rules. On a click in a page, Edge keeps the visible text and ignores the later writes of DIME. When the focus moves to the address bar, Edge deletes the open text. See [tsf_text_store.cc](https://chromium.googlesource.com/chromium/src/+/main/ui/base/ime/win/tsf_text_store.cc). A tap on Alt alone does not end the text through DIME. Edge then moves the focus to a button and keeps the text. A test in Edge 159 confirms this.
- Known limits in a browser:
  - DIME cannot see a focus change by a script of the page before Edge ends the text. A touch or a pen can also give no mouse event. In these cases, Edge can keep the open code or delete the open text.
  - A browser game in an InPrivate or Incognito window possibly gets no Chinese. From the source of Chromium, a page without a text field gives the same signals there as a password field: the scope `IS_PRIVATE` and a disabled, empty context. DIME then gives the keys to the page without conversion. No text is lost.
- An event outside DIME can end the text: a click outside the text, a change to a different application, a change of the width, the settings window, or the application. The converted text stays, and DIME removes only the open code. See `_KeepSmartText` in `EndComposition.cpp`. 智慧選字 has the same rule. DIME writes nothing if the document is read-only, or if the application changed the text. In these two cases, an open code can stay in the text.
- The old settings dialog (`ConfigDialog`) has no switch for this mode.

## 6. Learning

A phrase of two or more characters that the user selects is the same for all modes. 二碼模式 writes it as 智慧選字 does: in the empty context, without the keys `#e/`, when the user sends the text. This includes characters that the user selected one after the other. The same applies to a pair of words if the user selected both words. 智慧選字 and 二碼模式 read these shared rows.

These rows stay separate and have the keys `#e/`:

- The choice of a character or a phrase for a two-key code.
- A selected character with a neighbor that the user did not select.
- All text that the user sent without a selection.

The other modes do not read the rows with `#e/`. So the choice of one character and sent text do not change 智慧選字.

智慧選字 learns when it sends the text, and only from selected candidates. 二碼模式 adds two rules:

- A selection teaches at once. Enter teaches the other parts that 智慧選字 also learns, for example the selected character with its neighbor.
- Enter also teaches each phrase of the text that has no selected character.

The table `ngram` holds these rows:

| Context | Word | Written by |
|---|---|---|
| Empty | The selected phrase | Enter. All modes read this row. |
| The previous word | The selected word, if the user also selected the previous word | Enter. All modes read this row. |
| `@#e/at` | The selected character or phrase | A selection |
| The previous word | `@#e/at:` and the selection | Enter |
| `*#e/at #e/lg` | The selected character with its neighbor | Enter. Earlier trial versions also wrote a selected phrase here. The core still reads these rows. |
| `!#e/at #e/lg` | A shared phrase that the user replaced in 二碼模式, with the number of its uses at that time | A selection |
| `+#e/at` | A phrase without a selected character | Enter |

One selection counts one time. A shared row and a tagged row for the same phrase do not add up. The core uses the row with the larger effect. The row `@#e/at #e/lg` only makes the phrase the choice for this code. 智慧選字 also writes such a row, with the full codes.

A later correction in 二碼模式 replaces an earlier choice, also a shared phrase:

- Example: the user selects 甲丙. Later, the user changes 甲 to 乙 in 二碼模式. Without a rule, the shared 甲丙 wins again.
- 二碼模式 then writes a row with `!`. It ignores the earlier uses of 甲丙 for this code. The shared row does not change, so 智慧選字 still gives 甲丙.
- A later selection of 甲丙 in any mode counts again. But if the user selected a different phrase for the code in 二碼模式, that phrase stays the choice until a new selection in 二碼模式.
- After the same previous word, a learned choice of 二碼模式 for the same keys has priority over a shared pair. The rule applies only if the learned word is a possible choice at this place. So a correction in 二碼模式 replaces a shared pair with the same number of characters.

智慧選字 does not have this priority, because its results must not change for a user who never uses 二碼模式. 簡碼 selections of 行列 write the same type of pair. After a pair from 二碼模式, 智慧選字 uses the pair as if it came from a 簡碼 selection. A later choice with the full code wins when it has more uses than the pair. With the same number of uses, the first candidate wins. The C++ core gives the same result. The installers contain only the Rust core, because `deploy-wix-installer.ps1` always sets `DimeRustSession=true`.

Known limits of the learning:

- A correction of one character does not replace a shared pair of phrases. Example: the user selects 天氣 and then 很好 in 二碼模式. A later change of only 很 or only 好 does not change the next text 天氣很好. A selection of a different phrase for both codes replaces it.
- A correction before a learned phrase is complete has no effect on this phrase. Example: 天氣很 is a learned phrase. The user types two codes, changes 天, and then types the third code. The next text is 天氣很 again. A correction after the third code works.

A row with `+` has a smaller effect than a selection:

- One use adds 0.30 to the logarithmic score of the phrase. Four or more uses add 0.70. One shared use or one use in a row with `*` adds 1.49.
- The core ignores the `+` rows of a code if the user made a selection for the same code.
- A selection removes the learned rows of the same codes that have a different character at the selected position. So sent text with a wrong guess does not prevent a later correction.

DIME writes the learned rows in the order of the actions. It writes nothing in a password field or in an AppContainer process. If the text ends without Enter, or if DIME sends the first part of a long text, the text without a selection is not learned.

A backup contains both settings of this mode and all learned rows. `scripts/test_backup_commands.py` checks them after a restore. If a restore occurs while a text is open, DIME does not write the learned rows of that text.

## 7. Tests

`src/tests/DayiTwoCodeTest.cpp` sends key events through the TSF thread manager to a text store. It uses the installed Windows Dayi table and a temporary profile. If the Windows table is missing, these tests fail.

| Rule in `LIME_CORE_DAYI2.md` | Test |
|---|---|
| 2.1 Two keys | `TwoKeysMakeOneCharacter` |
| 2.1 One key and Space | `OneKeyAndSpaceMakeOneCharacter` |
| 2.1 Capital letters and other printed keys | `CapitalsAndPrintedKeys` |
| 2.1 No character | `CodeWithoutCharacterIsCleared` |
| 2.2 Space and Enter | `SpaceAddsABlank`, `ShiftSpaceAddsABlank` |
| 2.2 Keys with an open code | `OpenCodeOnlyGivesASound` |
| 2.2 Esc and Backspace | `EscapeAndBackspaceRemoveTheOpenCode`, `BackspaceAndDeleteAtTheCursor` |
| 2.2 Delete and the cursor keys | `BackspaceAndDeleteAtTheCursor`, `ListBelongsToTheCharacterAtTheCursor` |
| 2.2 Tab | `TabSetsAPhraseBoundary` |
| 2.2 Long text | `LongTextSendsTheFirstPart` |
| 2.3 Visible list and selection | `ListIsVisibleAndSelects`, `MouseSelects`, `SelectedCandidateStaysFixed` |
| 2.3 Insertion point and boundaries of a selection | `SelectionKeepsTheInsertionPoint` |
| 2.3 Learning | `SelectionIsLearnedAtOnce`, `RestoreStopsLearningOfTheOpenText`, `OtherModesDoNotChange`, `EnterLearnsTheTextWithoutASelection`, `OneSelectionCorrectsSentText`, `PasswordFieldGetsTheKeys`, `PasswordFieldWithItsOwnClassNameGetsTheKeys`, `ShiftSpaceInAPasswordFieldGoesToTheApplication`, `RefusedPasswordCheckDoesNotStopTheInput`, `PrivateFieldConvertsWithoutLearning`, `SentTextIsOnlyForThisMode`, `SelectedPhraseIsForAllModes` |
| 2.3 Pages | `DownAndUpChangeThePage`, `LastPageHasOnlyItsOwnKeys` |
| 2.3 即時選字 off | `HiddenListOpensWithDown` |
| 2.4 Marks and symbols | `MarksByCodeAndByKey`, `SymbolsMatchTheFullCodeMode`, `AddressKeySettingHasNoEffect` |
| 3.1 One time for each character | `EachCharacterAppearsOneTime` |
| 3.5 Table and memory | `DatabaseAndMemoryGiveTheSameCandidates`, `CustomTableHasNoEffect` |
| 4 Hidden options | `HiddenOption_DayiTwoCode`, `HiddenRows_DayiTwoCode` |

The open text has these tests, for 二碼模式 and for 智慧選字: `ClickKeepsTheOpenText`, `WidthKeepsTheOpenText`, `ApplicationEndKeepsTheOpenText`, `EdgeClickKeepsTheOpenText`, `EdgeAddressBarKeepsTheOpenText`, `EdgeClickInTheTextRemovesTheOpenCode`, `ModifierKeysKeepTheTextOpen`, `ClickHookFollowsTheOpenText`, `DeactivationRemovesTheHooks`, `SettingsWindowKeepsTheOpenText`, `EnglishKeepsTheOpenText`, `FocusLossKeepsTheOpenText`, `DeactivationKeepsTheOpenText`, `ClickOutsideTheListEndsTheText`, `ClickInTheTextKeepsItOpen`, `ApplicationTextIsNotRestored`, `ReadOnlyTextGetsNoChange`, and `KeptTextIsConverted`. The build with the C++ core runs them for 智慧選字. `ClickClearsTheOpenFullCode` and `ClickOutsideTheListClearsAFullCode` check the full-code mode.

The tests stop if the profile is not temporary. Use `scripts/test_isolated_profile.ps1`.

`KeyTime` writes the time of a key in this mode and in the full-code mode with 智慧選字.
