# Excel cell tracking during composition

[Issue #140](https://github.com/jrywu/DIME/issues/140) describes a candidate list that opens at the screen corner after a single click in Excel 2024. The first key starts editing the cell. DIME Array needs a position for the candidate list before Excel finishes creating the text caret.

**Use the selection for the first visible position.** Use a fresh Text Services Framework (TSF) read to track the text as editing continues. Keep keyboard focus in Excel.

## What Excel reports

These observations come from Microsoft 365 Excel 16.0.20625.20232 on Windows 11 ARM64. The window classes describe this version of Excel. Other versions can use different classes. DIME uses the normal TSF path when it cannot verify the worksheet selection.

| Stage | Windows focus and caret | Geometry available to DIME |
| --- | --- | --- |
| Single click | The worksheet window (`EXCEL7`) owns a cell-sized selection caret. | Windows supplies the selected cell bounds. |
| First composition key | The worksheet still has focus in the first samples. | TSF can return a valid rectangle for the formula bar. |
| Transfer to the editor | The selection disappears. The in-cell editor (`EXCEL6`) gets focus before its text caret exists. | The document manager can change. An earlier edit cookie can no longer authorize a read. |
| In-cell editing | The editor owns a narrow text caret. | A fresh TSF read supplies the composition rectangle in the cell. |

An edit cookie identifies the access that TSF grants for one edit session. In the original failure, a read after the focus change returned `TF_E_NOLOCK`. DIME had also cleared its saved rectangle. The presenter placed the list at (0, 7). A fresh read corrected that error. It still allowed the list to appear briefly below the formula bar.

The [Microsoft Bopomofo and DIME traces](TSF_CARET_TRACKING_RESEARCH.md) show the order of the geometry changes. Microsoft Bopomofo did not display a candidate list on the first key in those trials. DIME Array does.

## How DIME selects a position

### Capture the selection

[CUIPresenter::_StartCandidateList](../src/UIPresenter.cpp) clears the previous worksheet state. It attempts to capture a selection when it creates a candidate window for a composition range. A reused phrase list and a Game Mode list without a composition range bypass this step.

1. Require focus on an `EXCEL7` window. Read the current thread with [GetGUIThreadInfo](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-getguithreadinfo).
2. Require the grid to own both focus and a nonempty caret rectangle. [GUITHREADINFO](https://learn.microsoft.com/en-us/windows/win32/api/winuser/ns-winuser-guithreadinfo) expresses the rectangle in the caret owner's client coordinates.
3. Convert both corners to screen coordinates with [MapWindowPoints](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-mapwindowpoints). Check that the selection fits vertically inside the worksheet. Save the grid handle, the top of the grid and the cell rectangle.

Capture occurs at candidate creation. In the measurements, the selection was still available at that point. DIME does not reuse a location from the floating 中／英 switch or a previous cell.

### Place the list

Both the move before `Show` displays the window and the extent read after `Show` pass through `_LayoutChangeNotification`. Apply the same placement decision to both.

- While the grid has focus, verify that its selection still matches. During the transfer, accept only an `EXCEL6` editor under the same top-level window.
- Use the selected cell if the initial text rectangle has positive width and ends at or above the top of the worksheet. The formula bar can start to the right of column A or end to the left of the last visible column. Horizontal overlap is unreliable.
- Pass the chosen rectangle to [CBaseWindow::_GetWindowExtent](../src/BaseWindow.cpp). This retains the existing rules for placing the list above the text or to its left near screen edges.
- If the editor range fits inside the cell and its right and bottom edges differ only by the system edge metrics, keep the list at the selection. Remember that editor range. An identical read keeps the position stable. A different range resumes normal tracking.
- Keep the temporary placement separate from the saved composition range. A mismatched focus or selection, a different editor range, cancellation or a new list discards the temporary state.

### Handle focus and layout changes

[CTfTextLayoutSink](../src/TfTextLayoutSink.cpp) requests a fresh read for the current composition. [CGetTextExtentEditSession](../src/GetTextExtentEditSession.cpp) uses the cookie supplied to that read. DIME permits one pending request and cancels obsolete requests. The presenter accepts a zero-width caret with positive height.

The [document focus handler](../src/ThreadMgrEventSink.cpp) calls `OnDocumentFocusLost`. During the worksheet-to-editor transfer, DIME can keep an already visible list in place. This requires a pending cell position, a composition range, and the same foreground editor with no caret yet. DIME cancels the pending read. When the document regains focus, DIME requests fresh geometry.

The [thread focus handler](../src/ThreadFocusSink.cpp) still calls `OnKillThreadFocus` directly. Leaving the application hides the list. The [30 ms window order timer](KEEP_FG_FLICKERING.md) remains independent. This change adds no timer, sleep or polling loop to DIME.

## How to reproduce

Use a blank workbook. Enable DIME Array in Chinese mode with automatic composition. Press Escape twice between trials. Record the first visible list position and any changes before pressing another key.

| Test | Expected behavior |
| --- | --- |
| Click K7, G9, J8 and H10 once each. Press S after each click. | The list opens beside the current cell and stays there as the editor gains focus. |
| Repeat in A1, B9, C14 and Q23. | The formula bar width does not affect placement. The list fits above or beside the selected cell near an edge. |
| Press F2, or double-click a cell, before pressing S. | The editor caret controls placement. |
| Click inside the formula bar and press S. | The list follows the formula bar. |
| Change cells quickly. Cancel composition and start again. | No earlier cell supplies the new position. |
| Switch applications during composition. | The candidate list leaves the screen when Excel loses focus. |

Run the tests whose names start with `Issue140_` in [UIPresenterIntegrationTest.cpp](../src/tests/UIPresenterIntegrationTest.cpp). The automated tests exercise rectangle selection, repeated reads, focus loss, cancellation, edit cookies and invalid geometry. Use Excel to verify the actual window classes, visibility and placement.

## Measurements on 18 December 2026

The tested VM used a 2280 × 1602 screen. I sampled visible candidate windows, focus, caret bounds and window order. Values below are the top-left corner of the candidate list in screen pixels. The intervals measure how long the original position persisted between samples. They do not measure keystroke latency.

| Cell | First position before the workaround | Correction interval | Stable position with the workaround |
| --- | --- | --- | --- |
| K7 | 1331, 420 | 116 ms | 1460, 726 |
| G9 | 819, 420 | 33 ms | 948, 798 |
| J8 | 1203, 420 | 37 ms | 1332, 762 |
| H10 | 947, 420 | 32 ms | 1076, 834 |

The first prototype checked horizontal overlap with the formula bar. It missed A1, B9, C14 and Q23. The measured bottom of the formula bar was y = 413. The grid began at y = 430. DIME now checks the actual grid boundary on each capture. It has no hard-coded screen coordinates.

I sampled 16 single-click trials with the final local DLL. Each trial kept one list position through the transition to the editor. No sample showed the list disappearing and returning before cancellation.

| Condition | Cells or action | Result |
| --- | --- | --- |
| 100% zoom | K7, G9, J8, H10 | See the table above. |
| Screen edges | A1, B9, C14, Q23 | The list stayed at (180, 510), (308, 798), (436, 384) and (1905, 708), respectively. |
| 120% zoom | Four rapid changes of selection | Each first key used the new selection. |
| Merge and center | E6 through G6 | The list stayed below the left edge of the merged cell at (563, 690). The text was centered. The list follows the wide cell boundary in this case. |
| After scrolling | Row 25 at the top of the sheet, three different cells | Each list opened beside the current cell. |

I also checked F2 in M11, double-click in E14 and direct input in the formula bar. Each used the intended editing area. The list disappeared when I switched to VS Code. In G9, I typed 希 and clicked 望. The cell displayed 希望.

The installed ARM64EC DLL reported version 1.3.684.61218. Its SHA-256 was `7E0812F1BACFEC30047E76ECD6F002E65187112DC21FF316701B29B24293105B`. Earlier local trials shared the version number. The hash distinguishes the tested binary.

VSTest reported 645 passes in each of five configurations. I checked all seven `Issue140_` results in ARM64 Release, Win32 Debug and Release, and x64 Debug and Release. Some unrelated settings tests can return before their assertions when dialog creation fails. The logs include error 1406 and a skipped common dialog. The pass count does not establish full settings coverage.

I also checked a new Notepad process with the same DLL hash. The list followed two keystrokes in a blank window and closed on Escape. The [earlier application checks](TSF_CARET_TRACKING_RESEARCH.md#checks-in-other-applications) used the preceding build.

These observations cover one Windows 11 VM. Window sampling can miss a change between samples. I did not test Excel 2024, a hidden formula bar, multiple monitors or every display scale.
