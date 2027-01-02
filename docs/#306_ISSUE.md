# Issue 306: A failed save can destroy the custom phrase table

Related: issue 181 (export).

## Cause

DIME opened the destination file with `CREATE_ALWAYS` or `w+`. This empties the old file before the first write. DIME did not check the write results.

## Fix

`src/SafeFile.h` saves a file in these steps:

1. Write a new file in the same folder.
2. Check each write, the flush, and the close.
3. Replace the old file with the new file. `ReplaceFileW` keeps the permissions and the attributes of the old file.

If a step fails, DIME removes the new file and keeps the old file. DIME shows a message to the user.

## Places

| Operation | File |
|---|---|
| Save and export in the settings window | `src/DIMESettings/SettingsWindow.cpp` |
| Save and export in the old dialog | `src/ConfigDialog.cpp` |
| Write of each `.cin` table | `src/Config.cpp` (`parseCINFile`) |
| Command line import and export | `src/DIMESettings/CLI.cpp` |

After a failed save in the settings window, the save button stays enabled.

## Limits

- The `.txt` file and the `.cin` file are saved one after the other. If the second save fails, the `.txt` file is new and the `.cin` file is old. DIME tells the user to save again.
- The old dialog can close after a failed save. The old file stays, but the edits in the dialog are lost.
- If a destination is a symbolic link, the replacement can change the link itself. This case is not tested.
- `CConfig::WriteConfig` still writes the settings `.ini` file in place. This issue does not include it.

## Tests

`src/tests/CINParserTest.cpp` has tests for a failed write, a failed replace of a text file, a failed replace of a table, and a successful save. The tests use only a folder in `%TEMP%`.
