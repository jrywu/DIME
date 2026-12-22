# Report: rename of Phrase.db to lime.db

Date: 2026-12-22. Branch: `jrywu/rename-phrase-db-to`. Base: `af2526b`.

This report covers the first step of the `lime.db` migration. The step changes only the file name. The database format, the schema, `user_version` (3), and the contents do not change. The shared LIME schema, the Dayi table, backup, and restore are not started.

## Commits

| Commit | Content |
|---|---|
| `ac70bae` | Snapshot of the uncommitted Rust work from the master checkout. 60 files. |
| `08dca63` | The rename: C++ code, Rust adapter, custom action, MSI sources, tests, scripts, workflow. |
| `988a0ae` | Documents. |
| `bf48cf6` | Test scripts for the isolated profile and for the VM. |
| The commit after it | This report. |

Nothing was pushed. No pull request and no GitHub comment was made.

### Snapshot

- Source: the master checkout, branch `master`, HEAD `3a40d54`.
- Time of the copy: 2026-12-22 13:52:47 +0800. A SHA-256 comparison of the 60 files at 13:52:53 found no difference.
- Not copied: `txt/`, `installer/DIME-32bit.msi`, `installer/DIME-64bit.msi`, `installer/DIME-Universal.zip`, and `README.md`. The only change in that `README.md` was the version line and the checksums of the rebuilt installers.
- `src/BuildInfo.h` is in the snapshot with the value from the master checkout (2.0.730.61222).
- **One file changed in the master checkout after the snapshot.** `installer/DIME-Universal.nsi` changed at 14:56:05 +0800. `PRODUCT_VERSION` changed from `1.2.478` to `2.0.730`, and `PRODUCT_SUBVERSION` changed from `60305` to `61222`. The branch has the snapshot version of this file. The other 59 files were the same at 15:11. I did not change, stage, stash, or commit anything in that folder.

### src/rust

The coordinator asked me not to edit `src/rust`. The rename needs no change there. `src/rust/src/model/tests.rs` still uses `Phrase.db` as the name of a temporary test file.

## What changed

- `src/SmartSelection.h`: `profileDatabase` selects the personal file. The C++ model uses it. The seed name is `lime.db`.
- `src/RustModel.h`: the Rust adapter uses the same function and passes the selected path to the Rust store.
- `src/LimeDbRename.h` (new): the rename procedure for one folder. It uses only Win32 functions. The custom action and `DIMESettings.exe` share it.
- `src/DIMESettings/DIMESettings.cpp`: the switch `--rename-phrase-db`.
- `installer/wix/DIMEInstallerCA`: the commit custom action `RenameUserDatabases`.
- `installer/wix/DIME-64bit.wxs` and `DIME-32bit.wxs`: component `CmpLimeDb` with the removal of `Phrase.db`, component `CmpRenameUserDb` for Active Setup, and the custom action. `Bundle.wxs` needs no change, because the bundle runs the two MSI packages.
- `installer/DIME-Universal.nsi`: no change. The NSIS script installs no database.
- `installer/lime.db`: the seed, renamed with `git mv`. The content is the same (SHA-256 `B943F67C...9822`).
- Tests, scripts, and the test workflow use the new name.

These names stay, because they are not the name of the database file: the environment variable `DIME_TEST_PHRASE_DB`, `scripts/build_phrase_db.py`, `installer/Phrase-LICENSE.txt`, and `Phrase.cin`.

## Installer design

[MSI_INSTALLER.md](MSI_INSTALLER.md#database-rename-phrasedb-to-limedb) has the full description. This is the summary.

**Bundled database.** The MSI installs `lime.db` in `Program Files\DIME` and removes `Phrase.db` there.

**User database, all profiles.** The MSI is a per-machine package, and its elevated actions run as SYSTEM. There are two paths, with the same rename code:

1. Signed-out users. The commit custom action `RenameUserDatabases` reads the profile list from `HKLM`, and it renames `<profile>\AppData\Local\DIME\Phrase.db` during the installation.
2. Signed-in users. The installer does not touch their files. It registers `"[INSTALLDIR]DIMESettings.exe" --rename-phrase-db` with Active Setup. Windows runs this command as the user at the next sign-in, before the desktop starts.

Signed-in users wait because their applications can have the old `DIME.dll` in memory. The old DLL knows only `Phrase.db`. A rename at that time stops smart selection in those applications until they restart. At the next sign-in, no application of that user has the old DLL. This is also the answer for a file that an application holds open: the rename is complete at the next sign-in, and thus at the next restart.

**Safety as SYSTEM.** The action takes profile paths only from `HKLM`. It uses only `S-1-5-21-` and `S-1-12-1-` accounts. It opens each file with `FILE_FLAG_OPEN_REPARSE_POINT`, rejects reparse points and directories, and compares the final path of each handle with the expected path. It renames through the open handle with a name that has no path, so the target stays in the same folder. A unit test with a junction shows that the action stops.

**Journal, WAL, and SHM files.** The procedure opens `Phrase.db` with share mode 0. SQLite opens a database without delete sharing, so this open is successful only when no connection is open, and it blocks new connections during the work. The procedure deletes the `-shm` file, moves the `-journal` and `-wal` files to the new name, and renames the database last. If the last step fails, it moves the files back. A hot journal thus stays with its database, and SQLite recovers at the next open. DIME uses `journal_mode=delete`, so a journal exists only after a process stopped during a write.

**Never replace `lime.db`.** If `lime.db` exists, the procedure does nothing. The rename call uses `ReplaceIfExists = FALSE`. The procedure never deletes `Phrase.db`.

**Behavior of DIME until the rename is complete.** This is the smallest safe behavior that I found:

| Files in `%LOCALAPPDATA%\DIME` | DIME opens | Seed copy |
|---|---|---|
| `lime.db` only | `lime.db` | No |
| `Phrase.db` only | `Phrase.db`, in place | No. DIME does not create `lime.db`. |
| Both | `lime.db` | No |
| Neither | `lime.db` | Yes |

DIME thus continues to learn into `Phrase.db`, and the later rename keeps that data. An old `DIME.dll` that is still in memory can create `Phrase.db` again after the rename. DIME ignores that file when `lime.db` exists.

**Rollback.** `RenameUserDatabases` is a commit action. It runs only after a successful installation, so a rollback has nothing to undo. The MSI rolls back the seed file and the Active Setup values.

**Repair.** The action runs again and does nothing for a user who has `lime.db`.

**Uninstall.** No change to the treatment of user data. The uninstall does not touch `%LOCALAPPDATA%\DIME`. The MSI removes the Active Setup key.

**Downgrade.** The installer does not rename `lime.db` back. v1.3.730 creates a new `Phrase.db` from its seed. `lime.db` stays, and a later upgrade uses it again.

**Rejected methods.**

- `MoveFileExW(MOVEFILE_DELAY_UNTIL_REBOOT)`. It follows links as SYSTEM during startup. It cannot check for an existing `lime.db` or move the journal files conditionally. It sets the reboot-pending flag, which this installer prevents because of the Burn bundle.
- A rename by DIME on first run. The owner decided against it.
- SQLite operations as SYSTEM on user files.
- `msiexec /fu` from Active Setup, a scheduled task as SYSTEM, and `rundll32` with the custom action DLL.

## Test results

### Unit tests

`scripts\test_isolated_profile.ps1` ran each suite with `USERPROFILE`, `APPDATA`, `LOCALAPPDATA`, `TEMP`, and `TMP` set to a temporary profile. The files in the real `%APPDATA%\DIME` and `%LOCALAPPDATA%\DIME` had the same size and time after the runs.

| Core | Platform | Configuration | Result | Test list check |
|---|---|---|---:|---|
| C++ | x64 | Release | 725 passed, 0 failed | 725 discovered identities; 0 problems |
| C++ | x64 | Debug | 725 passed, 0 failed | 725 discovered identities; 0 problems |
| C++ | Win32 | Release | 725 passed, 0 failed | 725 discovered identities; 0 problems |
| C++ | Win32 | Debug | 725 passed, 0 failed | 725 discovered identities; 0 problems |
| Rust | x64 | Release | 725 passed, 0 failed | 725 discovered identities; 0 problems |
| Rust | x64 | Debug | 725 passed, 0 failed | 725 discovered identities; 0 problems |
| Rust | Win32 | Release | Not completed | The build stopped before test discovery. MSBuild could not find `BuildInfo.cmd`. |
| Rust | Win32 | Debug | Not run | The Rust Win32 Release build stopped before the matrix could continue. |

The expected list contains 725 tests in each completed configuration. Each completed TRX run matched the discovered list with no repeated or missing identities. No test failure was reported in a completed run. Rust Win32 Release and Debug remain unverified. A fresh Rust matrix attempt stopped at the first build because the project pre-build event could not resolve `BuildInfo.cmd`; no tests ran in that attempt.

The suite has 725 tests. Ten are new, in `src/tests/LimeDbRenameTest.cpp`.

`scripts\test_rust_model.ps1` passed for x64 and x86 with the renamed seed (952 selection trace lines matched).

### Installer tests in a VM

I used a disposable Windows 11 Pro 24H2 VM (build 26100.4349, x64). I did not change a different VM or its snapshots (`DIME`, `DIME-161-test`, and `DIME-limecore-test`, which appeared during my work). Nothing was installed on the host PC.

The old version was the released v1.3.730 (the checksums match the published values). The new version was build 2.0.733 with the Rust core, built from `08dca63`. The first account made real learned data: it typed with DIME v1.3.730 in Notepad and selected candidates. Three more accounts got a copy of the seed with an added learned row.

"Same content" means the same SHA-256 value, row count, and learned rows.

| Case | Result |
|---|---|
| Upgrade from v1.3.730 with `DIME-64bit.msi /qn` | Pass. Exit code 0. The program folder has `lime.db` and no `Phrase.db`. |
| Upgrade from the v1.3.730 bundle with `DIME-Universal.exe /quiet` (Burn) | Pass. Exit code 0. Same results for the four accounts. |
| Learned data, signed-out user | Pass. Renamed during the installation. Same content. An empty `Phrase.db-journal` moved to `lime.db-journal`. |
| Two user accounts and more | Pass. Four accounts, each with its own result in the custom action log. |
| Existing `lime.db` | Pass. No change to `lime.db` or `Phrase.db`. Tested with the custom action for a signed-out user, and with the sign-in command. |
| An application holds the file, signed-in user (Notepad with the old DLL and an open composition) | Pass. No change during the installation. The old DLL continued to learn into `Phrase.db`. |
| A different process holds the file of a signed-out user | Pass. No change during the installation (`in use` in the log). The sign-in command renamed the file later. Same content. |
| DIME 2.0.733 in a new application before the restart | Pass. It used the personal `Phrase.db`, showed the learned choice, and saved a new choice. It did not create `lime.db`. |
| `DIMESettings.exe --rename-phrase-db` while an application holds the file | Pass. Exit code 2 after 3 seconds. No change. |
| Restart, sign-in of the first account | Pass. Active Setup ran the command. `lime.db` has the same content that `Phrase.db` had before the restart. DIME then learned into `lime.db` and did not create `Phrase.db`. |
| Real sign-in of a standard account whose rename was not complete | Pass. Active Setup ran the command. Same content. |
| Repair with `msiexec /fomus` | Pass. No restart. No change to the databases. |
| Uninstall | Pass. The program folder and the Active Setup key are gone. All user databases are the same. |
| v1.3.730 installed after the uninstall | As designed. The old version created a new `Phrase.db` from its seed. `lime.db` is the same. |
| v1.3.730 installed directly over 2.0.733 | As designed. The program folder has `Phrase.db` and no `lime.db`. The Active Setup key is gone. All user databases are the same. |

The VM tests used the Rust core only. The unit tests cover the C++ core.

The VM logs are in `txt\TestResults\vm-final-logs` in this worktree. The VM is shut down. It has two snapshots that I made. I did not delete it.

## Not tested

- An installation of `DIME-32bit.msi`. Its launch condition needs 32-bit Windows, and VMPal has only a Windows 11 image. The package builds, the MSI source has the same changes as the 64-bit source, and the Win32 unit tests pass.
- ARM64 Windows.
- A rollback of a failed installation. The design relies on the commit action, which does not run in that condition.
- A hot journal file or a WAL file in the VM. The unit tests move a journal file and a WAL file.
- A sandboxed (AppContainer) application.
- Domain accounts, Microsoft Entra accounts, a redirected local data folder, and a shell that is not Explorer.
- The sign-in command when a process holds the file at the time of the sign-in. I tested the command by hand in that condition.
- The GitHub workflows. They did not run.
- `installer\wix\Test-DIMEInstaller.ps1`. I changed its assertions and did not run the script.
- `scripts\test_rust_binding.ps1`. It does not use the database.

## Other observations

The final automated test matrix has six completed configurations and two untested Rust Win32 configurations. The Rust Win32 build failure is a test environment or build invocation issue; no product test failure was observed. The C++ and Rust x64 completed logs and all four C++ completed logs are in `txt\TestResults`.


- `msiexec /fa ... /qn /norestart` restarted the VM. An application had `DIME.dll` in memory, `/fa` replaces all files, and the installer moves a locked DLL only during an installation or an upgrade. The log shows that Windows Installer started the restart. The rename did not cause it. The released v1.3.730 has the same conditions on these actions.
- After the MSI upgrade with an open composition in Notepad (old DLL), the text in Notepad was different from the text before. I did not find the cause, and I did not do this test again.
- `CaBurnLog` in the custom action DLL appends to the shared public log file as SYSTEM. Standard users can write in that folder. This code is older than this task. The new action adds lines through the same function.
- My first full test runs had 20 failures in each Debug configuration. The cause was in my script: it built only `DIMETests`, and the settings dialog tests load `DIME.dll` of the same configuration. The script now builds `DIME` too.

## Open questions for the owner

1. **Signed-in users.** The installer process renames only for signed-out users. For signed-in users, the installer registers a command, and `DIMESettings.exe` renames at the next sign-in. Is this acceptable under decision 1?
2. **Step 2.** After this step, a personal `lime.db` has the v3 schema. Does the shared schema step reset that learning or upgrade it? `RUST_CORE.md` now records this as an open decision.
3. **Downgrade.** There is no reverse rename. After a downgrade, the old version starts with a new `Phrase.db`, and the learning in `lime.db` is not visible until the next upgrade. Is this acceptable?
4. **Old `Phrase.db` beside `lime.db`.** The installer and DIME never delete it. Should a later version remove it?
5. **Retry.** If the file is in use during the sign-in command, Active Setup does not run the command again for the same version. DIME continues with `Phrase.db`, and the next version tries again. Is a second trigger necessary, for example at the start of DIME Settings?
6. **NSIS.** The NSIS script installs no database, so it has no change. Its version defines changed in the master checkout after the snapshot.
7. **README.md encoding.** `README.md` has no byte order mark, and I kept that. The deployment script writes the file again without a mark.
8. **Log file in the shared public folder.** See "Other observations". Should the custom action write only to `C:\Windows\Temp`?
