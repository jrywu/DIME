# Issue 215. Candidate selection in DIME 1.3

DIME 1.3 offers manual selection and contextual preselection. Manual selection is the default. Contextual preselection highlights the first match on the first page. The table order and number keys stay the same.

DIME reads `PreselectCandidate = 2` as contextual preselection. It ignores the old `SmartBufferMode` line. The CLI accepts `--set PreselectCandidate 2`, returns exit code 0, and saves 1. A CLI read of an old file shows `PreselectCandidate=1`. A direct CLI request for `SmartBufferMode` returns exit code 1 and an unknown-key error.

The DLL uses the existing input context and phrase tables for preselection. It loads the settings before it prepares preselection. It still calls `_StartComposition` with `false`.

The installers remove `Phrase.db` and its old notice from the program directory. The personal copy in `%LOCALAPPDATA%\DIME` stays available for DIME 2.0. The package includes the copyright page with the phonetic punctuation notice.

## Test results

| Release test | Base | Patch |
|---|---:|---:|
| DIME x64, Settings Win32, tests x64 | Pass | Pass |
| Named tests without windows or live TSF | 622 pass, 3 fail | 611 pass |
| Real DIME profile check | Unchanged | Unchanged |

The three new settings tests ran in both builds. The base read and saved 2 and accepted the old key. The patch read and saved 1 and rejected the old key. The tests for manual selection, contextual preselection, phonetic punctuation, page offsets, and the settings reload passed.

The first INI test run used cached settings in both builds. The corrected test forces a reload. Only the test DLLs needed a second build.

The x64 Release project excludes `FileIOTest.cpp`. The two issue 175 diagnostic tests require a build with `DEBUG_PRINT`.

## Test changes

- `Phonetic_ReadingShareUsesRankWithinEachSyllable`. Removed the phonetic model ranking method.
- `SmartGameBackspaceDiscardsStalePreview`. Removed the inline preview state.
- `SmartSelectionPaths`. Removed the path ranking model.
- `SmartSelectionInlineKeys`. Removed key handling for inline preview.
- `SmartSelectionSettings`. Removed the old buffer lengths and third selection mode.
- `SmartPhoneticLookupTiming`. Removed the phonetic model lookup.
- `SmartArraySelectionKeepsSlotsAndContext`. Removed shortcut units and the learning context.
- `SmartArraySymbolsBreakLearning`. Removed symbol handling in the learning model.
- `SmartCaretFollowsCandidateTarget`. Removed movement between buffered words. The composition caret still uses a clone of its range.
- `SmartMenuBoundsAndSelection`. Removed the old correction menu.
- `SmartPhoneticPassage`. Removed the phonetic model and seed.
- `SmartSelectionDatabase`. Removed database opening, updating, and learning.
- `Issue161_FullCode_Case3_SmartSelection`. Removed adding full-code candidates to the sentence buffer.
- `SmartPreviewKeepsNumberKeysOnOriginalPages`. Removed inline preview. The issue 129 page offset test remains.
- `SmartSwitchToEnglishCommitsOnlyTheOriginalComposition`. Replaced with EnglishSwitchEndsOnlyTheOriginalComposition.
- `SmartSelectionDayiPunctuation`. Replaced with DayiPunctuationDirectInput.

The English switch test still checks that a delayed edit ends only its own composition. The Dayi test still checks punctuation during ordinary input and key priority when the candidate list is open.

The CLI list and reset tests keep their checks for current keys. The phonetic punctuation test keeps its table and key checks. The phrase-grid test keeps its navigation checks. The removed PowerShell scripts tested protected-field learning and failed codes in the old buffer.

## Package and DLL checks

Both WiX files put the legacy file removal in the program directory. The installer test checks that the old files are absent.

The patched x64 DLL has no SQLite import or string for `winsqlite3.dll`, `sqlite3_open_v2`, or `Phrase.db`. The base DLL contains all three strings. The source search found the old names only in upgrade actions and tests.

## VM checks

1. Install 1.3.711 in a disposable profile. Record the SHA-256 of its personal database. Install 1.3.730 and compare the hash. Check that the program copies of the seed and its notice are absent.
2. Load a settings file that uses value 2. Check that Settings selects 聯想預選. Check that the menu also offers 手動選字 and that the other input options are available.
3. Compare input in Excel, LibreOffice, and Notepad++ with the base in contextual mode. Check the candidate order, highlighted match, Space, number keys, next root, and focus changes. Check the fallback when the app cannot return text before the caret.
4. Check phonetic punctuation, Dayi and Array shortcuts, the composition caret, and horizontal candidates. Check both selection modes.
5. Trace file opens during input. Check that the DLL does not open either copy of the database.

Installer execution, live TSF tests, and UI tests remain for the VM.
