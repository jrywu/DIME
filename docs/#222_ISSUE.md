# #222 DIME cannot load a second time in the same program

## Observed

A program unloads DIME.dll and loads it again. The second load can fail with error 1114, and DIME is then not available in this program.

Expected: DIME loads each time.

## Cause

DIME registers window classes when it loads. It did not remove them when it unloads. Windows keeps them, so the next load finds the names in use.

## Correction

- DIME removes its window classes when a program unloads DIME.dll.
- If a class still exists because a window uses it, DIME accepts it only when it belongs to the same code.

## Tests

- x64 and Win32 Release builds: passed.
- `DllLoadsAgainAfterAnUnload` loads and unloads a copy of DIME.dll 20 times, and once with a window that stays open.

## Check in a virtual machine

31 Dec 2026, Windows 11 x64, with a private test build of master and all twelve open DIME 1.3 changes, this one included.

- `DllLoadsAgainAfterAnUnload` passed: 20 rounds, and once with a window that stays open.
- The complete test assembly passed, 742 of 742.

| Tested file | SHA-256 |
| --- | --- |
| DIME-Universal.exe, bundle | `b6d170e3c049e5eae2f437c264bdfe24c461d14e9f43371c1f860b4282b63bb2` |
| DIME-64bit.msi | `73d345e26fdacf028ec8a9ba33c406758944ab1be52306287b2dfa879b2dbb11` |
