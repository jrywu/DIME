# Issue #269: an upgrade and a removal leave the cached installer and its registry keys

## Problem

These items stayed after an upgrade from 1.3.644 to 1.3.864, and after the removal of 1.3.864:

- `C:\ProgramData\Package Cache\{ProductCode}v<version>\DIME-64bit.msi`
- `HKLM\SOFTWARE\Classes\Installer\Dependencies\{ProductCode}_v<version>`
- `HKLM\SOFTWARE\Classes\Installer\Dependencies\{bundle id}`

A removal through the MSI entry also left the items of 1.3.864.

## Cause

Burn creates these items and removes them only when the same bundle removes its package.
The DIME bundle has no `UpgradeCode`, so a new bundle does not remove an old bundle.
Burn does not run for a removal through the MSI entry.
`CleanupBurnRegistration` removed ARP entries and bundle folders only.
Its scan of dependents opens `Dependencies\{ProductCode}`. Burn names the package key `{ProductCode}_v<version>`.

## Change

`CleanupBurnRegistration` now removes the DIME leftovers before its old work.
The rules are in `docs/MSI_INSTALLER.md`, section "Package cache leftovers".
Both MSI packages pass the session values to the action.

The existing commit action is the correct place.
It runs only after a successful install, repair or removal, so a cancel or a rollback removes nothing.
It also runs for a removal through the MSI entry.
`Cache="remove"` is not used. It removes the repair source of the MSI entry, and it does not remove old items.
There is no new restart request.

## Limits

- An old key stays when nothing on the computer proves that it is DIME. Examples: a package key without its cached MSI, or a bundle key whose version has no cached DIME MSI.
- The bundle key proof by name and version does not read a manufacturer from the key. The cached MSI of that version supplies the manufacturer.
- The existing ARP cleanup is not changed. It can remove the ARP entry and the cache folder of the bundle that runs, because the commit action does not receive the bundle id there.

## Tests

- `pwsh -File scripts/test_installer_cache_decision.ps1`: PASS. It tests the decision only.
- The custom action DLL (x64 and Win32) and both MSI packages compile. The MSI build used stand-in DIME binaries.
- Nothing was installed. The registry and file code did not run.

## VM check

Use a Windows 11 virtual machine. Take a snapshot first.
Record the `Package Cache` folders and the `Installer\Dependencies` keys before each step and after each step.
Add one item of another program to the record, for example a Visual C++ Redistributable.

1. Install 1.3.644 and then the new EXE. Only the items of the new version stay. `C:\Windows\Temp\DIMEBurnCA.txt` lists each removed item.
2. Remove DIME with the EXE. No DIME item stays.
3. Install the new EXE again. Remove DIME with the MSI entry of the Apps list. No DIME item stays.
4. On a computer with leftovers of 1.3.644 and 1.3.864, install the new EXE. The leftovers go.
5. Repair with the EXE and with the MSI entry. Both succeed.
6. Downgrade with the EXE. Cancel one run and confirm one run. Then remove DIME.
7. Make an installation fail after `InstallInitialize`. The previous version and its items stay.
8. Make a junction in `Package Cache` with the name of a DIME folder. Its target stays.
9. No step asks for a restart. Items of other programs do not change.

A 32-bit Windows computer is necessary to check `DIME-32bit.msi`.

## Related: MsiExec crash during the removal of 1.3.730

Build 1.3.730 (commit `3a40d54`) starts `HeartbeatThread` in `EarlyRenameForValidate`.
The thread runs for 90 seconds, and Windows unloads the DLL when the action returns.
Commit `71be69e` removed the thread, so the present code does not have it.
