# #163 A custom dictionary is not overwritten after a read failure

## Reproduction

1. Make sure that a custom dictionary (自建詞庫) has some rows.
2. Let another program hold the `*-CUSTOM.txt` file, or remove your read permission for it.
3. Open DIME Settings and open the custom dictionary page.
4. The editor is empty.
5. Type one new row and press 儲存.

The new row replaces the whole dictionary. All earlier rows are lost.

## Cause

The editor did not check the result of the file read. An unreadable file looked the same as a new dictionary.

## Correction

`SettingsWindow.cpp` now records a failed read.

- The editor shows a read error and is read-only.
- 儲存, 匯入 and 匯出 are disabled.
- A new read of the page tries the file again.
- 儲存 also stops when DIME cannot get the complete text from the editor.

A missing file is not an error. An empty file is not an error.

## Tests

Win32 Release Settings build: passed.

There is no automated test. The changed code runs only with the Settings window.

## Open checks

Run these checks on a virtual machine with a Settings program built from this change.

1. Save a custom dictionary with at least two rows. Record the SHA-256 of the TXT and CIN files.
2. Hold the TXT file with no sharing. Open the custom dictionary page.
3. Confirm the read error in the editor. Confirm that you cannot type.
4. Confirm that 儲存, 匯入 and 匯出 are disabled. Press Ctrl+S.
5. Change the window size. Confirm the same state.
6. Release the file. Confirm that both SHA-256 values are unchanged.
7. Open the page again. Confirm that the rows appear and that 儲存 works after an edit.
8. Delete the TXT file. Confirm an empty editor that accepts and saves a new row.
