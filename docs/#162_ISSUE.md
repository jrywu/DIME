# Issue #162: the horizontal candidate list goes out of the screen

## Report

Version 1.3.728, LibreOffice Draw. The text is near the left side of the screen, directly above the taskbar.
The candidates 1 to 8 are out of the screen. The right edge of the list is at the left edge of the text.

## Cause

`CBaseWindow::CalcFitPointAroundTextExtent` put the list at the right end of the text.
If the list crossed the right edge of the work area, the function used `x = text left - list width`.
Nothing limited this value to the left edge of the work area.
A narrow vertical list has room there. A horizontal list of 1400 pixels does not.

In the picture, the text goes from x = 413 to x = 543. The list is 1400 pixels wide, and 543 + 1400 is more than 1920.
The function gave x = 413 - 1400 = -987.

## Rule

- The complete window stays in the work area of the monitor of the text.
- The window goes below the text line. If there is no room below, it goes above the line.
- If there is no room at the right of the text, the window moves left only as much as necessary.
- If the window is wider than the work area, it starts at the left edge. The first candidate stays visible.
- If the window is too high for the two sides of the line, it goes beside the text. If there is also no room beside the text,
  the window stays in the work area and can cover the line.

## Changes

| Window | Change |
|--------|--------|
| All | `CalcFitPointAroundTextExtent` uses the rule. It is static and needs no window. |
| All | `TextPoint` selects the monitor. Text at the edge of a monitor no longer selects the next monitor. |
| Vertical list | The list gets its final width when it draws a long phrase. It then uses the rule again. |
| Horizontal list | The list uses the monitor of the text for its width. It calculates its rows again when the text is on a different monitor. |
| Notifications | `FitStackAroundText` gives the stack a different place if it leaves the work area, or covers the text line or the list. |

The associated phrases and smart selection use the same candidate list, so they use the same rule.

## Tests

- `WindowPositionTest.cpp` calculates the position for five monitors, five scales from 100% to 200%, and a taskbar at each side.
  The monitors include one at the left with negative coordinates.
- `Issue162_ListsStayInTheWorkArea` in `UIPresenterIntegrationTest.cpp` uses the real list windows with long phrases.
