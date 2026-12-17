# PR #156 - Chinese input and candidate window crashes in World of Warcraft

- **Repository** [jrywu/DIME](https://github.com/jrywu/DIME)
- **Report** [Issue #155](https://github.com/jrywu/DIME/issues/155)
- **Proposed changes** [Pull request #156](https://github.com/jrywu/DIME/pull/156) at [e846e8f](https://github.com/fenky/DIME/tree/e846e8f9b7add56630910143a8091953f83772d2)
- **Reporter and contributor** [@fenky](https://github.com/fenky)
- **Environment** Windows 11 24H2, 64-bit World of Warcraft client build 71139, exclusive fullscreen
- **Status** Under review. The contributor tested a custom build in the game. Automated tests passed locally. The revised build still needs in-game verification.

## Acknowledgments

Thank you to [@fenky](https://github.com/fenky) for reporting the input failure, tracing two crashes to the candidate window code, implementing Game Mode, and testing Dayi and Bopomofo in the game. This report consolidates the contributor's [six original documents](https://github.com/fenky/DIME/tree/e846e8f9b7add56630910143a8091953f83772d2/MD), including the investigation, issue and PR drafts, development log, and backup instructions.

## Problem Statement

### Reproduction

1. Start the game in exclusive fullscreen mode.
2. Open the chat box and select DIME Dayi or Bopomofo.
3. Switch to Chinese input and type a character code.
4. Press Space or a number key to select a candidate.

**Expected behavior**

DIME shows the code and candidates. The selected Chinese character appears in the chat box.

**Observed behavior before the changes**

The game received the original letters or treated them as shortcuts. DIME showed no code or candidates. Microsoft Dayi and Bopomofo worked in the same session.

## RC Analysis

### Loading DIME

@fenky found no unsigned `DIME.dll` in the game's module list. The game loaded the test DLL after the contributor signed it and configured the test computer to trust the certificate. This observation applies to that setup. It does not establish a signing requirement for all games.

### Empty input context

The Windows Text Services Framework (TSF) can report an empty context when an application provides no text store for composition. In [KeyEventSink.cpp](../src/KeyEventSink.cpp), `_IsKeyboardDisabled` reads two flags into the same variable. The empty-context value overwrites the keyboard-disabled value. When the context is empty, the original code passes the keys to the application.

### Candidate window crash

In two crash reports from a diagnostic build, @fenky mapped the same relative address (`0x61760`) to `CUIPresenter::GetCurrentPage`. The host can call this method during `BeginUIElement`, before DIME creates the candidate window. With diagnostic logging enabled, the log statement accesses the window before the null check.

The contributor also identified paths that access a missing composition object during input, editing, or candidate selection. These paths need separate tests.

## Proposed Solution

The PR checks pointers before logging or accessing composition data. Game Mode displays the code in a separate window when the application has no text store. It sends selected text through `WM_CHAR`. The original PR used `SendInput` when it could not find a focused window.

The contributor also documented a custom installer, certificate setup, scheduled repair, and migration to another computer. The backup instructions cover the installer, user settings, and signing key. These procedures describe the contributor's test environment. The local revision keeps the existing DIME build and installer. It excludes the custom installer, certificate, scheduled task, and publishing scripts.

### Local revision

DIME now reads the keyboard-disabled flag and the empty-context flag separately. It passes keys through if it cannot read the context. The following table shows when DIME can process a key. The usual input mode and key checks still apply.

| Keyboard disabled | Empty context | Behavior |
|---|---|---|
| No | No | Use normal TSF input. |
| No | Yes | Use Game Mode. |
| Yes | No | Pass the key to the application. |
| Yes | Yes | Use Game Mode only in `Wow.exe`. Pass the key through in other applications. |

When DIME loses focus, it clears the game input buffer and closes the candidate list. Candidate setup fails if the presenter is missing. DIME checks the focused window before it queues each character. If a partial commit fails, a retry to the same window skips the prefix already in the queue. A successful queue operation does not prove that the game displayed the text.

## Regression Tests / Verification

**Contributor results**

@fenky reported that Dayi and Bopomofo displayed codes and candidates. Space and number keys selected Chinese text in chat. The crash did not recur. The contributor also reported normal input in Notepad, Edge, and File Explorer.

**Automated tests**

Seven tests in [TSFCoreLogicIntegrationTest.cpp](../src/tests/TSFCoreLogicIntegrationTest.cpp) cover the changes. On ARM64 Release, three of these tests failed before the local corrections. They reproduced the missing presenter, stale composition after focus loss, and success on an empty commit.

| Test | Check |
|---|---|
| `Issue156_KeyboardAndEmptyFlagsRemainIndependent` | Test all four flag combinations and the exception for `Wow.exe`. |
| `Issue156_FocusLossClearsGameComposition` | Clear composition, candidate mode, and wildcard state when the context disappears. |
| `Issue156_FocusCallbackEndsGameMode` | End Game Mode as soon as TSF reports loss of focus. |
| `Issue156_CandidatePageBeforeWindowCreation` | Return page zero when the candidate window does not yet exist. |
| `Issue156_MissingPresenterFailsCandidateSetup` | Report failure when the presenter is missing. |
| `Issue156_EmptyCommitKeepsGameComposition` | Keep the composition active when there is no text to send. |
| `Issue156_RetrySkipsQueuedCharacters` | Reject a missing target and a changed prefix. Resume a partial commit without repeating the first character. |

**Local test results on 2026-12-17**

| Platform | Configuration | Passed | Failed |
|---|---|---:|---:|
| ARM64 | Release | 628 | 0 |
| Win32 | Debug | 628 | 0 |
| Win32 | Release | 628 | 0 |
| x64 | Debug | 628 | 0 |
| x64 | Release | 628 | 0 |

The first concurrent Release runs on Win32 and x64 reported 10 file sharing errors each. Separate temporary folders resolved the conflicts. Three Array tests returned early when Windows could not find the table. All six dictionary tests passed separately on each configuration with both tables present. These six tests are part of the 628.

For isolated runs, give each test process its own temporary folder and user profile. Set `USERPROFILE`, `APPDATA`, `TEMP`, and `TMP` for that process. Verify that the Windows roaming folder resolves to the temporary profile before running the CLI tests. These tests can modify input settings and custom tables.

The ARM64EC Release build succeeded. After the full runs, the local revision added a null window check and marked the notification context as optional. The final ARM64EC build reported no warnings. All 67 focused tests passed on each of the five configurations after those edits.

**Manual verification pending**

Repeat the reproduction steps in the game with the revised build. Test both input methods. Switch to an editor while entering a code, then return to the game. Confirm that the editor received no game text and the game shows no stale candidates.

## Files Changed

| Source files in PR #156 | Purpose |
|---|---|
| [KeyEventSink.cpp](../src/KeyEventSink.cpp), [DIME.h](../src/DIME.h), [DIME.cpp](../src/DIME.cpp) | Select Game Mode and track composition state. |
| [KeyHandler.cpp](../src/KeyHandler.cpp), [CandidateHandler.cpp](../src/CandidateHandler.cpp), [Composition.cpp](../src/Composition.cpp) | Handle input, candidate selection, and text delivery. |
| [UIPresenter.cpp](../src/UIPresenter.cpp), [UIPresenter.h](../src/UIPresenter.h), [BaseStructure.h](../src/BaseStructure.h), [TextEditSink.cpp](../src/TextEditSink.cpp) | Display the code and check pointers during callbacks. |
| [Globals.cpp](../src/Globals.cpp) | Close the diagnostic log after each write. |
