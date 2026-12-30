# #226 A wildcard search can miss a character

## Observed

A wildcard search removes the second of two different characters when Windows sorts both as equal. An example is U+9F9C and U+F907: both look like 龜.

Expected: The list shows both characters.

## Cause

DIME removed repeated results with the language comparison of Windows. This comparison treats some different characters as equal.

## Correction

- DIME compares the exact characters. The order of the table does not change.

## Tests

- x64 and Win32 Release builds: passed.
- `TableEngine_WildcardSearch_KeepsDistinctLocaleEqualCharacters`: passed.
- `Issue177_WildcardSearch_KeepsTableOrder`: passed.

## Check in a virtual machine

The check in a virtual machine follows. This document gets the result.
