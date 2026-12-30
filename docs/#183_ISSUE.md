# #183 An installer rollback restores the earlier IME registration

## Reproduction

1. Install DIME.
2. Start a repair or an uninstallation, and let it fail after the registration step. A full disk or a locked file can do this.
3. Windows Installer rolls back the files.

The registration does not come back, or the rollback removes it. DIME is installed but not in the input method list.

## Cause

The rollback actions could only unregister. Nothing recorded the registration that existed before the operation.

## Correction

- Two new custom actions read the registered DLL path in the 32-bit and the 64-bit registry view before any change.
- A rollback action registers that DLL again with the matching `regsvr32`. It is scheduled directly after `InstallInitialize`, so it runs after the other rollback actions.
- A view that had no registration stays unregistered.
- A damaged registration that cannot be read counts as none. It does not stop the repair or the uninstallation.

## Tests

No installer ran. The installer sources were compiled with placeholder files. The rule for a damaged registration was added after these checks. The build of the pull request compiles it.

| Check | Without the correction | With the correction |
|---|---|---|
| Custom action DLL builds for x64 and Win32 | Passed | Passed |
| Both MSI packages and the NSIS script compile | Passed | Passed |
| Actions that record the earlier registration | None | Before `ConfirmAndRemoveNsisInstall` (sequence 1499) |
| Actions that restore it in a rollback | None | Directly after `InstallInitialize` |

The values come from the tables of the compiled packages. They show the order of the actions. They do not show the behaviour of a rollback.

## Open checks

Use a virtual machine with a snapshot. Record both registry views before and after each case.

1. Repair with a forced failure after registration. Confirm the earlier paths.
2. Uninstallation with a forced failure after unregistration. Confirm the earlier paths.
3. Fresh installation with a forced failure. Confirm that both views stay unregistered.
4. x64: let the 32-bit registration fail after the 64-bit registration. Confirm the earlier state of both views.
5. Repeat on 32-bit Windows and on ARM64.
6. Run the same failures through the bundle. Confirm that it reports failure.
7. Normal installation, upgrade, repair and uninstallation. Confirm that they succeed.
8. Empty the registered DLL path, then repair and uninstall. Confirm that both succeed.
