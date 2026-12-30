# #182 The installer reports a failed IME registration

## Reproduction

1. Make `regsvr32` fail for `DIME.dll` during an installation. A policy or a security product can do this.
2. Run the installer.

The installer reports success. DIME does not appear in the input method list.

## Cause

The MSI registration actions had `Return="ignore"`. The NSIS script did not read the exit code of `regsvr32`.

## Correction

- `DIME-32bit.wxs` and `DIME-64bit.wxs`: the registration actions have `Return="check"`. A failure stops the installation, and Windows Installer rolls it back.
- `DIME-Universal.nsi`: the script reads each exit code and stops with an error. NSIS does not remove the files that it already copied.

Apply #183 first. With this change, a failed repair starts a rollback. #183 makes that rollback restore the earlier registration.

## Tests

No installer ran. The installer sources were compiled with placeholder files.

| Check | Without the correction | With the correction |
|---|---|---|
| Both MSI packages compile | Passed | Passed |
| NSIS script compiles | Passed | Passed |
| MSI type of each registration action | 3137 (the result is ignored) | 3073 (the result is checked) |

The MSI values come from the `CustomAction` table of the compiled packages. They show that the package configuration changed. They do not show the behaviour of a failed installation.

## Open checks

Use a virtual machine with a snapshot. Build the packages from this change and from #183.

1. Install on a clean system. Confirm exit code 0 and both registry views.
2. Make the 32-bit registration fail. Confirm that the MSI returns 1603 and that nothing stays installed or registered.
3. Make the 64-bit registration fail (x64 and ARM64). Confirm the same.
4. Run the bundle with a failing registration. Confirm that the bundle reports failure.
5. Run the NSIS installer with a failing registration, one time for 64-bit and one time for 32-bit. Confirm the error message and a nonzero exit code.
6. Upgrade from the released version. Confirm that the registration stays.
