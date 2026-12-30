# Issue #139 - Chinese input stops in the Copilot chat box

- **Repository** [jrywu/DIME](https://github.com/jrywu/DIME/issues/139)
- **Reported with** DIME v1.3.644 and v1.3.728
- **Status** The reporter confirmed on 2026-12-24 that v1.3.736 solves problem 1 in Word with Copilot. Problem 2 was found in the code. This change brings the same correction to `master`.

## Problem 1: The chat box receives English text

1. Open Word and the Copilot sidebar.
2. Click the chat box and type with DIME.

The chat box receives English letters after the first character. The keys that change the mode have no effect.

### Cause

Windows examines each top-level window that a thread destroys. If the window class has no `CS_IME` style and the thread has no focus window and no other visible window, Windows deactivates all text services of the thread. Commit `7279ef2` removed `CS_IME` from the candidate window and the notification window. DIME can then deactivate itself when it closes one of these windows.

### Correction

`_InitPopupWindowClass` in [BaseWindow.cpp](../src/BaseWindow.cpp) sets `CS_IME` again. `CShadowWindow` draws the window shadow, so the appearance does not change.

## Problem 2: A new candidate selection mode starts late

`_HandleCompositionInput` prepared the preselection before `_StartComposition` reloaded the settings. The first composition after a change used the old mode. It now reloads the settings first.

The list that the reporter described for this problem was 提示聯想字詞. It works as designed.

## Tests

| Test | What it checks |
|---|---|
| `Issue139_PopupWindowClasses_AreImeWindows` | The four popup window classes have `CS_IME`. |
| `Issue139_PreselectionUsesReloadedSelectionMode` | The first composition uses the new selection mode. |

On 2026-12-24 each test failed without its correction and passed with it. The full suite passed on x64 and Win32 with 716 tests each. These results are from the test branch of v1.3.736. The tests on `master` are open.

A VM test with a forced focus condition reproduced problem 1 without `CS_IME`. With `CS_IME`, both characters were Chinese. The reporter tested in Word with Copilot.

## Earlier crash with v1.3.644

The first report in this issue is a restart of Copilot with v1.3.644. The corrections `af713c6` and `c9a2f75` are on `master` since v1.3.698. A reporter wrote after a first test that v1.3.698 works in Copilot.
