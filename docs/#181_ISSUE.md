# #181 Failed custom dictionary export can truncate an existing export file

## Reproduction

In Settings, export a custom dictionary to an existing TXT file when replacement fails. The existing file can be damaged before export completes.

## Cause

The export path wrote directly to the destination. Cleanup could also change the error number before the command line reported it.

## Correction

The export writes to a temporary file beside the destination. It replaces the destination after the write succeeds. The copy export preserves its error number after cleanup. This patch uses file helpers from #165. Apply #165 first.

## Tests

The x64 test build and Win32 Settings build passed. Two named tests passed for destination retention and error preservation. The destination-retention test failed without the correction, as expected.

## Checks in a virtual machine

31 Dec 2026, Windows 11 x64, with a private test build of master `af2526b` and eighteen corrections, this one included.

- An export to a new and to an existing file works. When another program holds the file, DIME shows the error and keeps the file. This was checked in DIME Settings and with `--export-custom`.

| Tested file | SHA-256 |
| --- | --- |
| DIMESettings.exe | `334cb70abdf6a15e26e81d8ea977ccbafbc0a34233c5b44b01a3e0b0744e9869` |
