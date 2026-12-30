# #224 A wide candidate list can start outside the left edge of the screen

## Observed

Type near the left edge with a wide horizontal candidate list that has no space at the right side. The list moves to the left side of the text, and its first candidates are outside the screen.

Expected: The first candidate is always on the screen.

## Cause

DIME moved the list left by its full width without a limit.

## Correction

- The left edge of the list stays in the work area of the screen.

## Tests

- x64 and Win32 Release builds: passed.
- Calculation for text at 10 and a list 100 wide: the list started at -90 and now starts at 0.

## Check in a virtual machine

31 Dec 2026, Windows 11 x64, with a private test build of master and all fifteen open DIME 1.3 changes, this one included.

- A wide horizontal list near the left edge starts on the screen.
- The complete test assembly passed, 747 of 747.

Not checked, or a known limit:

- With a font of 60 points or more, the top of the list can be above the screen.

| Tested file | SHA-256 |
| --- | --- |
| DIME-Universal.exe, bundle | `5c59f715cbd2177607ef785a914df0c57b35ca64e53c5a7050387a88338fe5ff` |
| DIME-64bit.msi | `a0171e664bc12c81bbb38cceee01994a1b34f7b6ab2f75b64f0ca6cd9c8a94f8` |
