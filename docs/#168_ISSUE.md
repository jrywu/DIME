# #168 Settings can decode UTF-16BE custom dictionaries twice

## Reproduction

Save a 自建詞庫 list as UTF-16BE with a byte order mark. Import it in the settings. The codes and texts are wrong characters.

## Cause

The UTF-16BE loader swapped each code unit after it had already assembled the correct value.

## Correction

The loader now converts each UTF-16BE code unit once.

## Tests

The x64 Release DIMETests build passed. UT_LT_05_LoadTextFile_Utf16BE_BOM passed.

## Checks in a virtual machine

30 Dec 2026, with a private test build of master `af2526b` and ten open corrections, this one included.

- On master, a UTF-16BE file gave unreadable text after the import.
- With this change, the import and the save are correct, and typing a code gives its text.

The new test failed on master without the correction.

| Tested file | SHA-256 |
| --- | --- |
| DIME.dll x64 | `87430b67e510b1f31f7ad6d9566b82d7857241fe27c6a9d2c3a8717a6c0f90ea` |
| DIMESettings.exe | `3d6a6ce5c8f7df06b45ef4a4a7f6b6429a327afb097ac2161d67d611e51a882e` |
