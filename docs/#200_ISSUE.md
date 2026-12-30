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

## Open checks

On a virtual machine:

1. Upgrade from the released 1.3.644 with the MSI and with the bundle. Confirm all files, both registry views and typing.
2. Upgrade with changed table content while the table is held open. The table content of this version differs from 1.3.644. Record the exit code and the scheduled file operations. Confirm the table after a restart.
3. Restart after an upgrade. Confirm the files.
4. Type after an upgrade.
5. Force a failure late in an upgrade. Confirm the rollback.
6. 32-bit Windows.
7. ARM64.
