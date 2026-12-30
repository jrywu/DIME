# #223 A setting of one input method can move to another input method

## Observed

Turn on 繁簡 output in 行列. Switch to an input method that has no settings file yet. It also starts with 繁簡 output, and DIME saves this value in the new file. A missing line in a settings file has the same effect.

Expected: An input method without a saved value uses its own default.

## Cause

All input methods share the same settings in memory. Before DIME read a settings file, it set only a part of them to their defaults.

## Correction

- DIME sets all settings to the defaults of the input method before it reads or makes its file.
- After DIME makes a new file, it reads the file of the next input method again.

## Tests

- x64 and Win32 Release builds: passed.
- `MissingModeSettings_DoNotCarryOrReplacePreviousMode`: passed.

## Check in a virtual machine

31 Dec 2026, Windows 11 x64, with a private test build of master and all fifteen open DIME 1.3 changes, this one included.

- 繁簡 output in one input method does not move to another input method.
- The complete test assembly passed, 747 of 747.

| Tested file | SHA-256 |
| --- | --- |
| DIME-Universal.exe, bundle | `5c59f715cbd2177607ef785a914df0c57b35ca64e53c5a7050387a88338fe5ff` |
| DIME-64bit.msi | `a0171e664bc12c81bbb38cceee01994a1b34f7b6ab2f75b64f0ca6cd9c8a94f8` |
