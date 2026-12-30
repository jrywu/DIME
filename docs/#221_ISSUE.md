# #221 An application can stop some seconds after it loses the focus

## Observed

Type with DIME in Notepad on Windows 11, then give the focus to a window of another program. Some seconds later, Notepad can stop with exception 0xc0000374 (heap corruption).

Expected: Notepad continues to run.

## Cause

When DIME closes its hint window or candidate window, Windows can call DIME again before the window is gone. This nested call deletes the window object that the first call still uses. The first call then writes to free memory. Windows finds the damage some seconds later and stops the program. Two crash dumps and a page heap run confirmed this for DIME 1.3.735.

## Correction

- DIME takes the window out of its list before it closes the window. A nested call then finds nothing to delete.
- DIME keeps its display object alive until the call ends.
- DIME makes no new hint window after its shutdown.

## Tests

- x64 and Win32 Release builds: passed.
- `Lifetime_DisconnectInsideWindowDestroyKeepsObjectsAlive` closes DIME inside the close of each window.

## Check in a virtual machine

31 Dec 2026, Windows 11 x64, with a private test build of master and all fifteen open DIME 1.3 changes, this one included.

- Notepad continues to run after it loses the focus, in 5 of 5 rounds of 30 seconds. Windows logged no crash.
- `Lifetime_DisconnectInsideWindowDestroyKeepsObjectsAlive` passed.
- The complete test assembly passed, 747 of 747.

| Tested file | SHA-256 |
| --- | --- |
| DIME-Universal.exe, bundle | `5c59f715cbd2177607ef785a914df0c57b35ca64e53c5a7050387a88338fe5ff` |
| DIME-64bit.msi | `a0171e664bc12c81bbb38cceee01994a1b34f7b6ab2f75b64f0ca6cd9c8a94f8` |
