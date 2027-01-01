# Issue #257: a repair can restart Windows without a question, and old DLL files stay

## Problem

1. `msiexec /fa` with Explorer holding `DIME.dll` returned 1641. Windows restarted without a question.
2. After a forced failure of an upgrade, renamed `DIME.dll.<version>.<number>` files stayed.
3. After an upgrade, a renamed DLL that a process held stayed after the next start of Windows.

## Cause

1. A repair did not run `EarlyRenameForValidate` or `MoveLockedDimeDll`. The Restart Manager then closed the holders. When Explorer loaded the DLL again before the file copy, Windows Installer scheduled a restart. With `/quiet` and no `REBOOT` value, it restarted Windows.
2. The removal of the old product inside an upgrade records its renames under the same `InstallerState` names. The rollback action then did not know the first backups.
3. The commit action deleted a backup only if no process held it. Only a full removal gave a delete order for the next start.

## Change

- Both MSI files run the rename and copy-back for a repair (`REINSTALL` set).
- A repair gets `REBOOT=ReallySuppress` if the caller gives no `REBOOT` value. A restart that cannot be avoided gives `3010`.
- The commit action gives a delete order for each DIME DLL backup that is still there.
- The rollback action deletes the backups that are left, or gives a delete order. It does this only in a folder that has a `DIME.dll`.

A backup name is unique. A delete order cannot delete a live or a new `DIME.dll` (#238).

## Results

Virtual machine: Windows 11 26H2 x64. Old package: 1.3.864. Test packages: A (1.3.880) and B (1.3.881). A and B have the same binaries.
Explorer and Notepad held `DIME.dll`.

| Step | Result |
|---|---|
| 1.3.864 `msiexec /fa`, first run | Exit 0. The Restart Manager closed and started Explorer and Notepad. The fault depends on timing |
| 1.3.864 `msiexec /fa`, with a holder that loads the DLL again | Exit 1641. Windows restarted. Fault reproduced |
| A, `msiexec /fa /quiet`, same holder | Exit 0. No restart. All holders kept their process ID |
| A, repair from the maintenance window | Exit 0. No restart. Process IDs unchanged |
| A, repair from the EXE window | Exit 0. No restart. Process IDs unchanged |
| Type one word (ㄋㄧˇ, 你) after the command-line repair | Pass |
| Upgrade A to B with `msiexec /i` | Exit 0. No restart. One held backup got a delete order |
| Restart after the upgrade | No backup stays. No pending order. Both DLL files are there |
| Forced failure of the upgrade A to B | Exit 1603. A stays. One held backup got a delete order |
| Type one word on A after the failure | Pass |
| Restart after the failure | No backup stays. Both DLL files are there |
| Remove A with `msiexec /x` | Exit 0. One held backup got a delete order |
| Restart after the removal | The DIME folder is gone. No pending order |

The upgrade step came from a test script error. The forced-failure script did not change the package B, so the run was a normal upgrade. The forced failure then ran on a new installation of A.

The holder that loads the DLL again was `rundll32`, started again each time it closed.

## Not run

- `DIME-32bit.msi` on 32-bit Windows, and ARM64.
- A repair that keeps a file in use. The exit code 3010 was not seen. The log shows that the repair sets `REBOOT=ReallySuppress`.
- `DIME-Universal.exe /repair` from the command line.
- Upgrade with the EXE, downgrade and cancel.
- A failure between `EarlyRenameForValidate` and `MoveLockedDimeDll`. The rollback action is not armed there. DIME 2.0 restores the backups with exit actions (see [issue #290](%23290_ISSUE.md)).
- The delete order for old NSIS backups in `System32` and `SysWOW64`.

## DIME 2.0

The correction is a port of the 1.3 change (merge `c53c0f55`). All three causes are present in the 2.0 code.

| Cause | DIME 2.0 code before the change |
|---|---|
| 1. Repair | Both MSI files had the same conditions as 1.3. A repair did not rename `DIME.dll` |
| 2. Failed upgrade | The removal of the old product writes the same `InstallerState` names. The rollback action only restored the recorded names |
| 3. Held backup after an upgrade | The commit action did not give a delete order. Only a removal did |

These points differ:

| Point | DIME 2.0 | Reason |
|---|---|---|
| Delete orders of the commit action | `CleanupBaks` gives them for an install or a repair. A removal keeps its orders in `CleanupDimeDllBakUninstall` | Install and removal share `CleanupBaks` |
| Pending moves of an earlier installation | A repair keeps them. The MSI passes `REINSTALL` to `MoveLockedDimeDll` | 2.0 removes these moves after an installation. `msiexec /fu` does not copy `lime.db` again, so the move can be the only way to the new file |
| Property `REINSTALL` with a long value | `EarlyRenameForValidate` reads it as a repair | A long list does not fit in the buffer |

### Results of DIME 2.0

- The custom action DLL (x64 and Win32) and both MSI packages compile. The MSI build used stand-in DIME binaries.
- `scripts/test_installer_repair.ps1`: 16 PASS for both MSI packages. It evaluates the conditions of the built packages. It runs no action.
- `scripts/test_installer_actions.ps1`, with new cases for the delete orders, the rollback action and the repair: 95 PASS, 0 failures. Windows deletion at restart is replaced by a list in a test folder.

### Not proven for DIME 2.0

- No installation ran. No repair, upgrade, forced failure or restart of DIME 2.0 was tested on a Windows system.
- The result "no restart" and the exit code 3010 are not seen for 2.0.
- A `.cin` backup that stays after a failed upgrade or after an upgrade gets no delete order. This change covers DLL backups only, as in 1.3.
- The items in "Not run" above also apply to 2.0.

### Check for the next DIME 2 nightly VM run

Use a 64-bit Windows 11 virtual machine with a snapshot. "Holder" is a process that loads `DIME.dll` again each time it closes (`rundll32`), with Explorer and Notepad.

A repair test needs an installed package that has this change.

1. Install the previous nightly. Start the holder.
2. Upgrade to the new nightly with the holder running. Restart. Expect no `DIME.dll.*` file in `%ProgramFiles%\DIME`, no pending order, and all DLL files.
3. Start the holder. Run `msiexec /fa <the new DIME-64bit.msi> /quiet /l*v repair.log`. Expect exit code 0 or 3010, no restart, and unchanged process IDs. The log shows `REBOOT=ReallySuppress` and `[MoveLockedDimeDll] renamed`.
4. Type one word. Then repair from the maintenance window and from `DIME-Universal.exe`. Expect no restart.
5. Go back to the snapshot of step 1. Force a failure of the upgrade (exit 1603) with the holder running. Restart. Expect the old version to work and no `DIME.dll.*` file.
6. Upgrade while a program holds `lime.db`, then run `msiexec /fu` before a restart. Restart. Expect the new `lime.db`.
7. Remove DIME with the holder running. Restart. Expect no DIME folder and no pending order.
