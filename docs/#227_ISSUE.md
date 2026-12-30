# #227 A file without codes can replace a working table

## Observed

Load a table file that has only comments or header lines. DIME accepts the file, and the input method then has no candidates.

Expected: DIME refuses the file and keeps the table.

## Cause

DIME did not check that the file has at least one code before it replaced the table.

## Correction

- DIME looks for at least one code before it replaces the table. This applies to both settings windows and to the command `--load-main`.
- The own dictionary of the user can still be empty.

## Tests

- x64 and Win32 Release builds: passed.
- All 16 tests of the table reader and the four `LoadMain` tests passed. They include UTF-16 files, tabs, extra spaces and an empty own dictionary.
- `ParseCIN_MainTableWithoutCodes_KeepsDestination` and `LoadMain_TableWithoutCodes_KeepsTheOldTable` fail without the correction.

## Check in a virtual machine

31 Dec 2026, Windows 11 x64, with a private test build of master and all fifteen open DIME 1.3 changes, this one included.

- Both settings windows refuse a table without codes and show an error. The old table keeps its SHA-256.
- An empty own dictionary can be saved.
- `--load-main` returns 2 for a table without codes.
- The complete test assembly passed, 747 of 747.

| Tested file | SHA-256 |
| --- | --- |
| DIME-Universal.exe, bundle | `5c59f715cbd2177607ef785a914df0c57b35ca64e53c5a7050387a88338fe5ff` |
| DIME-64bit.msi | `a0171e664bc12c81bbb38cceee01994a1b34f7b6ab2f75b64f0ca6cd9c8a94f8` |
