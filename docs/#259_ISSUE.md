# #259 A window can move to another screen

## Observed

Type on a screen that does not start at 0. The window does not fit at the left or at the top of that screen. The window then goes to another screen.

Expected: The window stays on the screen with the text.

## Cause

DIME set the position of the window to 0 in these cases. 0 is the edge of one screen only.

## Correction

- At the left, DIME uses the left edge of the work area of the screen.
- At the top, DIME uses the top edge of the work area of the screen.
- A window that fits keeps its place.

## Tests

- New unit tests calculate the position for screens left of, right of and above 0, and for a screen at 0.
- The five new tests passed on GitHub in x64 and Win32 Release. The installer build passed. Merged into `master` as 3e6bc806 ([#266](https://github.com/jrywu/DIME/pull/266)).
- Open: a check with two real screens.
