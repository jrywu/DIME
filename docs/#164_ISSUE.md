# #164 Two Settings command line updates keep both changes

## Reproduction

1. Run two commands at the same time, for example from two scripts:
   `DIMESettings.exe --mode dayi --set FontSize 17` and `DIMESettings.exe --mode dayi --set ColorMode 2`.
2. Read both values.

Sometimes one value is the old one.

A failed read has a related problem. When another program holds the file, the command reports success but saves nothing. When the file is not UTF-16, the command saves default values over your settings.

## Cause

Each command read the file, changed its copy and saved the whole file. Nothing made the second command wait. The command did not check the result of the read.

## Correction

- `--set` and `--reset` take a named lock for the read and the save. A second command waits up to 2 seconds, then returns an error.
- When the file cannot be read, the command changes nothing and returns exit code 2.

This change needs #171, which finds a failed read. Apply #171, then #164.

The Settings window does not take this lock.

## Tests

x64 Release test build on #171.

| Test | Without the correction | With the correction |
| --- | --- | --- |
| `Issue164_Set_KeepsTheChangeOfAnotherWriter` | Failed | Passed |
| `Issue164_SetAndReset_FailedReadChangesNothing` (a held file and a UTF-8 file) | Failed | Passed |

The first test holds the lock as a second writer and saves its own change during the command.

A second check ran two `DIMESettings.exe --set` processes at the same time, 200 times. Without the correction, one round lost a change. With the correction, no round lost a change.

Win32 Release Settings build: passed.

## Open checks

None for the command line.
