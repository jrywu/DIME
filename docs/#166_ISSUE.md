# #166 Unsaved custom dictionary edits stay after resize and page changes

## Reproduction

1. Open DIME Settings and open the custom dictionary page.
2. Type a new row. Do not press 儲存.
3. Change the window size. The editor reads the file again, and the new row is gone.
4. Type the row again. Select another input method on the side bar, or close the window. The row is gone and DIME does not ask.

## Cause

The page destroyed the editor and made a new one at each layout change. Only the breadcrumb link checked for unsaved text.

## Correction

- A layout change keeps the edited editor, with its undo history.
- A change of input method or page, the close button, and 匯入 ask first: save, discard, or continue to edit.
- When the save fails, DIME stays on the page and keeps the text.

This change needs #165, which reports a failed save, and #163, which changes the same editor code. Apply #165, then #163, then #166.

## Tests

Win32 Release Settings build on #165 and #163: passed.

There is no automated test. The changed code runs only with the Settings window.

## Open checks

Run these checks on a virtual machine with a Settings program built from this change.

1. Type a row. Change the size, maximize and restore the window. Confirm that the row and undo stay.
2. Select another input method. Confirm the question. Select 取消. Confirm that the row stays.
3. Repeat with the breadcrumb link, a side bar entry that is not an input method, and the close button.
4. Select 否. Confirm that the file is unchanged.
5. Select 是. Confirm that the file has the row.
6. Type an invalid row. Select 是. Confirm that DIME stays on the page with the text.
7. Hold the CIN file. Select 是. Confirm the save error and that the text stays.
8. Make an edit, then press 匯入. Confirm the question.
9. Confirm that 儲存 stays enabled after a size change.
10. Save a large dictionary, more than 64,000 characters. Confirm that the save succeeds. The save now stops when the length of the editor text differs from the length of the copied text.
