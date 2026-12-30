# #237 An upgrade from DIME 1.2 can lose new files

## Observed

Upgrade from DIME 1.2. The old uninstaller can delete files that the new version has just installed. The old entry can also stay in the list of programs.

Expected: The new version is complete, and the old entry is gone.

## Cause

The old uninstaller starts a copy of itself and ends at once. The installer waited only for the first process, so the copy still ran during the new installation.

## Correction

- The installer starts the old uninstaller so that it makes no copy, and waits for it, for up to 2 minutes.
- If the old uninstaller is missing, fails or needs more time, the installation continues and writes this to its log.
- At the end, the installer removes the old entry and the old uninstaller.

## Tests

- The custom action DLL and both MSI packages (x64 and Win32) build in Release.
- The upgrade from DIME 1.2, with and without its uninstaller, runs in the virtual machine.
- Limit: an old uninstaller that needs more than 2 minutes can still delete new files. The log states this.

## Check in a virtual machine

The check in a virtual machine follows. This document gets the result.
