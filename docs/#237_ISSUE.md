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
- Limit: an old uninstaller that needs more than 2 minutes can still delete new files. The log states this.

## Check in a virtual machine

31 Dec 2026, Windows 11 x64, with a private test build of master and all twelve open DIME 1.3 changes, this one included.

- Upgrades from 1.2, one with its uninstaller and one with the uninstaller renamed: exit code 0, no restart request, one entry in the list of programs, and typing works in 大易, 行列, 注音 and 自建.

Not checked, or a known limit:

- `phone.cin` of DIME 1.2 stays in the program folder after the upgrade.
- ARM64 and 32-bit Windows.

| Tested file | SHA-256 |
| --- | --- |
| DIME-Universal.exe, bundle | `b6d170e3c049e5eae2f437c264bdfe24c461d14e9f43371c1f860b4282b63bb2` |
| DIME-64bit.msi | `73d345e26fdacf028ec8a9ba33c406758944ab1be52306287b2dfa879b2dbb11` |
