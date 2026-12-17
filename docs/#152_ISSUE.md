# Issue #152 - Wildcard input can close the host application

- **Repository** [jrywu/DIME](https://github.com/jrywu/DIME/issues/152)
- **Reporter** sylar633232
- **Area** Incremental candidate lookup and display
- **Reported versions** 1.3.644 and 1.3.666.60713
- **Severity** High. The host application can close while the user types.
- **Status** Fixed in source and verified with automated tests on 2026-12-17.

## Problem Statement

The reporter entered a code containing `*` in Notepad on Windows 11. Notepad closed. WinDbg showed an unhandled `std::bad_array_new_length` exception in `DIME.dll`.

The reporter used a custom Cangjie table and reported a difference between Cangjie and phonetic reverse lookup. The original table was unavailable. A small test table reproduced the exception without reverse lookup.

### Reproduction

1. Use Generic mode with a table that maps `a` to 日 and `aba` to 明.
2. Enable **打字時同步組字** (`AutoCompose`) to show candidates as you type.
3. Enter `a*`. Repeat with `*a` and `a**`.

**Expected behavior**

DIME shows both candidates. For `a*`, 日 has no remaining key. 明 shows the final `a`. The application stays open.

**Observed behavior before the fix**

The incremental search returned the correct candidates. DIME threw an exception when the candidate window tried to copy the remaining keys for 日.

## RC Analysis

### A wildcard can match an empty string

In [KeyHandler.cpp](../src/KeyHandler.cpp), `_HandleCompositionInputWorker` requests incremental candidates when `AutoCompose` is enabled. The candidate window also receives the remaining keys for display.

In [CompositionProcessorEngine.cpp](../src/CompositionProcessorEngine.cpp), `GetCandidateList` advanced the key pointer by the input length. It then subtracted that length from the matched key length. Both operations assumed that the matched key was at least as long as the input.

| Input | Matched key | Previous length calculation | Correct remaining keys |
|---|---|---|---|
| `a*` | `a` | 1 − 2 wraps to the largest unsigned value | None |
| `*a` | `a` | 1 − 2 wraps to the largest unsigned value | None |
| `a**` | `a` | 1 − 3 also wraps | None |
| `a**` | `aba` | 3 − 3 = 0 | None |
| `a*` | `aba` | 3 − 2 = 1 | `a` |

### The candidate window uses the invalid length

For `a*` matching `a`, the x64 test measured a remaining length of `18446744073709551615`. In [CandidateWindow.cpp](../src/CandidateWindow.cpp), `CCandidateWindow::_AddString` used this value to allocate a `WCHAR` array. The allocation threw `std::bad_array_new_length`.

An isolated x64 test reproduced the exception in four of 24 cases. A bounds check prevented all four exceptions. Repeating the test with the original code reproduced the same four failures.

## Proposed Solution

Check the lengths before advancing the pointer or subtracting the input length. If the matched key is shorter than or equal to the input, clear the remaining key range. Keep the candidate text. For longer keys, keep the existing display rule.

This change leaves wildcard matching, candidate order, and reverse lookup unchanged.

## Regression Tests / Verification

`TableDictionaryEngineTest::IncrementalWildcardKeepsShorterCandidateKeysInBounds` calls the production `GetCandidateList` method with a two-entry table. It checks that both candidates remain present. It checks the length of each remaining key range and the character in each nonempty range.

The new test failed on the original code and passed after the fix. The ARM64 Release baseline had 620 passing tests. All 620 still passed after the fix. The new test raised the count to 621.

| Platform | Configuration | Passed | Failed |
|---|---|---:|---:|
| ARM64 | Release | 621 | 0 |
| Win32 | Debug | 621 | 0 |
| Win32 | Release | 621 | 0 |
| x64 | Debug | 621 | 0 |
| x64 | Release | 621 | 0 |

The tests used a temporary profile to protect the user's settings. All six dictionary integration tests also passed with the Array and Dayi tables present.

The automated tests cover the engine. The original Notepad session and the reporter's custom table remain unverified.

## Files Changed

| File | Purpose |
|---|---|
| [CompositionProcessorEngine.cpp](../src/CompositionProcessorEngine.cpp) | Check the key length before calculating the remaining range. |
| [CompositionProcessorEngine.h](../src/CompositionProcessorEngine.h) | Give the test class access to the dictionary and input buffer in test builds only. |
| [TableDictionaryEngineTest.cpp](../src/tests/TableDictionaryEngineTest.cpp) | Exercise shorter, equal, and longer key matches for issue #152. |
