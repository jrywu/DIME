# lime-core for DIME and LIME

## Decision

Use one Rust core, one SQLite schema, and one database workflow for DIME and LIME. Each profile will keep its installed input methods, user tables, language model, and personal learning.

Start with Windows and use the C++ implementation as the reference. Keep existing behavior and every test. Compare both builds with the same keystrokes, application events, and database input. A passing suite covers only the behavior that it exercises.

See the [four-platform plan](DIME_LIME_MACOS_PORT.md) for work on macOS, Android, and iOS. Plan changes to predictions, scoring, and the database format separately from the Windows replacement.

## Current status

On 2026-12-22, DIME had implemented and committed stages 0 through 4 on `jrywu/dime-2.0`. lime-core is the default engine of DIME. A build without options uses all three Rust components.

The core is in the public [lime-core repository](https://github.com/jrywu/lime-core) under the BSD 3-Clause License. DIME 2.0 uses a commit of the branch `jrywu/emoji-han-for-dime-2.0` at `src/rust`. This branch has the core of DIME 2.0 with 繁簡, the emoji, and the scores of the characters. The crate is `lime_core`. The C interface uses the `lime_` prefix.

The options below are for comparison tests. `DimeRustSession=false` builds the old C++ learning and selection engine. The proposal is to remove that engine after DIME 2.0. The reader for `.cin` and TTS files is in each build. It is the fallback if `lime.db` has no table for the input method.

| Build option | Rust component |
|---|---|
| `DimeRustStore=true` | SQLite profile store, queries, upgrades, and learning writes |
| `DimeRustSelection=true` | Store, ranking, segmentation, and correction menus |
| `DimeRustSession=true` (default) | Store, selection engine, and desktop composition edits |

DIME keeps Windows TSF, CIN and Windows Table Text Service (TTS) parsing, CIN lookup, the Dayi shortcut rule, settings, the user interface, and installer actions. DIME also keeps the C++ adapters `RustModel.h`, `RustSelection.h`, and `RustSession.h`. The `RustStore.props` file connects the core to MSBuild. The DIME test suite and comparison clients use DIME headers and the bundled language model. They stay in DIME. The core repository contains the Rust source, C interface headers, unit tests, and the standalone binding test.

### DIME 2.0 release

The Windows target is Windows 10 or later. DIME v1.3.730 is the last version that supports Windows 8. DIME uses lime-core. The [packaging script](../installer/deploy-wix-installer.ps1) builds each DIME DLL with the default settings of the project and puts it into the installers. lime-core uses the [common database](#step-2-common-schema) of DIME and LIME. The model tables in it keep the v3 format.

The [file rename](#step-1-file-rename) is complete. The [Dayi table](#dayi-table) is complete on its development branch. The [common schema](#step-2-common-schema) and the restore of LIME backups are complete on the branch `jrywu/connect-common-db`.

### Open checks

- Native ARM execution remains open. The binding and the Windows input method built for the applicable ARM targets.
- Repeat the application checks before the release of DIME 2.0. Include protected input, AppContainer, two processes with one profile, and a pending learning write during shutdown.
- Add a platform layer for Android, iOS, and macOS. Their current Cargo checks cover only the text test interface. The layer must supply SQLite access, file publication, paths, and UTF-16 conversion. The model, selection, and session interfaces need pure C headers that use `uint16_t`.

## Clone, build, and test DIME

Clone DIME with its submodule. Switch to a DIME 2.0 branch that contains the submodule reference.

```powershell
git clone --recurse-submodules https://github.com/jrywu/DIME.git
cd DIME
git switch <DIME-2.0-branch>
git submodule update --init
```

Use an MSVC developer shell with Rust and the x64 and x86 Windows MSVC Rust targets. Remove `NoDefaultCurrentDirectoryInExePath` from the build environment. Build from the DIME root.

```powershell
Remove-Item Env:NoDefaultCurrentDirectoryInExePath -ErrorAction SilentlyContinue
msbuild src\DIME.sln /p:Configuration=Release /p:Platform=x64
```

Run the full suite with a disposable Windows profile. The tests write to the profile’s DIME folders. Run the builds of the two engines in sequence. They use the same output paths.

```powershell
.\scripts\test_isolated_profile.ps1 -Core cpp -Platforms x64,Win32 -Configurations Release,Debug
.\scripts\test_isolated_profile.ps1 -Core rust -Platforms x64,Win32 -Configurations Release,Debug
.\scripts\test_rust_model.ps1 -Architecture x64
.\scripts\test_rust_model.ps1 -Architecture x86
.\src\rust\scripts\test_binding.ps1
```

See the [build guide](HOW_TO_BUILD.md) and the [test environment guide](BUILD_TEST_ENV.md).

### Change the core

1. In DIME, switch the submodule to its `main` branch with `git -C src/rust switch main`.
2. Update the core, then run its unit and binding tests.
3. Commit and push the change in lime-core first.
4. In DIME, update the submodule to the published commit. Stage `src/rust` and commit the new submodule reference.
5. Build and test DIME with the new reference.

## 1. Why Windows first

Windows already has a working implementation, a trained model, integration tests, and applications that expose real editing behavior. Starting here lets us change the implementation language while keeping the host, dictionaries, data, and expected results fixed.

Most of the first step fits within two headers. [SmartSelection.h](../src/SmartSelection.h) contains the production SQLite calls, scoring, segmentation, and learning. [SmartBuffer.h](../src/SmartBuffer.h) holds the editable composition. The Windows handlers also make decisions that belong in the core. Moving only the SQL calls would leave two implementations of Smart IM.

| Current responsibility | Rust destination | What stays native |
|---|---|---|
| [Model and SQLite access](../src/SmartSelection.h) | Open and close, seed initialization, schema upgrades, queries, transactions, cache invalidation, phrase synchronization, and learning writes | Resolve authorized paths and determine whether the host permits a writable model. |
| [Composition buffer](../src/SmartBuffer.h) | Input units, selected and original candidates, reading keys, locked choices, segment boundaries, marked ranges, cursor, and correction menu | Translate results to application ranges and draw the composition. |
| [Key handling](../src/KeyHandler.cpp) | Smart selection decisions, ranking, revision after edits, and fallback when context is unavailable | Receive key events, read permitted context, and supply candidates from the existing input method. |
| [Candidate handling](../src/CandidateHandler.cpp) | Correction options, prefix selection, remaining buffer state, and the learning data for confirmed actions | Apply TSF edits, detect rejection or reentry, and report the outcome. |
| [DIME instance](../src/DIME.h) | One independent smart session per input context | Own the session handle and invalidate it on focus or document changes. |
| [Composition cleanup](../src/Composition.cpp), [end of composition](../src/EndComposition.cpp), and [language changes](../src/LanguageBar.cpp) | Report whether the buffer contains text. Clear pending choices and release session state on termination. | Preserve the existing choice between committing and canceling. Reset the Rust session on both cleanup paths. |

Keep CIN and Windows Table Text Service (TTS) lookup in C++ initially. Pass the complete ordered candidate list, reading scores, and original code to Rust. Keep the [model generator](../scripts/build_phrase_db.py) and [offline evaluator](../scripts/evaluate_phonetic.py) as independent tools. The production SQLite boundary excludes offline tools and independent test fixtures.

## 2. Test contract

### Preserve the complete suite

1. Build the unmodified C++ baseline. Save the commit, build configuration, toolchain, test identities, results, settings, and fixture hashes.
2. Record every existing test, including tests outside Smart IM. Compare discovered and executed test identities for each build configuration.
3. Keep existing test names, inputs, expected values, assertions, time limits, and coverage. Add new tests in separate files.
4. Run the same suite against the Rust-backed build. Reject missing, filtered, disabled, skipped, inconclusive, timed-out, or failed tests.
5. Require every existing test and every new test to pass. Investigate a baseline failure before claiming equivalence. Never waive it as a known failure.

Use the [Windows test workflow](../.github/workflows/DIME_tests.yml) matrix. Run the complete `DIMETests.dll` without a test filter on Win32 and x64, in Debug and Release. Compare the individual test results in the TRX files. A successful build or an unchanged total count does not prove that the same tests ran.

Keep every other existing test target. Include the current ARM64 and ARM64EC build checks. Record native execution separately from cross-compilation. Missing hardware, fixtures, or toolchains leave the affected checks open.

Run the suite in a disposable Windows profile. [ConfigTest](../src/tests/ConfigTest.cpp#L126) deletes configuration files in the current profile before tests. A separate source directory does not isolate those files.

Save each TRX as `<platform>-<configuration>.trx`. Save the corresponding VSTest `/ListTests` output as `<platform>-<configuration>-list.log`. Run [verify_rust_baseline.py](../scripts/verify_rust_baseline.py) on the results directory. For a replacement build, supply the original results directory with `--reference`. Review early returns separately because some tests log no message.

### Keep existing C++ tests meaningful

[TSFCoreLogicIntegrationTest.cpp](../src/tests/TSFCoreLogicIntegrationTest.cpp) directly constructs `Smart::Model`, `Smart::Buffer`, and `Smart::Graph`. Some tests inspect fields or call helpers that production builds omit. Preserve these test interfaces through thin C++ adapters. Keep the test sources unchanged.

- Translate test input and expose Rust results in the existing C++ types. Where a test assigns fields directly, transfer that state before the operation.
- Keep SQL fixture setup and independent verification available. For example, `SmartSelectionDatabase` uses a second connection to hold a write lock. The Rust store must encounter that real lock.
- Preserve test-only operations such as `clearLearning` and `complete` through test bindings. Do not expose them to production solely for testing.
- Adapters may convert data and manage handles. They must not calculate scores, select candidates, segment text, or perform the production database operations under test.
- Add a positive check that the integration tests reach Rust. At final acceptance, inspect the link inputs and verify that the old implementation cannot run as a fallback.

During migration, run the reference executable and replacement executable separately. Keep the original executable and its inputs for comparison. Never let both implementations write to one live profile or commit text to the same application.

## 3. Engine boundary

Use a Rust library with a small C interface. Link the library into the Windows input method and its tests. Build the same Rust modules for future clients. Keep Windows headers, COM objects, and TSF callbacks outside the portable engine.

| Component | First Windows implementation | Later use |
|---|---|---|
| Store | Own all runtime SQLite operations on the v3 database during compatibility testing. Its file name is `lime.db`. The name was `Phrase.db` through v1.3.730. | Use one shared `lime.db` schema and migration history for both products. Upgrade existing `lime.db` profiles in place. |
| Language model | Preserve DIME’s lookup, scoring, segmentation, and correction rules. | Score the same words for desktop and mobile clients. |
| Desktop session | Maintain editable text, reading units, candidate options, and pending edits. | Supply the same decisions to Swift and InputMethodKit on macOS. |
| SearchServer | Accept ordered candidates from the Windows dictionary engine. | Add SQLite dictionary queries, mobile continuous input (LD), and Quick Phrase (QP) search. |
| DBServer | Reproduce first-use initialization, the v1/v2 migration, and custom phrase synchronization. | Add independent model upgrades, backup, restore, local and downloaded table installation, and iOS synchronization. |

Keep the first interface narrow. A keystroke should not require a separate native call for every candidate or every SQLite row.

### Standalone Windows binding

Run [test_binding.ps1](https://github.com/jrywu/lime-core/blob/v0.1.0/scripts/test_binding.ps1) in `src\rust\scripts` from PowerShell with Rust and MSVC installed. The default run tests x64 and x86 in Debug and Release. Use `-Architecture arm64,arm64ec` for cross-compilation. Install the corresponding Rust targets first.

The [C++ test client](https://github.com/jrywu/lime-core/blob/v0.1.0/tests/binding.cpp) loads the library, checks UTF-16 boundaries and error handling, releases the handles, and unloads the library. It repeats this sequence 32 times per configuration. The test interface does not change the DIME loader or implement composition decisions.

### Session and edit sequence

1. Create a session with its input method, settings, access policy, and model handle.
2. Pass an event, ordered candidates, reading information, and permitted context. Distinguish a key test from a real edit.
3. Return the proposed action, candidate order, highlight, display text, cursor, marked range, and any prefix to commit.
4. Apply the requested edit in the host. Report the action ID and outcome to Rust.
5. Accept each successful action once. On rejection, retain the last valid state. If a prefix already committed, never send it again.
6. Invalidate pending actions after a document or composition change. Reject stale callbacks and duplicate acknowledgements.

Keep an incomplete reading separate from converted text. For example, switching to English with `天氣ㄊ` commits only `天氣`. Distinguish the selected word from the visible preview and the text the application actually accepted.

Use explicit lengths and ownership for every string and result buffer. Windows text ranges use UTF-16 code units. The engine also needs input-unit positions. Never expose Rust byte offsets as application positions. Test `天`, `𠀀`, and `氣象` as three units with cumulative UTF-16 offsets of 1, 3, and 5.

Keep allocation and release in the same library. Define status codes for unavailable data, read-only operation, contention, rejected edits, and invalid handles. Prevent Rust panics and C++ exceptions from crossing the interface. Do not hold database transactions across calls into the host application.

## 4. Windows compatibility before migration

Keep the existing file locations, database schema, trained data, and personal history. A Rust installation must open the same valid v3 profile without rewriting it simply because the implementation changed.

| Area | Required behavior |
|---|---|
| Provider | First use dynamic loading of the system `winsqlite3.dll` from System32. Keep the current fallback if SQLite is unavailable. Verify the existing DLL dependencies after linking Rust. |
| Files | Keep the installed seed and the per-user `%APPDATA%\DIME\Database\lime.db`. Use the per-user `Phrase.db` in place while the installer rename is not complete. Preserve safe first-use initialization when several applications start together. |
| AppContainer | Open the personal database read-only, or the installed seed if that fails. Do not create a writable personal copy, learn, or add phrases from that host. |
| Upgrade | Reproduce the v1 and v2 upgrade to v3. Import the seed’s reading and supplementary rows. Preserve personal counts and explicit phrase order. Roll back incomplete upgrades. |
| Data | Preserve `ngram(context, word, basescore, userscore, customorder)`, its composite key, metadata, null values, and score precision. |
| Reads | Keep a consistent snapshot for each scoring operation. Preserve cache invalidation after local writes and changes through another connection. |
| Contention | Preserve the existing 30 ms model timeout and the 1,000 ms learning timeout on their respective paths. Keep background writes off the input thread. |
| Custom phrases | Preserve the per-head `Phrase.cin` synchronization rules, import order, duplicate handling, and removal of obsolete entries. Do not clear unrelated learning. |
| Failure | Test missing files, invalid data, read-only storage, busy writers, interrupted initialization, and unsuccessful commits. Compare the visible fallback and resulting rows. |

Use the same database provider for the first comparison. Evaluate a bundled SQLite build separately if a later platform needs it. Validate compatibility before changing the provider or journal settings.

### Scoring and learning

Preserve vocabulary rows with empty context, ordinary transitions, `@` reading keys, and `~` supplementary transitions. Preserve reading-specific corrections after a previous word. Do not collapse these records into one phrase count.

Start with the constants and formulas in [SmartSelection.h](../src/SmartSelection.h). Preserve logarithmic scores, missing-score handling, reading bonuses, learned weights, tie order, graph pruning, and correction replacement rules. Compare selected paths and complete candidate order. A small numerical difference never excuses a changed selection.

The next words (聯想字) of DIME have their own learned rows with the context `@>` and the text before. 智慧選字 does not read these rows. See [NEXT_WORDS.md](NEXT_WORDS.md).

Keep explicit phrase addition separate from automatic learning. Automatic learning follows confirmed corrections and context choices. Never learn from a preview, cancellation, key test, rejected edit, or protected field. Compare committed prefixes and the final buffer separately so one correction cannot count twice.

Today, `Smart::remember` schedules a Windows thread-pool callback and keeps the input DLL loaded until the callback returns. Initially keep scheduling and module lifetime in the Windows adapter. Transfer an owned learning request to the worker. Rust opens the connection and performs the transaction. The worker must never borrow session data or call unloaded code.

## 5. DBServer upgrades and recovery

Treat database maintenance as a required deliverable of the shared core. Specify and test it on disposable profiles during the Windows port. Enable new maintenance operations separately after the replacement passes the compatibility checks. Never run a download or a full model upgrade from a keystroke callback.

### Common user database

Use LIME’s input-method database as the starting point. Add DIME’s language model and learning semantics to the common schema. Publish one schema definition, one ordered set of migrations, and one backup format. Both products run the same Rust `DBServer` operations. `SearchServer` reads and learns through the same store.

| Data in the common schema | What an upgrade must preserve |
|---|---|
| Input method (IM) catalog and keyboard metadata | Stable IM identity, enabled state, selected variant, key labels, selection keys, and termination keys |
| Main, supplementary, and user IM tables | Original codes, output text, duplicate-key candidate order, custom mappings, and table priority |
| Language model and associations | Vocabulary, readings, transitions, legacy associations, and their distinct score meanings |
| Personal learning | Shared phrase counts and corrections, explicit phrase order, and code preferences scoped to each IM |
| Maintenance metadata | Schema and model revisions, installed package versions, source identity, user overrides, and completed migrations |

Use the same workflow in Settings on Windows, macOS, Android, and iOS. Users can list, download, import, enable, update, export, and remove IM tables. They can edit personal entries, retain learning during replacement, back up a profile, restore it, and reset it. The Windows command line calls the same operations. Native clients handle presentation, file access, network transfer, and permissions.

The installer or app bundle supplies a read-only seed. Each profile owns a writable working database. The two files serve different roles and use the same schema. On iOS, Settings owns cold and the keyboard owns hot. Both copies use that schema. Synchronization and process locks remain platform-specific. They do not change the meaning of an operation.

### DIME 2.0 database

The database change has two steps. Step 1 changes the file name. Step 2 changes the schema.

#### Step 1: file rename

The WiX installer replaces the bundled `Phrase.db` with `lime.db`. It renames the personal database for users who are signed out. For users who are signed in, Active Setup starts the rename at their next sign-in.

When DIME Settings opens, a background thread tries once to rename the database for the current user. The window opens without waiting and shows no error. The procedure leaves the files in place if an application has `Phrase.db` open or if `lime.db` exists.

DIME uses `Phrase.db` until the rename succeeds. When both files exist, DIME uses `lime.db`. The rename keeps the format, `user_version` 3, and all learning. DIME and lime-core keep the same v3 data rules. See the [installer procedure and results](MSI_INSTALLER.md#database-rename-phrasedb-to-limedb).

#### Step 2: common schema

A common database has `user_version` 105 and the value 3 for `ngram_schema` in `metadata`. The file name alone cannot identify the format. The C++ core and the Rust core use a v3 database and a common database. Only the Rust core changes a v3 database into a common database.

1. The installer supplies a common database. A new user gets a copy of it. [LIME_DB_SEED.md](LIME_DB_SEED.md) lists its content.
2. When the user activates DIME, `Smart::upgradeDatabase` starts `lime_model_upgrade` on a thread of the thread pool. This occurs one time in each process, after the import of the Dayi table. The key thread does not wait.
3. The upgrade adds the LIME tables in many short transactions. The number in `user_version` stays 3 until the last one. After a stop, the next process continues. The upgrade keeps the model rows, the learning, the phrases of the user, and the Dayi table. Thus the candidates and their order stay the same.
4. If the upgrade fails, the v3 database stays usable. The next process tries again.
5. A process with an open database can continue to read and to learn during the upgrade.

DIME does not upgrade a database in an AppContainer process or with the name `Phrase.db`.

**A new language model for existing users.** `ngram_data` is the version of the supplied model rows. If the installed database has a larger number, the same call of `lime_model_upgrade` replaces the supplied rows after step 3.

- The learned words, the phrases of the user, and the order of an import stay. The result is the same as a new database with the data of the user.
- The work has many short transactions. It took 6 to 13 seconds in the test VM, and more time with a busy disk. DIME types and learns during this time. After a stop, the next process continues.
- A commit can lock the database for a short time. `Smart::retryRead` then tries a read again for 250 ms, so the candidates keep their usual order. If the lock stays, DIME uses the order of the table for this key. The next successful read corrects the text. If the last read failed, DIME reads again before it sends the text (Enter, punctuation, or a change of the focus). This read has its own limit of 3 seconds, also after earlier failures, because the sent text cannot change later. If the database is still locked after this time, DIME sends the visible text. Then the limit is 250 ms until the next successful read, so a program that keeps the lock cannot stop each Enter for 3 seconds. In the 二碼模式, DIME does not learn a text without a successful read.
- A backup or a restore waits 20 seconds for a replacement in another process. Then it reports `updating`, and the user must try again after one minute.
- SQLite writes zeros over the old supplied rows. A backup also has no old text, because `VACUUM` makes a new copy. A safety backup or a backup from before the replacement keeps the old model.
- After each write, the pause is two times as long as the write. So the keys can read on a slow disk, but the work can need some minutes.
- `DIME.dll` does not replace the pairs in `related` if the user has learned or changed a pair. DIMESettings replaces them, because its core has the feature `backup`.
- DIMESettings makes the same call in the background at its start and after a restore. A backup or a restore waits for this work. If the user closes the window, the process continues without a window until the current step ends. The command `--restore` makes the call before it ends.

`scripts/test_common_database.py --only renew` checks these rules. `scripts/Test-RenewalTyping.ps1` types with real keys during the work.

**Marks of a later version.** `customorder` can have a value that this version does not know, for example -2 for a phrase that is not active. When the user adds the same phrase, DIME makes the warning sound and does not change the row.

**Learning during a restore.** A restore can lock the database when DIME writes a selection. `Smart::store` tries again on the background thread for approximately three seconds. If the generation changed, it stops, because the selection belongs to the earlier data.

Step 1 always leaves an unused `Phrase.db` in place. If step 2 adds cleanup, wait until the new database opens and all legacy connections close.

#### Existing LIME profiles

Upgrade LIME v105 in place under its existing `lime.db` name. Retain IM tables, `related` pairs, scores, and per-IM LD and QP preferences. Add `ngram`, model metadata, and missing maintenance tables. Do not count shortcut scores as independent word commits. Both products then use the same schema and upgrade procedure.

### Dayi table

The `dayi` table in `lime.db` holds the full Windows Dayi table and the generated three-code shortcuts. DIME imports the Windows TTS file one time. Each process then uses the table for all Dayi mapping lookups. It no longer scans the TTS text for each key press.

For example, TTS supplies `1fg. → 詩`. The generator adds `1f. → 詩`. Both mappings go into the `dayi` table.

#### Schema

The SQL text of the `dayi` table, the `dayi_idx_code` index, and the `im` table is identical to `Database/lime.db` in LIME v105. There is one difference: DIME adds the index `dayi_idx_code3r` on `dayi(code3r)`. LIME v105 has such an index only for the table `phonetic`. LIME can read the table with this index, because SQLite maintains it. `PRAGMA user_version` stays 3. The bundled seed does not contain the table, because the rows come from a Windows file.

| Item | Content |
|---|---|
| `_id` | The order of the rows, from 1. The TTS mappings are first, in source order. The generated shortcuts follow, in the source order of their four-code mappings. |
| `code` | The key in lowercase, as in LIME |
| `word` | The character |
| `score`, `basescore` | 0. A new import keeps a nonzero `score` if the same mapping remains. |
| `code3r` | The two-key code for a later 二碼模式. See the rule below. |
| `related` | NULL |
| `im` rows for `dayi` | `source`, `name`, `imkeys`, `imkeynames`, `native`, `amount`, `version`, and `import` |

`native` is the number of TTS mappings. `amount` is the number of TTS mappings and shortcuts together. A row is a TTS mapping if its `_id` is not more than `native`. A row is a generated shortcut if its `_id` is more than `native` and not more than `amount`. Later rows belong to the user. A new import keeps them. DIME does not show them.

`code3r` depends only on `code` and on the number of characters in `word`:

| Row | `code3r` | Example |
|---|---|---|
| TTS row or user row, one or two keys | The code | `ab` gives `ab` |
| TTS row or user row, three or more keys | The first key and the last key | `1fg.` gives `1.` |
| Generated shortcut | NULL. The row of the full code already gives the two-key code of this character. | `1f.` gives NULL |
| Row with more than one character | NULL | |

A character can have several TTS rows with the same two-key code. For example, 你 has `ant` and `at`, and both rows hold `at`. The Windows table has 1,497 such pairs of character and two-key code. Each row keeps its value, and a later lookup must remove the duplicates.

One function in the core, `short_code` in `src/rust/src/dayi.rs`, calculates the value. DIME does not read the column. All current modes give the same candidates as before.

`version` contains the rule number, the source length, and a hash of the source text. An example is `dime-dayi-2-490111-0ddbbf174435692e`. Rule 2 added `code3r` and its index. Increase the rule number in [PrepareDayiTable](../src/TableDictionaryEngine.cpp) if the import rule changes.

The current Windows file gives 23,254 mappings. It gives 3,791 shortcuts. The table does not store 105 shortcuts that repeat a mapping with the same code and character. The table has 26,940 rows.

#### How LIME reads the rows

This description comes from the LIME v105 source code. LIME did not run with this database.

- LIME ignores the `im` title `native`, so it reads each shortcut as a usual mapping.
- An exact search in LIME sorts by score and then by `_id`. With equal scores, the shortcuts follow the TTS mappings of the same code. This order is the same as in DIME.
- A prefix search and a reverse lookup in LIME also show the shortcut rows. DIME excludes them.
- A LIME export writes the shortcuts as usual rows. A later import of that file has no `dime-dayi-` version. DIME then treats the table as a user table and does not change it.

#### Data that stays in the TTS file

| Data | Reason |
|---|---|
| `[Phrase]` | DIME uses these phrases for the words after a commit. The applicable LIME table is `related`. All input methods share it, and it holds learned pairs. An import would change predictions in other input methods. |
| `[Symbol]` | These rows have codes that start with `=`. In the `dayi` table, they would change the results for the key `=`. |
| `[Radical]` | DIME reads the key names when it loads the settings. The table has a copy in `imkeys` and `imkeynames` for LIME. |
| Settings sections | DIME reads the settings when it loads the file. |

DIME releases the text of the file when the table is ready. If the user opens the phrase or symbol list, DIME loads the file again without the `[Text]` section. If a lookup falls back to the file, DIME loads the complete file.

DIME reads the file one time in each process to calculate the version. Then each lookup compares only the file time. A changed file time makes DIME use the file until the next activation checks the content.

#### User `Dayi.cin`

A user can load `%APPDATA%/DIME/Dayi.cin`. DIME then uses only this file for typing, lookup, and reverse lookup. It does not generate shortcuts for it. The rows of this file do not go into `lime.db`. The project owner decided this on 2026-12-22.

The owner also decided that `lime.db` always gets the Windows table, also for these users. When the user activates Dayi with a `Dayi.cin`, DIME checks the `dayi` table one time for each activation:

| State of the `dayi` table | Action |
|---|---|
| Missing or empty | DIME builds it from the Windows file. |
| An older rule number | DIME builds it again. Learned scores and user rows stay. |
| The current rule number or a newer one | DIME reads only the version. It does not read the Windows file for a hash. |
| Rows without a host version | The table belongs to the user. DIME does not change it. |

An AppContainer process and a profile with `Phrase.db` do not build the table. If the Windows file is missing or the import fails, DIME continues with `Dayi.cin`. The next activation tries again. If the user removes `Dayi.cin`, DIME uses the `dayi` table and compares the full version again.

#### Source of the rows

The installer and the repositories do not contain the Dayi table. The rows come only from the Windows file on the PC of the user. The test `InstallerDatabaseHasNoDayiRows` checks that `installer/lime.db` has no `dayi` rows and that the installer folder has no TTS table. The comparison scripts write their output to `txt/TestResults`, which Git ignores.

#### Import and lookup

The shortcut rule is `ABCD → ABD`. It applies to single Big5 level 1 Han characters in the TTS `[Text]` section. DIME parses the file with the same parser as the file scan and applies the rule. The core functions in `src/rust/src/dayi.rs` write and read the table.

| Case | Result |
|---|---|
| New profile | DIME copies the seed and imports the table when the user activates Dayi. |
| Existing profile | DIME adds the tables and the rows. All other data stays. |
| A table with a `dime-shortcut-` version | This former table holds only the shortcuts. DIME replaces it with the full table in one transaction. |
| A table with rule 1 | DIME builds the table again one time to fill `code3r`. Learned scores and user rows stay. |
| Same source | DIME compares the version and does not write. |
| Changed source | The next activation replaces the rows. A process with the old source stops using the table when its version does not match. |
| Interrupted import | The rows and the version are in one transaction. SQLite restores the previous state. The next activation imports the table. |
| Two processes | One process writes. The other process finds the same version, or uses the file until its next activation. |
| A `dayi` table without a host version | The table belongs to the user. DIME does not change it. |
| A reverse lookup from another input method | DIME opens an existing table read-only. It does not create or import a table. |

Exact, prefix, incremental, wildcard, and reverse lookup use the table. Only the exact lookup of a three-key code reads the shortcut rows. Prefix, wildcard, and four-key lookups do not return them.

DIME scans the loaded TTS text if it cannot use the table. The candidates are the same. This applies to these cases:

- An AppContainer process. DIME does not read tables from the personal database there.
- A profile that still uses `Phrase.db`. DIME does not open the file for this purpose, so that the rename can continue.
- A locked, missing, or unreadable database.
- A TTS file with lowercase letters, wildcard characters, or characters outside ASCII in its codes. The LIME table does not keep this information.
- A build with the C++ core, and DIME Settings.

The candidate order did not change. Custom candidates are first or last, as the user selected. TTS exact matches, generated shortcuts, and longer hints follow each other in this order. DIME removes duplicate candidates.

See the [comparison and measurements](#dayi-table-results).

### When a release supplies a newer database

Run the same version check after installation, application update, and restore. Initialize from the seed only for a new profile. For an existing profile, compare the revisions of its components and prepare one update plan.

| Incoming change | Common action in DIME and LIME |
|---|---|
| New schema | Back up the profile and run each required migration in order. |
| New model, same schema | Refresh pretrained fields using the merge rules below. Retain personal counts, custom order, and all IM tables. |
| New bundled IM table | Update the matching managed package by IM, role, and variant. Preserve user edits and learning. Never replace a custom table merely because its name matches. |
| Updated download or local import | Use the same staged installer. Preserve unrelated tables and apply the user’s learning choice only to the selected IM. |
| Package absent from the seed | Keep downloaded and user-created tables. Do not interpret absence as a deletion request. Respect prior removals of optional packages. |
| Older application or seed | Never downgrade user data automatically. Use compatible data or report that the profile requires a newer reader. |

For example, a user installs Array 30, downloads a Dayi variant, and creates a personal table. A release updates Array 30 and the model. Only the managed Array package and pretrained model fields change. The Dayi variant, personal table, enabled state, and learned choices survive.

### Current Windows profile behavior

The [installer](../installer/wix/DIME-64bit.wxs) ships a seed `lime.db`. The [model constructor](../src/SmartSelection.h) copies it when a writable profile has no personal database. Installing a newer seed does **not** refresh an existing v3 profile.

The current migration handles one case. A writable v1 or v2 database can import `@` readings and `~` supplementary transitions from a v3 seed. It updates base scores for matching keys and retains personal scores and custom order. It does not refresh ordinary vocabulary or ordinary transitions.

The inspected seed contains 509,252 records. The migration filter selects 235,396 of them. The remaining 273,856 records are outside that update. Both `PRAGMA user_version` and the model metadata say `3`. Neither identifies a later training release with the same schema.

**Example.** A user has selected a phrase 40 times. A new model changes its base score without changing the schema. The current v3 profile retains the old base score. Replacing the file with the new seed would erase the 40 selections. DBServer must update the base score and keep the count at 40, even after a retry.

Existing Windows CIN loading and `Phrase.cin` synchronization are separate from database maintenance. They do not provide a download catalog, full profile backup, or restore.

### Track four versions independently

| Version | What it identifies | When it changes |
|---|---|---|
| Database schema | Tables, columns, keys, and indexes for one database format | After a successful schema migration |
| Language model | Published vocabulary, scores, readings, and transition data | After a verified model installation |
| Dictionary | One input method, table role, variant, and content revision | After installing or replacing that table |
| Backup format | Archive layout and compatibility rules | When the archive contract changes |

Record the content digest and supported reader versions with each release. Identify LIME v105 by its layout before interpreting version numbers. Assign a common format identifier and schema revision to the DIME seed and upgraded LIME profiles. Both products then follow one migration history.

### Upgrade procedure

1. Inspect the installed schema, model revision, dictionary revisions, available space, and access policy. Return a proposed upgrade plan without changing the profile.
2. Reject unsupported newer formats. If an older client still holds the store, defer incompatible changes until that client releases it.
3. Validate the incoming release and prepare its indexes in private staging storage. Keep the current store available during preparation.
4. Acquire the per-user maintenance lock. Recheck the active generation and revisions. If they changed, recompute the plan.
5. Drain pending learning and coordinate writers across processes. Create a consistent recovery snapshot before altering live data.
6. Apply ordered schema migrations. Merge changed model and dictionary packages with the latest personal data. Use a transaction for in-place changes.
7. Validate required tables, indexes, model counts, personal records, and representative queries. Record the new revisions in the same commit as the data.
8. For file replacement, close old handles and retain the previous generation until the new store reopens successfully.
9. Invalidate affected caches and stale candidate IDs. Resume clients only after checking the active generation.
10. On restart, check the recorded operation state. Resume publication or recover the previous generation without applying personal counts twice.

Do not silently replace an unreadable profile with a fresh database. Preserve the original file and report the recovery options. A read-only host may use the installed seed but cannot upgrade the personal store.

### Model merge rules

Map legacy DIME keys `(context, word)` into the common schema. Include record kind and IM scope where applicable. Use identical merge rules in both products.

| Case | Required result |
|---|---|
| New pretrained key | Insert its base score. Start with no personal count or custom order. |
| Key in both releases | Replace only pretrained fields. Keep the current personal count and custom order. |
| Personal key becomes pretrained | Add its base score to the existing row. Preserve its identity and personal fields. |
| Retired pretrained key with personal data | Clear the obsolete base score. Keep the learned or explicitly added entry. |
| Retired pretrained key without personal data | Remove it only when the old release identifies it as seed data and the new release confirms retirement. |
| Unknown origin or partial update | Retain unmatched rows. Absence from a patch is insufficient evidence of deletion. |
| Same revision and digest | Make no changes. If the digest differs for the same revision, report a conflict. |

Keep explicit user deletions separate from model retirements when the application supports them. Rebuild derived indexes from the accepted data. A model update must never reset IM preferences, LD/QP mappings, or unrelated dictionaries.

### Backup and restore

Provide the same DBServer operations to desktop settings, the Windows command line, and mobile settings. Keep archive selection, permissions, progress, and platform preference handling in the native client.

| Operation | Scope |
|---|---|
| Full backup | Capture a consistent store, installed table inventory, custom mappings, learned records, and supported preferences. Include external CIN and configuration files for legacy Windows profiles. |
| Recovery snapshot | Preserve the complete pre-upgrade state locally until validation and reopen succeed. |
| Per-IM learning backup | Keep code preferences and learned mappings for one table replacement. Exclude global counts from the merge. |
| Table export | Export only the selected dictionary or association list. Exclude private model records and synchronization state. |

Include a manifest with format versions, content digests, included resources, and any exclusions. LIME restores must also recognize existing archives with `lime.db`, `preferences/lime_prefs.json`, and supported legacy preferences. Preserve the [iOS hot snapshot and restore protocol](DIME_LIME_MACOS_PORT.md#current-backup-and-restore-paths). Never substitute a stale cold copy when the keyboard cannot publish a backup.

Restore into staging first. Validate archive paths, sizes, required entries, checksums, SQLite integrity, and supported versions. Upgrade older data in staging. Reuse the replacement and recovery procedure above. Restore recorded counts exactly. Never add them to the current counts. Separate database success from preference or notification failures so retries cannot repeat a restore.

On iOS, publish a fresh restore epoch and rebuild hot from the restored cold database. Discard obsolete delivery records. A routine model update must preserve pending learning and must not trigger a factory reset.

### Download and import input tables

Use one installation path for local files and downloads. Follow LIME’s [Android download flow](https://github.com/lime-ime/limeime/blob/be9fa5adf4600e74829076775bfd1ed3b8d1eb41/LimeStudio/app/src/main/java/org/limeime/ui/controller/SetupImController.java) and [iOS table catalog](https://github.com/lime-ime/limeime/blob/be9fa5adf4600e74829076775bfd1ed3b8d1eb41/LimeIME-iOS/LimeSettings/Controllers/IMStoreView.swift) for selection, progress, and the option to retain learning.

1. Show the installed and available versions, target IM, variant, size, source, and license. Identify main, supplementary, and associated phrase tables separately.
2. Download into a temporary file through the native client. Verify the package against a trusted catalog before import. Permit cancellation before activation.
3. Have Rust inspect the staged file. Accept supported CIN, LIME text, [`.limedb`](https://github.com/lime-ime/limeime/blob/be9fa5adf4600e74829076775bfd1ed3b8d1eb41/docs/LIMEDB_SPEC.md), and legacy zipped SQLite tables. Reject a full profile archive in the table importer.
4. Validate the requested table, required columns, key names, selection keys, termination keys, and nonempty mappings. Report incompatible keyboard metadata before activation.
5. Preserve source candidate order within each code. If sorting is necessary, use a stable key sort. Never sort duplicate-key values by output text.
6. If the user chooses to retain learning, match eligible preferences by IM, code, and output. Never use source row IDs as permanent identities.
7. Commit mappings, metadata, table revision, and retained learning together. Invalidate affected search caches. On iOS, publish the table change through the cold/hot protocol.
8. Report installed rows, retained preferences, and unmatched records. Leave the previous table usable if download, verification, or staging fails.

### Maintenance acceptance tests

| Scenario | Evidence required |
|---|---|
| Fresh install and v1/v2 migration | Existing `SmartSelectionDatabase` results remain unchanged. Reopening a v3 profile during the compatibility phase does not refresh its data. |
| File rename (step 1) | Upgrade from v1.3.730 with learned data. Test a signed-out user, a signed-in user, an application that holds the file, a restart, an existing `lime.db`, and uninstall. Verify that learned rows stay the same. See the [results](MSI_INSTALLER.md#database-rename-phrasedb-to-limedb). |
| Windows installer upgrade | Test both MSI architectures. Verify removal of the installed `Phrase.db`. Test deferred cleanup with an active legacy client and failed initialization. |
| First DIME profile | Test neither file, each file alone, and both files. For step 2, verify the reset or the upgrade that the owner selects, preservation of CIN files, interrupted initialization, and retention of new learning after restart. |
| Common profile upgrade | Verify identical target schemas for fresh DIME and upgraded LIME profiles. Preserve existing `lime.db` learning across upgrades and retries. |
| Shared workflow | Run identical install, edit, upgrade, backup, restore, and removal sequences on DIME and LIME. Exchange backups in both directions. Compare logical rows, revisions, and candidate order for the same IM and settings. |
| Combined release | Upgrade the model and one managed table together. Verify that downloaded variants, user tables, disabled IMs, explicit removals, and personal scores survive. |
| New model with unchanged schema | Test all four model record types, additions, changed scores, retirements, personal-only rows, and explicit ordering. Repeat the update and compare every row. |
| Interrupted upgrade | Stop before commit, during replacement, and after commit before notification. Reopen exactly one valid generation without losing or doubling learning. |
| Busy or restricted host | Keep two Windows applications open. Test a pending write, a blocked replacement, an older reader, and a read-only AppContainer. |
| Backup and restore | Restore to a clean profile and compare logical rows, settings, table versions, and predictions. Test an older archive, a newer unsupported schema, corruption, and insufficient space. |
| Table replacement | Compare local and downloaded copies of the same table. Test both learning choices, cancellation, invalid packages, and duplicate-key candidate order. |
| Reset and synchronization | Distinguish clearing learning, replacing associations, updating the model, and factory reset. Test iOS with pending hot learning and Full Access both on and off. |

## 6. Migration sequence

| Stage | Work | Exit condition |
|---|---|---|
| 0. Baseline | Capture all current tests and repeatable input traces. Use copies of the seed, personal profiles, and custom tables. | All current tests pass. Repeated baseline runs give the same expected behavior. |
| 1. Windows binding | Link a Rust library into a test client. Exercise handle lifetime, strings, error returns, and repeated load and unload. | All existing tests still pass. New tests demonstrate calls into Rust on each supported build target. |
| 2. Store | Implement the SQLite model in Rust. Exercise it first against isolated database copies. Route the existing model interface through Rust. | Reads, upgrades, writes, contention, and cache behavior match C++. No production SQL remains in C++. |
| 3. Smart selection | Move graph construction, segmentation, ranking, correction options, and learning decisions into Rust. | Every candidate, highlight, segment boundary, and learned record matches the reference traces. |
| 4. Desktop session | Move buffer editing, marking, locked corrections, prefix release, and recalculation into Rust. Keep TSF operations native. | Compare every event, including rejected edits, reentry, and focus changes. All desktop regression cases pass. |
| 5. Replacement | Remove the replaced C++ algorithms from the production and test link paths. Retain only bindings and independent test fixtures. | All original tests and new tests pass on the Rust-backed build. Application replays and database comparisons show no unexplained differences. |
| 6. Common DBServer | Adopt the common LIME schema. Add backup, recovery, and restore. Add versioned updates and table installation. | Verify upgrade, retention, and recovery with the maintenance cases in section 5. |
| 7. Other clients | Connect macOS, Android, and iOS to the same store and maintenance workflow. | Each client retains its own test suite and passes the shared behavioral cases that apply to it. |

Run the full existing suite at each Windows stage. Focused tests shorten diagnosis but cannot replace the full run. Stop at the first unexplained difference. If the reference has a defect, record it separately and keep the migration behavior unchanged.

## 7. Evidence for acceptance

### Submodule split

The split validation compared `ac70bae` and `5958ca7` in disposable profiles. Each build passed 715 tests in x64 C++, x64 Rust-session, and Win32 Rust-session. The test identities and outcomes matched. On x64 and x86, 509,252 model entries, 1,001 scan rows, and 952 selection trace lines matched. All seven Rust unit tests passed per architecture. The binding client completed 32 load and unload cycles per configuration.

The core CI passed on Windows x64 and x86 in [run 50989161753](https://github.com/jrywu/lime-core/actions/runs/50989161753) and [run 50989834386](https://github.com/jrywu/lime-core/actions/runs/50989834386).

The split VM checks used the two cores in Notepad, Edge, and 32-bit PowerShell ISE. Sixteen of the 17 recorded cases had the same expected text and candidates in both builds. The remaining case was the Notepad focus-loss crash. Both profiles had the same 14 changed rows after typing. All seed rows were present.

### DIME 2.0 integration

The integration at `c3fa82d` merged the database rename, #161 candidate selection modes, the #139 selection mode reload, and the Notepad focus-loss fix. DIME Settings gained the background database rename. The C++ key handlers implement #161 and #139 in both builds. The Rust-session build also uses lime-core for smart selection and session edits.

The Notepad fix keeps native windows and their presenter alive through nested focus callbacks. In the fix branch VM test, Notepad stopped in 10 of 10 runs before the correction and 0 of 12 after it. The VM test used the x64 Release C++ build of `af2526b`. The integration suite checks the lifetime rule with both cores.

| Configuration | C++ | Rust session |
|---|---:|---:|
| x64 Release | 740 of 740 | 740 of 740 |
| Win32 Release | 740 of 740 | 740 of 740 |
| x64 Debug | 740 of 740 | 740 of 740 |

Each run matched the expected discovery list. The verifier found no missing, repeated, or skipped tests.

The integration retained all branch test identities and added two for the Settings retry. The name comparison included the base and all four input branches. The 12 definitions in `FileIOTest.cpp` were outside the test project in each revision.

Model parity passed on x64 and x86. On each architecture, 509,252 model entries, 1,001 ordered scan rows, and 952 selection traces matched. All seven Rust unit tests passed on each architecture.

The #161 branch passed 725 x64 Release tests and eight Notepad VM cases. The #139 branch reported 715 x64 Release passes. One dialog test in that branch could skip its checks. Its first-composition regression passed after the fix.

The WiX rename branch recorded 725 passes in each of eight core, architecture, and configuration combinations. That branch also tested the 64-bit MSI and universal bundle upgrades in a VM. It verified the seed name, sign-in behavior, learned data, an existing target, repair, uninstall, and downgrade. The integration built the Win32 Settings executable and checked the headless rename in four disposable-profile cases. The integration did not repeat the installer, sign-in, or typing tests in a VM.


### Dayi table results

Run the comparison from PowerShell 7. It builds a baseline commit and the current tree with the Rust session. It runs both with temporary profiles.

```powershell
scripts\compare_dayi_table.ps1 -Baseline 620f859
scripts\compare_dayi_table.ps1 -Package C:\path\to\package
```

The second command creates the benchmark package. Run `measure_dayi_table.ps1` in that package.

#### Candidate comparison

The inputs contain every TTS code, every prefix, every shortcut code, the symbol keys, the phrase heads, every form of each code with one `?` or one `*`, and a reverse lookup for each character of the basic plane. Most inputs use exact and incremental lookup. Thirteen configurations change the custom table, its priority, the Big5 filter, the key sort, the input set, and the source. The sources are the table, the file without a database, and a user `Dayi.cin`.

All 1,005,756 lists had the same text, codes, and order as commit `64faca2`. The branch then merged `620f859`, which changed the wildcard rule: only words with the same characters are duplicates. The table lookup uses the same rule. A second comparison with `620f859` also gave 1,005,756 lists with the same text, codes, and order. The custom table in the test contains characters that Windows treats as equal, such as U+F9BA and U+4E86. Their wildcard lists now contain both characters in both versions. A third comparison at `f9978d2` with `620f859` also had no difference. It includes the import with a user `Dayi.cin`.

After an import in a copy of the seed, all 509,252 `ngram` rows were unchanged. The database grew by 868,352 bytes. With `code3r` and its index, it grows by 1,179,648 bytes. The former shortcut table added 139,264 bytes.

#### Benchmark of three versions

| Version | Commit | Design |
|---|---|---|
| A | `25fbdaf` | The shortcuts stay in memory. The database has no Dayi table. |
| B | `64faca2` | The database holds only the generated shortcuts. |
| C | `cbb5d1a` | The database holds the full Dayi table and the shortcuts. |

Each cell gives the median and the 95th percentile. The clients are x64 Release builds with the Rust session. All versions used the same inputs in 20 rounds. The order of the versions changed in each round, and each round started new processes. A first value has 20 samples. A repeated value has 2,400 to 4,000 samples. The PC is an x64 Windows 11 PC. The VM is a Windows 11 24H2 VM with four processors. Both runs started after 60 s of low CPU use. The VM run also waited for low disk use. The file cache was warm.

| Measurement | PC, A | PC, B | PC, C | VM, A | VM, B | VM, C |
|---|---:|---:|---:|---:|---:|---:|
| Setup, new profile, ms | 15.46 / 18.02 | 52.50 / 56.39 | 98.68 / 105.08 | 12.04 / 16.89 | 63.81 / 76.13 | 99.84 / 117.03 |
| Setup, existing profile without the table, ms | 15.04 / 16.48 | 28.57 / 32.38 | 74.81 / 78.30 | 11.55 / 13.39 | 32.18 / 35.80 | 65.84 / 71.44 |
| Setup, table present, ms | 5.25 / 5.59 | 6.00 / 6.29 | 6.05 / 6.71 | 3.23 / 4.61 | 3.82 / 5.61 | 3.94 / 5.32 |
| First key press, 1 code, ms | 31.70 / 69.57 | 29.16 / 76.28 | 0.92 / 1.61 | 20.18 / 41.42 | 16.46 / 29.09 | 0.83 / 1.21 |
| First key press, 2 codes, ms | 4.53 / 5.37 | 4.33 / 8.00 | 0.28 / 0.34 | 3.00 / 3.83 | 2.93 / 4.56 | 0.27 / 0.35 |
| First key press, 3 codes, ms | 4.30 / 4.78 | 4.51 / 4.85 | 0.43 / 0.54 | 2.58 / 2.75 | 2.80 / 4.22 | 0.29 / 0.47 |
| First key press, 4 codes, ms | 4.19 / 4.58 | 3.54 / 4.50 | 0.21 / 0.23 | 2.54 / 3.03 | 2.56 / 4.10 | 0.15 / 0.25 |
| Repeated key press, 1 code, ms | 25.05 / 72.01 | 24.50 / 68.52 | 0.72 / 1.44 | 16.51 / 42.06 | 16.64 / 42.28 | 0.53 / 0.96 |
| Repeated key press, 2 codes, ms | 4.11 / 6.28 | 3.88 / 6.15 | 0.24 / 0.34 | 2.93 / 4.24 | 2.90 / 4.47 | 0.18 / 0.28 |
| Repeated key press, 3 codes, ms | 3.42 / 4.63 | 3.19 / 4.70 | 0.29 / 0.40 | 2.60 / 3.52 | 2.68 / 3.92 | 0.16 / 0.30 |
| Repeated key press, 4 codes, ms | 3.31 / 4.50 | 3.00 / 4.42 | 0.15 / 0.22 | 2.55 / 3.41 | 2.53 / 3.68 | 0.08 / 0.17 |
| First complete list, 4 codes, ms | 4.10 / 4.38 | 3.63 / 4.40 | 0.20 / 0.27 | 2.49 / 2.60 | 2.49 / 3.97 | 0.14 / 0.20 |
| Repeated complete list, 4 codes, ms | 3.20 / 4.38 | 2.89 / 4.30 | 0.09 / 0.15 | 2.50 / 3.38 | 2.48 / 3.68 | 0.04 / 0.10 |
| Repeated complete list, 3 codes, ms | 3.12 / 4.33 | 2.94 / 4.37 | 0.16 / 0.28 | 2.46 / 3.25 | 2.54 / 3.72 | 0.07 / 0.17 |
| First wildcard lookup, ms | 4.36 / 4.87 | 4.10 / 5.04 | 0.58 / 0.63 | 2.81 / 2.99 | 2.83 / 4.43 | 0.31 / 0.43 |
| Repeated wildcard lookup, ms | 4.66 / 11.20 | 4.65 / 11.08 | 0.53 / 1.98 | 2.80 / 7.18 | 2.80 / 7.28 | 0.27 / 1.21 |
| First reverse lookup, ms | 7.97 / 9.41 | 8.70 / 9.79 | 1.85 / 1.97 | 5.58 / 6.70 | 5.70 / 9.42 | 1.33 / 1.47 |
| Repeated reverse lookup, ms | 7.66 / 9.66 | 6.75 / 9.59 | 0.99 / 1.27 | 5.60 / 6.80 | 5.62 / 7.20 | 0.76 / 1.15 |
| First phrase list, ms | 2.18 / 3.24 | 2.26 / 3.22 | 1.72 / 2.08 | 1.98 / 2.50 | 1.98 / 2.85 | 1.02 / 1.28 |
| Private memory after the first import, MB | 1.08 / 1.09 | 1.31 / 1.31 | 2.44 / 2.44 | 1.09 / 1.11 | 1.30 / 1.31 | 2.85 / 2.86 |
| Private memory after setup, table present, MB | 1.09 / 1.10 | 1.18 / 1.18 | 1.18 / 1.18 | 1.09 / 1.10 | 1.17 / 1.19 | 1.18 / 1.18 |
| Private memory after 1,452 lookups, MB | 1.28 / 1.33 | 1.51 / 1.65 | 3.33 / 3.46 | 1.31 / 1.36 | 1.61 / 1.65 | 3.39 / 3.47 |
| Private memory after a phrase list, MB | 1.28 / 1.33 | 1.51 / 1.65 | 3.87 / 4.37 | 1.31 / 1.36 | 1.61 / 1.65 | 3.94 / 4.42 |
| Size of `lime.db`, MB | 16.23 / 16.23 | 16.37 / 16.37 | 17.10 / 17.10 | 16.23 / 16.23 | 16.37 / 16.37 | 17.10 / 17.10 |

C is faster in all lookups. C is slower or larger in these cases:

- The first setup is slower because it imports the complete table. On the PC, a new profile needs 46 ms more than B and 83 ms more than A. An existing profile needs 46 ms more than B and 60 ms more than A. In the VM, a new profile needs 36 ms more than B and 88 ms more than A. This occurs one time for each profile and each version of the TTS file.
- The setup with the table present needs 0.7 ms to 0.8 ms more than A. It is almost the same as B.
- After the lookups, C uses about 2.1 MB more private memory than A and 1.8 MB more than B. After the first phrase list, C uses about 2.6 MB more than A. The memory of the `[Text]` section is free, but the Windows heap keeps part of it for later use. A test with a 512 KB SQLite page cache did not give a consistent reduction, so the default stays.
- The database is 0.87 MB larger than in A and 0.73 MB larger than in B.

In A and B, a new profile does not include the same work. A does not copy the 16 MB seed during setup. B and C copy it.

The merge of `620f859` after this benchmark changed the duplicate check of the wildcard lookup. Incremental lookup uses the same function, so the change applies to the key presses and the wildcard lookups in the table above. The next benchmark measures both designs with the new rule.

#### Later benchmarks

These versions are additions to the list above:

| Version | Commit | Design |
|---|---|---|
| M | `620f859` | Version B with the exact-character rule |
| C | `8720e72` | The full table with the exact-character rule |
| D | `dca89d1` | Version C with `code3r` and its index |
| E | `f9978d2` | Version D with the import for users of `Dayi.cin` |

The method is the same, with 30 rounds for the first two tables and 20 rounds for the last table. The VM started after 60 s of low CPU and disk use. The PC did not have 60 s of low CPU use in 20 minutes, so its runs had some background load. Compare only the columns of one table with each other.

`code3r` and its index:

| Measurement | PC, C | PC, D | VM, C | VM, D |
|---|---:|---:|---:|---:|
| Setup, new profile, ms | 103.94 / 122.55 | 116.15 / 127.51 | 96.40 / 141.34 | 105.28 / 135.36 |
| Setup, existing profile without the table, ms | 80.01 / 85.80 | 94.10 / 105.92 | 69.67 / 134.61 | 80.17 / 336.06 |
| Setup, upgrade from the shortcut table (B), ms | 68.55 / 74.30 | 80.28 / 88.16 | 55.25 / 77.43 | 64.12 / 73.27 |
| Setup, upgrade from the full table with rule 1 (C), ms | – | 94.53 / 100.69 | – | 72.29 / 107.04 |
| Setup, table present, ms | 6.56 / 7.27 | 6.63 / 7.72 | 4.32 / 6.26 | 4.25 / 9.69 |
| Repeated key press, 1 code, ms | 0.78 / 1.42 | 0.78 / 1.42 | 0.53 / 1.00 | 0.54 / 1.05 |
| Repeated key press, 4 codes, ms | 0.16 / 0.24 | 0.17 / 0.25 | 0.09 / 0.19 | 0.10 / 0.21 |
| Repeated complete list, 4 codes, ms | 0.10 / 0.17 | 0.10 / 0.17 | 0.04 / 0.12 | 0.04 / 0.13 |
| Private memory after the first import, MB | 2.83 / 2.84 | 3.37 / 3.38 | 2.85 / 2.86 | 3.39 / 3.40 |
| Private memory after the lookups, MB | 3.36 / 3.42 | 3.48 / 3.62 | 3.37 / 3.55 | 3.47 / 3.56 |
| Size of `lime.db`, MB | 17.10 / 17.10 | 17.41 / 17.41 | 17.10 / 17.10 | 17.41 / 17.41 |

The import needs 9 ms to 14 ms more, one time. The first import uses 0.54 MB more private memory. The file is 311,296 bytes larger. The lookups and the setup with the table present have no clear difference. In the VM, some first imports in both versions needed more than 100 ms.

Activation with a user `Dayi.cin`:

| Measurement | PC, D | PC, E | VM, D | VM, E |
|---|---:|---:|---:|---:|
| First activation, new profile, ms | 22.30 / 26.09 | 127.75 / 134.88 | 16.04 / 21.49 | 107.37 / 117.19 |
| First activation, existing profile without the table, ms | 22.53 / 27.79 | 106.16 / 113.00 | 16.01 / 18.68 | 81.92 / 111.53 |
| Later activation, ms | 5.56 / 6.65 | 6.90 / 7.91 | 2.86 / 3.47 | 3.98 / 4.65 |
| Private memory after the first activation, MB | 1.10 / 1.11 | 2.23 / 2.24 | 1.11 / 1.11 | 2.26 / 2.72 |
| Private memory after a later activation, MB | 1.10 / 1.10 | 1.22 / 1.22 | 1.10 / 1.11 | 1.29 / 1.29 |
| Size of `lime.db`, MB | 16.23 / 16.23 | 17.41 / 17.41 | 16.23 / 16.23 | 17.41 / 17.41 |

The first activation imports the table and needs 66 ms to 105 ms more, one time. Each later activation needs 1.1 ms to 1.3 ms more to open `lime.db` and read the version. It uses 0.1 MB to 0.2 MB more private memory.

File scan and table with the exact-character rule:

| Measurement | PC, M | PC, E | VM, M | VM, E |
|---|---:|---:|---:|---:|
| Repeated key press, 1 code, ms | 22.94 / 44.91 | 0.81 / 1.46 | 11.68 / 22.06 | 0.53 / 0.95 |
| Repeated key press, 2 codes, ms | 4.85 / 6.71 | 0.29 / 0.40 | 2.96 / 4.39 | 0.18 / 0.30 |
| Repeated key press, 3 codes, ms | 4.47 / 5.03 | 0.35 / 0.52 | 2.74 / 3.77 | 0.18 / 0.33 |
| Repeated key press, 4 codes, ms | 4.27 / 4.66 | 0.19 / 0.29 | 2.57 / 3.51 | 0.10 / 0.19 |
| Repeated complete list, 4 codes, ms | 4.18 / 4.56 | 0.12 / 0.20 | 2.53 / 3.38 | 0.04 / 0.12 |
| Repeated wildcard lookup, ms | 4.87 / 12.75 | 0.62 / 2.16 | 2.87 / 7.48 | 0.28 / 1.29 |
| Repeated reverse lookup, ms | 9.03 / 10.12 | 1.23 / 1.42 | 5.73 / 7.40 | 0.79 / 1.21 |
| Private memory after the lookups, MB | 1.58 / 1.64 | 3.51 / 3.60 | 1.60 / 1.65 | 3.48 / 3.59 |

The table is faster in all these lookups. It uses about 1.9 MB more private memory.

#### Tests

The full suite passed 754 of 754 tests after the merge and 755 of 755 tests at `f9978d2`, with each core in x64 and Win32, Release and Debug. The verifier found no missing or skipped tests. On x64 and x86, all 20 Rust unit tests passed. All 509,252 model entries, 1,001 scan rows, and 952 selection trace lines matched the C++ core. The Rust tests include four concurrent processes and a process that stops before the commit.

`SmartSelectionDatabase` failed one time during these runs. The cause was a script that read `installer/lime.db` in the same tree at the same time. The model upgrade in that test attaches this file and needs an exclusive lock on it if the process can write to the file. A reader makes the upgrade fail, and the model then keeps version 1 until the next start. The failure occurs each time while a reader has the file open. It does not occur if the process cannot write to the seed. This is the usual condition for an installed DIME, so the failure is a problem of the test environment. The C++ core uses the same statements.

These checks remain open: typing in applications with an installed build, an AppContainer process, native ARM execution, and LIME with this database.

### Stage 2 Windows store

Use an MSVC developer shell with `rustc`, Cargo, and the matching Windows MSVC Rust targets installed. Run these commands from the repository root.

```powershell
scripts\test_rust_model.ps1 -Architecture x64
scripts\test_rust_model.ps1 -Architecture x86
msbuild src\DIME.sln /p:DimeRustStore=true /p:Configuration=Release /p:Platform=x64
```

The [build settings](../src/RustStore.props) link Rust into each binary. The store loads `winsqlite3.dll` from the Windows system directory. The [C++ adapter](../src/RustModel.h) selects the profile path and access mode. Rust handles the seed copy, schema upgrades, queries, cache, learning, and custom phrase order. C++ still controls composition and ranking. This stage retains the current schema. The file name changed to `lime.db` in a [separate step](#step-1-file-rename).

The [comparison client](../src/tests/RustParity/model_parity.cpp) checks a disposable copy of the seed against the C++ model. On x86 and x64, all 509,252 exact lookups and 1,001 ordered scan results matched. The seed copy retained its original hash. Separate [store tests](https://github.com/jrywu/lime-core/blob/v0.1.0/src/model/tests.rs) cover concurrent initialization, read-only access, failed upgrades, rollback, cache invalidation, and corrections.

The Rust build passed all 714 existing tests in each Win32 and x64 Debug and Release run. Test identities matched the corrected reference. The reports showed no skips. Both architectures also passed all six Rust tests. The ARM64 tests and the combined ARM64X input method built in Debug and Release. Native ARM execution remains open.

All 88 Smart Array WPF screenshots matched the reference files byte for byte. The four runs also matched the table hashes, settings, text, and caret traces. Other application checks remain open.

Five x64 Release runs per build alternated the execution order. The median total for `u4`, `g4`, `ru4`, and `wu0` was 21.872 ms with C++ and 21.264 ms with Rust. This small sample measures candidate collection and selection together. It does not establish a general speed improvement.

The x64 Release DLL grew from 2,580,992 bytes with the current C++ store to 3,285,504 bytes with Rust. The Rust build adds five Windows system imports. Check deployment on supported Windows versions before the release.

The standard Rust MSVC targets support Windows 10 and later. DIME 2.0 has the same requirement. The x64 Release `DIME.dll` with the Rust session imports `ProcessPrng` from `bcryptprimitives.dll`. Windows cannot load the DLL if a required import is missing. This build was not tested on Windows 8. The [installers reject Windows 8](MSI_INSTALLER.md#windows-version-check). Do not distribute a Rust build to Windows 8 users.

### Stage 3 Smart selection

Use the Stage 2 toolchain. The selection option enables the Rust store automatically.

```powershell
msbuild src\DIME.sln /p:DimeRustSelection=true /p:Configuration=Release /p:Platform=x64
```

The [Rust graph](https://github.com/jrywu/lime-core/blob/v0.1.0/src/selection.rs) extends the existing paths as input arrives. It preserves dictionary order for ties, finds segment boundaries, and ranks corrections. It also selects the words and context pairs to learn. The [adapter](../src/RustSelection.h) keeps the Windows buffer, graph lifetime, and original candidate indices. Existing graph tests supply their own dictionary through the test adapter.

Run both architecture commands from Stage 2. The script compiles the [replay client](../src/tests/RustParity/selection_parity.cpp) separately for C++ and Rust. Each client uses the same read-only seed copy. The traces include selected indices, segment boundaries, menu order, highlights, scores to ten decimal places, and proposed learning records. Both architectures matched across 96 cases and 816 states. The replay checks learning decisions before storage. The database tests check writes separately.

Each Win32 and x64 Debug and Release run passed the same 714 tests as the corrected reference. No test reported a skip. The ARM64 tests and ARM64X input method built in both configurations. Native ARM execution remains open. All 88 WPF screenshots matched byte for byte. Text, caret positions, settings, and table hashes also matched across all four runs.

Five alternating x64 Release runs per build gave median totals of 23.448 ms for C++ and 23.148 ms for Rust. These totals cover the four phonetic inputs from Stage 2. The sample does not establish a speed improvement. The x64 Release DLL measured 3,291,136 bytes, an increase of 5,632 bytes over Stage 2.

### Stage 4 Windows composition session

This stage is the default. It includes the Rust store and selection engine. Use the Stage 2 toolchain and run this command from the repository root.

```powershell
msbuild src\DIME.sln /p:Configuration=Release /p:Platform=x64
```

The [Rust session](https://github.com/jrywu/lime-core/blob/v0.1.0/src/session.rs) calculates edits from the current unit metadata. It handles insertion, deletion, cursor movement, marking, correction locks, Array slots, menu highlights, UTF-16 offsets, and prefix removal. Rust rebuilds the graph inside a read transaction and closes the transaction before Windows receives the result.

The [Windows adapter](../src/RustSession.h) owns the candidate strings and applies the changes to the existing buffer. The [preview handler](../src/SmartBuffer.h) keeps a copy of the previous buffer during an edit. A rejected preview restores the previous units and preserves any new restriction on learning. After the host accepts the text, a later formatting error does not restore the previous units. A new action, a focus change, or composition cleanup invalidates the previous action ID.

The [prefix handler](../src/CandidateHandler.cpp) waits for the host to accept the range change. It removes the accepted text before it releases the range, even if focus changes during the call. If a callback replaces the composition, the handler stops without requesting a second commit. Windows still controls TSF ranges, display attributes, and the final application commit.

The [session replay](../src/tests/RustParity/selection_parity.cpp) adds insertion, deletion, marking limits, invalid corrections, UTF-16 offsets, and prefix decisions to the Stage 3 traces. The [Windows integration test](../src/tests/TSFCoreLogicIntegrationTest.cpp) exercises range rejection, acceptance, and focus loss during the range change and cleanup. It also checks text rejection and formatting errors after text acceptance.

Before the follow-up fixes, Win32 and x64 passed all 715 tests in Debug and Release. Each run included the original 714 test identities and `SmartSessionPrefixRelease`. The reports showed no skips. The C++ x64 Release build also passed the prefix and shared selection fixture tests. ARM64 tests and the ARM64X input method built in Debug and Release. Native ARM execution remains open.

Both x86 and x64 matched all 952 replay lines, including 40 additional session records. All seven Rust tests passed on each architecture. The x64 Release WPF run matched all 88 reference screenshots, settings, text, and caret traces.

The x64 Release DLL measured 3,327,488 bytes. This adds 36,352 bytes to Stage 3. Five alternating timing runs per build gave median totals of 21.531 ms for C++ and 21.374 ms for Rust. The first C++ sample took 76.256 ms. The timing test measures four phonetic lookups. It does not measure the cost of copying a long buffer during editing.

### Stage 4 follow-up checks

The 2026-12-22 retest passed all 715 tests in each Rust-session Win32 and x64 Debug and Release run. The C++ x64 Release run also passed all 715. The verifier found every expected result. The x64 Release WPF run matched all 88 screenshots, text, and caret traces.

The extended `SmartSessionPrefixRelease` test covers two failure cases. A formatting error after text acceptance must keep the accepted state. A host focus change during a range edit must remove the accepted prefix. A separate fix permits the model to stay available after a failed `DETACH`. That fix has no separate test.

An earlier Stage 4 build passed the #129 checks and entered the expected text in six input locations. In Excel, the correction list can stay at the right edge of a cell. Both cores show that behavior.

### Windows baseline at `3a40d54`

The reference build used a source archive of `3a40d546b6a0f1417b2bd1f7f9dfbb917e81845c` and MSBuild 18.13.2. The build received the commit count of 730 because the archive excluded Git history. The separate binding used Rust 1.100.1.

| Check | Result |
|---|---|
| Win32 and x64, Debug and Release | Each run discovered 714 tests. VSTest reported 714 passes. The test identities matched discovery in each configuration. |
| Settings test coverage | The original reports contain early returns. The corrected fixture passed all four runs with the same 714 test identities and no reported skips. |
| Standalone Rust binding | Rust unit tests and the C++ client passed on x86 and x64 in Debug and Release. The client completed 128 load and unload cycles in total. |
| ARM64 and ARM64EC | The binding cross-compiled for both targets in Debug and Release. The ARM64 solution also built the ARM64 tests and ARM64EC input method. Native execution remains open. |
| Smart Array visual checks | The x64 Release WPF editor captured 22 states per settings combination. All four runs produced identical text and caret traces. |

The original settings tests passed a null parent to a [child dialog](../src/DIME.rc#L21). Two tests logged the failure. Others could return silently. The [shared fixture](../src/tests/SettingsDialogIntegrationTest.cpp#L25) gives all 20 tests a parent window and a temporary settings file. The color test checks the [three editable palettes](../README.md#L391) and the disabled controls in System mode. The AutoCompose test uses Array 40 because Array 30 always enables that setting.

The WPF screenshots confirm the short-code rows, empty slots, symbol and radical groups, and Backspace restoration. The editor retained 到 after an empty slot. It displayed 到，次 after symbol selection and 到次元 after middle insertion. Down opened corrections at the caret. Esc preserved 到元次要. The capture checks composition before commit. Mouse selection, Notepad commits, and the separate issue scenarios below remain open for this revision.

### Compare replacement builds

Record one result per event. Include the consumed key, remaining code, composition, caret, marked range, candidate order, selected index, committed text, and learning changes. Compare logical database rows after pending writes finish. Physical SQLite page layout can differ.

| Existing coverage | Additional comparison |
|---|---|
| `SmartSelectionDatabase` | Compare v1, v2, and v3 profiles. Verify model metadata, custom order, locked writes, cross-connection invalidation, and reopened scores. |
| `SmartSelectionPaths` and `SmartPhoneticPassage` | Replay entire sentences, punctuation, competing readings, overlapping phrases, corrections, and Backspace. Compare intermediate choices. |
| `SmartCaretFollowsCandidateTarget` and `SmartMenuBoundsAndSelection` | Compare menu order, selection, page changes, supplementary characters, and multi-character candidates. |
| `SmartSwitchToEnglishCommitsOnlyTheOriginalComposition` and `SmartGameBackspaceDiscardsStalePreview` | Compare partial readings, mode switches, stale previews, and game mode. |
| `SmartPhoneticLookupTiming` | Keep the current limit. Compare cold initialization, repeated queries, long sentences, and the 95th percentile of key handling time on the same machine. |
| Remaining Windows tests | Cover manual selection, contextual preselection, associated phrases, settings, and all input methods. Preserve the key handling from issues #142 and #160. |

### Visual regression baseline

Run the same checks on the C++ reference and each Rust replacement. Verify the DLL loaded by the editor before recording a result. Record the revision, host, display scale, table hashes, selection mode, layout, and settings. Use disposable text and restore settings after each run.

Capture the candidate list before selection, the editable composition after selection, and the final application text. Record the highlighted slot, empty slots, caret position, and list position. A matching final string alone cannot establish a pass. Mark missing observations as pending.

Use the standard [Smart Array cases](SMART_ARRAY.md#acceptance-tests) in a fresh WPF editor. Repeat in horizontal and vertical layouts with both saved `AutoCompose` values. Include the Notepad sequence below.

Run [capture_smart_array.ps1](../scripts/capture_smart_array.ps1) after VSTest exits. Supply the x64 DLL with `-Dll`. Set `-Horizontal` and `-AutoCompose` to 0 or 1. The editor verifies the loaded DLL path before sending keys. Inspect the screenshots, settings, hashes, and text records under `txt/`. Check mouse selection and Notepad separately.

| Case | Required visual evidence |
|---|---|
| Array 30 short codes | Show the row for `a`, then `aa`. Check `a2 → 到`, `a0 → 要`, `aa2 → 元`, and `aa7 → 次` before Enter. Slots 4 through 6 stay empty. `a2aa4` keeps 到. |
| Row changes | A third root hides the row. Backspace restores it. Space converts `a` to 一 and `aa` to 二. Clicking slot one and typing `aa7` gives 一次. |
| Symbols and radicals | `w1` opens a group starting with ， and 、. It must not select 女. `hg` shows no empty row. `hg0` opens with ⼀ (U+2F00). Verify `a2w11aa7 → 到，次` before commit. |
| Insertion and correction | Insert `aa7` between 到 and 元. Expect 到次元. After `a2`, Down then 1 changes 到 to 一 without duplication. Check list placement at the first, middle, and last units. |
| Notepad | Enter `a2aa2aa7a0`. Move left three times. Down opens corrections at the caret. Esc closes the list. Enter commits 到元次要 once. |
| Mode switch | Switch to English with completed units and a pending reading. For 天氣ㄊ, verify a single commit of 天氣. Check Shift and Ctrl+Space separately. |
| [#129](https://github.com/jrywu/DIME/issues/129) | Check the context-dependent highlight, original slot order, and selection during continuous typing. |
| [#142](https://github.com/jrywu/DIME/issues/142) and [#160](https://github.com/jrywu/DIME/issues/160) | Open associated phrases in manual Array mode in Notepad. Test Backspace, Delete, Enter, and digits separately. Check list dismissal and the host action. Check Esc, Shift+slash, and Shift+digit separately. |
| [#158](https://github.com/jrywu/DIME/issues/158) | Scroll the document outside the list. Verify composition cancellation and list dismissal. Scroll inside the list separately and verify candidate navigation. Record the actual host. |

Also check a browser text field, protected input, two host processes using one profile, and document changes during composition. Test with a pending learning write during shutdown. Confirm that restricted processes leave the personal database untouched.

For each build, report the baseline and replacement test identities, pass counts, failures, skipped cases, trace differences, database differences, and timing results. Keep fixtures and reports under `txt/`. Use disposable database copies. Do not include personal typing history in published reports.

## 8. Work after compatibility

Treat associated phrase improvements as a separate feature after the replacement passes. First compare vocabulary completion and next-word prediction against the existing list. Keep user-defined order and the current display rules.

Follow the [four-platform plan](DIME_LIME_MACOS_PORT.md) for SQLite dictionary import, LIME’s integrated language model, and shared database maintenance. Retain iOS cold and hot ownership. Keep desktop composition and mobile LD/QP sessions separate. Share the Rust store, query engine, and language model where their behavior agrees.

The Windows replacement is complete only when the Rust implementation runs the current features, **every test passes**, and **all existing behavior is preserved**.
