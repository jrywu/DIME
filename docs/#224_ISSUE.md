# #224 A wide candidate list can start outside the left edge of the screen

## Observed

Type near the left edge with a wide horizontal candidate list that has no space at the right side. The list moves to the left side of the text, and its first candidates are outside the screen.

Expected: The first candidate is always on the screen.

## Cause

DIME moved the list left by its full width without a limit.

## Correction

- The left edge of the list stays in the work area of the screen.

## Tests

- x64 and Win32 Release builds: passed.
- Calculation for text at 10 and a list 100 wide: the list started at -90 and now starts at 0.

## Check in a virtual machine

The check in a virtual machine follows. This document gets the result.
