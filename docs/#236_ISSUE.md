# #236 Old DIME files stay on the computer after DIME is removed

## Observed

Remove DIME while another program still uses it. Renamed files such as `DIME.dll.<version>` stay in the program folder.

Expected: No DIME file stays after the next start of Windows. The installer does not ask for a restart.

## Cause

The removal tried to delete the renamed files only once. A file that was still open stayed for ever.

## Correction

- When DIME is removed, Windows deletes each remaining renamed file at its next start.
- An upgrade does not use this. The next installation deletes the files that an upgrade left.

## Tests

- The custom action DLL and both MSI packages (x64 and Win32) build in Release.
- The removal with an open DIME file runs in the virtual machine.

## Check in a virtual machine

The check in a virtual machine follows. This document gets the result.
