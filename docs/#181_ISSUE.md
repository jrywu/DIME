# #181 Failed custom dictionary export can truncate an existing export file

## Reproduction

In Settings, export a custom dictionary to an existing TXT file when replacement fails. The existing file can be damaged before export completes.

## Cause

The export path wrote directly to the destination. Cleanup could also change the error number before the command line reported it.

## Correction

The export writes to a temporary file beside the destination. It replaces the destination after the write succeeds. The copy export preserves its error number after cleanup. This patch uses file helpers from #165. Apply #165 first.

## Tests

The x64 test build and Win32 Settings build passed. Two named tests passed for destination retention and error preservation. The destination-retention test failed without the correction, as expected.

## Open checks

Open check: In a Windows VM, export a custom table from Settings and the CLI to existing files that reject replacement.
