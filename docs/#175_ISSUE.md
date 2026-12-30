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

## Open checks

On a virtual machine with a diagnostic build:

1. Type, select candidates and use a custom dictionary. Confirm that the logs hold no typed text and no user path.
2. Confirm that another standard user cannot read a log.
