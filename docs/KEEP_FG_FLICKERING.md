# Candidate window flicker and first-key placement

**Implementation notes for [#140](https://github.com/jrywu/DIME/issues/140) · 18 December 2026**

Show the candidate list beside the selected cell on the first key. Use the cell bounds only during the transition to in-cell editing. Keep the [#135](https://github.com/jrywu/DIME/issues/135) timer unchanged. The measurements below explain the original proposal. See [Excel cell tracking](EXCEL_CELL_TRACKING.md) for the implementation and the results of 16 single-click trials.

## Two ways the list can flicker

| Symptom | Evidence | Action |
| --- | --- | --- |
| Another window covers the list | In Firefox, autocomplete opened above the associated phrase list. The list could blink as DIME raised it repeatedly. | Check window order. Keep keyboard focus in the host. |
| The list appears in two places | In Excel, the same candidate window moved from the formula bar to the cell. Its handle stayed the same throughout each trial. | Check the first position that DIME displays and the later text layout. |

### How DIME keeps the list visible

[Commit fc574d1](https://github.com/jrywu/DIME/commit/fc574d1) added a [30 ms timer](../src/UIConstants.h#L114). While the list is visible, the [callback](../src/CandidateWindow.cpp#L339-L408) checks up to 20 windows above it. It ignores hidden windows and windows with a width or height of 8 pixels or less. A qualifying window can trigger DIME to raise the list even if it does not overlap the list.

DIME raises the list with `HWND_TOPMOST` and `SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE`. The host keeps keyboard focus. Hiding the list stops the timer.

A DIME reverse-lookup hint could trigger the old check on every tick. Raising the list also updated its shadow. [Commit a595243](https://github.com/jrywu/DIME/commit/a595243) excluded DIME window classes. The host and DIME can share a process, so filtering by process ID would also exclude the host popup. The [reporter confirmed the fix in 1.3.655](https://github.com/jrywu/DIME/issues/135#issuecomment-4493257015). See the [Firefox investigation](%23135_ISSUE.md).

## What happened in Excel

I tested DIME Array 1.3.684.61218 in a blank Microsoft 365 Excel workbook on Windows 11 ARM64. I clicked one cell, pressed S once and cancelled before the next trial. I sampled the selection, the editor caret, the candidate window and the windows above it. Coordinates are physical screen pixels at 2280 × 1602.

Before typing, the worksheet (`EXCEL7`) exposed a cell-sized selection rectangle. Early Text Services Framework (TSF) reads described the formula bar. The selection disappeared as Excel created its in-cell editor (`EXCEL6`). The candidate moved when the editor caret appeared. No sample showed a qualifying window above the list. Sampling cannot exclude an event between readings.

| Cell | Selection bounds (left, top, right, bottom) | First observed list (x, y) | Predicted list (x, y) | Final list (x, y) | Time between observed positions |
| --- | --- | --- | --- | --- | --- |
| K7 | 1331, 682, 1460, 719 | 1331, 420 | 1460, 726 | 1458, 725 | 116 ms |
| G9 | 819, 754, 948, 791 | 819, 420 | 948, 798 | 946, 797 | 33 ms |
| J8 | 1203, 718, 1332, 755 | 1203, 420 | 1332, 762 | 1330, 761 | 37 ms |
| H10 | 947, 790, 1076, 827 | 947, 420 | 1076, 834 | 1074, 833 | 32 ms |

The predicted positions use the right edge and the bottom edge plus half the [shadow spread](../src/Define.h#L59). That matches the [existing placement rule](../src/BaseWindow.cpp#L480-L517) for these four rectangles. Every prediction was 2 pixels right and 1 pixel below the final position. This is a calculation from the trace. It does not measure first-paint latency. Do not hard-code those offsets.

The [earlier traces](TSF_CARET_TRACKING_RESEARCH.md) also show why a valid TSF result can describe the wrong place. A fresh read fixes the stale edit cookie. It can still return the formula bar before the editor is ready.

## First-key behavior

1. Capture the current selection at candidate creation while the grid still owns the caret. Use [GetGUIThreadInfo](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-getguithreadinfo). Convert [rcCaret](https://learn.microsoft.com/en-us/windows/win32/api/winuser/ns-winuser-guithreadinfo) from the caret owner's client coordinates to screen coordinates.
2. Check that the focused worksheet owns the selection. Use the cell when the initial TSF rectangle ends above the worksheet. A horizontal overlap check failed for columns near both edges. Direct formula-bar input, F2 and double-click editing follow the existing editor path.
3. Pass the selection to the existing placement calculation before the first visible paint. Keep this temporary position separate from the saved composition rectangle. In [CUIPresenter](../src/UIPresenter.cpp), check both the move inside `ToShowUIWindows` and the extent read after `Show` in `_StartCandidateList`. Either can expose the early formula-bar position. Keep processing keys immediately.
4. Reuse the fresh TSF read on focus and [layout change](https://learn.microsoft.com/en-us/windows/win32/api/msctf/nf-msctf-itftextlayoutsink-onlayoutchange). Keep the temporary position while the same editor range differs from the cell edges only by the border inset. Resume normal tracking when the editor range changes.
5. Discard the temporary position on cancellation, a different selection, an unrelated focus change, a new composition or a lost context. If an early formula-bar read placed the list beside the cell, keep that position until the editor supplies its geometry. Never reuse a previous cell. Leave phrase candidates, Game Mode and the floating 中／英 switch on their current paths.

The main risk is a stale selection. The [earlier probe study](CARET_TRACKING_PROBE.md#L158-L189) found that a cached location could stick to the first cell. A distance threshold also failed near the formula bar. A fixed wait would delay every affected first key and could still expire too early.

## Regression checklist

- Record the first key, first visible paint, each position change and the first valid editor layout. Compare the current and proposed builds on the same cells. Confirm that a candidate can be selected immediately.
- Require the first visible frame to appear beside the active cell. Check for a second jump, shadow flicker and loss of keyboard focus. Compare key-to-first-paint times across repeated cold and warm trials.
- Repeat with rapid cell changes, the top row, wide and merged cells, zoom changes, a hidden formula bar, scrolling, and cells near screen edges. Check both directions of placement. Verify F2, double-click and direct formula-bar editing separately.
- Add automated cases for repeated formula-bar reads, missing geometry, a late result from the previous cell, cancellation and an unrelated focus change. Verify that a normal text caret bypasses the workaround.
- Repeat the Firefox autocomplete test with reverse lookup and special-code hints enabled. Check Word, PowerPoint, Chrome, Edge, VS Code and native text controls. Keep the existing window order timer independent of placement.
