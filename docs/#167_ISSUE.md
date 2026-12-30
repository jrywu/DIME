# #167 Custom dictionary import can drop an accepted row with leading whitespace

## Reproduction

Add the row `␠␠a<Tab>中` (two spaces before the code) to 自建詞庫 in the settings and save. The settings accept the row. Type `a`. DIME does not find 中.

## Cause

The check of the rows ignores spaces before the code. The conversion to the CIN file did not remove them, so the table had another code than the one that was checked.

## Correction

Custom-table parsing trims accepted key whitespace before it writes the CIN row.

## Tests

The x64 Release DIMETests build passed. ParseCIN_CustomTableMode_TrimsAcceptedLeadingWhitespace passed.

## Checks in a virtual machine

30 Dec 2026, with a private test build of master `af2526b` and ten open corrections, this one included.

- On master, a row with spaces before the code was accepted, but typing the code did not find the text.
- With this change, the same row works after the save in the settings.

The new test failed on master without the correction.

| Tested file | SHA-256 |
| --- | --- |
| DIME.dll x64 | `87430b67e510b1f31f7ad6d9566b82d7857241fe27c6a9d2c3a8717a6c0f90ea` |
| DIMESettings.exe | `3d6a6ce5c8f7df06b45ef4a4a7f6b6429a327afb097ac2161d67d611e51a882e` |
