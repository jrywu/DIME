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
- Both settings windows are checked in the virtual machine.

## Check in a virtual machine

The check in a virtual machine follows. This document gets the result.
