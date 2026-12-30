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

## Checks in a virtual machine

30 Dec 2026, with a private test build of master `af2526b` and ten open corrections, this one included.

- On master, a locked file gave an empty editor, and a save then replaced the rows.
- With this change, the editor shows the read error, and 儲存, 匯入 and 匯出 are off, also after a change of the window size. The file did not change.
- After the file was free, the page showed the rows, and a save worked.
- A missing file and an empty file gave an empty editor that accepts and saves a new row.

| Tested file | SHA-256 |
| --- | --- |
| DIMESettings.exe | `3d6a6ce5c8f7df06b45ef4a4a7f6b6429a327afb097ac2161d67d611e51a882e` |
