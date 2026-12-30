# #168 Settings can decode UTF-16BE custom dictionaries twice

## Reproduction

Save a 自建詞庫 list as UTF-16BE with a byte order mark. Import it in the settings. The codes and texts are wrong characters.

## Cause

The UTF-16BE loader swapped each code unit after it had already assembled the correct value.

## Correction

The loader now converts each UTF-16BE code unit once.

## Tests

The x64 Release DIMETests build passed. UT_LT_05_LoadTextFile_Utf16BE_BOM passed.

## Open checks

- The new test without the correction.
- Import in a virtual machine.
