# Issue #139 - Copilot chat box input and delayed candidate selection mode

- **Repository** [jrywu/DIME](https://github.com/jrywu/DIME/issues/139)
- **Area** Configuration reload at the start of a composition. Key routing on a second input thread.
- **Found in** DIME v1.3.728, reported on 2026-12-22
- **Severity** Medium. The user cannot type Chinese in the Copilot chat box. A new candidate selection mode starts late.
- **Status** Updated on 2026-12-24.
  - Problem 1: The popup windows of DIME did not have the `CS_IME` class style. Windows can then deactivate DIME when DIME closes a popup window. This is corrected in source. A VM test reproduced the symptom with a forced focus condition. No test used Word with Copilot.
  - Problem 2: The list in the report is the associated phrase list (提示聯想字詞). It operates as designed. The selection mode changed correctly in each test.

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

This sequence causes a delay only when the application does not report a document focus change after the settings program closes.

The log of 2026-12-23 shows that Word reports this change. `OnSetFocus` ran after each of the two settings sessions, more than 3 seconds before the next key. `OnSetFocus` reloads the configuration. Thus this sequence does not explain the report from Word.

## Problem 2: Correction

`_HandleCompositionInput` now reloads the configuration before `_PreparePreselection`. `_StartComposition` has a new parameter, `reloadConfig`, with the default value `true`. `_HandleCompositionInput` passes `false`, because it did the reload one step earlier. The other caller in [CandidateHandler.cpp](../src/CandidateHandler.cpp) keeps the default.

| File | Change |
|---|---|
| [KeyHandler.cpp](../src/KeyHandler.cpp) | Call `_LoadConfig()` before `_PreparePreselection`. Pass `false` to `_StartComposition`. |
| [StartComposition.cpp](../src/StartComposition.cpp) | Reload the configuration only when `reloadConfig` is `true`. |
| [DIME.h](../src/DIME.h) | Add the `reloadConfig` parameter to the declaration. |

## Problem 2: Second Investigation, 2026-12-23

### Evidence from the log of v1.3.732

- The user opened the settings two times. In the first session, the log shows no focus change to a control. In the second session, the focus moved to one control. The log does not record the control or its value.
- After both sessions, each character had its own composition. A list of associated phrases followed. Thus 智慧選字 was not active in Word.
- The log cannot separate 手動選字 from 聯想預選. No log line gave the loaded selection mode.

### Tests in a virtual machine

The tests used Notepad and DIME Array 30. The settings window changed the mode, and the first keys followed immediately.

| Change | Build | Result |
|---|---|---|
| 手動選字 to 智慧選字 | v1.3.732 | The first composition used 智慧選字. |
| 手動選字 to 聯想預選 | Diagnostic build of this branch | The first list preselected 性 after 人 with the code `nor` and Space. |
| 手動選字 to 聯想預選 to 智慧選字 | Diagnostic build of this branch | Each new value was in use at the first `OnSetFocus`. |

The diagnostic build also contained a correction for the lifetime of the window objects. Notepad stopped four times with v1.3.732 in this VM. The error code was 0xC0000374. The section about the root cause of Problem 1 gives the cause.

### Result of 2026-12-24

The reporter used Array 30 with the character set 行列30 Unicode Ext-A. The reporter set 聯想預選, typed 中 in Notepad, and got the list `1 心 2 共 3 國 4 央`. The reporter identified this list as 智慧選字.

This list is the associated phrase list. It shows characters that can follow 中. The option is 提示聯想字詞 (`MakePhrase`). It is on by default. The code is in `_HandleCandidateWorker` in [CandidateHandler.cpp](../src/CandidateHandler.cpp).

These tests used v1.3.732, Ext-A (`ArrayScope = 0`), Notepad, and the code of 中 with Space.

| Selection mode | 提示聯想字詞 | List after 中 |
|---|---|---|
| 手動選字 | On | `1 心 2 共 3 國 4 央 …` |
| 聯想預選 | On | `1 心 2 共 3 國 4 央 …` |
| 智慧選字 | On | No list |
| 手動選字 | Off | No list |

Thus the list proves that 智慧選字 is not active. The settings window and DIME use the same key, `PreselectCandidate` in `ArrayConfig.ini`. The character set is a different key in the same file. It has no effect on the mode.

There is no defect in this report. The names 聯想預選 and 提示聯想字詞 are similar, and the options are independent. This can cause confusion.

### Possible explanations before the result of 2026-12-24

1. The user selected 聯想預選 and typed short codes. For Array 30, 聯想預選 has an effect only after a full code and Space. This is the most probable explanation for 聯想預選.
2. The settings program did not save the change, or the user changed the mode of a different input method. Each input method has its own mode.
3. Word read the file while a different process wrote it. The source permits this event. No test produced it.

Because no second defect was reproduced, there is no second correction and no new failing test. The new `_LoadConfig` log line shows the mode in use. It separates explanation 1 from explanations 2 and 3.

## Problem 1: Root Cause and Correction, 2026-12-24

### New result from the reporter

The reporter set 在桌面模式顯示浮動中英切換視窗 to off and started Office again. The first character in the chat box was Chinese. The second character was English. Thus the notification window is one trigger, but it is not the only trigger.

### Root cause

TSF examines each window that a thread destroys. The code is in `msctf!TF_Notify` and `msctf!CanDeactivateTIPs` of Windows 11. TSF deactivates all text services of the thread when these conditions are true.

1. The window is a top-level window.
2. The window class does not have the `CS_IME` style.
3. `GetFocus` returns no window of this thread, or the destroyed window owns the focus window.
4. The thread has no other visible top-level window without `CS_IME`.

TSF uses this rule to detect that an application closes its last window. A window with `CS_IME` is exempt.

Commit `7279ef2` of 2026-03-29 removed `CS_IME` from the candidate window and the notification window. Since that commit, DIME can cause its own deactivation when it closes one of these windows.

| Setting | First window that DIME closes in the chat box | Result |
|---|---|---|
| Notification on | The notification window, at the first key | No Chinese character |
| Notification off | The candidate window or the associated phrase list, after the first character | One Chinese character |

This explains both results from the reporter.

### Test in a virtual machine

The test host shows a document box on one thread and a WebView2 control with visual hosting on a second thread. This host agrees with the Word log in these points: The keys arrive on the pane thread of the host. The contexts change between read-only and writable. The WebView2 process gets no focus and no key.

In this host, the pane thread owns the focus window, and DIME continued to operate. The test host then forced condition 3: only `msctf.dll` received no window from `GetFocus` on the pane thread. Each run typed two characters in the web box. The two DLLs differ only in the class style.

| DLL | Notification | Text in the web box | `Deactivate` at the second character |
|---|---|---|---|
| Without `CS_IME` | Off | One Chinese character, then the typed keys | Yes |
| Without `CS_IME` | On | One Chinese character, then the typed keys | Yes |
| With `CS_IME` | Off | Two Chinese characters | No |
| With `CS_IME` | On | Two Chinese characters | No |

The call stack without `CS_IME` shows that DIME closed the associated phrase list at the second character.

These items are not proven.

- The reason for condition 3 in Word is not known. The log does not record it.
- With the notification on, the host failed at the second character. Word failed at the first key.
- No test used Word with Copilot.

### Correction

`_InitPopupWindowClass` in [BaseWindow.cpp](../src/BaseWindow.cpp) sets `CS_IME` again. The reason for the removal was the window shadow. `CShadowWindow` now draws the shadow. Its class already has `CS_IME`. Screenshots showed the same shadow, corners and layout before and after the change. The candidate window also stayed above the Start menu.

The same path caused a crash of Notepad. With v1.3.732, Notepad stopped with error 0xC0000374 in 3 of 3 tests when the settings window opened. With the correction, one Notepad process continued through 3 of 3 openings.

## Problem 1: Analysis of the Log, 2026-12-23

The log shows the event that stops Chinese input. The section above gives the cause.

### What the log of v1.3.732 proves

- The chat box uses a second user interface thread of Word. DIME is active on this thread before the first key.
- The first key reaches `OnKeyDown` on this thread. `Deactivate` runs inside `OnKeyDown`, less than 3 milliseconds after its first log line. This occurred on both visits that had a key.
- `Deactivate` removes the key sink and the preserved keys. `_ReadKeyboardState` then returns `valid = 0`. DIME releases the key.
- The thread gets no more keys and no activation until the user leaves the chat box and comes back. This explains the English text, the mode keys and `Ctrl+\` that have no effect.
- `OnKillThreadFocus` does not occur before this `Deactivate`.
- The setting 在桌面模式顯示浮動中英切換視窗 was on during the full Word log.

### What the log does not prove

- The log does not show the function that called `Deactivate`.
- The log does not show the window that had the focus, or the receiver of the later keys. DIME was active in one WebView2 process, but no focus event and no key reached DIME there.
- The log does not show a disabled or empty context. The values `disabled = 0` and `empty = 0` are initial values, because DIME did not read the context.

### Most probable cause

`OnKeyDown` calls `ClearNotify` and `showChnEngNotify` before `_IsKeyEaten`. These calls create or destroy the mode notification window. In this interval of the source, no other DIME call can run a Windows hook. TSF has a window hook that can call `Deactivate`.

A test in a VM recorded this chain. The test host had a document box on one thread and a WebView2 control on a second thread.

`OnKillThreadFocus` > `ClearNotify` > `CBaseWindow::_Destroy` > `DestroyWindow` > `msctf!TF_Notify` > `CDIME::Deactivate`

The same clicks and keys ran with the setting on and off. The table counts the focus losses of the pane thread and the WebView2 thread.

| 在桌面模式顯示浮動中英切換視窗 | Focus losses | `Deactivate` calls |
|---|---|---|
| On | 3 | 3 |
| Off | 3 | 0 |

The test proves that the notification window of DIME can start a deactivation inside a DIME callback. The test does not reproduce Problem 1. In the test host, the WebView2 process had the focus, DIME got the keys there, and Chinese input operated correctly. In Word, the first key goes to a thread of Word. The reason for this difference is not known.

### Evidence from the earlier log

The reporter attached a diagnostic log on 2026-08-18 for an earlier problem in the same sidebar. The log shows these facts.

- The Copilot chat box uses a second user interface thread in the same process as the document. Each thread has its own `CDIME` object. The two objects share the static data in `CConfig` and `Global`.
- The text contexts on the second thread have the `TS_SS_TRANSITORY` flag. The focus moves between a read-only context and a writable context.
- On the first key in the chat box, TSF called `CDIME::Deactivate` during `OnKeyDown`. The call came after the first log line of `OnKeyDown` and before `_IsKeyEaten`. In that build, the only DIME calls in that interval were `ClearNotify` and `showChnEngNotify`.

The log is from a build before the lifetime corrections for #148. The log of v1.3.732 shows the same event.

### Paths in the current source

The log of v1.3.732 confirms the first row. Each row gives a path that sends a key to the application without conversion. The log lines added in this change show which path the key uses.

| Path | Location | Agreement with the report |
|---|---|---|
| The host deactivates DIME on the second thread and does not activate it again. `_pThreadMgr` is then null and `_ReadKeyboardState` returns `FALSE`. | `Deactivate` in [DIME.cpp](../src/DIME.cpp), `_ReadKeyboardState` in [KeyEventSink.cpp](../src/KeyEventSink.cpp) | Agrees with all three symptoms. The August log shows this event in an earlier build. |
| The focused context has `GUID_COMPARTMENT_KEYBOARD_DISABLED`. DIME reads this value from the context since the #156 change. | `_ApplyKeyboardState` in [KeyEventSink.cpp](../src/KeyEventSink.cpp) | Agrees with English output. A preserved key would then continue to change the indicator, and the report says that the indicator does not change. |
| The focused context has `GUID_COMPARTMENT_EMPTYCONTEXT` and the fallback finds no target window. | `_ReadKeyboardState` and `_ApplyKeyboardState` in [KeyEventSink.cpp](../src/KeyEventSink.cpp) | Same as the row above. |
| The edit session returns `TF_E_READONLY`, `TF_E_SYNCHRONOUS` or `S_FALSE`, and DIME releases the key. | `_InvokeKeyHandler` in [KeyHandler.cpp](../src/KeyHandler.cpp) | Agrees with English output only. |

`OnTestKeyDown` and `OnKeyDown` call `showChnEngNotify` for each key. `OnSetFocus` skips this notification for read-only and transitory contexts. The key handlers do not have this check. `showChnEngNotify` does nothing when the setting 在桌面模式顯示浮動中英切換視窗 is off.

### Next test and next log

The reporter did this test on 2026-12-23. The first character was Chinese and the second character was English.

1. Set 在桌面模式顯示浮動中英切換視窗 to off. Close the settings.
2. Close all Office applications. Open Word and Copilot.
3. Type in the chat box. Record if Chinese text appears.

If the correction with `CS_IME` does not solve Problem 1 in Word, make a diagnostic build of this branch. Then get one log with these steps.

1. Restart the computer after the installation. Open Word and Copilot.
2. With the setting off, click the chat box. Type two characters. Wait 5 seconds. Click the document.
3. Set the setting to on. Restart Word. Do step 2 again.
4. Set the mode of Array to 智慧選字. Go back to the document. Type two characters.

| New log line | Answer |
|---|---|
| `_LogDeactivation() #n module+offset` | The call stack of `Deactivate`. DIME frames below `TF_Notify` show a DIME window call. Office frames show a request from Word. |
| `_LogDeactivation() result = …` | The active keyboard profile and layout at the deactivation. |
| `_LogKeyHost() before notification` and `after notification` | `active` changes from 1 to 0 when the notification starts the event. `focusPid` and `class` identify the window that has the focus. |
| `_LoadConfig() … preselect = …, notify = …` | The selection mode and the notification setting in use. |
| `_InvokeKeyHandler()` | The result of the edit session, if DIME stays active. |

### Data requested on 2026-12-23

1. Install the diagnostic build of the current version on a system with Office and Copilot.
2. Do the steps of Problem 1. Send `%APPDATA%\DIME\debug.txt`.
3. Do the steps again with the setting 在桌面模式顯示浮動中英切換視窗 off. Record if the chat box receives Chinese text.

A [comment on the issue](https://github.com/jrywu/DIME/issues/139#issuecomment-7958553857) asked the reporter for this data on 2026-12-23. The comment links to the diagnostic installer v1.3.732 at commit `09be5aa`. It also asks the reporter to confirm the correction of Problem 2.

The request listed these items for the thread of the chat box.

- A `CDIME::Deactivate()` line after the first key.
- The values in the `CDIME::_ReadKeyboardState()` line: `valid`, `disabled`, `empty`, `isOpen` and `target`.
- The values in the `CDIME::_InvokeKeyHandler()` line: `request` and `session`.
- The presence of `OnTestKeyDown` or `OnKeyDown` lines for each key.

## Diagnostic Changes

| File | Change |
|---|---|
| [KeyEventSink.cpp](../src/KeyEventSink.cpp) | `_ReadKeyboardState` writes its inputs and result to the diagnostic log. |
| [KeyHandler.cpp](../src/KeyHandler.cpp) | `_InvokeKeyHandler` writes the request result and the session result to the diagnostic log. |
| [DIME.vcxproj](../src/DIME.vcxproj) | `KeyHandler.cpp` now gets `DEBUG_PRINT` with `DiagnosticLogging`. Without this setting, v1.3.732 could not write the `_InvokeKeyHandler` line. |
| [DIME.cpp](../src/DIME.cpp) | `_LoadConfig` writes the loaded mode. `_LogDeactivation` writes the active profile and the call stack. |
| [KeyEventSink.cpp](../src/KeyEventSink.cpp) | `_LogKeyHost` writes the state and the focus window before and after the notification. |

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

`installer\build-logging-installer.ps1` built the diagnostic installer v1.3.732 on 2026-12-23. The installer is `installer\logging-output\DIME-Universal-logging.zip`. The log from the reporter contains the `_ReadKeyboardState` line. It does not contain the `_InvokeKeyHandler` line, because `KeyHandler.cpp` had no `DEBUG_PRINT` setting. The diagnostic log records each key that the user types while DIME is active.

`Issue139_PopupWindowClasses_AreImeWindows` in [NotificationWindowIntegrationTest.cpp](../src/tests/NotificationWindowIntegrationTest.cpp) checks the `CS_IME` style of the four popup window classes. On 2026-12-24, the test failed on x64 without the correction and passed with it.

| Build of 2026-12-24 | Full suite in a VM |
|---|---|
| x64 Release | 716 tests ran. 716 passed. |
| Win32 Release | 716 tests ran. 716 passed. |

On 2026-12-23, these builds succeeded with the new log lines: `DIME` and `DIMETests` for x64 and Win32 Release, `DIMESettings` for Win32 Release, and `DIME` x64 Release with `DiagnosticLogging`. The full test suites ran in a VM.

| Platform | Result of the full suite | Second run of the 4 failed tests |
|---|---|---|
| x64 Release | 715 tests ran. 711 passed. 4 failed. | 4 passed. |
| Win32 Release | 715 tests ran. 711 passed. 4 failed. | 4 passed. |

The 4 tests read data files from `installer`. The VM did not have these files in the first run. The second run had the files.

The full test suite deletes and writes the configuration files in `%APPDATA%\DIME`. Use a dedicated test profile, or make a copy of this folder before a run.

## Items Not Verified

- The correction of Problem 1 was not tested in Word with Copilot.
- The correction was not tested in applications with other window layers, for example full-screen games.
- The new log lines were tested on x64. They were not tested on ARM64 or in a 32-bit application.
- No test covers the full first buffer in 智慧選字 mode.

## Open Items

- The reporter must test a build with the `CS_IME` correction in Word with Copilot.
- On 2026-12-23, `master` does not contain the correction of Problem 2.
