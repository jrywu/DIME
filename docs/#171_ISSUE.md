# #171 The settings update at start keeps your settings

## Reproduction

1. Change some settings.
2. Save the settings file (for example `ArrayConfig.ini`) as UTF-8 or ANSI in a text editor. DIME reads UTF-16 only. Or use a settings file from an older version that lacks some values.
3. Start a program that loads DIME, or open DIME Settings.

DIME writes the whole file again. When it could not read the file, default values replace all your settings. When the file lacks values, DIME adds whatever values it holds in memory.

## Cause

`CConfig::LoadConfig` sets the access rights of the settings folder. It then saved the whole settings file to record that step, also after a failed read.

## Correction

- The start does not save the settings file.
- DIME sets the access rights only after a successful read.
- After a failed read, DIME reads the file again at the next load.
- DIME records the access rights step only when Windows accepts the new rights.

The settings file records the step at the next normal save.

## Tests

x64 Release test build. Both tests use a settings file with one user value.

| Test | Without the correction | With the correction |
| --- | --- | --- |
| `Issue171_StartupLoad_KeepsFileThatLacksValues` | Failed | Passed |
| `Issue171_StartupLoad_KeepsFileThatCannotBeRead` (a UTF-8 file) | Failed | Passed |

Win32 Release Settings build: passed.

## Open checks

On a virtual machine, confirm that a Microsoft Store app can still read the settings after a first start with this change.
