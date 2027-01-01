# Issue #269: an upgrade and a removal leave the cached installer and its registry keys

DIME 1.3 and DIME 2.0 have this defect. Both have the same correction.
DIME 1.3 has it on `master` (merge `717bcdb9`). DIME 2.0 has it on `jrywu/dime-2.0`.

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

## DIME 2.0

The correction is a port of the 1.3 change. These points differ:

| Point | DIME 2.0 | Reason |
|---|---|---|
| Bundle key proof by name | The name `DIME` is also accepted. The version of the key must be the version of a cached DIME MSI or of this session | The 2.0 bundle name is `DIME` and has no version. The 1.3 rule never matches it |
| Bundle key proof by name, 1.3 form | Kept | 1.3 leftovers must also go |
| Log | The lines go to the log of Windows Installer, with the prefix `DIME:` | 2.0 writes no log file of its own |

These points are the same:

- The package key name is `DIME 輸入法` for x64 and x86, also in a nightly build. The nightly label is only in the MSI product name. This was read from the manifest of the published bundle 2.0.1138.26365.
- The `UpgradeCode` values, the manufacturer and the names of the package files.
- The values that the packages give to the action, and the condition `NOT UPGRADINGPRODUCTCODE`. That condition stops the action in the nested removal during an upgrade.

### Issue #256

Issue #256 reports the items that stay after a removal through the Apps list (DIME 2.0).

| Item in #256 | With this change |
|---|---|
| Cached `DIME-64bit.msi` | Removed. Not yet proved in a virtual machine for 2.0 |
| Two keys under `Installer\Dependencies` | Removed. Not yet proved in a virtual machine for 2.0 |
| Active Setup entry of the user (`HKCU`) | Stays |
| 倉頡 entry under `HKCU\Software\Microsoft\CTF\TIP` | Stays |

This change does not touch the keys of a user.

## Limits

- An old key stays when nothing on the computer proves that it is DIME. Examples: a package key without its cached MSI, or a bundle key whose version has no cached DIME MSI.
- The bundle key proof by name and version does not read a manufacturer from the key. The cached MSI of that version, or this session, supplies the proof.
- A 2.0 bundle key with the name `DIME` stays when no cached DIME MSI and no session has its version.
- The existing ARP cleanup is not changed. It can remove the ARP entry and the cache folder of the bundle that runs, because the commit action does not receive the bundle id there.

## Tests of DIME 1.3

- `pwsh -File scripts/test_installer_cache_decision.ps1`: PASS. It tests the decision only.
- The custom action DLL (x64 and Win32) and both MSI packages compile. The MSI build used stand-in DIME binaries.
- The installation tests ran in a virtual machine. See "VM check results".

## Tests of DIME 2.0

- `pwsh -File scripts/test_installer_cache_decision.ps1`: PASS, with cases for the 2.0 names. It tests the decision only.
- The custom action DLL (x64 and Win32) and both MSI packages compile. The MSI build used stand-in DIME binaries and the nightly label.
- No installation test ran. See "VM check that DIME 2.0 needs".
- `scripts/test_installer_actions.ps1` did not run.

## VM check that DIME 2.0 needs

Use a Windows 11 x64 virtual machine. Take a snapshot first.
Use these packages:

- Old: the published 1.3.644 and 1.3.864, and a 2.0 nightly without this change (for example 2.0.1138.26365).
- N: the first 2.0 nightly with this change.
- M: a second build with this change and a higher version.

Before each step and after each step, record the `Package Cache` folders and the keys under
`HKLM\SOFTWARE\Classes\Installer\Dependencies` (name, `DisplayName`, `Version`).
Also record one item of another program, for example a Visual C++ Redistributable.

1. Install 1.3.644. Upgrade to the old 2.0 nightly. Upgrade to N with its EXE. Only the items of N stay. The MSI log has a `DIME: [PackageCache] removed` line for each removed item.
2. Type one word. Upgrade N to M. Only the items of M stay. The cached MSI is the same as the package.
3. Repair with the EXE. Repair with the MSI entry. Both succeed. The items of M stay.
4. Remove M with the window of the EXE. No DIME item stays.
5. Install N. Remove it with the MSI entry of the Apps list (issue #256). No DIME item stays in `Package Cache` or `Dependencies`. Record the `HKCU` entries.
6. Install N. Downgrade to 1.3.864: cancel one run, then confirm one run. Remove 1.3.864. Install N again. Only the items of N stay.
7. Make the upgrade N to M fail after `InstallInitialize`. N and its items stay.
8. Make a junction in `Package Cache` with the name of a DIME folder. Its target stays.
9. Steps 1 to 8 show no new restart request, and the item of the other program does not change.

A 32-bit Windows computer is necessary to check `DIME-32bit.msi`.

## VM check of DIME 1.3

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

## VM check results of DIME 1.3

Windows 11 x64 virtual machine. The old packages were 1.3.644 and 1.3.864.
Two local test packages had the change: A (1.3.866) and B (1.3.867).
The machine had leftovers of 1.3.730 and of several 2.0 builds.
Two items of another program were added as controls: cache folders with DIME file names and their keys.

| Step | Result |
|---|---|
| Upgrade 1.3.644 to A, with leftovers of 1.3.644, 1.3.730, 1.3.864 and 2.0 | Pass. Only the items of A stay, and one 2.0 key (see below) |
| Upgrade A to B | Pass. Only the items of B stay. The cached MSI of B is the same as the package |
| Type one word after the upgrade | Pass |
| Repair through the MSI entry (`msiexec /fa`) | The repair is correct, but Windows restarted (exit 1641). See below |
| Remove with the window of the B EXE | Pass |
| Repair with the EXE | Pass |
| Remove through the MSI entry | Pass |
| Downgrade B to 1.3.864: cancel, then confirm | Pass |
| Remove 1.3.864 after the downgrade | The items of B and of 1.3.864 stay. The next install of A removed them |
| Forced failure of the upgrade A to B | Pass. Exit 1603. A and its items stay |
| Junction with the name of a DIME cache folder | Pass. The junction and its target stay. A plain folder with the same MSI was removed |
| No restart request | Fail for the MSI repair only |
| Items of other programs | Pass. No change |
| `DIME-32bit.msi` | Not run. No 32-bit Windows is available |

Findings:

- 2.0 leftovers: all cache folders and all keys went, except one bundle key with the name `DIME`. Its name has no version, no package lists it, and it has no cache folder. Nothing proves that it is DIME.
- Restart after the MSI repair: Explorer had `DIME.dll` loaded. A repair does not move the loaded DLL away, because `MoveLockedDimeDll` runs only for an installation or an upgrade. This behaviour is older than this change.
- Downgrade: 1.3.864 does not have the new cleanup, so the items of B stay.
- After the forced failure, `DIME.dll.<version>.<number>` files stayed in the DIME folder until the next repair. The early rename is older code.
- One MsiExec crash occurred, during the removal of 1.3.730. It is the crash of the old thread.
