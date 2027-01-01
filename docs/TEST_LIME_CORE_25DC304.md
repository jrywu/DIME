# Test of lime-core 25dc3048 in DIME 2

DIME 2 moves from lime-core 53f9eacc to 25dc30486a1562970d73387e2f7b3fc2a11e7b8f. DIME and LIME then use one common core. The test date is 2027-01-01.

## Plan

1. Move the submodule `src/rust` to 25dc3048.
2. Change the expectations that the new core changes. Do not delete or skip a test.
3. Check the upgrade of a `lime.db` that the old core made. Learned words and user tables must stay.
4. Check the 聯想字 behavior of commits 156503a and 53f9eacc.
5. Show 其他資料表 in place of the name `other-tables`.
6. Build Release. Run the changed tests. Run `CommonDatabaseTest` in a test VM.

## Results

| Test | Result |
|---|---|
| Release build: DIME and DIMETests x64, DIMESettings Win32 | Passed |
| Rust core tests x64 | 982 passed, 0 failed, 36 ignored |
| Model comparison with C++ | 603,881 entries and 1,228 scan rows matched |
| Selection comparison with C++ | 2,801 lines compared. 385 lines differ as recorded. |
| `test_backup_commands.py` | 0 failures |
| `test_common_database.py`: upgrade, restore, pairs, states | Passed |
| `test_common_database.py`: table, lime-table, trip | 0 failures after the changes below |
| Upgrade of a database from the old core | 0 failures |
| `uses` tests of 53f9eacc and `next` tests, on 25dc3048 | 20 passed after the changes below |
| `CommonDatabaseTest` in the VM | 14 of 14 passed in each of the last two runs |

### Upgrade of a database from the old core

DIMESettings with the old core made the database. It restored a LIME backup into a profile with learned words. The new core then upgraded the database. All rows of the learning, the tables `dayi`, `custom`, `cj`, `lime_dayi`, `lime_cj`, and `lime_phonetic`, the user rows of `related`, and `im` stayed. The upgrade added two learning rows. They are copies of the 倉頡 selections.

### Changed expectations

| Change | Reason |
|---|---|
| A new copy of the installed database gives upgrade result 2. | The new core adds `common_schema`. |
| The upgrade adds `@#cj/` rows to the learning. | The new core copies the 倉頡 selections. |
| One corrected character in 注音 and 大易二碼 has a small effect. The parity script records the 385 lines that differ from C++. | Commit acf6160, owner decision of 2026-12-28. See `src/rust/docs/ONE_LEARNING_RULE.md`. |
| An added phrase that the model does not have scores -2.5. It was -1.5. | `ONE_LEARNING_RULE.md`, "Added phrase". The C++ core keeps -1.5. |
| LIME functions have no `learning` path. A LIME package has no `learning.sqlite`. | The new core has one database. |
| `build_related_base.py` gets a table number. | New argument of the core script. |
| Lock files and refused backup targets are in `%APPDATA%\DIME\Database`. | DIME moved `lime.db` there (issue #283). |

### Faults in the test scripts after the move of `lime.db`

These faults came from the move, not from the new core.

- `test_common_database.py` did not set `APPDATA` for its typing clients. The clients could use the real profile of the user. The script now sets `APPDATA`.
- `typing_client.exe` and the parity programs did not link. The scripts now link `shell32.lib`.

### 聯想字

No behavior of 156503a or 53f9eacc is lost. The new core counts more texts: a text with a line break, a text with more than 64 characters, and a text with a reserved start such as `@`. The temporary copy of the old tests does not expect these texts to be refused.

## What users notice

- The first start after the update upgrades the personal database in the background. Learned words and tables stay.
- One corrected character in 注音 or 大易二碼 changes later sentences less than before.
- An added phrase that the model does not have is less strong than before.
- A restore of a later backup shows 其他資料表 for unknown tables.

## Limits

- `UpgradeDoesNotStopTheCallerAndTriesAgainAfterAFailure` failed one time in the VM with "The upgrade did not end". The vstest process then did not end. The test passed in the first full run, 5 times alone, and in 2 more full runs. The cause is not known.
- After the move of `lime.db`, DIMESettings accepts a backup target in `%LOCALAPPDATA%\DIME`. This test did not examine if this is correct.
- The rest of DIMETests, the C++ engine build, Debug, the installer, and the window tests did not run.
- The Release build of DIME and DIMETests for Win32 did not run after the last changes.
- The `renew` and `measure` groups did not run.
- The recorded selection lines are for x64 and the present `installer/lime.db`. A new core or seed needs a new review.
- `New-DimeNotice.ps1` needs the new pin in a commit.
