# Issue #142 - Associated phrase candidate leaks Esc and loses shifted symbols

- **Repository:** jrywu/DIME
- **Area:** Associated phrase candidate (`CANDIDATE_PHRASE`) key routing
- **Severity:** Medium (UX correctness - candidate cleanup leaks host shortcuts; shifted punctuation can be inserted as the base key)
- **Status:** The Esc and shifted-symbol fixes remain in place. Question mark and asterisk handling is closed. This change restores Backspace dismissal for an open associated phrase list.

## Problem Statement

### Backspace closes the list and deletes the committed character

When an associated phrase list is open after a character is committed, `Backspace` must close the list and keep that character. When no list is open, `Backspace` must keep its normal behavior. `Esc` closes the list. `Shift+1` through `Shift+0` keep their phrase-selection behavior.

The source cause was the `CANDIDATE_PHRASE` path in `IsVirtualKeyNeed`. It set candidate cancel for `VK_BACK` but returned `FALSE`. The host therefore received Backspace and deleted the committed character. The fix returns `TRUE` for Backspace in phrase mode and routes it to candidate cancel. The composing-mode Backspace path remains unchanged.

The automated test `Issue142_PhraseBackspace_IsEatenAsCandidateCancel` passes with this change and fails without it. The behavior in an application still needs a check in a virtual machine.

### An application can refuse the edit session

`OnTestKeyDown` leaves the list open for `OnKeyDown`. `OnKeyDown` asks the application for an edit session to close the list. An application can refuse this request. Before this change, `OnKeyDown` then gave `Backspace` or `Esc` to the application and left the list open. `OnKeyDown` now closes the list without an edit session and keeps the key. This applies only to a key that cancels the associated phrase list.

The older test `Issue160_PassedKeysClosePhraseListInBothCallbacks` expected that the application receives `Backspace`. `Backspace` is no longer in its list of passed keys. The test now checks `Backspace` and `Esc` through `OnTestKeyDown` and `OnKeyDown` with a context that refuses the request.

The original report tracks two user-visible failures while the associated phrase candidate window is visible.

### 1. Esc closes the phrase candidate but is also delivered to the app

Expected:

- Pressing `Esc` closes only the associated phrase candidate.
- DIME consumes the key.
- The host app does not receive `Esc`.

Observed:

- Pressing `Esc` closes the phrase candidate.
- The host app also receives `Esc`.
- In apps where `Esc` has application meaning, this can trigger an unwanted app action. The reported example is Super.

### 2. Shift+/ while phrase candidate is visible inserts `/` instead of `?`

Expected:

- User holds `Shift` and presses `/`.
- Associated phrase candidate is dismissed.
- The inserted character is `?`.

Observed:

- Associated phrase candidate is dismissed.
- The inserted character is `/`, as if the shifted printable was converted back to the base key.

## RC Analysis

### RC 1 - `OnTestKeyDown` mutates candidate state before `OnKeyDown`

The first attempted fix only adjusted `OnKeyDown`. That failed because the candidate can already be gone before `OnKeyDown` runs.

Current flow for hard candidate-cancel keys such as `Esc`:

1. `OnTestKeyDown` calls `_IsKeyEaten`.
2. `IsVirtualKeyNeed` sees `candidateMode == CANDIDATE_PHRASE` and `uCode == VK_ESCAPE`.
3. It returns `TRUE` and sets:

```cpp
Category = CATEGORY_CANDIDATE;
Function = FUNCTION_CANCEL;
```

4. `OnTestKeyDown` then immediately invokes the edit session for `CATEGORY_CANDIDATE / FUNCTION_CANCEL`:

```cpp
else if (KeystrokeState.Category == KEYSTROKE_CATEGORY::CATEGORY_CANDIDATE
    && KeystrokeState.Function == KEYSTROKE_FUNCTION::FUNCTION_CANCEL)
{
    _InvokeKeyHandler(...);
}
```

5. That cancels the phrase candidate during the test phase.
6. Later, `OnKeyDown` calls `_IsKeyEaten` again, but the phrase candidate may no longer exist, so the second decision can become "not eaten" or a different category.
7. Result: DIME visually closes the phrase candidate, but the host may still see `Esc`.

The important distinction:

- Generic associated-phrase cancel with a normal printable key intentionally returns `FALSE` so the host can also receive the user's key after DIME dismisses the phrase candidate.
- Hard control-key cancels like `Esc`, `Backspace`, `Delete`, etc. return `TRUE`; they must be handled in `OnKeyDown`, not destructively processed in `OnTestKeyDown`.

So `OnTestKeyDown` should only perform the early phrase-cancel edit session for candidate cancel states when `*pIsEaten == FALSE`.

### RC 2 - The one-line bare Shift fix is not enough

The first attempted fix changed the generic phrase-cancel fallback from:

```cpp
candidateMode == CANDIDATE_PHRASE
&& !(GetCandidateListPhraseModifier() == 0 && uCode == VK_SHIFT)
```

to:

```cpp
candidateMode == CANDIDATE_PHRASE
&& uCode != VK_SHIFT
```

That is still a valid guard: bare `VK_SHIFT` should not cancel an associated phrase candidate. But it does not explain the final `/` vs `?` output by itself.

The actual shifted-symbol loss happens later in the shifted-English handler.

When phrase candidate is visible and `Shift+/` is pressed, `_IsKeyEaten` has a phrase-specific branch:

```cpp
if (_candidateMode == CANDIDATE_MODE::CANDIDATE_PHRASE &&
    (Global::ModifiersValue & SHIFT_MASK) != 0 &&
    pwch && *pwch && iswprint(*pwch) && *pwch != L' ' &&
    !(*pCodeOut >= '0' && *pCodeOut <= '9'))
{
    Category = CATEGORY_COMPOSING;
    Function = FUNCTION_SHIFT_ENGLISH_INPUT;
    return TRUE;
}
```

That correctly routes the key to `_HandleCompositionShiftEnglishInput`.

But `_HandleCompositionShiftEnglishInput` treats non-digit symbols as legacy Shift-English output:

- CapsLock off: clear Shift and recompute the base symbol.
- CapsLock on: keep Shift and recompute the shifted symbol.

So even if `wch` arrives as `?`, the handler can deliberately convert it back to `/` when CapsLock is off.

That behavior may be intentional for normal Shift-English mode, but it is wrong for the associated-phrase dismissal case. In phrase dismissal, the user is not asking DIME to reinterpret Shift-English policy; they are continuing text input with the exact shifted printable they typed.

## Proposed Solution

### Fix 1 - Do not perform eaten candidate cancels inside `OnTestKeyDown`

In `OnTestKeyDown`, keep the early edit-session path for pass-through phrase cancellation only:

```cpp
else if (!*pIsEaten
    && KeystrokeState.Category == KEYSTROKE_CATEGORY::CATEGORY_CANDIDATE
    && KeystrokeState.Function == KEYSTROKE_FUNCTION::FUNCTION_CANCEL)
{
    _InvokeKeyHandler(pContext, code, wch, (DWORD)lParam, KeystrokeState);
}
```

This preserves the intended pass-through behavior for normal keys that dismiss associated phrase candidates, while preventing hard eaten cancels like `Esc` from destroying state before `OnKeyDown` handles them.

Also keep `OnKeyDown` from rewriting phrase-mode `Esc` candidate cancel into composing cancel:

```cpp
if (code == VK_ESCAPE &&
    !(_candidateMode == CANDIDATE_MODE::CANDIDATE_PHRASE &&
      KeystrokeState.Category == KEYSTROKE_CATEGORY::CATEGORY_CANDIDATE &&
      KeystrokeState.Function == KEYSTROKE_FUNCTION::FUNCTION_CANCEL))
{
    KeystrokeState.Category = KEYSTROKE_CATEGORY::CATEGORY_COMPOSING;
}
```

### Fix 2 - Bare Shift must not cancel associated phrase

Keep the generic phrase-cancel fallback from treating bare Shift as a cancellation key:

```cpp
if (candidateMode == CANDIDATE_MODE::CANDIDATE_PHRASE
    && uCode != VK_SHIFT)
{
    Category = CATEGORY_CANDIDATE;
    Function = FUNCTION_CANCEL;
    return FALSE;
}
```

This prevents a standalone `Shift` keydown from destroying the phrase candidate or modifier intent.

### Fix 3 - Preserve shifted printable symbols when dismissing phrase candidates

In `_HandleCompositionShiftEnglishInput`, capture phrase state before finalizing / canceling the candidate:

```cpp
const BOOL wasPhraseCandidate = (_candidateMode == CANDIDATE_MODE::CANDIDATE_PHRASE);
```

Then preserve `wch` for non-digit symbols only when the handler was entered from phrase candidate dismissal:

```cpp
else if (!wasPhraseCandidate)
{
    // Existing legacy symbol behavior:
    // CapsLock OFF -> base char, CapsLock ON -> shifted char.
}
```

Because `outputChar` is initialized as `wch`, skipping the legacy symbol recompute under `wasPhraseCandidate == TRUE` keeps `Shift+/` as `?`.

Do not change digit-row behavior. `Shift+1` must continue to participate in phrase selection and shifted-digit preferences.

## Regression Tests / Verification

Automated coverage to keep:

- `Issue142_PhraseEscape_IsEatenAsCandidateCancel` - pins the lower-level `Esc` routing as eaten candidate cancel.
- `Issue142_PhraseShiftOnly_DoesNotCancelCandidate` - pins that bare `VK_SHIFT` is not phrase cancel.

Manual verification still required because the failed behavior depends on the full TSF `OnTestKeyDown` -> `OnKeyDown` sequence and host key delivery:

| Scenario | Expected |
|---|---|
| Associated phrase visible, press `Esc` | Phrase candidate closes; app does not receive `Esc`. |
| Associated phrase visible, press bare `Shift` | Phrase candidate remains; no cancel, no commit. |
| Associated phrase visible, press `Shift+/` | Phrase candidate closes; `?` is inserted. |
| Associated phrase visible, press `/` | Phrase candidate closes; `/` follows existing pass-through / input behavior. |
| Associated phrase visible, press `Shift+1` | Phrase selection via shifted digit remains unchanged. |

## Files Expected To Change

| File | Purpose |
|---|---|
| `src/KeyEventSink.cpp` | Prevent destructive hard-cancel handling during `OnTestKeyDown`; preserve phrase Esc candidate-cancel category in `OnKeyDown`. |
| `src/KeyProcesser.cpp` | Do not treat bare `VK_SHIFT` as generic phrase-cancel input. |
| `src/KeyHandler.cpp` | Preserve shifted printable symbols when shifted-English input is entered from phrase candidate dismissal. |
| `src/tests/TSFCoreLogicIntegrationTest.cpp` | Add focused regression coverage for phrase Esc and bare Shift routing. |

## Checks in a virtual machine

31 Dec 2026, Windows 11 x64, with a private test build of master `af2526b` and eighteen corrections, this one included.

- Backspace and Esc close the 聯想字 list. The text stays, and the application does not get the key. This was checked in Notepad and in a 32-bit application.
- Shift+/ types `?` while the list is open.
- The complete test assembly passed, 743 of 743.

| Tested file | SHA-256 |
| --- | --- |
| DIME.dll x64 | `ac171f65e8e2f69d5ba9bccc45a0da5733db8e6bd62eff0451258d2f9fa81476` |
