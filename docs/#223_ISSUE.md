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

The check in a virtual machine follows. This document gets the result.
