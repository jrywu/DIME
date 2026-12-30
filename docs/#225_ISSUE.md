# #225 A hint window can appear at the height of earlier text

## Observed

Use two monitors, with one at the left of the main monitor. Type on the left monitor, then continue in a program on the main monitor. A hint such as 中文/英文 can appear at the height of the earlier text.

Expected: The hint appears at the current text position.

## Cause

Positions on a monitor at the left are negative. DIME tested and replaced the horizontal and the vertical value separately. It could keep one old value.

## Correction

- When one value of the position is not usable, DIME takes both values from the caret.

## Tests

- x64 and Win32 Release builds: passed.
- Calculation for an old position (100, -1) and a caret at (400, 500): the hint was at (100, 500) and is now at (400, 500).

## Check in a virtual machine

The check in a virtual machine follows. This document gets the result.
