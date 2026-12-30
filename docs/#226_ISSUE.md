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

31 Dec 2026, Windows 11 x64, with a private test build of master and all fifteen open DIME 1.3 changes, this one included.

- A 注音 wildcard search with 字集查詢範圍 Unicode ExtAB lists U+9F9C and U+F907 as separate entries.
- The complete test assembly passed, 747 of 747.

| Tested file | SHA-256 |
| --- | --- |
| DIME-Universal.exe, bundle | `5c59f715cbd2177607ef785a914df0c57b35ca64e53c5a7050387a88338fe5ff` |
| DIME-64bit.msi | `a0171e664bc12c81bbb38cceee01994a1b34f7b6ab2f75b64f0ca6cd9c8a94f8` |
