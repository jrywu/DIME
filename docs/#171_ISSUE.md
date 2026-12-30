# #171 The settings update at start keeps your settings

## Reproduction

1. Change some settings.
2. Save the settings file (for example `ArrayConfig.ini`) as UTF-8 or ANSI in a text editor. DIME reads UTF-16 only. Or use a settings file from an older version that lacks some values.
3. Start a program that loads DIME, or open DIME Settings.

DIME writes the whole file again. When it could not read the file, default values replace all your settings. When the file lacks values, DIME adds whatever values it holds in memory.

## Cause

`CConfig::LoadConfig` sets the access rights of the settings folder. It then saved the whole settings file to record that step, also after a failed read.

DIME Settings had a second save without an action of the user. The program fills the box for the maximum composition length when it shows a page. Windows then reports a change of the box, and the program saved the settings. This occurred when the program opened and when the user selected an input method. It replaced a file that DIME could not read with default values.

## Correction

- The start does not save the settings file.
- DIME sets the access rights only after a successful read.
- After a failed read, DIME reads the file again at the next load.
- DIME records the access rights step only when Windows accepts the new rights.

- DIME Settings saves the maximum composition length only when the value changes. Opening and closing the program does not write the file.
- A save can follow a failed read, for example when the user changes one setting. DIME first copies the unreadable file to `<name>.ini.bak` in the same folder. A later copy gets the name `.bak2`, `.bak3`, and so on. DIME does not overwrite an earlier copy. If DIME cannot make the copy, it does not write the settings file.

The settings file records the access rights step at the next normal save.

A normal first start without a settings file still makes the file.

To get the old settings back, open the `.bak` file in a text editor, save it as UTF-16 LE, and give it the name of the settings file.

## Tests

x64 Release test build. The tests of the load use a settings file with one user value.

| Test | Without the correction | With the correction |
| --- | --- | --- |
| `Issue171_StartupLoad_KeepsFileThatLacksValues` | Failed | Passed |
| `Issue171_StartupLoad_KeepsFileThatCannotBeRead` (a UTF-8 file) | Failed | Passed |

The next tests run for Dayi, Array, Phonetic and Generic input. "Without" means the source of the first correction.

| Test | Without | With |
| --- | --- | --- |
| `Issue171_SettingsStart_WritesNothing` | Failed (see below) | Passed |
| `Issue171_SaveAfterFailedRead_KeepsTheFile` | Failed | Passed |
| `Issue171_FirstStart_MakesTheFile` | Passed | Passed |

The test project does not contain the settings window. `Issue171_SettingsStart_WritesNothing` repeats the steps of the window through `SettingsModel::ApplyMaxCodesText`. For the run without the correction, this function used the old rule: save each valid number.

Win32 Release Settings build: passed.

## Open checks

On a virtual machine:

- Confirm that a Microsoft Store app can still read the settings after a first start with this change.
- Save a settings file as UTF-8. Open DIME Settings, select each input method, and close the program. The file must not change.
- With the same file, change one setting. A `.bak` file with the old content must appear.
