# Issue #139 - Copilot chat box input and delayed candidate selection mode

- **Repository** [jrywu/DIME](https://github.com/jrywu/DIME/issues/139)
- **Area** Configuration reload at the start of a composition. Key routing on a second input thread.
- **Found in** DIME v1.3.728, reported on 2026-12-22
- **Severity** Medium. The user cannot type Chinese in the Copilot chat box. A new candidate selection mode starts late.
- **Status** Problem 2 is corrected in source on 2026-12-22. A unit test covers the correction. No test in Word was done. Problem 1 has no confirmed cause and no correction.

## Problem Statement

The reporter installed v1.3.728 and used DIME Array in an Office application with the Copilot sidebar open.

### Problem 1: The Copilot chat box receives English text

1. Open an Office application. Open the Copilot sidebar.
2. Type in the document. Chinese input operates correctly.
3. Click the Copilot chat box and type.

**Observed behavior**

The chat box receives English letters. The input indicator continues to show Chinese mode and Array. The keys that change the Chinese or English mode have no effect. The keys that change the input method have no effect. When the user clicks the document again, Chinese input operates correctly.

### Problem 2: A new candidate selection mode starts late

1. Open the DIME settings. Change the candidate selection mode (重碼選字方式) to 聯想預選 or 智慧選字.
2. Go back to the document and type.

**Observed behavior**

DIME continues to select candidates as before. The new mode starts after a later action. The reporter did not identify the action.

## Problem 2: Root Cause

DIME reads the selection mode before it reloads the configuration file.

The settings program saves each change to the configuration file immediately. The input method reloads the file at two times. The first time is a change of the focused document in [ThreadMgrEventSink.cpp](../src/ThreadMgrEventSink.cpp) (`_LoadConfig(FALSE)` in `OnSetFocus`). The second time is the start of a composition in [StartComposition.cpp](../src/StartComposition.cpp) (`_LoadConfig()` in `_StartComposition`). `OnSetThreadFocus` in [ThreadFocusSink.cpp](../src/ThreadFocusSink.cpp) does not reload the file.

Before this correction, `_HandleCompositionInput` in [KeyHandler.cpp](../src/KeyHandler.cpp) used this sequence for the first key of a composition.

1. `_PreparePreselection` read `CConfig::GetPreselectCandidate()` and set `_preselectAtInsertion`.
2. `_StartComposition` reloaded the configuration file.

Step 1 used the value from before the settings change. If the old mode was 手動選字, `_PreparePreselection` returned immediately and `_preselectAtInsertion` stayed `false`. `_Preselect` returns 0 when `_preselectAtInsertion` is `false`. Thus the first composition after the change had no preselection.

The effect depends on the new mode.

| New mode | Effect of the old sequence |
|---|---|
| 聯想預選 | The first character has no preselection. `_RememberCandidate` also does not record this character. |
| 智慧選字 | One composition holds all the characters in the buffer. `_PreparePreselection` runs only when a composition starts. Thus the full first buffer has no smart selection. Smart selection starts after the user commits the buffer. |

This agrees with the report: the new mode starts after a later action. The condition is that the application does not report a document focus change when the user comes back from the settings program. This behavior of Word was not measured.

## Problem 2: Correction

`_HandleCompositionInput` now reloads the configuration before `_PreparePreselection`. `_StartComposition` has a new parameter, `reloadConfig`, with the default value `true`. `_HandleCompositionInput` passes `false`, because it did the reload one step earlier. The other caller in [CandidateHandler.cpp](../src/CandidateHandler.cpp) keeps the default.

| File | Change |
|---|---|
| [KeyHandler.cpp](../src/KeyHandler.cpp) | Call `_LoadConfig()` before `_PreparePreselection`. Pass `false` to `_StartComposition`. |
| [StartComposition.cpp](../src/StartComposition.cpp) | Reload the configuration only when `reloadConfig` is `true`. |
| [DIME.h](../src/DIME.h) | Add the `reloadConfig` parameter to the declaration. |

## Problem 1: Analysis

The cause is not confirmed. A confirmation needs Office with Copilot and a diagnostic log from the current version.

### Evidence

The reporter attached a diagnostic log on 2026-08-18 for an earlier problem in the same sidebar. The log shows these facts.

- The Copilot chat box uses a second user interface thread in the same process as the document. Each thread has its own `CDIME` object. The two objects share the static data in `CConfig` and `Global`.
- The text contexts on the second thread have the `TS_SS_TRANSITORY` flag. The focus moves between a read-only context and a writable context.
- On the first key in the chat box, TSF called `CDIME::Deactivate` during `OnKeyDown`. The call came after the first log line of `OnKeyDown` and before `_IsKeyEaten`. In that build, the only DIME calls in that interval were `ClearNotify` and `showChnEngNotify`.

The log is from a build before the lifetime corrections for #148. It does not show the behavior of v1.3.728.

### Possible causes in the current source

Each row gives a path that sends a key to the application without conversion. The log lines added in this change show which path the key uses.

| Path | Location | Agreement with the report |
|---|---|---|
| The host deactivates DIME on the second thread and does not activate it again. `_pThreadMgr` is then null and `_ReadKeyboardState` returns `FALSE`. | `Deactivate` in [DIME.cpp](../src/DIME.cpp), `_ReadKeyboardState` in [KeyEventSink.cpp](../src/KeyEventSink.cpp) | Agrees with all three symptoms. The August log shows this event in an earlier build. |
| The focused context has `GUID_COMPARTMENT_KEYBOARD_DISABLED`. DIME reads this value from the context since the #156 change. | `_ApplyKeyboardState` in [KeyEventSink.cpp](../src/KeyEventSink.cpp) | Agrees with English output. A preserved key would then continue to change the indicator, and the report says that the indicator does not change. |
| The focused context has `GUID_COMPARTMENT_EMPTYCONTEXT` and the fallback finds no target window. | `_ReadKeyboardState` and `_ApplyKeyboardState` in [KeyEventSink.cpp](../src/KeyEventSink.cpp) | Same as the row above. |
| The edit session returns `TF_E_READONLY`, `TF_E_SYNCHRONOUS` or `S_FALSE`, and DIME releases the key. | `_InvokeKeyHandler` in [KeyHandler.cpp](../src/KeyHandler.cpp) | Agrees with English output only. |

`OnTestKeyDown` and `OnKeyDown` call `showChnEngNotify` for each key. `OnSetFocus` skips this notification for read-only and transitory contexts. The key handlers do not have this check. `showChnEngNotify` does nothing when the setting 在桌面模式顯示浮動中英切換視窗 is off.

### Data necessary for confirmation

1. Install the diagnostic build of the current version on a system with Office and Copilot.
2. Do the steps of Problem 1. Send `%APPDATA%\DIME\debug.txt`.
3. Do the steps again with the setting 在桌面模式顯示浮動中英切換視窗 off. Record if the chat box receives Chinese text.

Examine these items in the log for the thread of the chat box.

- A `CDIME::Deactivate()` line after the first key.
- The values in the `CDIME::_ReadKeyboardState()` line: `valid`, `disabled`, `empty`, `isOpen` and `target`.
- The values in the `CDIME::_InvokeKeyHandler()` line: `request` and `session`.
- The presence of `OnTestKeyDown` or `OnKeyDown` lines for each key.

## Diagnostic Changes

| File | Change |
|---|---|
| [KeyEventSink.cpp](../src/KeyEventSink.cpp) | `_ReadKeyboardState` writes its inputs and result to the diagnostic log. |
| [KeyHandler.cpp](../src/KeyHandler.cpp) | `_InvokeKeyHandler` writes the request result and the session result to the diagnostic log. |

`debugPrint` is empty in a build without `DiagnosticLogging`. These lines do not change the behavior of a release build.

## Test

`Issue139_PreselectionUsesReloadedSelectionMode` in [TSFCoreLogicIntegrationTest.cpp](../src/tests/TSFCoreLogicIntegrationTest.cpp) keeps an old selection mode in memory and starts a composition. The test context records the mode at the time of the selection query from `_PreparePreselection`. The test does not write to the configuration file.

| Build | Result |
|---|---|
| x64 Release with the old sequence in `_HandleCompositionInput` | Failed. The preselection step used the old mode. |
| x64 Release with the correction | Passed. |

These builds and test runs were done on 2026-12-22 with the settings in `src\DIME.sln`.

| Item | Result |
|---|---|
| Build `DIME`, x64 Release | Succeeded. |
| Build `DIMESettings`, Win32 Release | Succeeded. |
| Build `DIMETests`, x64 Release and Win32 Release | Succeeded. |
| Full test suite, x64 Release | 715 tests ran. 715 passed. 0 failed. |
| `Issue139_PreselectionUsesReloadedSelectionMode`, Win32 Release | Passed. |

One dialog test in the full suite skips its checks when the system cannot create the common dialog (`CreateDialogParam` error 1406). The test framework counts this test as passed.

These items were not run: the full test suite for Win32 and the Debug configurations.

`installer\build-logging-installer.ps1` built the diagnostic installer v1.3.732 on 2026-12-23. The installer is `installer\logging-output\DIME-Universal-logging.zip`. Its x64, ARM64 and x86 DLLs contain the new log lines. The installer was not installed or tested with Office. The diagnostic log records each key that the user types while DIME is active.

The full test suite deletes and writes the configuration files in `%APPDATA%\DIME`. Use a dedicated test profile, or make a copy of this folder before a run.

## Items Not Verified

- Problem 1 has no reproduction and no correction.
- Problem 2 was not tested in Word. The test proves the sequence in the source. It does not prove that Word omits the document focus change.
- No test covers the full first buffer in 智慧選字 mode.
