# #238 A restart after an upgrade can delete a new DIME file

## Observed

An earlier installation told Windows to delete a DIME file at the next start. Upgrade DIME before that start. Windows can then delete the new file.

Expected: The new files stay.

## Cause

The installer removes such an old order before it copies the new files. It did not recognize orders that Windows writes with a number in front of the path. It could also remove an order that puts a new file in place.

## Correction

- The installer recognizes both forms.
- It removes only orders that delete a DIME file, and keeps orders that put a new file in place.

## Tests

- The custom action DLL and both MSI packages (x64 and Win32) build in Release.

## Check in a virtual machine

31 Dec 2026, Windows 11 x64, with a private test build of master and all twelve open DIME 1.3 changes, this one included.

- An upgrade from 1.3.730 with an old order to delete `DIME.dll`, and a restart: the new files stay.
- Upgrades from 1.3.644, 1.3.708 and 1.3.711: exit code 0, no restart request, one entry in the list of programs, and typing works in 大易, 行列, 注音 and 自建.

Not checked, or a known limit:

- ARM64 and 32-bit Windows.

| Tested file | SHA-256 |
| --- | --- |
| DIME-Universal.exe, bundle | `b6d170e3c049e5eae2f437c264bdfe24c461d14e9f43371c1f860b4282b63bb2` |
| DIME-64bit.msi | `73d345e26fdacf028ec8a9ba33c406758944ab1be52306287b2dfa879b2dbb11` |
