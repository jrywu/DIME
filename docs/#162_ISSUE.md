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
- `scripts/Test-ListPosition.ps1` types real keys at seven places at the edges of the screen. It compares two DLL files and takes pictures.

## Results on 2026-12-25

The tests ran in a VM with Windows 11 26H2 and one display of 1920 x 1080.

- `WindowPositionTest.cpp` with the old function: 4 of 9 tests fail. The test for the picture gives x = -987.
- `WindowPositionTest.cpp` with the new function: 9 of 9 tests pass.
- Real keys: "before" is 2.0.969 without the correction. "After" is 2.0.1045 with the correction. Each run has 35 windows.

| Scale | List | Font size | Windows out of the work area, before | After |
|-------|------|-----------|--------------------------------------|-------|
| 100% | horizontal | 12 | 0 | 0 |
| 100% | horizontal | 40 | 8 | 0 |
| 100% | vertical | 12 | 0 | 0 |
| 100% | vertical | 40 | 0 | 0 |
| 200% | horizontal | 12 | 1 | 0 |
| 200% | horizontal | 24 | 14 | 0 |
| 200% | vertical | 12 | 0 | 0 |
| 200% | vertical | 24 | 30 | 28 |

- The 28 windows are vertical lists of 994 or 1095 pixels. The work area has a height of 984 pixels.
  The list now starts at the top edge, so the first candidate is visible. The bottom of the list is out of the work area.
- In the middle of the screen, a high vertical list has no room above and below the line. It goes beside the text, as before.

## Limits

- The VM has one display. Only the calculated tests check more than one monitor, and a taskbar at the left, the top, or the right.
- The first version of the correction moved a notification without a known position onto the screen.
  Commit 0449f53 in `jrywu/emoji-han-2.0` corrects this and adds a test.
