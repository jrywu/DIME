# #222 DIME cannot load a second time in the same program

## Observed

A program unloads DIME.dll and loads it again. The second load can fail with error 1114, and DIME is then not available in this program.

Expected: DIME loads each time.

## Cause

DIME registers window classes when it loads. It did not remove them when it unloads. Windows keeps them, so the next load finds the names in use.

## Correction

- DIME removes its window classes when a program unloads DIME.dll.
- If a class still exists because a window uses it, DIME accepts it only when it belongs to the same code.

## Tests

- x64 and Win32 Release builds: passed.
- `DllLoadsAgainAfterAnUnload` loads and unloads a copy of DIME.dll 20 times, and once with a window that stays open. It runs in the virtual machine.

## Check in a virtual machine

The check in a virtual machine follows. This document gets the result.
