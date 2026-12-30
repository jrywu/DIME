# #165 Custom dictionary save can leave TXT and CIN files out of sync

## Reproduction

In Settings, change a custom dictionary entry and select Save while the CIN folder is unavailable. The save can report failure after it changes the TXT file.

## Cause

The save path could replace the TXT file before it knew that the CIN file could be replaced. A failed replacement could also move the old file to a backup name before returning an error.

## Correction

The save path prepares both files before it replaces either file. If replacement fails after it moves the old file to a backup, the code restores the file. If restoration fails, the code keeps the backup and reports its path for the TXT file.

## Tests

The x64 test build and Win32 Settings build passed. Four named tests passed for rollback, a missing table folder, a line without a value, and first save. The rollback test failed without the correction, as expected. A failed CIN conversion has no automated test. Code review confirms that the save calls `parseCINFile` before it replaces a file. The rare `ReplaceFileW` failure that removes the target could not be forced in a test.

## Open checks

The Settings window and the `--import-custom` command were not checked yet. Power loss between file replacements remains outside these tests.
