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
- `Lifetime_DisconnectInsideWindowDestroyKeepsObjectsAlive` closes DIME inside the close of each window. It runs in the virtual machine, because it opens windows.

## Check in a virtual machine

The check in a virtual machine follows. This document gets the result.
