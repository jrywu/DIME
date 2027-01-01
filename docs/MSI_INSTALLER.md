# DIME MSI Installer — Architecture & Mechanism

## Overview

DIME uses a WiX 4 / Burn installer bundle (`DIME-Universal.exe`) that wraps two MSI packages:

| Package | Target | DLL architecture |
|---|---|---|
| `DIME-64bit.msi` | 64-bit Windows (AMD64 + ARM64) | amd64 + arm64 + x86 (WOW64) |
| `DIME-32bit.msi` | 32-bit Windows only | x86 only |

The Burn bundle selects which MSI to install based on OS architecture.

### Key Capabilities

- **No reboot required** on install, upgrade, downgrade, and uninstall — even while DIME.dll or `.cin` table files are held open by running processes
- **Silent NSIS migration** — detects and removes the legacy NSIS installation automatically before the WiX install proceeds
- **Downgrade confirmation** — Yes/No dialog before rolling back to an older version; silent downgrades blocked automatically
- **Architecture-aware** — a single `DIME-Universal.exe` selects the correct MSI and installs AMD64, ARM64, or x86 DLLs based on detected hardware
- **No prerequisites** — DIME binaries use static CRT (`/MT`); no Visual C++ Redistributable needed
- **Clean uninstall** — removes DLLs, `.cin` files, registry entries, Burn ARP entry, and the DIME items in the Package Cache (see [Package cache leftovers](#package-cache-leftovers))

### Windows version check

DIME 2.0 requires Windows 10 or later. DIME v1.3.730 is the last version that supports Windows 8.

- Each MSI reads `CurrentMajorVersionNumber` from `HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion`. This value exists only on Windows 10 and later. The MSI does not use `VersionNT`, because Windows Installer reports `603` on Windows 8.1 and on later versions.
- The `Launch` condition stops the installation before Windows Installer removes an older DIME version or changes its files. Repair and uninstall remain available.
- `DIME-Universal.exe` has no separate check. The MSI that it starts shows the message.
- The NSIS installer uses `AtLeastWin10` at the start of `.onInit`.

---

## DLL Installation Location

### New WiX installer (v1.3 onward)

DIME.dll is installed under `%ProgramFiles%\DIME\` in per-architecture subdirectories:

```
C:\Program Files\DIME\
    amd64\DIME.dll      registered in 64-bit COM hive; loaded by x64 processes
    arm64\DIME.dll      registered in ARM64 COM hive; loaded by native ARM64 processes
    x86\DIME.dll        registered in 32-bit COM hive via SysWOW64\regsvr32.exe
    DIMESettings.exe
    *.cin               input method table files
```

ProgramFiles is never subject to WOW64 filesystem redirection, so all paths are
unambiguous regardless of whether the installer MSI is 32-bit or 64-bit.

### Legacy NSIS installer (already on user machines)

The NSIS installer placed DLLs in the Windows system directories:

```
C:\Windows\System32\DIME.dll    x64 (or x86 on 32-bit OS)
C:\Windows\SysWOW64\DIME.dll   x86 (on 64-bit OS only)
```

These locations cannot be changed retroactively. The WiX installer handles
migration away from them automatically via `ConfirmAndRemoveNsisInstall`.

---

## TSF Registration

DIME is a Text Services Framework (TSF) in-process COM server. Registration
via `regsvr32` writes the CLSID → path mapping to the registry:

```
HKCR\CLSID\{guid}\InProcServer32  = "%ProgramFiles%\DIME\amd64\DIME.dll"
```

TSF then loads the DLL by path on demand into every text-input process (Notepad,
browsers, etc.). The physical location (System32 vs ProgramFiles) is irrelevant
to TSF — only the registry path matters.

For the x86 arch on a 64-bit OS, `SysWOW64\regsvr32.exe` must be used so the
registration lands in the 32-bit COM hive (`HKCR` under WOW6432Node).

---

## Reboot-Free File Replacement

Windows loads DLLs with `FILE_SHARE_DELETE`, so a file can be **renamed** while in use — but not deleted. DIME uses a scrub + rename + copy-back pattern on every DIME.dll and `.cin` file before `RemoveFiles` / `InstallFiles` runs:

1. **Scrub** — `ScrubPendingFileRenameOperation` removes any stale `PendingFileRenameOperations` entry for the path left by a prior failed install, preventing `MsiSystemRebootPending=1` and the cascade that forces reboot-path handling for all subsequent files
2. **Rename** `original → original.{ver}.{tick}` — old inode moves to the bak; running processes keep their inode reference; the original path is now vacant
3. **Copy-back** `bak → original` — a fresh, unlocked inode is created at the original path; `RemoveFiles` / `InstallFiles` operate on it without a sharing violation
4. **Rollback** (on failure) — `RollbackMoveLockedDimeDll` reads `InstallerState` and renames every bak back to its recorded original path
5. **Commit** (on success) — `CleanupDimeDllBak` marks baks delete-pending with these steps:
   - `DeleteFileW` — immediate if no holder
   - `FileDispositionInfoEx` + `POSIX_SEMANTICS` (Win10 1709+) — removes directory entry instantly while inode stays alive until last handle closes
   - `FileDispositionInfo` delete-pending (older OS) — auto-deletes on last handle close; no reboot required
   - A file that is still in use stays. The next install deletes it.
   - A DLL backup that is still there gets a delete order for the next start of Windows (`MoveFileExW(MOVEFILE_DELAY_UNTIL_REBOOT)`). The commit and rollback actions give this order. It does not change the installer result.
   - After a removal, there is no next install. So `CleanupDimeDllBakUninstall` calls `MoveFileExW(MOVEFILE_DELAY_UNTIL_REBOOT)` for the remaining baks and the empty folders. Windows deletes them at the next restart. The removal does not ask for a restart.
   - **Scrub the entries of live files** — an installation calls `ScrubPendingFileRenameOperation` for each live file in `%ProgramFiles%\DIME`. An application can hold `lime.db` or a `.cin` file without `FILE_SHARE_DELETE`. Then Windows Installer schedules the deletion of the old file for the next restart. That entry has only the path, so Windows would delete a newly installed file with the same name. This occurs after a removal and a new installation without a restart between them.
   - The function also reads the entry form of new Windows versions, for example `*1\??\C:\...`. It keeps the entries if a later entry moves a new file to the same path.
   - The function removes only deletions. If a program holds `lime.db`, Windows Installer writes the new file to `TBM*.tmp` in the same folder, and an entry moves it to `lime.db` at the next restart. This entry must stay. Without it, Windows deletes `lime.db` and nothing replaces it.
   - **Remove the moves of an earlier installation** — the user can install a second time, or remove DIME, without a restart. Then the entry of the first installation would replace the newer `lime.db`, or bring it back after a removal. `MoveLockedDimeDll` saves the moves into `%ProgramFiles%\DIME` in the value `old_moves` of `InstallerState` before Windows Installer copies files. The commit action removes the saved entries and their `TBM*.tmp` files, and keeps the entries of this installation. A removal removes all moves into the folder. If the installation fails, the rollback changes no entry.
   - A removal does not scrub these entries, because Windows must delete the files.

Bak names include `GetTickCount64()` as a 16-character hex suffix, guaranteeing uniqueness across rapid cycles. A delete order for a bak name therefore never deletes a live or a new `DIME.dll`. `InstallerState` stores `src|bak` pairs for all renamed files and is deleted by the commit or rollback CA.

A repair (`REINSTALL` set) uses the same rename and copy-back as an upgrade. The MSI also sets `REBOOT=ReallySuppress` for a repair when the caller gives no `REBOOT` value. A repair then never restarts Windows by itself. If a file stays in use, the result is `3010`. A repair keeps the pending moves of the earlier installation, because the package is the same and `msiexec /fu` does not copy `lime.db` again. The MSI passes `REINSTALL` to `MoveLockedDimeDll` for this.

The removal of the old product inside an upgrade records its renames in the same `InstallerState` values. The rollback action therefore also removes, or orders the removal of, the DLL backups that are left in the DIME folders.

---

## Registry Handoff Key

`HKLM\SOFTWARE\DIME\InstallerState` is a temporary scratch key used to
communicate bak paths between deferred and commit/rollback CAs (which run
in separate MSI engine invocations and cannot share in-memory state).

Values written by `MoveLockedDimeDll` and `ConfirmAndRemoveNsisInstall`, each as a `src|bak` pair:

```
nsis_bak_0  = "C:\Windows\System32\DIME.dll|C:\Windows\System32\DIME.dll.1.2.3.4.1A2B3C4D"
nsis_bak_1  = "C:\Windows\SysWOW64\DIME.dll|C:\Windows\SysWOW64\DIME.dll.1.2.3.4.1A2B3C4D"
wix_bak_0   = "C:\Program Files\DIME\amd64\DIME.dll|C:\Program Files\DIME\amd64\DIME.dll.1.2.3.4.2B3C4D5E"
wix_bak_1   = "C:\Program Files\DIME\x86\DIME.dll|C:\Program Files\DIME\x86\DIME.dll.1.2.3.4.2B3C4D5E"
cin_bak_0   = "C:\Program Files\DIME\Array.cin|C:\Program Files\DIME\Array.cin.1.2.3.4.3C4D5E6F"
```

The `src` component is used by `RollbackMoveLockedDimeDll` to restore any file type to its exact original path. The `bak` component is used by `CleanupDimeDllBak` for deletion. This key is deleted by either CA when it finishes.

---

## NSIS Migration (First-Time WiX Install)

When the WiX installer detects a prior NSIS installation via the registry key
`HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\DIME`, it performs
a fully silent migration before proceeding:

### Migration technique: rename + copy-back

`ConfirmAndRemoveNsisInstall` (immediate CA, user session) performs:

```
For each of System32\DIME.dll and SysWOW64\DIME.dll that exists:

  1. MoveFileExW(dll, bak_unique)
        The old inode moves to the bak name.
        Running processes retain their inode reference — unaffected.

  2. CopyFileW(bak_unique, dll)
        A brand-new unlocked inode is created at the original path.
        No process holds this new file open.
        CopyFileW can read the bak because the OS loader opened it with
        FILE_SHARE_READ — compatible with CopyFileW's read-only open.

  3. WriteInstallerState("nsis_bak_N", bak_unique)

4. Launch uninst.exe /S and wait (up to 2 minutes)
        If the registry key is gone, delete uninst.exe.
        If the uninstaller stopped early or still runs, write one line
        to the MSI log. Do not stop the process.

5. At the end of the installation (`RemoveOldUninstaller` in the commit action
   `CleanupDimeDllBak`), remove what the old uninstaller left:
        uninst.exe, the registry key in both views, the shortcut Uninstall.lnk,
        and DIME.dll in the system folders
        A file that is in use goes away at the next restart.
```

NSIS then:
- `regsvr32 /u /s DIME.dll` — TSF deregistration succeeds on the unlocked copy
- `Delete DIME.dll` — succeeds immediately (no process holds the new inode)
- Falls through to `lbContinueUninstall`
- Removes registry keys, `$INSTDIR`, shortcuts — full cleanup
- Exits silently (no `lbNeedReboot` path reached)

The old uninstaller uses the same folder as the new version. A later start of it
deletes the new files, so its entry must not stay. Step 5 runs in the commit phase:
if the installation fails, the user still has the old entry. The step also removes
an entry that an earlier installer left. It deletes the registry key only if
`UninstallString` is `uninst.exe` in the folder `DIME` of Program Files.

Known limit: if the old uninstaller still runs after 2 minutes, it can delete new
files. The MSI log has a line about this. A repair of DIME brings the files back.

The baks from the old inode remain at their unique paths, loaded by running
processes, and are cleaned up by `CleanupDimeDllBak` in the commit phase.

### After a removal

A removal does not change the input method list of the users. After a new installation, DIME is in the list again.

Known limit of Windows: `ctfmon.exe` stops and starts again and again if a user has no usable input method. `InputService.dll` ends the process on purpose (`InputServiceFactory::CreateProcessor`, `FailFastWithHR`, code `0x675`). Then the user cannot type in the Windows search box. This occurs if DIME was the only input method of the user, after a removal and a restart. Tests on Windows 11 24H2 (26100.4349) show the same fault with an invented text service, and with a language that has no input method. It does not occur if the user has one more input method or keyboard.

`InstallLayoutOrTip` with `ILOT_UNINSTALL` does not prevent it. The function removes DIME from the list, but it adds no other input method. The user must add a keyboard or an input method in the Windows settings.

---

## Database rename (`Phrase.db` to `lime.db`)

DIME v1.3.730 and earlier versions use the file name `Phrase.db` for the smart selection database. Later versions use `lime.db`. The installer does the rename. The database format, the schema, `user_version` (3), and the contents do not change.

### Installed seed

Component `CmpLimeDb` installs `[INSTALLDIR]lime.db`. Its `RemoveFile` entry deletes `[INSTALLDIR]Phrase.db` during an installation. In a major upgrade, the removal of the old product also deletes the old file.

### Personal database

The MSI is a per-machine package. Its deferred and commit actions run as SYSTEM. Each user has a personal database in `%APPDATA%\DIME\Database`. Earlier versions kept it in `%LOCALAPPDATA%\DIME`; see [Database move](#database-move). The installer uses two paths, and both paths call the same code in [LimeDbRename.h](../src/LimeDbRename.h).

| State of the user during the installation | Who renames the file | When |
|---|---|---|
| Signed out. The registry hive of the user is not loaded. | Commit custom action `RenameUserDatabases`, as SYSTEM | At the end of the installation |
| Signed in | `DIMESettings.exe --rename-phrase-db`, as the user. Active Setup starts it. | At the next sign-in of that user |

**Signed-in users wait.** The owner approved the next sign-in for these users. Applications of a signed-in user can have the old `DIME.dll` in memory. The old DLL knows only the name `Phrase.db`. If the installer renames the file at that time, smart selection stops in those applications until they restart. At the next sign-in, no application of that user has the old DLL.

**Active Setup.** Component `CmpRenameUserDb` writes `HKLM\SOFTWARE\Microsoft\Active Setup\Installed Components\{27D9D0E4-F1E7-48DB-87C4-3592BFF2F08C}`. `StubPath` is `"[INSTALLDIR]DIMESettings.exe" --rename-phrase-db`. `Version` is the build version with commas, for example `2,0,732`. Windows runs the command one time for each user and each version at sign-in, before the desktop starts. The command shows no window. [deploy-wix-installer.ps1](../installer/deploy-wix-installer.ps1) supplies the version to `wix build`.

**DIME Settings.** When the window opens, a background thread tries once to rename the database for the current user. If an application has the file open, the thread stops. The window opens without waiting and shows no error.

### Rename procedure for one folder

1. If `Phrase.db` is absent, stop. There is nothing to rename.
2. If `lime.db` exists, stop. The installer does not replace `lime.db`. It does not delete `Phrase.db`.
3. Open `Phrase.db` with share mode 0. SQLite opens a database without delete sharing, so this step is successful only when no connection is open. While the handle is open, no process can open the database. If an application holds the file, try 10 times in 2 seconds, then stop. The file stays as it is.
4. Delete `Phrase.db-shm` and `lime.db-shm`. A `-shm` file is an index for the WAL file and holds no committed data.
5. Move `Phrase.db-journal` to `lime.db-journal` and `Phrase.db-wal` to `lime.db-wal`. SQLite then finds a hot journal or WAL file under the new name and completes its recovery at the next open.
6. Rename the database. This is the last step. If it fails, move the files of step 5 back.

DIME uses `journal_mode=delete`. A `-journal` file exists only after a process stopped during a write. The procedure does not open the database with SQLite.

If a `lime.db-journal` or `lime.db-wal` file exists without `lime.db`, step 5 replaces it only when the same `Phrase.db` file also exists. If it does not, an earlier run stopped between steps 5 and 6. The procedure then keeps the file, because it belongs to this database.

### Safety as SYSTEM

`RenameUserDatabases` reads the profile list from `HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\ProfileList`. It uses only local and domain accounts (`S-1-5-21-`) and Microsoft Entra accounts (`S-1-12-1-`). It does not use a path from a user registry hive.

- It opens the profile folder and reads its final path. The database folder is `<final path>\AppData\Local\DIME`.
- It opens each file with `FILE_FLAG_OPEN_REPARSE_POINT`. It rejects a reparse point and a directory.
- It compares the final path of each handle with the expected path. A junction or a link in the path gives a different final path, and the action then stops for that user.
- It renames through the open handle with a file name that has no path. The target cannot be in a different folder.
- It does not use `MoveFileExW(MOVEFILE_DELAY_UNTIL_REBOOT)`. That operation follows links as SYSTEM during startup. It cannot check for an existing `lime.db` at that time. It also sets the reboot-pending flag, which the Burn bundle must not get.

These other methods were rejected:

- DIME renames the file on its first use. The owner decided against it.
- The action opens the databases of the users with SQLite as SYSTEM.
- Active Setup starts `msiexec /fu`, a scheduled task runs as SYSTEM, or `rundll32` loads the custom action DLL.

The action writes one line for each user to the [log of Windows Installer](#log-of-the-custom-actions). It always returns success. A failure for one user does not stop the installation.

### Behavior of DIME until the rename is complete

DIME selects the file in `UserDb::Current` in [UserDatabase.h](../src/UserDatabase.h). If `%APPDATA%\DIME\Database\lime.db` exists, DIME opens it. If not, DIME uses the files in `%LOCALAPPDATA%\DIME` as follows.

| Files in `%LOCALAPPDATA%\DIME` | DIME opens | Seed copy |
|---|---|---|
| `lime.db` only | `lime.db` | No |
| `Phrase.db` only | `Phrase.db` | No. DIME does not create `lime.db`. |
| Both | `lime.db` | No |
| Neither | `%APPDATA%\DIME\Database\lime.db` | Yes |

A new DIME thus continues to learn into `Phrase.db` until the rename. The rename then keeps that data. An old `DIME.dll` that is still in memory can create a new `Phrase.db` after the rename. DIME ignores that file when `lime.db` exists. The installer does not delete it.

### Database move

`lime.db` and the safety backups move from `%LOCALAPPDATA%\DIME` to `%APPDATA%\DIME\Database`. The installer does not move them. DIME moves them as the user:

- Active Setup (`--rename-phrase-db`) at the next sign-in.
- DIME Settings when its window opens, and DIME when an input method starts. Both only if the user signed in after the installation. No application then holds the earlier `DIME.dll`.

See [#283](%23283_ISSUE.md) for the rules and the access rights.

### Maintenance operations

| Operation | Result |
|---|---|
| Rollback | `RenameUserDatabases` is a commit action. It runs only after a successful installation, so a rollback has nothing to undo. The MSI rolls back the seed file and the Active Setup values. |
| Repair | The commit action runs again. The procedure does nothing for a user who has `lime.db`. |
| Uninstall | The treatment of user data does not change. The uninstall does not touch `%APPDATA%\DIME` or `%LOCALAPPDATA%\DIME`. The MSI removes the Active Setup key. |
| Downgrade to v1.3.730 or earlier | The installer does not rename `lime.db` back. The old version creates a new `Phrase.db` from its seed. `lime.db` stays, and a later upgrade uses it again. |

### Limits

- A sandboxed (AppContainer) application that has the old `DIME.dll` in memory cannot open `[INSTALLDIR]Phrase.db` after the upgrade. Smart selection stops in that application until it restarts.
- Active Setup runs when the Explorer shell starts. A user who gets a different shell does not run the command. DIME continues to use `Phrase.db` until the rename succeeds.
- If an application holds `Phrase.db` open during the sign-in command, the rename does not occur. Active Setup does not run the command again for the same version. DIME continues to use `Phrase.db`. DIME Settings tries again when the user opens its window. The next version of the installer also tries again.
- The SYSTEM action expects the local data folder at `<profile>\AppData\Local`. For a signed-out user with a redirected folder, the sign-in command does the rename.

### Test results

Date: 2026-12-22. System: a new virtual machine with Windows 11 Pro 24H2 (26100.4349), x64. Old version: the released v1.3.730 packages. New version: build 2.0.733 with the Rust core. The VM had four local accounts. One administrator was signed in. Three standard users were signed out.

[test_lime_db_rename_vm.ps1](../scripts/test_lime_db_rename_vm.ps1) prepared the accounts and printed the state. [inspect_smart_database.ps1](../scripts/inspect_smart_database.ps1) read each database. "Same content" in the table means that the SHA-256 value, the row count, and the learned rows did not change.

| Case | Result |
|---|---|
| Upgrade with `DIME-64bit.msi /qn` | Exit code 0. `[INSTALLDIR]` has `lime.db` and no `Phrase.db`. The Active Setup key has `Version` `2,0,733`. |
| Upgrade with `DIME-Universal.exe /quiet`, from the v1.3.730 bundle | Exit code 0. The results for the four accounts were the same as with the MSI. |
| Signed-out user with learned data and an empty `Phrase.db-journal` | The custom action renamed the database. Same content. The journal file moved to `lime.db-journal`. |
| Signed-out user with `Phrase.db` and an existing `lime.db` | No change to the two files. |
| Signed-out user, and a different process holds `Phrase.db` open | No change during the installation. The log shows `in use`. The sign-in command did the rename later. Same content. |
| Signed-in user. Notepad has the old `DIME.dll` and an open composition, so it holds `Phrase.db`. | No change during the installation. The old DLL continued to learn into `Phrase.db`. |
| A new application loads DIME 2.0.733 before the restart | DIME used the personal `Phrase.db`. It showed the choice that the old DLL learned, and it saved a new choice. DIME did not create `lime.db`. |
| `DIMESettings.exe --rename-phrase-db` while an application holds the file | Exit code 2 after 3 seconds. No change to the file. |
| Restart, then sign-in of the first user | Active Setup ran the command. `lime.db` has the same content that `Phrase.db` had before the restart. DIME then learned into `lime.db` and did not create `Phrase.db`. |
| Sign-in of a standard user whose rename was not complete | Active Setup ran the command. Same content. |
| Repair with `msiexec /fomus` | Exit code 0 without a restart. No change to the databases. |
| Uninstall with `msiexec /x` | The program folder and the Active Setup key are gone. All user databases stay the same. |
| v1.3.730 installed after the uninstall | The old version created a new `Phrase.db` from its seed. `lime.db` stays the same. |
| v1.3.730 installed directly over 2.0.733 | `[INSTALLDIR]` has `Phrase.db` and no `lime.db`. The Active Setup key is gone. All user databases stay the same. |
| Upgrade to 2.0.733 again for a signed-in user with the two files | No change to the two files. The unit tests show that DIME uses `lime.db` in this condition. |

`msiexec /fa` with `/qn` restarted the VM while an application had `DIME.dll` in memory. That option replaces all files, and the installer moves a locked `DIME.dll` only during an installation or an upgrade. The rename did not cause the restart. The databases did not change.

These cases were not tested:

- An installation of `DIME-32bit.msi`. It needs 32-bit Windows 10. The package was built, and the Win32 unit tests of the rename code pass.
- ARM64 Windows.
- A rollback of a failed installation.
- A hot journal file in the VM. The unit tests in [LimeDbRenameTest.cpp](../src/tests/LimeDbRenameTest.cpp) move a journal file and a WAL file.
- Domain accounts, Microsoft Entra accounts, a redirected local data folder, and a shell that is not Explorer.
- A sandboxed application.

---

## Custom Action DLL (`DIMEInstallerCA.dll`)

A single DLL embedded in both `DIME-64bit.msi` and `DIME-32bit.msi` as a Binary resource.
No CRT dependency — uses `kernel32`, `user32`, `advapi32`, `shell32`, `version.lib`, `msi.lib`.

### Exports

| Export | Execute | Impersonate | Purpose |
|---|---|---|---|
| `ConfirmAndRemoveNsisInstall` | immediate | yes (user) | NSIS detection, rename, copy-back, silent uninst |
| `ConfirmDowngrade` | immediate | yes (user) | Reads `WIX_UPGRADE_DETECTED`; compares `ProductVersion` vs installed version; for downgrades sets `REINSTALLMODE=amus` and shows a Yes/No messagebox; for upgrades returns immediately; returns `ERROR_INSTALL_USEREXIT` on No or silent downgrade |
| `MoveLockedDimeDll` | deferred | no (SYSTEM) | Rename DLLs away; write bak paths to registry |
| `RollbackMoveLockedDimeDll` | rollback | no (SYSTEM) | Restore baks to original paths on failure |
| `CleanupDimeDllBak` | commit | no (SYSTEM) | Mark baks delete-pending; glob-scan orphan baks; remove empty dirs |
| `CleanupDimeDllBakUninstall` | commit | no (SYSTEM) | Removal only: do `CleanupDimeDllBak`, then let Windows delete the baks in use at the next restart |
| `AddCangjieProfile` | commit | no (SYSTEM) | Add the TSF profile of 倉頡 if it is missing. An upgrade does not register the DLL again, and an earlier DIME does not have this profile. The action changes no other profile and no setting of a user. Condition: `NOT REMOVE AND WIX_UPGRADE_DETECTED` |
| `RenameUserDatabases` | commit | no (SYSTEM) | Rename the personal `Phrase.db` of each signed-out user to `lime.db`. See [Database rename](#database-rename-phrasedb-to-limedb). Condition: `NOT REMOVE` |
| `CleanupBurnRegistration` | commit | no (SYSTEM) | First remove DIME [package cache leftovers](#package-cache-leftovers). Then remove orphaned Burn ARP entries. `SetCleanupBurnRegistrationData` supplies the session values in `CustomActionData` — commit CAs cannot read other session properties |

Deferred/rollback/commit CAs use `Impersonate="no"` (SYSTEM token) — a UAC-filtered user token cannot write to `%ProgramFiles%`. `ConfirmAndRemoveNsisInstall` uses `Execute="immediate"` to run in the user session (for UI access) before elevation. For the full CA-by-CA execution order see the [Scenario Comparison table](#scenario-comparison--execution-chain).

### Log of the custom actions

The actions write their lines to the log of Windows Installer. They write no log file of their own. Each line starts with `DIME: `.

- For an MSI package, use `msiexec /i DIME-64bit.msi /l*v install.log`.
- `DIME-Universal.exe` writes one log for each package beside its own log. The default folder is `%TEMP%`.

DIME 1.3 versions also wrote these lines to `DIMEBurnCA.txt` in `C:\Windows\Temp` and `C:\Users\Public`. An upgrade from such a version can still write these two files, because Windows Installer runs the actions of the old package to remove it.

A custom action that runs as SYSTEM does not create, move or delete a file in a folder where a standard user can write. `RenameUserDatabases` is the only exception. [Safety as SYSTEM](#safety-as-system) describes its checks.

### `ConfirmDowngrade` — decision logic

`ConfirmDowngrade` fires unconditionally. It compares versions via `ParseVersionStr` (maps `"major.minor.build.rev"` to a `ULONGLONG`, 16 bits per field) and takes the following action:

| Case | Action |
|---|---|
| `WIX_UPGRADE_DETECTED` empty | Fresh install — proceed immediately |
| Installing version ≥ installed | Upgrade — proceed immediately |
| Downgrade, `UILevel ≤ 2` (silent) | Return `ERROR_INSTALL_USEREXIT` — blocked |
| Downgrade, interactive | Set `REINSTALLMODE=amus`; show Yes/No dialog |

`REINSTALLMODE=amus` forces `CostFinalize` to overwrite higher-versioned on-disk files; without it, `InstallFiles` would skip the older DLLs after `RemoveExistingProducts` deletes the newer ones. It is set in the UISequence so it transfers to the elevated server session before any deferred CAs run.

### CustomActionData format

```
{ProductVersion}|{PF}\DIME\amd64\DIME.dll|{PF}\DIME\arm64\DIME.dll|{PF}\DIME\x86\DIME.dll
```

For `DIME-32bit.msi` (32-bit Windows only, single DLL):
```
{ProductVersion}|{PF}\DIME\x86\DIME.dll
```

For `CleanupBurnRegistration` (set by `SetCleanupBurnRegistrationData`):
```
{ProductCode}|{ProductVersion}|{BURN_BUNDLE_ID}|{REMOVE}|{WIX_UPGRADE_DETECTED}
```

### Package cache leftovers

Burn caches each MSI and writes dependency keys.
The bundle has no `UpgradeCode`, so a new bundle does not remove the items of an old bundle.
Burn does not run for a removal through the MSI entry.
`CleanupBurnRegistration` removes these items at commit. `PackageCacheDecision.h` makes the decision.

| Item | Proof that it is DIME |
|---|---|
| `Package Cache\{ProductCode}v<version>` | The cached MSI has a DIME `UpgradeCode`, manufacturer `Jeremy Wu`, and the same `ProductCode` |
| `Dependencies\{ProductCode}_v<version>` | Display name `DIME 輸入法`, and a proved cached MSI or this MSI session has the `ProductCode` |
| `Package Cache\{bundle id}` | The version resource of `DIME-Universal.exe` has company `Jeremy Wu` and a `DIME` product name |
| `Dependencies\{bundle id}` | Display name starts with `DIME`, and one of these: the bundle depends on a DIME package; its cache folder is proved; its name is `DIME` (2.0) or `DIME 輸入法 <version>` (1.3), and a DIME MSI or this session has its version |

Rules:
- The items of an installed product version stay.
- The bundle that runs now (`BURN_BUNDLE_ID`) stays.
- During a removal through the bundle, Burn removes the current package itself.
- The action deletes only the Burn files. A folder with other files stays. The action does not follow links or junctions.
- An item without proof stays.

The bundle does not use `Cache="remove"`.
The cached MSI is the source that Windows Installer uses to repair the MSI entry.
That option also does not remove old items.

---

## Burn Bundle (`DIMEInstallerCA.exe`)

`DIME-Universal.exe` is a WiX Burn bundle. It:

1. Detects OS architecture
2. Installs the appropriate MSI package (`DIME-64bit.msi` or `DIME-32bit.msi`)
3. Passes `REBOOT=ReallySuppress` to all MSI packages — **no reboot prompts**

DIME.dll and DIMESettings.exe are built with the static CRT (`/MT`), so no
Visual C++ Redistributable package is required. The Burn bundle does not need
to install any runtime prerequisites.

> **Important**: Burn passes `REBOOT=ReallySuppress` and `/norestart` to all MSI
> packages — no reboot prompts or automatic reboots are initiated. If the MSI engine
> sets the reboot-pending flag (e.g. via `MoveFileExW(MOVEFILE_DELAY_UNTIL_REBOOT)`),
> the installer exits `3010` (reboot required but not initiated) rather than `1641`
> (reboot initiated). Only the commit and rollback actions give delete orders, for renamed files that are in use,
> after MSI calculated its exit code. These orders do not change the exit code.
> `3010` is only expected in the G3 edge case (CIN locked without `FILE_SHARE_DELETE`).

---

## Scenario Comparison — Execution Chain

Happy-path action-by-action chain for each scenario, in execution order.
Standard WiX/MSI engine actions are **bold**; Custom Actions are unformatted.
`skip` = condition false, action not executed. `—` = not applicable to this scenario/pass.

### UISequence (user session, pre-elevation)

| # | Action | Condition | Fresh install | NSIS migration | Uninstall | Upgrade | Downgrade (Yes) |
|---|---|---|---|---|---|---|---|
| 1 | CA: `CleanupBurnARPEarly` | unconditional | no Burn ARP — exits¹⁰ | no Burn ARP — exits¹⁰ | finds Burn ARP (if installed via Burn); deletes registry entry only¹⁰ | finds old-ver Burn ARP; deletes registry only¹⁰ | finds newer-ver Burn ARP; deletes registry only¹⁰ |
| 2 | **FindRelatedProducts** | — | `WIX_UPGRADE_DETECTED` = *(empty)* | *(empty)* | *(empty)* | set to old ProductCode | set to newer ProductCode |
| 3 | CA: `ConfirmDowngrade` | unconditional¹ | returns immediately (no `WIX_UPGRADE_DETECTED`) | returns immediately (no `WIX_UPGRADE_DETECTED`) | returns immediately (no `WIX_UPGRADE_DETECTED`) | returns immediately (upgrade direction²) | sets `REINSTALLMODE=amus`; messagebox → user clicks Yes |

### ExecuteSequence (elevated; deferred/rollback/commit run as SYSTEM)

Rows marked **(sub-pass)** belong to the old product's own execute sequence, triggered inside `RemoveExistingProducts` with `UPGRADINGPRODUCTCODE` set on that sub-invocation.

| # | Type | Action | Condition | Fresh install | NSIS migration | Uninstall | Upgrade | Downgrade (Yes) |
|---|---|---|---|---|---|---|---|---|
| 1 | immediate | CA: `ConfirmAndRemoveNsisInstall` | `NOT Installed`<br>`AND NOT UPGRADINGPRODUCTCODE`<br>`AND NOT WIX_UPGRADE_DETECTED` | NSIS key absent — skips | **renames sys32/syswow64 DLLs → bak; copy-back unlocked inode**; runs `uninst.exe /S`; waits ≤2 min | skip (`Installed` = true) | skip (`WIX_UPGRADE_DETECTED` set) | skip |
| 2 | standard | **InstallInitialize** | — | ✓ | ✓ | ✓ | ✓ | ✓ |
| 3 | standard | **RemoveExistingProducts** *(afterInstallInitialize)* | major upgrade only | N/A | N/A | N/A | triggers old-product sub-pass | triggers newer-product sub-pass |
| 3a | **(sub-pass)** deferred | CA: `UnregisterXxxDll` | `REMOVE AND NOT UPGRADINGPRODUCTCODE` | — | — | — | condition false (`UPGRADINGPRODUCTCODE` is set in sub-pass) — does not run | condition false — does not run |
| 3b | **(sub-pass)** deferred | CA: `MoveLockedDimeDllUninstall` | `REMOVE AND NOT UPGRADINGPRODUCTCODE` | — | — | — | condition false — does not run | condition false — does not run |
| 3c | **(sub-pass)** standard | **RemoveFiles** | — | — | — | — | deletes old-ver DLLs at original path; if locked: waits until freed³ | deletes newer-ver DLLs; if locked: waits³ |
| 3d | **(sub-pass)** commit | CA: `CleanupDimeDllBakUninstall` | `REMOVE AND NOT UPGRADINGPRODUCTCODE` | — | — | — | condition false — does not run | condition false — does not run |
| 3e | **(sub-pass)** commit | CA: `CleanupBurnRegistration` | `NOT UPGRADINGPRODUCTCODE` | — | — | — | condition false — does not run | condition false — does not run |
| 4 | deferred | CA: `UnregisterXxxDll` *(Before=**RemoveFiles**)* | `REMOVE AND NOT UPGRADINGPRODUCTCODE` | skip | skip | `regsvr32 /u` on live DLL at original path | skip | skip |
| 5 | rollback | CA: `RollbackMoveLockedDimeDllUninstall` | `REMOVE AND NOT UPGRADINGPRODUCTCODE` | skip | skip | armed: renames bak → original path on failure | skip | skip |
| 6 | deferred | CA: `MoveLockedDimeDllUninstall` *(After=CA:`UnregisterX86Dll`, Before=**RemoveFiles**)* | `REMOVE AND NOT UPGRADINGPRODUCTCODE` | skip | skip | scrub stale pending⁴; **rename → bak; copy-back fresh inode** | skip | skip |
| 7 | standard | **RemoveFiles** | — | nothing to remove | nothing to remove | deletes copy-back at original path cleanly (unlocked) | nothing for new product's components | nothing |
| 8 | rollback | CA: `RollbackMoveLockedDimeDllInstall` | `NOT Installed OR UPGRADINGPRODUCTCODE OR WIX_UPGRADE_DETECTED OR (REINSTALL AND NOT REMOVE)` | skip | skip | skip | armed | armed |
| 9 | deferred | CA: `MoveLockedDimeDllInstall` *(Before=**InstallFiles**)* | `NOT Installed OR UPGRADINGPRODUCTCODE OR WIX_UPGRADE_DETECTED OR (REINSTALL AND NOT REMOVE)` | DLL absent — internal skip | PF DLLs absent — internal skip⁵ | skip | if DLL removed by 3c: absent — internal skip; if 3c left locked DLL: scrub⁴; **rename → bak; copy-back** | if DLL removed by 3c: absent — internal skip; if 3c left locked DLL: scrub⁴; **rename → bak; copy-back** |
| 10 | standard | **InstallFiles** | — | places DLL | places DLL | nothing to install | places new-ver DLL (overwrites any copy-back from step 9) | places old-ver DLL (forced by `REINSTALLMODE=amus`) |
| 11 | deferred | CA: `RegisterXxxDll` *(After=**InstallFiles**)* | `NOT REMOVE` | `regsvr32` | `regsvr32` | skip | `regsvr32` | `regsvr32` |
| 12 | standard | **InstallFinalize** | — | ✓ | ✓ | ✓ | ✓ | ✓ |
| 13 | commit | CA: `CleanupDimeDllBakInstall` / CA: `CleanupDimeDllBakUninstall` | `NOT REMOVE` / `REMOVE AND NOT UPGRADINGPRODUCTCODE` | no-op⁶ | marks NSIS baks delete-pending⁷ | marks WiX bak delete-pending⁷ | marks old-ver bak delete-pending⁷ (if step 9 renamed one) | marks newer-ver bak delete-pending⁷ (if step 9 renamed one) |
| 13.5 | immediate | CA: `SetCleanupBurnRegistrationData` *(Before=CA:`CleanupBurnRegistration`)* | `NOT UPGRADINGPRODUCTCODE` | sets `CustomActionData` = `[ProductCode]` | same | same | same | same |
| 14 | commit | CA: `CleanupBurnRegistration` | `NOT UPGRADINGPRODUCTCODE` | no match — exits; no stale Dependents | no match — exits; no stale Dependents | deletes Burn ARP registry + Package Cache⁸; removes stale bundle GUIDs from `{ProductCode}\Dependents`⁹ | deletes old-ver Burn ARP + cache⁸; removes stale bundle GUIDs from `{ProductCode}\Dependents`⁹ | deletes newer-ver Burn ARP + cache⁸; removes stale bundle GUIDs from `{ProductCode}\Dependents`⁹ |

**On failure** at any step after a `MoveLockedDimeDll` rename: the armed rollback CA (`RollbackMoveLockedDimeDllInstall` or `RollbackMoveLockedDimeDllUninstall`) renames every bak back to the original path and deletes `InstallerState`. The rollback CA then deletes the DLL backups that are left, or orders their deletion at the next start. The commit CA never runs.

A repair is not a column of this table. It runs `EarlyRenameForValidate`, both `MoveLockedDimeDll` install actions, **InstallFiles**, the register actions and `CleanupDimeDllBakInstall`.

¹ `ConfirmDowngrade` has no WXS `Condition` attribute — it always fires and checks internally.  
² `ParseVersionStr(installing) >= ParseVersionStr(installed)` → not a downgrade → returns `ERROR_SUCCESS` immediately.  
³ Burn passes `REBOOT=ReallySuppress` to the MSI; a file that cannot be deleted after the wait would return error 1603, aborting the install. In practice TSF unloads DLLs between input sessions so the lock window is bounded.  
⁴ `ScrubPendingFileRenameOperation` — removes any `PendingFileRenameOperations` entry for this DLL path left by a prior failed install, preventing the OS from deleting the freshly installed DLL on the next reboot.  
⁵ `ConfirmAndRemoveNsisInstall` already cleared the sys32/syswow64 DLLs via NSIS; the `%ProgramFiles%\DIME\` paths do not yet exist on first WiX install.  
⁶ `InstallerState` is empty; glob-scan of known DLL directories finds no orphan baks.  
⁷ Steps for each bak: `DeleteFileW` (immediate if no process holds it) → `FileDispositionInfoEx + POSIX_SEMANTICS` (Win10 1709+: removes directory entry instantly while inode stays alive until last handle closes) → `FileDispositionInfo` delete-pending (older OS: auto-deletes on last handle close). After a removal, `CleanupDimeDllBakUninstall` uses `MOVEFILE_DELAY_UNTIL_REBOOT` for a bak that is still in use. Also glob-scans for orphan baks from prior interrupted cycles.  
⁸ `CleanupBurnARPEarly` (UISequence, step 1) deletes the ARP entry. `CleanupBurnRegistration` (commit) removes the cache folders as [Package cache leftovers](#package-cache-leftovers) describes.  
⁹ `CleanupBurnRegistration` reads `ProductCode` from `CustomActionData` (supplied by `SetCleanupBurnRegistrationData`; commit CAs cannot read arbitrary session properties via `MsiGetPropertyW` — only `CustomActionData` is reliably available in that context). It opens `SOFTWARE\Classes\Installer\Dependencies\{ProductCode}\Dependents` and removes every sub-key whose GUID is not the current bundle GUID (`CurrentBundleId` from `SOFTWARE\DIME\BurnCacheCleanup`, written by `CleanupBurnARPEarly`¹⁰). This prevents Burn error 2803 when a stale bundle GUID remains in the Dependents key after a reinstall or upgrade.  
The scan of footnote ⁹ opens `Dependencies\{ProductCode}`. Burn names the package key `{ProductCode}_v<version>`, so the scan does not open a key that Burn made.  
¹⁰ `CleanupBurnARPEarly` also saves `BURN_BUNDLE_ID` (readable in UISequence immediate context) to `HKLM\SOFTWARE\DIME\BurnCacheCleanup\CurrentBundleId`. This GUID identifies the active (new) bundle and is used by `CleanupBurnRegistration`'s stale-Dependent scan (footnote ⁹) to determine which entry to preserve.

---

## Verified Test Matrix

All scenarios below have been tested on Windows 11 x64 with v1.3.478 builds.
✅ = correct / clean  ❌ = not updated (expected for repair)  — = N/A (uninstalled)

### Same-version maintenance (running installer against already-installed same version)

_"Installed by"_ = how the current installation was done.  
_"User runs"_ = which installer the user double-clicks.

| Installed by | User runs | Action | DIME.dll updated | Visible ARP | Package Cache | Notes |
|---|---|---|:---:|---|---|---|
| Burn | Burn | Repair | ❌ | Burn ✅ | Burn + MSI ✅ | `INSTALLEDBYBURN=1` → `CleanupBurnRegistration` no-ops; Burn still owns ARP |
| Burn | Burn | Uninstall | — | Empty ✅ | Empty ✅ | Burn self-cleans ARP and cache |
| Burn | MSI | Repair | ❌ | Burn ✅ | Burn + MSI ✅ | MSI re-verifies files; no ARP change; Burn still owns visible ARP |
| Burn | MSI | Uninstall | — | Empty ✅ | Empty ✅ | `CleanupBurnRegistration` → Burn `/uninstall /quiet` detached; Burn cleans ARP + cache after mutex released |
| MSI | MSI | Repair | ❌ | Hidden ✅ | MSI ✅ | No Burn involved; MSI ARP has `SystemComponent=1` (invisible to user) |
| MSI | MSI | Uninstall | — | Empty ✅ | Empty ✅ | No Burn ARP to clean; `CleanupBurnRegistration` exits early (no match) |
| MSI | Burn | Repair | ❌ | Burn ✅ | Burn + MSI ✅ | Burn writes its visible ARP; MSI ARP gains `SystemComponent=1` via Burn's `ARPSYSTEMCOMPONENT` variable |
| MSI | Burn | Uninstall | — | Empty ✅ | Empty ✅ | Burn self-cleans |

**The "Package Cache" column was recorded before the change for issue #269. See [Package cache leftovers](#package-cache-leftovers) for the present rules.**

**Package Cache — "Burn + MSI" means two entries:**
- `{MSI-ProductCode}\DIME-64bit.msi` (~3.5 MB) — Burn's cached payload
- `{Bundle-ProductCode}\DIME-Universal.exe` (~1 MB) — Windows Installer's cached source for the bundle EXE

### MajorUpgrade (new version over old)

| Old installer | New installer | DIME.dll updated | Visible ARP | Package Cache | Notes |
|---|---|:---:|---|---|---|
| Burn | Burn | ✅ | Burn (new) ✅ | Burn + MSI (new) ✅ | `INSTALLEDBYBURN=1` → CA no-ops; Burn updates its own ARP in-place |
| Burn | MSI | ✅ | Hidden ✅ | MSI (new) ✅ | `WIX_UPGRADE_DETECTED` → `CleanupBurnRegistration` → old Burn `/uninstall /quiet` detached; old Burn cache cleaned after mutex |
| MSI | Burn | ✅ | Burn (new) ✅ | Burn + MSI (new) ✅ | Old MSI removed by `RemoveExistingProducts`; Burn writes new visible ARP; `INSTALLEDBYBURN=1` prevents CA double-fire |
| MSI | MSI | ✅ | Hidden ✅ | MSI (new) ✅ | `WIX_UPGRADE_DETECTED` triggers CA; no Burn ARP exists; CA finds no `BundleUpgradeCode` match and exits cleanly |

### Downgrade (old version over new — user-confirmed)

⚠️ Messagebox confirmed working. DLL presence after downgrade pending retest after `REINSTALLMODE=amus` fix.

| Old installer | New installer | User confirms? | DIME.dll updated | Visible ARP | Package Cache | Notes |
|---|---|:---:|:---:|---|---|---|
| Burn | Burn | Yes | ⏳ | Burn (old) ⏳ | Burn + MSI (old) ⏳ | `ConfirmDowngrade` messagebox ✅; `REINSTALLMODE=amus` set ✅; DLL presence needs retest |
| Burn | MSI | Yes | ⏳ | Hidden ⏳ | MSI (old) ⏳ | Same |
| MSI | MSI | Yes | ⏳ | Hidden ⏳ | MSI (old) ⏳ | MSI engine removes newer; CA finds no Burn ARP; DLL presence needs retest |
| MSI | Burn | Yes | ⏳ | Burn (old) ⏳ | Burn + MSI (old) ⏳ | Same; Burn writes new visible ARP |
| any | any | No | ❌ | Unchanged ✅ | Unchanged ✅ | `ConfirmDowngrade` returns 1602 (user cancel); nothing touched |

*Visible ARP "Hidden" = MSI ARP exists with `SystemComponent=1`; not shown in Settings → Apps.*  
*⏳ = Mechanism implemented and partially verified; full DLL-presence test pending rebuild after `REINSTALLMODE=amus` fix.*

---

## CRT Linkage — No Redistributable Required

All DIME binaries (`DIME.dll`, `DIMESettings.exe`) are built with the **static
CRT** (`/MT` — Multi-threaded, not DLL). The Visual C++ runtime is linked
directly into each binary rather than loaded from `VCRUNTIME140.dll` /
`MSVCP140.dll` at runtime.

### Why `/MT` is safe for DIME

DIME.dll is a COM in-process server. Callers communicate exclusively through COM
interfaces (`IUnknown*`, `HRESULT`, `BSTR`, `ITfXxx*`). No CRT-managed objects
(heap pointers, `FILE*`, `std::string`) cross the DLL boundary, so the
separate-heap constraint of `/MT` does not apply.

### Benefits

- No VC++ Redistributable prerequisite — `DIME-64bit.msi`, `DIME-32bit.msi`, and `DIME-Universal.exe`
  install on any Windows 10/11 machine without additional runtime packages
- `DIME-Universal.exe` (Burn bundle) does not need a VC++ Redistributable
  `<ExePackage>` at all
- Eliminates runtime version mismatch issues entirely

### Verification

After building, confirm no CRT DLL dependency:

```powershell
dumpbin /dependents src\Release\x64\DIME.dll
```

`VCRUNTIME140.dll` and `MSVCP140.dll` must **not** appear in the output.

### Visual Studio setting

**Project Properties → C/C++ → Code Generation → Runtime Library**:
set to `Multi-threaded (/MT)` for all Release configurations (x64, ARM64, Win32).

---

## Build Targets

| Project | Output | Purpose |
|---|---|---|
| `DIMEInstallerCA.vcxproj` (x64) | `bin\x64\DIMEInstallerCA_x64.dll` | Embedded in `DIME-64bit.msi` |
| `DIMEInstallerCA.vcxproj` (Win32) | `bin\x86\DIMEInstallerCA_x86.dll` | Embedded in `DIME-32bit.msi` |

Both are built from the same `DIMEInstallerCA.cpp` source.

Build command:
```powershell
$msbuild = "C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe"
& $msbuild installer\wix\DIMEInstallerCA\DIMEInstallerCA.vcxproj /p:Configuration=Release /p:Platform=x64 /t:Rebuild
& $msbuild installer\wix\DIMEInstallerCA\DIMEInstallerCA.vcxproj /p:Configuration=Release /p:Platform=Win32 /t:Rebuild
```

Build the full installer set from the repository root. The script rebuilds each DIME DLL before packaging.
```powershell
.\installer\deploy-wix-installer.ps1
```

---

## Tests

All installer scenarios are covered by an automated PowerShell test suite:
`installer\wix\Test-DIMEInstaller.ps1`

### Test Script Overview

The script requires Administrator rights and accepts these key parameters:

| Parameter | Default | Purpose |
|---|---|---|
| `-OldVersion` | `1.3.477.0` | Version string for the "old" installer |
| `-NewVersion` | `1.3.478.0` | Version string for the "new" installer |
| `-TestWorkDir` | `.` | Working folder for built installers and logs |
| `-NsisExe` | `..\DIME-NSIS-Universal.exe` | Optional: path to legacy NSIS installer (enables Scenario B) |
| `-Scenarios` | all | Subset to run: `A,B,C,D,E,F,G,H,I,Matrix` |
| `-StopOnFail` | off | Abort on first FAIL |
| `-Rebuild` | off | Force rebuild even if cached installers are fresh |
| `-Cleanup` | off | Remove all DIME installs and exit |

**Build phase:** the script calls `deploy-wix-installer.ps1` with `-ProductVersionOverride` to build both the old and new installer pairs (`DIME-Universal-{ver}.exe` + `DIME-64bit-{ver}.msi`) using the release build procedure. Both version overrides use the Rust core. A source-staleness check (comparing `.wxs`, `deploy-wix-installer.ps1`, `DIMEInstallerCA.cpp`, and `.h` file timestamps against the cached MSI) forces a rebuild when any source is newer than the cached output.

**Framework:** each test calls `Assert-True`, `Assert-FileExists`, `Assert-FileAbsent`, `Assert-RegKeyAbsent`, etc. Results are accumulated in `$Script:Results` and printed as a `PASS/FAIL/WARN` summary at the end. `-StopOnFail` aborts on the first failure.

**Install methods tested:** every scenario that involves installing or uninstalling exercises both `Install-ViaBurn` (Burn bundle, `/install /quiet /norestart`) and `Install-ViaMsi` (msiexec, `/qn /norestart`) unless noted.

**Cleanup:** `Remove-AllDimeInstalls` runs before and after each scenario. It uninstalls all DIME MSI products by deterministic `ProductCode`, sweeps orphan MSI ARP entries, sweeps Burn bundle ARP entries and Package Cache, removes COM/TSF registry keys from both 64-bit and 32-bit hives, and removes any orphan `Dependents` GUIDs whose bundle is no longer in the ARP hive.

**Timing regression detection:** `Assert-Duration` (120 s limit) catches any operation that stalls — e.g. a missing `MsiRestartManagerControl=Disable` causes a ~60 s RmGetList stall inside InstallValidate.

### Assertions — Installed State

After every successful install, `Assert-InstalledClean` verifies:

1. Arch-correct DLL files present under `%ProgramFiles%\DIME\amd64\` (AMD64) or `arm64\` (ARM64), plus `x86\` always
2. 64-bit COM `InProcServer32` points to the arch-correct DLL (`Registry64` view)
3. 32-bit COM `InProcServer32` points to `x86\DIME.dll` (`Registry32`/WOW6432Node view)
4. Five 64-bit TSF TIP language profiles present (Dayi, Array, Phonetic, Generic, Cangjie)
5. Five 32-bit TSF TIP language profiles present (WOW6432Node view)
6. MSI ARP entry — exactly one, no `BundleVersion` (Burn ARP absent)
7. Burn ARP absent (skipped for Burn-to-Burn upgrade — Burn re-registers post-CA by design)
8. Package Cache absent (skipped for Burn-to-Burn upgrade)
9. Side-channel key `HKLM\SOFTWARE\DIME\BurnCacheCleanup` absent
10. `InstalledVersion` value present under `HKLM\SOFTWARE\DIME`
11. `InstallerState` scratch key absent
12. No orphan `.bak` files in `%ProgramFiles%\DIME\` subdirectories
13. All eleven `.cin` table files present
14. `DIMESettings.exe` present
15. Start Menu shortcut `DIME設定.lnk` present with correct target
16. `lime.db` present and `Phrase.db` absent in `%ProgramFiles%\DIME\`
17. Active Setup key present, with the `--rename-phrase-db` command in `StubPath` and a `Version` value with commas

### Assertions — Uninstalled State

`Assert-UninstalledClean` verifies the Active Setup key, all DLL files, COM keys (both hives), TSF TIP keys (both hives), MSI ARP, Burn ARP, Package Cache, side-channel key, `HKLM\SOFTWARE\DIME` (entire key), `InstallerState`, orphan baks, the `%ProgramFiles%\DIME` directory, and the Start Menu shortcut are all absent.

### Scenarios

| Scenario | Description | Sub-cases |
|---|---|---|
| **A** | **Fresh install** — no prior DIME present | A1: via Burn bundle; A2: via MSI directly |
| **B** | **NSIS migration** — WiX install over legacy NSIS | B1: Burn bundle triggers `ConfirmAndRemoveNsisInstall`; verifies NSIS ARP key and `System32\DIME.dll` removed |
| **C** | **Major upgrade** — all 4 install-method combos (old→new) | BurnToBurn, BurnToMSI, MSIToBurn, MSIToMSI; Burn-to-Burn skips Burn ARP / Package Cache assertions (Burn re-registers post-CA by design) |
| **D** | **Uninstall + reinstall + rapid cycling** | Single cycle (Burn and MSI); reinstall after uninstall; 3× rapid install/uninstall loop to stress-test `BuildUniqueBakName` tick suffix |
| **E** | **Install failure rollback** — exclusive DLL lock forces MSI exit 1603 | E-MsiRestartManagerControl: Property table sanity check (no install); E1: fresh-install rollback with `DisableAutomaticApplicationShutdown=1` policy; E2: upgrade rollback; verifies rollback leaves no files/keys |
| **F** | **Downgrade** | F1: `/quiet` blocks downgrade (exit 1602); F2×2: downgrade via MSI with `DIME_DOWNGRADE_APPROVED=1`, for both Burn and MSI original install |
| **G** | **Locked DLL and CIN during upgrade** | G1: DLL held with `FILE_SHARE_READ\|WRITE\|DELETE` (loader flags) — rename+copy-back succeeds; G2: CIN held similarly — same mechanism; G3: CIN held without `FILE_SHARE_DELETE` — canary; warns if exit 3010 (known OS limitation) |
| **H** | **Uninstall with DLL locked (RM regression)** | All 4 install×uninstall combos with DLL open in permissive sharing; `Assert-Duration` (120 s limit) catches `MsiRestartManagerControl` missing, which causes ~60 s RmGetList stall |
| **I** | **Stale Dependent injection (error 2803 regression)** | Pre-injects fake GUID `{DEAD0000-...}` into `{ProductCode}\Dependents`; install must clean it via `CleanupBurnRegistration`; Burn uninstall then succeeds; 2 combos: Burn install and MSI install |
| **Matrix** | **Same-version repair + cross-method uninstall** | All 4 install×maintenance combos; MSI-to-Burn cross-repair warns on expected 1603 (SecureRepair filename mismatch — known limitation); cross-method uninstall fully asserted |

### Test Results

Final run (v1.3.478.0 vs v1.3.477.0, Windows 11 x64): **118/118 PASS**

Notable issues encountered and resolved during development:

| Issue | Root cause | Fix |
|---|---|---|
| E1/E2 rollback: child lock-holder killed by RM | Server-side RM session (msiserver, Session 0) ignores `MsiRestartManagerControl=Disable` in /qn | Set `DisableAutomaticApplicationShutdown=1` machine policy around E1/E2; restore in `finally` |
| E1/E2 rollback: `Remove-Item` fails — file still present | OS needs time to release kernel handle after `Kill()` | Add `WaitForExit(3000)` after `Kill()` before `Remove-Item` |
| G1/G2/G3: test script silently killed by RM | Lock held in test runner process itself — RM killed it | Move lock to child `powershell.exe` process via `Start-ExclusiveLockChild` |
| I: stale GUID still present after install | `CleanupBurnRegistration` called `MsiGetPropertyW("ProductCode")` which returns empty in commit CA context | Pass `[ProductCode]` via `CustomActionData` using a setter CA `SetCleanupBurnRegistrationData`; read `CustomActionData` in the C++ |
