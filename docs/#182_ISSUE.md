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

## Checks in a virtual machine

31 Dec 2026, Windows 11 x64, with a private test build of master `af2526b` and eighteen corrections, this one included.

- With a forced registration failure, 64-bit and 32-bit, the MSI and the bundle return 1603, and nothing stays installed. 1.3.644 returned 0.
- The NSIS installer shows the error and returns 2.
- A clean installation succeeds.

Not checked, or a known limit:

- ARM64 and 32-bit Windows.
- After a failure in the NSIS installer, the copied `DIME.dll` stays in the system folder.

| Tested file | SHA-256 |
| --- | --- |
| DIME-64bit.msi | `c4fbbe02478cb776c11310a2eb092f9830e4f9e7909e4c3cf6b764b5359bdef6` |
| DIME-Universal.exe, bundle | `b56d38f2a68c217bcf7ddb9f7d95d29349bb0cb3c6c80e468fc42e841ba9233c` |
| DIME-Universal.exe, NSIS | `8f072d9de785e9029a841b26535a411e7a17900e0048b8cedbc3aa9aa139826e` |
