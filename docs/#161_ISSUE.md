# Issue #161: Full-code auto-commit for custom input methods

## Reproduction

1. Load a custom CIN input method with a known maximum code length.
2. Enable full-code auto-commit.
3. Enter a complete code.
4. Confirm that the input method commits the matching candidate.

## Cause

The settings and candidate flow did not support auto-commit at the maximum code length defined by a custom table.

## Correction

The change adds a setting for generic custom input methods. It reads the maximum code length from the table and uses that value for auto-commit.

## Tests

The x64 Release test assembly built. Ten tests with the `Issue161` name prefix passed. The Win32 Release Settings project built.

## Checks in a virtual machine

30 Dec 2026, with a private test build of master `af2526b` and ten open corrections, this one included.

- 滿碼自動上字 is off by default, and the settings save it.
- With the setting on, a complete code with one candidate is committed without Space. A code with two candidates opens the list.
- DIME waits when 自建詞庫 has a longer code with the same start.
- The settings show the hint when 組字區最大長度 is too small.

| Tested file | SHA-256 |
| --- | --- |
| DIME.dll x64 | `87430b67e510b1f31f7ad6d9566b82d7857241fe27c6a9d2c3a8717a6c0f90ea` |
| DIMESettings.exe | `3d6a6ce5c8f7df06b45ef4a4a7f6b6429a327afb097ac2161d67d611e51a882e` |
