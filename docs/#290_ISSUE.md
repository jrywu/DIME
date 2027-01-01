# Issue #290: a failed repair leaves DLL backups and `InstallerState`

Public issue: https://github.com/jrywu/DIME/issues/290. DIME 2.0.

## Problem

The installer test failed two checks in `Matrix-MSI-Burn-PostRepair` (2691 of 2693 passed).

- `HKLM\SOFTWARE\DIME\InstallerState` stayed.
- A backup of `DIME.dll` stayed in `amd64` and in `x86`.

## Cause

1. Since the change for issue #257, a repair runs `EarlyRenameForValidate`.
2. This action renames `DIME.dll` to a backup and copies it back. It records the backup in `InstallerState`. It runs before the installation script.
3. The EXE repair of a product that the MSI installed fails with 1603 (SecureRepair). The test knows this limit.
4. The failure comes before the rollback action is in the script. No commit action runs. The backups and the key stay.

The last run that passed had the same 1603. A repair did not run `EarlyRenameForValidate` then.

- Failed run: https://github.com/jrywu/DIME/actions/runs/53181201363
- Passed run (commit 2b8e7c2b): https://github.com/jrywu/DIME/actions/runs/52979613717

## Fix

Both MSI files have two exit actions, `RestoreEarlyRenameOnError` and `RestoreEarlyRenameOnCancel`.
They call the existing function `RollbackMoveLockedDimeDll`. The C++ code did not change.

The function does these steps:

1. It moves each recorded backup back to its original path.
2. It deletes the `InstallerState` key.
3. It deletes the other `DIME.dll.*` backups in a folder that has a `DIME.dll`. If a file is in use, Windows deletes it at the next restart.

The actions do not run after a successful installation.
They do not run for a new installation or for the removal of the old product inside an upgrade.

Step 3 also runs when `EarlyRenameForValidate` did nothing. One example is a cancel of a downgrade. It then removes only old backups.

## Proof still needed

The job "Install and remove" of the GitHub build must show these results:

- Both MSI files build with the exit actions.
- `Matrix-MSI-Burn`: the log of the failed repair shows `RestoreEarlyRenameOnError`. No backup and no `InstallerState` stay.
- Scenario F1 (blocked downgrade): the log shows `RestoreEarlyRenameOnCancel`. Nothing was renamed, and DIME stays as it was.

The job does not prove these items:

- A restore after a failed upgrade. Scenario E2 makes an upgrade fail, but it removes the leftovers itself before its checks.
- A cancel after `EarlyRenameForValidate` renamed a file.
- A failed removal.
- A restore while a process holds the new `DIME.dll`.
- `DIME-32bit.msi`. The build makes it, but the test does not install it.

## DIME 1.3

`master` has the same repair condition in both MSI files. This change does not correct `master`.
