# Issue #160 - Associated phrase list stays open after Backspace in Windows 11 Notepad

- **Repository** [jrywu/DIME](https://github.com/jrywu/DIME/issues/160)
- **Area** Associated phrase list (`CANDIDATE_PHRASE`) key routing
- **Found in** Release x64 build of commit `31cbac5`
- **Severity** Medium. The text is correct. A list that does not apply to the text stays on the screen.
- **Status** Corrected in source on 2026-12-21. The x64 Release test runner reported 711 passes and no failures. The application checks covered Notepad and the Run dialog.

## Problem Statement

DIME shows the associated phrase list after the user commits a character. The user then presses a key that the application handles, such as `Backspace`. The application handles the key. In Windows 11 Notepad, the associated phrase list stays open.

### Reproduction

1. Use DIME Array with manual candidate selection (`PreselectCandidate=0`), associated phrases on (`MakePhrase=1`), `AutoCompose=1`, and the horizontal candidate window.
2. Open Windows 11 Notepad. Set DIME Array to Chinese mode.
3. Enter and commit one character, for example 的. The associated phrase list opens.
4. Press `Backspace`.

**Expected behavior**

Notepad deletes 的. The associated phrase list closes.

**Observed behavior**

Notepad deletes 的. The associated phrase list stays open. A second `Backspace` does not close it.

The table shows all the keys that were tested. In each test, the list was open and no phrase was selected.

| Application | Key | Application result | Associated phrase list |
|---|---|---|---|
| Notepad | `Backspace` | Deletes the previous character | Stays open |
| Notepad | `Delete` | Handles the key | Stays open |
| Notepad | `Enter` | Inserts a new line | Stays open |
| Notepad | `1` | Inserts `1` | Stays open |
| Notepad | `Esc` | Does not receive the key | Closes |
| Run dialog (Win+R) | `Backspace` | Deletes the previous character | Closes |

The same key gives different results in Notepad and in the Run dialog. The tests show that the result depends on the application. They do not identify the cause.

**Test environment**

- Windows 11 26H2 (build 26300.9457), x64, in a virtual machine
- DIME Array, Release x64 build of commit `31cbac5`

### Design rule

The associated phrase list is optional. It must not change the path of other input.

- A key that the application handles must reach the application.
- The same key press must close the associated phrase list for editing and navigation. Modifier keys and explicit phrase commands have separate rules.
- `Backspace` is the reference case. It deletes the previous character and closes the list in one key press.

Before #142, DIME consumed `Backspace` to close the list, and the application did not receive the key. That behavior did not agree with this rule. #142 corrected it. This issue keeps the #142 behavior and corrects the list that stays open.

## RC Analysis

### Commit `da1be3c` passes the editing keys to the application

The correction for #142 (commit `da1be3c`) changed `Backspace`, `Insert`, and `Delete` in phrase mode. `CCompositionProcessorEngine::IsVirtualKeyNeed` now returns `FALSE` for these keys:

```cpp
case VK_BACK:
case VK_INSERT:
case VK_DELETE:
    ...
    pKeyState->Category = KEYSTROKE_CATEGORY::CATEGORY_CANDIDATE;
    pKeyState->Function = KEYSTROKE_FUNCTION::FUNCTION_CANCEL;
    return candidateMode != CANDIDATE_MODE::CANDIDATE_PHRASE;
```

Before this commit, DIME consumed these keys and cancelled the list in `OnKeyDown`. `Esc` continues to use that path, and `Esc` closes the list in Notepad.

### Key handling in `31cbac5`

In this build, `_IsKeyEaten` sets `CATEGORY_CANDIDATE` and `FUNCTION_CANCEL` for keys that it passes through in phrase mode, except Shift. This replaces the initial category for Enter and Space when no phrase is selected. `OnTestKeyDown` then calls `_InvokeKeyHandler`. `_InvokeKeyHandler` requests an edit session with `TF_ES_ASYNCDONTCARE | TF_ES_READWRITE`. If the session runs and the original state remains active, `_CancelSmartKey` calls `_HandleCancel` to close the list.

`OnKeyDown` has no branch for a key that DIME does not consume with `CATEGORY_CANDIDATE` and `FUNCTION_CANCEL`.

### Results in Notepad

The list stayed open in Windows 11 Notepad. It closed in the Run dialog. The tests did not record whether the edit session ran.

### Conclusions and open items

- The change in `da1be3c` likely caused the failure for `Backspace` and `Delete`. The tests did not include an earlier build.
- The cause of the Notepad result is not known. No debug log shows if Notepad refuses the edit session or delays it.
- `Enter` and the digit keys used the same `OnTestKeyDown` path before `da1be3c`. Their behavior in Notepad before that commit was not tested.

## Correction

Close the associated phrase list directly when the application handles the key. Do not request an edit session. `_SkipAutoSpace` already closes the list with `_DeleteCandidateList(TRUE, context)` in the same way.

A new function, `CDIME::_DismissPhraseForPassedKey`, closes the list when all these conditions are true:

- DIME does not consume the key.
- The key state function is `FUNCTION_CANCEL`.
- The candidate mode is `CANDIDATE_PHRASE`.
- No composition is active.

```cpp
bool CDIME::_DismissPhraseForPassedKey(ITfContext* context, BOOL eaten, const _KEYSTROKE_STATE& state)
{
    if (eaten || state.Function != KEYSTROKE_FUNCTION::FUNCTION_CANCEL ||
        _candidateMode != CANDIDATE_MODE::CANDIDATE_PHRASE || _IsComposing()) return false;
    _DeleteCandidateList(TRUE, context);
    return true;
}
```

`OnTestKeyDown` calls this function before it requests an edit session. `OnKeyDown` also calls it, because some applications do not call `OnTestKeyDown` first.

This change leaves `Esc`, phrase selection with `Shift` and a digit, and the bare `Shift` key unchanged. DIME consumes `Esc` and the selection keys. `_IsKeyEaten` does not set `FUNCTION_CANCEL` for `VK_SHIFT`.

### Related behavior that this issue does not change

When the horizontal candidate window is expanded to a grid, the first `Esc` collapses the grid. The second `Esc` closes the associated phrase list. Commit `dfdc07a` added this behavior, and `UIPresenterIntegrationTest.cpp` has a test for it. A change to this behavior needs a separate decision.

### Navigation keys

Before this correction, `IsVirtualKeyNeed` consumed the navigation keys and used them on the associated phrase list. This occurred also when no phrase was selected. In Notepad, `Home` selected the first phrase and the caret did not move. This behavior did not agree with the design rule.

The decision for each key, with the associated phrase list open:

| Key | Behavior |
|---|---|
| `Left`, `Right`, `Up`, `Down` | Close the list. Pass the key to the application. |
| `Home`, `End` | Close the list. Pass the key to the application. |
| `PageUp`, `PageDown` | Close the list. Pass the key to the application. |
| `Backspace`, `Delete`, `Insert` | Close the list. Pass the key to the application. |
| `Enter`, `Space` | Keep the usual input when no phrase is selected. |
| `Shift` and a digit | Select the phrase. |
| Bare `Shift` | No change. |
| `Esc` | No change. |

One exception applies. When the user expands the horizontal list to a grid, the navigation keys move in the grid. The user expands the list with the mouse, so this is an explicit list command.

The implementation:

- `IsVirtualKeyNeed` returns `FALSE` with `FUNCTION_CANCEL` for the navigation keys in `CANDIDATE_PHRASE` mode when the grid is not expanded. `_DismissPhraseForPassedKey` then closes the list.
- `IsVirtualKeyNeed` has a new parameter, `gridExpanded`. `_IsKeyEaten` sets it from `CUIPresenter::IsCandidateGridExpanded`, which reads `CCandidateWindow::_IsGridExpanded`.
- The candidate list for a composition (`CANDIDATE_ORIGINAL`) does not change.

The results of this decision:

- `Down` does not expand the associated phrase list. The user expands it with the mouse.
- Use `Shift` and a digit to select a phrase on the current page. To reach later pages, use the mouse.
- In the expanded grid, use the navigation keys to highlight a phrase. Press `Enter` or `Space` to accept it.
- The first `Esc` collapses the grid and keeps the highlight. `Enter` and `Space` still accept the highlighted phrase.

## Regression Tests / Verification

`TSFCoreLogicIntegrationTest::PhraseListClosesForPassedKeyWithoutEditSession` uses a context that refuses each edit session and counts the requests. It checks these results:

| Input | Expected |
|---|---|
| Consumed key with `FUNCTION_CANCEL` | The function returns `false`. The mode stays `CANDIDATE_PHRASE`. |
| Key not consumed with `FUNCTION_INPUT` | The function returns `false`. |
| Key not consumed with `CATEGORY_CANDIDATE` and `FUNCTION_CANCEL` | The function returns `true`. The mode becomes `CANDIDATE_NONE`. |
| Key not consumed with `CATEGORY_INVOKE_COMPOSITION_EDIT_SESSION` and `FUNCTION_CANCEL` | The function returns `true`. The mode becomes `CANDIDATE_NONE`. |
| Key not consumed with `FUNCTION_CANCEL` in `CANDIDATE_ORIGINAL` mode | The function returns `false`. The mode does not change. |
| All calls | The number of `RequestEditSession` calls is 0. |

The nine focused tests passed in the x64 Release build.

- `PhraseListClosesForPassedKeyWithoutEditSession` passed.
- `Issue142_PhraseEditingKeys_ReachApplication` now includes the eight navigation keys. It passed.
- `Issue160_ExpandedPhraseGridKeepsNavigationKeys` checks all eight navigation keys in the expanded grid. It also checks that `Down` stays with the composition candidate list. It passed.
- `Issue129_DismissPhraseWithoutCancellingCommit` and the other four `Issue142_` tests passed.
- `Issue160_PassedKeysClosePhraseListInBothCallbacks` tests 14 keys in each callback. These include the eight navigation keys, `Backspace`, `Insert`, `Delete`, `Enter`, `Space`, and `1`. Each callback closes the list, reports the key as unconsumed, and makes no edit request.
- The same test clicks the expand button on a virtual window. It checks that DIME consumes `PageDown`. It calls the presenter directly to check selection changes for both page keys. After `Esc`, the highlight stays on the selected phrase. DIME consumes `Enter` and `Space` in this state.
The full x64 Release run reported 711 passes and no failures. Some tests could not check all steps. `IT07_01_FontSize_LoadChangeApplyVerify` returned early because `CreateDialogParam` failed with error 1406. The log also reports that `ActivateEx` failed because the test environment lacked language profiles. Other platforms and configurations were not tested.

The application checks used the corrected x64 Release build on Windows 11. The callback tests check whether DIME consumes each key. They cannot verify what the application does with it.

| Scenario | Expected | Result |
|---|---|---|
| Notepad, list open, press `Backspace` | Notepad deletes the character. The list closes. | Passed |
| Notepad, list open, press `Delete` | Notepad handles the key. The list closes. | Passed |
| Notepad, list open, press `Enter` | Notepad inserts a new line. The list closes. | Passed |
| Notepad, list open, press `1` | Notepad inserts `1`. The list closes. | Passed |
| Notepad, list open, press `Shift` and `1` | DIME inserts the first phrase. | Passed |
| Notepad, list open, press `Left` | The caret moves left. The list closes. | Passed |
| Notepad, list open, press `Home` | The caret moves to the start of the line. The list closes. | Passed |
| Notepad, list open, press `Down` | The list closes. The list does not expand. | Passed |
| Notepad, grid expanded with the mouse, press `Down` and `Right` | The selection moves in the grid. | Passed |
| Notepad, grid expanded, press `Esc` two times | The grid collapses. Then the list closes. | Passed |
| Notepad, list open, press `Right`, `Up`, `End`, `PageUp`, `PageDown` | DIME passes the key to Notepad. The list closes. | List closure verified for each key. The callback test confirms that DIME releases the key. |
| Notepad, list open, press `Insert` or `Space` with no selection | The list closes. | Passed for both keys. |
| Notepad, grid expanded, press `PageUp`, `PageDown` | The page changes in the grid. | Verified in the presenter test only. |
| Notepad, list not expanded, press `Esc` | The list closes. | Passed |
| Notepad, list open, press bare `Shift` | The configured language switch still works. | With `IMEShiftMode=0`, releasing Shift switched to English and closed the list. |
| Run dialog, list open, press `Backspace` | The dialog deletes the character. The list closes. | Passed. The input length changed from 1 to 0. The list closed. |

## Changed files

| File | Purpose |
|---|---|
| [KeyEventSink.cpp](../src/KeyEventSink.cpp) | Add `_DismissPhraseForPassedKey`. Call it in `OnTestKeyDown` and `OnKeyDown`. Pass the grid state to `IsVirtualKeyNeed`. |
| [KeyProcesser.cpp](../src/KeyProcesser.cpp) | Pass the navigation keys to the application in phrase mode when the grid is not expanded. |
| [CompositionProcessorEngine.h](../src/CompositionProcessorEngine.h) | Add the `gridExpanded` parameter. |
| [UIPresenter.h](../src/UIPresenter.h), [CandidateWindow.h](../src/CandidateWindow.h), [HorizontalCandidateWindow.h](../src/HorizontalCandidateWindow.h) | Report the expanded state of the grid. |
| [DIME.h](../src/DIME.h) | Declare `_DismissPhraseForPassedKey`. |
| [TSFCoreLogicIntegrationTest.cpp](../src/tests/TSFCoreLogicIntegrationTest.cpp) | Check key routing, list dismissal, and grid selection. |
