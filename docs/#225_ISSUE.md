# #225 A hint window can appear at the height of earlier text

## Observed

Use two monitors, with one at the left of the main monitor. Type on the left monitor, then continue in a program on the main monitor. A hint such as 中文/英文 can appear at the height of the earlier text.

Expected: The hint appears at the current text position.

## Cause

Positions on a monitor at the left are negative. DIME tested and replaced the horizontal and the vertical value separately. It could keep one old value.

## Correction

- When one value of the position is not usable, DIME takes both values from the caret.

## Tests

- x64 and Win32 Release builds: passed.
- Calculation for an old position (100, -1) and a caret at (400, 500): the hint was at (100, 500) and is now at (400, 500).

## Check in a virtual machine

31 Dec 2026, Windows 11 x64, with a private test build of master and all fifteen open DIME 1.3 changes, this one included.

- The complete test assembly passed, 747 of 747. It includes the calculation of the hint position.

Not checked, or a known limit:

- Two monitors. The virtual machine has one monitor.

| Tested file | SHA-256 |
| --- | --- |
| DIME-Universal.exe, bundle | `5c59f715cbd2177607ef785a914df0c57b35ca64e53c5a7050387a88338fe5ff` |
| DIME-64bit.msi | `a0171e664bc12c81bbb38cceee01994a1b34f7b6ab2f75b64f0ca6cd9c8a94f8` |
