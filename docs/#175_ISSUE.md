# #175 Diagnostic logs do not record typed text, and only you can read them

## Reproduction

This concerns a diagnostic build (`DEBUG_PRINT`). Release builds write no log.

1. Run a diagnostic build of DIME.
2. Type some text.
3. Open `%APPDATA%\DIME\debug-<program>-<pid>.txt`.

The log holds typed characters, key codes, candidate text, table keys and file paths. It inherits the access rights of the folder, so more accounts and apps can read it.

## Cause

Log calls wrote the values of keys, text and paths. The log file kept the inherited access rights.

## Correction

- Log calls write lengths, counts and states. They do not write typed characters, key codes, candidate text, keys or user file paths.
- The log file has a protected access list: the current user and SYSTEM. If DIME cannot set it, DIME writes nothing to the log.

A diagnostic build in a Microsoft Store app can therefore write no log.

## Tests

x64 Release test build with `/DDEBUG_PRINT`. The tests are compiled only in this build.

| Test | Without the correction | With the correction |
| --- | --- | --- |
| `Issue175_DiagnosticLog_HasNoTypedKeysOrPaths` | Failed | Passed |
| `Issue175_DiagnosticLog_AllowsOnlyUserAndSystem` | Failed | Passed |

The first test checks the composition key check, a file open and one key press. Other log calls were checked by reading the source.

Win32 Release Settings build: passed.

## Checks in a virtual machine

30 Dec 2026, with a private test build of master `af2526b` and ten open corrections, this one included.

- The log of a diagnostic build has no typed text, no candidate and no user path after typing, selection and use of 自建詞庫.
- Only the user and SYSTEM have access to the log. Another standard user could not open it.

| Tested file | SHA-256 |
| --- | --- |
| DIME.dll x64, diagnostic build | `59ad0e831f34b8e2417e72f10b2ec4f8085b75cccab1684ff3b9584e5a6db70f` |
