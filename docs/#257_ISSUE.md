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
- A failure between `InstallInitialize` and `MoveLockedDimeDll`. The rollback action is not armed there, so a backup can stay until the next installer run.
- The delete order for old NSIS backups in `System32` and `SysWOW64`.
