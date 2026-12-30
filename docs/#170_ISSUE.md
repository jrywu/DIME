# #170 a restore always keeps a safety copy

## Reproduction

1. Use a profile without a personal database.
2. Restore a backup in the settings.

The restore replaces the settings and tables, but there is no safety copy of the old files.

## Cause

The safety copy was made from the database only. Without a database, there was no copy.

## Correction

The shared core `lime-core` makes the copy and the replacement under one lock. This change moves `src/rust` to that version. The version also has two other corrections: a locked database answers a key sooner, and a use count from another device does not change which characters 智慧選字 can use. The settings program shows what the backup contains and why a restore stopped.

## Tests

The complete DIME 2.0 branch with this change passed 537 tests without windows. This change was not built alone.

`scripts/test_backup_commands.py` and `scripts/Test-BackupPage.ps1` cover the restore.

## Open checks

1. Build this branch alone, and run its tests.
2. Restore in a profile without a personal database. The safety copy exists and has the old files.
3. Restore while the backup folder is not writable. The restore stops, nothing changes, and the message names the folder.
