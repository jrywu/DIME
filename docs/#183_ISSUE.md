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

## Checks in a virtual machine

31 Dec 2026, Windows 11 x64, with a private test build of master `af2526b` and eighteen corrections, this one included.

- A forced failure during a repair and during an uninstallation keeps the registration. With 1.3.644, the registration was gone.
- A forced failure during a fresh installation leaves nothing.
- Repair and uninstallation work with a damaged registration.
- Normal installation, repair and uninstallation return 0.

Not checked, or a known limit:

- ARM64 and 32-bit Windows.

| Tested file | SHA-256 |
| --- | --- |
| DIME-64bit.msi | `c4fbbe02478cb776c11310a2eb092f9830e4f9e7909e4c3cf6b764b5359bdef6` |
