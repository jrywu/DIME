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

## Check in a virtual machine

31 Dec 2026, Windows 11 x64, with a private test build of master and all fifteen open DIME 1.3 changes, this one included.

- DIME was removed while Notepad used it: exit code 0 and no restart request. After the next start of Windows, no program folder and no DIME file is left.

Not checked, or a known limit:

- ARM64 and 32-bit Windows.

| Tested file | SHA-256 |
| --- | --- |
| DIME-Universal.exe, bundle | `5c59f715cbd2177607ef785a914df0c57b35ca64e53c5a7050387a88338fe5ff` |
| DIME-64bit.msi | `a0171e664bc12c81bbb38cceee01994a1b34f7b6ab2f75b64f0ca6cd9c8a94f8` |
