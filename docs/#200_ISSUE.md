# #200 An upgrade can remove a table file that another program has open

## Reproduction

1. Install DIME 1.3 with the MSI.
2. Open `Array.cin` in the DIME program folder with a program that does not allow other programs to delete or rename it.
3. Upgrade to a later version.

The installer returns 3010. After a restart, DIME is still registered, but `Array.cin` is missing.

## Cause

The upgrade removed the old product before it installed the new files (`afterInstallInitialize`). The removal could not delete the open table. Windows Installer then scheduled the deletion for the next restart. The scheduled deletion removed the table that the new product needs.

## Correction

`DIME-32bit.wxs` and `DIME-64bit.wxs` use `MajorUpgrade Schedule="afterInstallExecute"`. The new product is installed first. The old product is removed afterwards. Windows Installer keeps a file that both products list under the same component.

The component identifiers of `DIME.dll`, `DIMESettings.exe` and the table files in this package are the same as in the released 1.3.644 package. Only `phone.cin` exists in the old package and not in the new one.

### Removed code

| Removed | Why it is not necessary |
|---|---|
| The `.cin` rename and copy-back in `MoveLockedDimeDll` | It prepared the tables for the removal of the old product before `InstallFiles`. That removal now comes after `InstallFiles` and keeps the shared tables. It also could not rename a table that was open without delete sharing. |
| The pending-rename cleanup for tables in `CleanupDimeDllBak` | It deleted the scheduled deletion that the early removal created. That deletion is no longer created. This cleanup runs at commit time, so it could also remove a replacement that this installation scheduled. |

The pending-rename cleanup for tables in `EarlyRenameForValidate` stays. It runs before the installation changes anything. It removes a deletion that an earlier, failed or unfinished upgrade left behind. The new order does not make it unnecessary.

`DIME.dll` handling does not change.

## Upgrade from 1.3.644

The old package runs its own actions when it is removed. The removal now happens after the new files are in place. The sources of tag `v1.3.644` and the tables of its released MSI show the following.

- Unregister: the old package does not unregister during an upgrade. Its unregister actions have the condition `NOT UPGRADINGPRODUCTCODE`.
- Delete: Windows Installer deletes `phone.cin` only. Both packages list the other files under the same components.
- Rename: **the old `MoveLockedDimeDll` action runs on the new files.** Its condition includes `UPGRADINGPRODUCTCODE`. It renames each new `DIME.dll` and each new table, and copies it back under the original name.
- `EarlyRenameForValidate` of the old package does nothing during an upgrade. Its code returns when `UPGRADINGPRODUCTCODE` is set.

Result of the rename: the content of each file stays the same if every copy succeeds.

**Known risk.** If a copy back fails, for example on a full disk, the file is missing. The commit action of the new product then deletes the renamed file, which is the only other copy. The installer still returns 0. This package cannot change the actions of an installed package.

The old action also removes scheduled file operations whose source is a table or `DIME.dll`. The effect on a replacement that this installation scheduled for an open table is not determined. See open check 2.

A table that was edited after installation can stay. Windows Installer keeps a file without a version number when it was modified after it was created.

## Order with #183 and #182

This change applies alone. It also applies after the changes of #183 and #182.

The capture actions of #183 stay correct. They run before the installation changes anything, and they do not run when the old product is removed by an upgrade. The restore actions are scheduled directly after `InstallInitialize`, so a rollback runs them after the rollback of the removal.

## Tests

There is no automated test. An installer test needs a real installation.

| Check | Without the correction | With the correction |
|---|---|---|
| Custom action DLL builds for x64 and Win32 | Passed | Passed |
| Both MSI packages compile with placeholder files | Passed | Passed |
| Sequence of `RemoveExistingProducts` | 1501, before `InstallFiles` (4000) | 6501, after `InstallExecute` (6500) |

A private development package with the same upgrade order was tested on x64 Windows 11. Upgrades with the MSI and with the bundle ran normally and with `Array.cin` held open. Each returned 0, asked for no restart, and left the file unchanged. That package also removed the cleanup in `EarlyRenameForValidate`, which this change keeps. The table content did not change in those upgrades.

## Checks in a virtual machine

31 Dec 2026, Windows 11 x64, with a private test build of master `af2526b` and eighteen corrections, this one included.

- An upgrade from 1.3.644 with changed tables, while Explorer uses DIME, returns 0 without a restart. All tables are present and correct.
- The bundle also returns 0 without a restart while a program holds the tables.
- A failure late in an upgrade restores 1.3.644 with all its tables.

Not checked, or a known limit:

- ARM64 and 32-bit Windows.
- The MSI asks for a restart (3010) when Restart Manager is off and a program holds a changed table. The table is correct after the restart.
- A table that the user edited in the program folder stays as it is.

| Tested file | SHA-256 |
| --- | --- |
| DIME-64bit.msi | `c4fbbe02478cb776c11310a2eb092f9830e4f9e7909e4c3cf6b764b5359bdef6` |
| DIME-Universal.exe, bundle | `b56d38f2a68c217bcf7ddb9f7d95d29349bb0cb3c6c80e468fc42e841ba9233c` |
