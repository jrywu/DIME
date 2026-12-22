# PR #156 - Chinese input and candidate window crashes in World of Warcraft

- **Repository** [jrywu/DIME](https://github.com/jrywu/DIME)
- **Report** [Issue #155](https://github.com/jrywu/DIME/issues/155)
- **Proposed changes** [Pull request #156](https://github.com/jrywu/DIME/pull/156) at [e846e8f](https://github.com/fenky/DIME/tree/e846e8f9b7add56630910143a8091953f83772d2)
- **Reporter and contributor** [@fenky](https://github.com/fenky)
- **Environment** Windows 11 24H2, 64-bit World of Warcraft client build 71139, exclusive fullscreen
- **Status** The contributor tested a custom build in the game. Automated tests passed locally. The revised build still needs in-game verification.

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

The Windows Text Services Framework (TSF) can report an empty context when an application provides no text store for composition. In the original [KeyEventSink.cpp](../src/KeyEventSink.cpp), `_IsKeyboardDisabled` read two flags into the same variable. The empty-context value overwrote the keyboard-disabled value. When the context is empty, the original code passes the keys to the application.

### Candidate window crash

In two crash reports from a diagnostic build, @fenky mapped the same relative address (`0x61760`) to `CUIPresenter::GetCurrentPage`. The host can call this method during `BeginUIElement`, before DIME creates the candidate window. With diagnostic logging enabled, the log statement accesses the window before the null check.

The contributor also identified paths that access a missing composition object during input, editing, or candidate selection. The regression tests below cover composition and candidate handling.

## Proposed Solution

The PR checks pointers before logging or accessing composition data. Game Mode displays the code in a separate window when the application has no text store. It sends selected text through `WM_CHAR`. The original PR used `SendInput` when it could not find a focused window.

The contributor also documented a custom installer, certificate setup, scheduled repair, and migration to another computer. The backup instructions cover the installer, user settings, and signing key. These procedures describe the contributor's test environment. DIME keeps the existing DIME build and installer. It excludes the custom installer, certificate, scheduled task, and publishing scripts.

### DIME fallback behavior

Game Mode provides a fallback when the application has no usable text store. DIME checks the focused text context. It does not use an executable list or require fullscreen mode.

Microsoft permits an application to pass `NULL` for `punk` in [CreateContext](https://learn.microsoft.com/en-us/windows/win32/api/msctf/nf-msctf-itfdocumentmgr-createcontext). TSF also defines [TF_E_EMPTYCONTEXT](https://learn.microsoft.com/en-us/windows/win32/tsf/manager-return-values). An empty context alone does not identify the application or explain why the context is empty.

Microsoft defines `GUID_COMPARTMENT_EMPTYCONTEXT` and `GUID_COMPARTMENT_KEYBOARD_DISABLED` separately for each context. The earlier code queried the thread manager and read both values into a single variable. DIME now reads each value from the focused context. See [Predefined Compartments](https://learn.microsoft.com/en-us/windows/win32/tsf/predefined-compartments) and [Compartment Types](https://learn.microsoft.com/en-us/windows/win32/tsf/compartments).

| Keyboard disabled | Empty context | DIME behavior |
|---|---|---|
| No | No | Use normal TSF input. |
| Yes | No | Pass the key to the application. |
| No | Yes | Check whether DIME can use the fallback. |
| Yes | Yes | Apply the same fallback checks. The contributor observed this combination in the game. |

DIME requires Chinese input, a matching foreground control on the current thread, and a context that permits input. It excludes secure mode, read-only contexts, and password fields. The password field of Chromium browsers sets both flags, but it has a text store with the input scope `IS_PRIVATE`. A game has no such scope. DIME passes its keys to the application. If a normal composition, candidate list, or pending code still owns the buffer, DIME leaves it intact. A failed context lookup passes the key to the application.

An application can reject [StartComposition](https://learn.microsoft.com/en-us/windows/win32/api/msctf/nf-msctf-itfcontextcomposition-startcomposition) even when the call returns success. This rejection alone does not indicate an empty context. DIME returns an unhandled key when a synchronous composition attempt declines it. An [asynchronous edit session](https://learn.microsoft.com/en-us/windows/win32/api/msctf/nf-msctf-itfcontext-requesteditsession) retains the key to avoid duplicate input.

The empty-context signal comes from TSF. DIME implements the fallback display and `WM_CHAR` delivery. Microsoft does not define either behavior in the compartment reference.

When DIME loses focus, it clears the game input buffer and closes the candidate list. Candidate setup fails if the presenter is missing. DIME checks the focused window before it queues each character. If a partial commit fails, a retry to the same window skips the prefix already in the queue. A successful queue operation does not prove that the game displayed the text.

## Regression Tests / Verification

**Contributor results**

@fenky reported that Dayi and Bopomofo displayed codes and candidates. Space and number keys selected Chinese text in chat. The crash did not recur. The contributor also reported normal input in Notepad, Edge, and File Explorer.

**Automated tests**

Seventeen tests in [TSFCoreLogicIntegrationTest.cpp](../src/tests/TSFCoreLogicIntegrationTest.cpp) cover the changes. On ARM64 Release, three of these tests failed before the local corrections. They reproduced the missing presenter, stale composition after focus loss, and success on an empty commit.

| Test | Check |
|---|---|
| `Issue156_KeyboardAndEmptyFlagsRemainIndependent` | Check independent flags and reject a missing target. |
| `Issue156_FocusLossClearsGameComposition` | Clear composition, candidate mode, and wildcard state when the context disappears. |
| `Issue156_FocusCallbackEndsGameMode` | End Game Mode as soon as TSF reports loss of focus. |
| `Issue156_CandidatePageBeforeWindowCreation` | Return page zero when the candidate window does not yet exist. |
| `Issue156_MissingPresenterFailsCandidateSetup` | Report failure when the presenter is missing. |
| `Issue156_EmptyCommitKeepsGameComposition` | Keep the composition active when there is no text to send. |
| `Issue156_RetrySkipsQueuedCharacters` | Reject a missing target and a changed prefix. Resume a partial commit without repeating the first character. |
| `Issue156_EmptyContextWorksWithoutAnExecutableList` | Allow fallback in a host with both flags set. |
| `Issue156_FlagsBelongToTheTextContext` | Read distinct values from two Windows TSF contexts on one thread. |
| `Issue156_ActiveCompositionSurvivesEmptyContext` | Preserve an existing TSF composition across an empty context. |
| `Issue156_EmptyContextPreservesOrdinaryCandidates` | Preserve an editor's incremental candidates and wildcard state. |
| `Issue156_ChangingControlsDiscardsPendingGameInput` | Clear the buffer and retry position on a focus change. |
| `Issue156_FirstCommitCannotChangeControl` | Reject delivery to a different control before the first character. |
| `Issue156_DeclinedCompositionReachesKeySink` | Propagate a declined synchronous edit to the key handler. |
| `Issue156_RejectedStartPassesThroughWithoutConversion` | Stop input and conversion when the application refuses composition. |
| `Issue156_PendingSessionKeepsTheKey` | Retain a key that TSF has queued. |
| `Issue156_DeferredEditCannotEnterFallback` | Prevent an earlier TSF edit from entering a new fallback control. |

**Local test results on 2026-12-17**

| Platform | Configuration | Passed | Failed |
|---|---|---:|---:|
| ARM64 | Release | 638 | 0 |
| Win32 | Debug | 638 | 0 |
| Win32 | Release | 638 | 0 |
| x64 | Debug | 638 | 0 |
| x64 | Release | 638 | 0 |

Four new regression tests failed on commit `d7053ff`. They reproduced the executable restriction, lost candidates, delivery to a different control, and failure to return an unhandled key. The results above include the corrections. All six dictionary checks ran with both Array and Dayi data.

For isolated runs, give each test process its own temporary folder and user profile. Set `USERPROFILE`, `APPDATA`, `LOCALAPPDATA`, `TEMP`, and `TMP` for that process. Verify that the Windows roaming folder resolves to the temporary profile before running the CLI tests. These tests can modify input settings and custom tables.

The ARM64EC Release DLL also built successfully. The native ARM64 test suite runs separately.

**Manual verification pending**

Repeat the reproduction steps in the game with the revised build. Test both input methods. Switch to an editor while entering a code, then return to the game. Confirm that the editor received no game text and the game shows no stale candidates.

## Files Changed

| Source files in PR #156 | Purpose |
|---|---|
| [KeyEventSink.cpp](../src/KeyEventSink.cpp), [DIME.h](../src/DIME.h), [DIME.cpp](../src/DIME.cpp) | Select Game Mode and track composition state. |
| [KeyHandler.cpp](../src/KeyHandler.cpp), [CandidateHandler.cpp](../src/CandidateHandler.cpp), [Composition.cpp](../src/Composition.cpp) | Handle input, candidate selection, and text delivery. |
| [UIPresenter.cpp](../src/UIPresenter.cpp), [UIPresenter.h](../src/UIPresenter.h), [BaseStructure.h](../src/BaseStructure.h), [TextEditSink.cpp](../src/TextEditSink.cpp) | Display the code and check pointers during callbacks. |
| [KeyHandlerEditSession.cpp](../src/KeyHandlerEditSession.cpp), [KeyHandlerEditSession.h](../src/KeyHandlerEditSession.h), [KeyStateCategory.cpp](../src/KeyStateCategory.cpp) | Keep pending edits with the correct control and propagate failed starts. |
| [ThreadFocusSink.cpp](../src/ThreadFocusSink.cpp), [ThreadMgrEventSink.cpp](../src/ThreadMgrEventSink.cpp), [LanguageBar.cpp](../src/LanguageBar.cpp) | End fallback input on focus and mode changes. |
| [Globals.cpp](../src/Globals.cpp) | Close the diagnostic log after each write. |
