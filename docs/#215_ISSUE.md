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

## Check in a virtual machine

31 Dec 2026, Windows 11 x64, with a private test build of master and all twelve open DIME 1.3 changes, this one included.

- An upgrade from 1.3.730 with a saved 智慧選字 setting gives 聯想預選. DIME Settings offers only 手動選字 and 聯想預選.
- The program folder has no `Phrase.db`. The personal `Phrase.db` keeps its SHA-256.
- A file trace of Notepad shows no open database file while the user types.
- 聯想預選 works in 大易, 行列, 注音 and 自建, in Notepad and in Edge.
- 注音 punctuation, the 大易 and 行列 shortcuts, the horizontal candidate list and Backspace work.
- The complete test assembly passed, 742 of 742.

Not checked, or a known limit:

- Excel, LibreOffice and Notepad++.
- The 大易 `=` symbol key was not checked conclusively.

| Tested file | SHA-256 |
| --- | --- |
| DIME-Universal.exe, bundle | `b6d170e3c049e5eae2f437c264bdfe24c461d14e9f43371c1f860b4282b63bb2` |
| DIME-64bit.msi | `73d345e26fdacf028ec8a9ba33c406758944ab1be52306287b2dfa879b2dbb11` |
