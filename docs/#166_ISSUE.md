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

## Checks in a virtual machine

31 Dec 2026, Windows 11 x64, with a private test build of master `af2526b` and eighteen corrections, this one included.

- DIME asks before unsaved rows are lost.
- A failed save keeps the page and the text.
- A dictionary with 95,019 characters is saved completely.

| Tested file | SHA-256 |
| --- | --- |
| DIMESettings.exe | `334cb70abdf6a15e26e81d8ea977ccbafbc0a34233c5b44b01a3e0b0744e9869` |
