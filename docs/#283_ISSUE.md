# Issue #283: Microsoft Store applications must read the user's lime.db

## Problem

DIME kept the personal database in `%LOCALAPPDATA%\DIME\lime.db`. Microsoft Store applications run in an AppContainer. An AppContainer cannot read that folder. In those applications, DIME used only the installed seed database. The learned words did not show there.

## Fix

| Item | Place |
|---|---|
| Personal database | `%APPDATA%\DIME\Database\lime.db` |
| Safety backups | `%APPDATA%\DIME\Database\Safety` |
| Earlier place | `%LOCALAPPDATA%\DIME` |

The code is in [UserDatabase.h](../src/UserDatabase.h). In an AppContainer, DIME opens the personal database read-only. If DIME cannot open it, DIME opens the installed `lime.db`.

## Access rights

The folders do not inherit from `%APPDATA%\DIME`, because that folder can give Everyone the right to read.

| Folder | User, SYSTEM, administrators | ALL APPLICATION PACKAGES |
|---|---|---|
| `Database` | Full control | Read |
| `Database\Safety` | Full control | No access |

A test runs its calls with an AppContainer token of the current user. It gets these results:

- It can read `lime.db` and a learned word.
- It cannot write, append, delete, or change the permissions of `lime.db`.
- It cannot add or delete files in `Database`.
- It cannot read a safety backup.
- It cannot read the database at the earlier place.

**Every AppContainer application of the user can read `lime.db`**, also an application that does not load DIME. The file contains the learned words and the words that the user added. DIME gives no right to less privileged AppContainers (`ALL RESTRICTED APPLICATION PACKAGES`).

## Store applications

They can:

- use learned words and added words in smart selection and next words.

They cannot:

- learn, add words, or record the use of emoji;
- synchronize custom phrases or upgrade the database;
- read the input method tables from the personal database. They use the installed tables, as before.

The candidate order of a table does not change.

DIME reads its settings from `%APPDATA%\DIME` in these applications, as before. That folder must give app packages the right to read. If it does not, the application uses the default settings.

## Move rules

DIME moves the files as the user. The installer does not move them.

1. Active Setup starts `DIMESettings.exe --rename-phrase-db` at the next sign-in. The command renames `Phrase.db` if necessary, then moves `lime.db` and the safety backups. No application has loaded DIME at that time.
2. DIME Settings, and DIME when an input method starts, try again. Both only if the user signed in after the installation. An application with the earlier `DIME.dll` would make a new database at the earlier place.
3. Until the move, DIME uses the database at the earlier place. A Store application cannot read it, so it uses the seed.

For each file:

1. SQLite first completes a hot journal or a write-ahead log.
2. DIME opens the source with no sharing. If a process has the file open, DIME changes nothing and tries later.
3. DIME copies to a temporary file, writes it to the disk, and compares all bytes. Then it renames the file. It never replaces a file.
4. DIME deletes the source only if the target has the same bytes.
5. If both places have files with different content, DIME keeps both and uses the new one.
6. An interrupted move leaves the source. The next attempt deletes the temporary file and completes the move.

The removal of DIME keeps both folders. The handling of the DIME 1.3 `Phrase.db` does not change.

## SQLite journal mode

DIME uses a rollback journal. A read-only reader then needs only the right to read. If a writer stopped during a write, a read-only reader cannot repair the database. A Store application then uses the seed until a desktop application opens the database. With a write-ahead log, a read-only reader needs existing `-wal` and `-shm` files. DIME does not use that mode.

## Test evidence

Release x64, in a test virtual machine:

- `UserDatabaseTest`: 6 tests pass. They cover the move, a file in use, an interrupted move, two different files, a write-ahead log, and the AppContainer access.
- With a deliberately broken build (no move and no app package right), all 6 tests fail.
- `CangjieTableTest`, `CommonDatabaseTest`, `DayiTableTest`, `DayiTwoCodeTest`, `InputTableTest`, and `LimeDbRenameTest`: 187 of 188 tests passed. The one failure was an outdated expectation. After the correction, `UserDatabaseTest` and `LimeDbRenameTest` pass (17 tests).
- Upgrade: with an Active Setup key and a restart, the database moved at sign-in and got the access rights.
- Windows Search, a real AppContainer process, opened the database at the new place and composed a learned word.

The Store application test used a copy of the new `DIME.dll` and `DIMESettings.exe` over an installed DIME 1.3.730. In that test machine, `%APPDATA%\DIME` had no app package right. The test added it.

## Limits

- After an upgrade, Store applications see the learned words only after the user signs out and signs in.
- DIME processes keep `lime.db` open. If the move at sign-in fails, a later attempt succeeds only when no process uses the file.
- A second session of the same user that started before the installation can still use the earlier `DIME.dll`. DIME then keeps both files.
- In the Windows Clock timer name field, DIME did not read the smart selection model. Smart selection did not use the personal database there. The cause is not known.
- `%APPDATA%` roams with a roaming profile. The database is about 40 MB. A roaming profile and a folder redirected to a network share were not tested.
- The MSI package was not built or installed. ARM64 was not built.
- The full test suite did not run.
- These scripts changed or use the database place and did not run: `Test-BackupPage.ps1`, `test_backup_commands.py`, `CangjieTyping.cs`, `RenewalTyping.cs`, and `test_table_upgrade_vm.ps1`. The last one did not change.
