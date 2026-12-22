# Rust core for DIME and LIME

## Decision

**DIME and LIME will use one SQLite schema, one Rust implementation, and the same database workflow on all four platforms.** Each user database holds installed input methods, user tables, the language model, and personal learning. DIME 2.0 ships only `lime.db`. The filename alone does not establish compatibility.

Start on Windows. Replace DIME’s current Smart IM implementation and all production SQLite access with Rust. Keep the existing C++ Text Services Framework (TSF) integration, dictionary readers, settings, and user interface during this work.

**Keep every existing test. The complete suite must pass against the Rust implementation. All existing behavior must remain the same.** A passing suite is necessary. It cannot establish equivalence for behavior that the suite does not cover. Compare the two implementations with identical inputs and application events as well.

The Rust core is in the [lime-core](https://github.com/jrywu/lime-core) repository. DIME includes it as a Git submodule at `src/rust`. The default build uses the C++ model and does not need the submodule. The optional [Rust store](https://github.com/jrywu/lime-core/blob/main/include/model.h) replaces SQLite access in the Windows input method and its tests. The optional [Rust selection engine](https://github.com/jrywu/lime-core/blob/main/src/selection.rs) uses this store to rank candidates and build correction menus. The optional [Rust session](https://github.com/jrywu/lime-core/blob/main/src/session.rs) uses both and calculates composition edits. The standalone [Rust binding](https://github.com/jrywu/lime-core/blob/main/include/lime_core.h) exercises the test interface only. The first Windows baseline uses revision `3a40d54`. Record any later Smart Array fix as a separate baseline.

This plan revises the sequence in [DIME and LIME on macOS](DIME_LIME_MACOS_PORT.md). Windows becomes the first client of the Rust core. The macOS port and LIME integration follow Windows acceptance. Keep new predictions, scoring changes, and database redesign out of the replacement.

## Current status

Status on 2026-12-22: Stages 0 through 4 are implemented on Windows. Rust remains optional. The default build and all published installers use C++. The Rust work is not committed.

| Stage | Status | Remaining work |
|---|---|---|
| 0. Baseline | Complete for revision `3a40d54`. | None. |
| 1. Windows binding | Complete on x86 and x64. The ARM64 and ARM64EC libraries build. | Run the binding on ARM hardware. |
| 2. Store | Complete. Enable it with `DimeRustStore=true`. | Run it on ARM hardware. |
| 3. Smart selection | Complete. Enable it with `DimeRustSelection=true`. | Run it on ARM hardware. |
| 4. Desktop session | Implemented. Enable it with `DimeRustSession=true`. This option includes Stages 2 and 3. | Repeat the application checks after the latest fixes. Run it on ARM hardware. |
| 5. Replacement | Not started. The C++ model, graph, and buffer code remain in the source. | Make Rust the default. Remove the replaced C++ code. |
| 6. Common DBServer | The [file rename](#step-1-file-rename) to `lime.db` is implemented. DIME still uses the v3 schema. The other work is not started. | Complete the [database, backup, and restore work for 2.0](#dime-20-release). Then complete the rest of section 5. |
| 7. Other clients | Not started. | See the [four-platform plan](DIME_LIME_MACOS_PORT.md). |

### Latest fixes

Three fixes followed the Stage 4 test runs:

- A formatting error after the host accepts the text no longer restores the previous buffer.
- An accepted prefix leaves the buffer even if focus changes during the range change.
- A failed `DETACH` after a model upgrade no longer makes the model unavailable.

The retest on 2026-12-22 included these fixes and used `DimeRustSession=true`:

| Check | Result |
|---|---|
| Win32 and x64, Debug and Release | Each run passed all 715 tests. The [baseline checker](../scripts/verify_rust_baseline.py) found every reference test and no skips. |
| Default C++ core, x64 Release | All 715 tests passed. |
| C++ and Rust comparison, x86 and x64 | All 509,252 model entries, 1,001 scan rows, and 952 replay lines matched. All seven Rust tests passed. |
| WPF screenshots, x64 Release | All 88 screenshots, text, and caret traces matched the C++ reference. |
| ARM64 and ARM64X | The tests and the input method built in Debug and Release. They did not run on ARM hardware. |

The extended `SmartSessionPrefixRelease` test fails if either of the first two fixes is removed. The `DETACH` fix has no separate test.

### Open checks

- Repeat the application checks with the latest fixes. The earlier Stage 4 build passed the [#129 checks](%23129_ISSUE.md) and entered the expected text in [six input locations](SMART_ARRAY.md). The correction list can stay at the right edge of an Excel cell. The C++ reference has the same defect.
- Test a browser text field, protected input, an AppContainer, two host processes with one profile, and a pending learning write during shutdown.
- Run the ARM64 and ARM64X builds on ARM hardware.

### DIME 2.0 release

DIME 2.0 will use the Rust core by default, replace `Phrase.db` with `lime.db`, add backup and restore, and require Windows 10 or later. DIME v1.3.730 is the last version that supports Windows 8. That version includes revision `3a40d54` and uses the C++ core. The version prefix in [buildInfo.cmd](../src/buildInfo.cmd) is now `2.0`. The [installer workflow](../.github/workflows/build_installer.yml) builds the Rust core. The [test workflow](../.github/workflows/DIME_tests.yml) runs the suite with both cores. These workflow changes have not run on GitHub. The WiX and NSIS installers [require Windows 10](MSI_INSTALLER.md#windows-version-check). The check was not tested on Windows 8. The installer workflow publishes a developer build after each push to `master`. Preserve the v1.3.730 installers in a release before the first 2.0 push. Complete these changes before a 2.0 release:

- Enable `DimeRustSession` by default in the project files. See the [build guide](HOW_TO_BUILD.md) for the current build commands.
- Update the supported versions in the [README](../README.md). Link Windows 8 users to v1.3.730. Update the statements that DIME uses only C++.

The change to `lime.db` has two steps. The [file rename](#step-1-file-rename) is a separate first step, and it is implemented. It keeps the v3 schema and all learning. The planned one-time reset does not apply to that step. The change to the common schema is the second step. It requires this work:

- Define the common schema, format identifier, and revision numbers. Later releases must upgrade this format without losing personal data.
- Make the [model generator](../scripts/build_phrase_db.py) produce the `lime.db` seed.
- Open, initialize, and update `lime.db` in the Rust store. Follow the [DIME 2.0 database](#dime-20-database) procedure.
- Done in the first step: the WiX packages install only `lime.db` and remove the installed `Phrase.db`. The NSIS script installs no database.
- Decide if the second step resets or upgrades a personal `lime.db` that has the v3 schema. If it resets, tell users before upgrade that learned counts, corrections, and custom order will reset. External CIN files and settings remain.
- Pass the installer, first profile, and restricted host cases in the [maintenance tests](#maintenance-acceptance-tests).

Complete the Stage 4 and Stage 5 checks with the v3 schema first. Then change the schema. This order separates language migration errors from database errors.

DIME 2.0 also includes backup and restore:

- Implement full backup, recovery snapshots, and restore in the Rust DBServer. Follow [Backup and restore](#backup-and-restore).
- Define the archive manifest and backup format version. Later releases must read 2.0 archives.
- Include `lime.db`, external CIN files, and settings files in a full backup.
- Add the operations to DIME Settings and the Windows command line.
- Pass the backup and restore, interrupted upgrade, and busy host cases in the [maintenance tests](#maintenance-acceptance-tests).

The one-time reset does not apply to the file rename. If the second step resets a v3 profile, a 2.0 backup does not include the learning from that profile. Implement backup and restore after the new database passes its tests.

Table downloads and imports are not necessary for 2.0. Their release is not decided.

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

Run [test_binding.ps1](https://github.com/jrywu/lime-core/blob/main/scripts/test_binding.ps1) in `src\rust\scripts` from PowerShell with Rust and MSVC installed. The default run tests x64 and x86 in Debug and Release. Use `-Architecture arm64,arm64ec` for cross-compilation. Install the corresponding Rust targets first.

The [C++ test client](https://github.com/jrywu/lime-core/blob/main/tests/binding.cpp) loads the library, checks UTF-16 boundaries and error handling, releases the handles, and unloads the library. It repeats this sequence 32 times per configuration. The test interface does not change the DIME loader or implement composition decisions.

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
| Provider | First preserve dynamic loading of the system `winsqlite3.dll` from System32. Keep the current fallback if SQLite is unavailable. Verify the existing DLL dependencies after linking Rust. |
| Files | Keep the installed seed and the per-user `%LOCALAPPDATA%\DIME\lime.db`. Use the per-user `Phrase.db` in place while the installer rename is not complete. Preserve safe first-use initialization when several applications start together. |
| AppContainer | Open the installed seed read-only. Do not create a writable personal copy, learn, or add phrases from that host. |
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

The change has two steps. Step 1 changes only the file name. Step 2 changes the schema.

#### Step 1: file rename

Step 1 is implemented. It renames `Phrase.db` to `lime.db`. The database format, the schema, `user_version` (3), and the contents do not change. **Learning is kept. The one-time reset does not apply to this step.**

- Program Files: on the first upgrade, the old MSI removes `%ProgramFiles%\DIME\Phrase.db` during uninstall. The new MSI installs the bundled `%ProgramFiles%\DIME\lime.db` as the read-only seed. Fresh installations and later upgrades install only `lime.db`. No data migration is necessary in Program Files.
- Each user: the installer renames `%LOCALAPPDATA%\DIME\Phrase.db` to `lime.db`. It never replaces an existing `lime.db`. The owner approved the next sign-in for users who are signed in during installation.
- When the DIME Settings window opens, a background thread tries once to rename the database for the current user. If an application has the file open, the thread stops. The window opens without waiting and shows no error.
- Until the rename is complete, DIME opens the personal `Phrase.db` in place. It does not create `lime.db` from the seed while only `Phrase.db` exists. If both files exist, DIME uses `lime.db`.

See [Database rename](MSI_INSTALLER.md#database-rename-phrasedb-to-limedb) for the procedure, the test results, and the limits. This step did not change the Rust store. The [C++ adapter](../src/RustModel.h) and the [C++ model](../src/SmartSelection.h) select the file name.

#### Step 2: common schema

Step 2 is not started. After step 1, a personal `lime.db` can have the v3 schema. The file name does not identify the format. Step 2 must read the format identifier to find a v3 file.

The procedure below was written before step 1. It starts a fresh personal `lime.db` on the first release that uses the common format, and it does not import the v3 data. Learned counts, corrections, and custom order in the v3 file then reset. Step 1 changed one condition: the v3 file now has the name `lime.db`, so items 2 and 3 cannot use the file name to find a new profile. The owner must decide if step 2 resets a v3 `lime.db` or upgrades it. If it resets, tell users before upgrade.

1. Pass all existing tests unchanged against the legacy format before switching databases. Verify the new format separately.
2. Under the profile lock, open an existing `lime.db` or resume a pending operation. Never replace an existing profile with the seed.
3. If `lime.db` is absent, stage a copy of the validated seed. Verify it before publication and reopen it before cleanup.
4. Step 1 does not delete a personal `Phrase.db`. A `Phrase.db` that stays beside `lime.db` is unused. If step 2 adds cleanup, limit it to the upgrading user after successful initialization and closure of all legacy connections. If cleanup cannot run safely, leave the unused file in place.
5. Preserve settings and external CIN files. Continue normal synchronization of the optional custom association table, [`Phrase.cin`](../README.md#L895).

A reset in step 2 applies only to the change from the v3 schema. All later releases preserve personal data through the common upgrade procedure.

#### Existing LIME profiles

Upgrade LIME v105 in place under its existing `lime.db` name. Retain IM tables, `related` pairs, scores, and per-IM LD and QP preferences. Add `ngram`, model metadata, and missing maintenance tables. Do not count shortcut scores as independent word commits. Both products then use the same schema and upgrade procedure.

### First IM database trial

Test only the in-memory dictionary of generated Dayi shortcuts (`_dayiShortcuts`). This trial is independent of the profile upgrade. Keep the Windows Table Text Service (TTS) reader for all native mappings, including the original four-code entries.

For example, TTS supplies `1fg. → 詩`. The shortcut dictionary adds `1f. → 詩`. Only the second mapping goes into the SQLite trial database.

- Use a separate test database with LIME v105’s `dayi` table, `dayi_idx_code` index, and `im` metadata. Compare the schema with LIME’s `Database/lime.db`.
- Keep `_id`, `code`, `code3r`, `word`, `related`, `score`, and `basescore`. Store the generated three-code key in `code` and the character in `word`. Reserve `code3r` for toneless phonetic lookup.
- Insert only generated shortcuts in TTS source order. Use explicit `_id` ordering within each code. Keep equal keys in their original order.
- Follow [BuildDayiShortcuts](../src/TableDictionaryEngine.cpp#L272). Generate `ABCD → ABD` only for single Big5 level 1 Han characters in the TTS `[Text]` section. Leave custom CIN tables unchanged.
- Keep custom candidates first, followed by native exact matches, generated shortcuts, and longer hints. Suppress duplicate candidates. Preserve four-code input and the existing wildcard behavior.
- Compare the combined candidate lists with the current engine for every code and prefix. Replay the [Dayi tests](../src/tests/CMemoryFileTest.cpp#L191), including `1f. → 詩`, `7e5 → 國`, and `1fb. → 譸`. Exclude 譸 from generated `1f.` results.
- Measure import time, memory use, cold lookup, and repeated lookup latency in the same Windows VM. Require identical candidate lists and order before expanding to other IMs.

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

### What happens to an existing Windows profile today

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
| 6. Common DBServer | For DIME 2.0, initialize fresh DIME profiles. Then add backup, recovery, and restore. Later, upgrade existing LIME profiles and add versioned updates, download, and import. | The maintenance cases listed for 2.0 pass before that release. Verify the one-time DIME reset. All cases in section 5 pass at the end of this stage. |
| 7. Other clients | Connect macOS, Android, and iOS to the same store and maintenance workflow. | Each client retains its own test suite and passes the shared behavioral cases that apply to it. |

Run the [Dayi shortcut trial](#first-im-database-trial) independently once Rust can query SQLite. The profile upgrade does not depend on this trial.

Run the full existing suite at each Windows stage. Focused tests shorten diagnosis but cannot replace the full run. Stop at the first unexplained difference. If the reference has a defect, record it separately and keep the migration behavior unchanged.

## 7. Evidence for acceptance

### Stage 2 Windows store

Use an MSVC developer shell with `rustc`, Cargo, and the matching Windows MSVC Rust targets installed. Run these commands from the repository root.

```powershell
scripts\test_rust_model.ps1 -Architecture x64
scripts\test_rust_model.ps1 -Architecture x86
msbuild src\DIME.sln /p:DimeRustStore=true /p:Configuration=Release /p:Platform=x64
```

The [build settings](../src/RustStore.props) link Rust into each binary. The store loads `winsqlite3.dll` from the Windows system directory. The [C++ adapter](../src/RustModel.h) selects the profile path and access mode. Rust handles the seed copy, schema upgrades, queries, cache, learning, and custom phrase order. C++ still controls composition and ranking. This stage retains the current schema. The file name changed to `lime.db` in a [separate step](#step-1-file-rename).

The [comparison client](../src/tests/RustParity/model_parity.cpp) checks a disposable copy of the seed against the C++ model. On x86 and x64, all 509,252 exact lookups and 1,001 ordered scan results matched. The seed copy retained its original hash. Separate [store tests](https://github.com/jrywu/lime-core/blob/main/src/model/tests.rs) cover concurrent initialization, read-only access, failed upgrades, rollback, cache invalidation, and corrections.

The Rust build passed all 714 existing tests in each Win32 and x64 Debug and Release run. Test identities matched the corrected reference. The reports showed no skips. Both architectures also passed all six Rust tests. The ARM64 tests and the combined ARM64X input method built in Debug and Release. Native ARM execution remains open.

All 88 Smart Array WPF screenshots matched the reference files byte for byte. The four runs also matched the table hashes, settings, text, and caret traces. Other application checks remain open.

Five x64 Release runs per build alternated the execution order. The median total for `u4`, `g4`, `ru4`, and `wu0` was 21.872 ms with C++ and 21.264 ms with Rust. This small sample measures candidate collection and selection together. It does not establish a general speed improvement.

The x64 Release DLL grew from 2,580,992 bytes with the current C++ store to 3,285,504 bytes with Rust. The Rust build adds five Windows system imports. Check deployment on supported Windows versions before changing the default.

The standard Rust MSVC targets support Windows 10 and later. DIME 2.0 has the same requirement. The x64 Release `DIME.dll` with the Rust session imports `ProcessPrng` from `bcryptprimitives.dll`. Windows cannot load the DLL if a required import is missing. This build was not tested on Windows 8. The [installers reject Windows 8](MSI_INSTALLER.md#windows-version-check). Do not distribute a Rust build to Windows 8 users.

See [DIME 2.0 release](#dime-20-release) for the change in supported versions.

### Stage 3 Smart selection

Use the Stage 2 toolchain. The selection option enables the Rust store automatically.

```powershell
msbuild src\DIME.sln /p:DimeRustSelection=true /p:Configuration=Release /p:Platform=x64
```

The [Rust graph](https://github.com/jrywu/lime-core/blob/main/src/selection.rs) extends the existing paths as input arrives. It preserves dictionary order for ties, finds segment boundaries, and ranks corrections. It also selects the words and context pairs to learn. The [adapter](../src/RustSelection.h) keeps the Windows buffer, graph lifetime, and original candidate indices. Existing graph tests supply their own dictionary through the test adapter.

Run both architecture commands from Stage 2. The script compiles the [replay client](../src/tests/RustParity/selection_parity.cpp) separately for C++ and Rust. Each client uses the same read-only seed copy. The traces include selected indices, segment boundaries, menu order, highlights, scores to ten decimal places, and proposed learning records. Both architectures matched across 96 cases and 816 states. The replay checks learning decisions before storage. The database tests check writes separately.

Each Win32 and x64 Debug and Release run passed the same 714 tests as the corrected reference. No test reported a skip. The ARM64 tests and ARM64X input method built in both configurations. Native ARM execution remains open. All 88 WPF screenshots matched byte for byte. Text, caret positions, settings, and table hashes also matched across all four runs.

Five alternating x64 Release runs per build gave median totals of 23.448 ms for C++ and 23.148 ms for Rust. These totals cover the four phonetic inputs from Stage 2. The sample does not establish a speed improvement. The x64 Release DLL measured 3,291,136 bytes, an increase of 5,632 bytes over Stage 2.

### Stage 4 Windows composition session

The session option enables the Rust store and selection engine. Use the Stage 2 toolchain and run this command from the repository root.

```powershell
msbuild src\DIME.sln /p:DimeRustSession=true /p:Configuration=Release /p:Platform=x64
```

The [Rust session](https://github.com/jrywu/lime-core/blob/main/src/session.rs) calculates edits from the current unit metadata. It handles insertion, deletion, cursor movement, marking, correction locks, Array slots, menu highlights, UTF-16 offsets, and prefix removal. Rust rebuilds the graph inside a read transaction and closes the transaction before Windows receives the result.

The [Windows adapter](../src/RustSession.h) owns the candidate strings and applies the changes to the existing buffer. The [preview handler](../src/SmartBuffer.h) keeps a copy of the previous buffer during an edit. A rejected preview restores the previous units and preserves any new restriction on learning. After the host accepts the text, a later formatting error does not restore the previous units. A new action, a focus change, or composition cleanup invalidates the previous action ID.

The [prefix handler](../src/CandidateHandler.cpp) waits for the host to accept the range change. It removes the accepted text before it releases the range, even if focus changes during the call. If a callback replaces the composition, the handler stops without requesting a second commit. Windows still controls TSF ranges, display attributes, and the final application commit.

The [session replay](../src/tests/RustParity/selection_parity.cpp) adds insertion, deletion, marking limits, invalid corrections, UTF-16 offsets, and prefix decisions to the Stage 3 traces. The [Windows integration test](../src/tests/TSFCoreLogicIntegrationTest.cpp) exercises range rejection, acceptance, and focus loss during the range change and cleanup. It also checks text rejection and formatting errors after text acceptance.

The results in the rest of this section precede the [latest fixes](#latest-fixes). Win32 and x64 passed all 715 tests in Debug and Release. Each run included the original 714 test identities and `SmartSessionPrefixRelease`. The reports showed no skips. The default C++ x64 Release build also passed the prefix and shared selection fixture tests. ARM64 tests and the ARM64X input method built in Debug and Release. Native ARM execution remains open. See [Open checks](#open-checks) for the application checks.

Both x86 and x64 matched all 952 replay lines, including 40 additional session records. All seven Rust tests passed on each architecture. The x64 Release WPF run matched all 88 reference screenshots, settings, text, and caret traces.

The x64 Release DLL measured 3,327,488 bytes. This adds 36,352 bytes to Stage 3. Five alternating timing runs per build gave median totals of 21.531 ms for C++ and 21.374 ms for Rust. The first C++ sample took 76.256 ms. The timing test measures four phonetic lookups. It does not measure the cost of copying a long buffer during editing.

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

Use `txt/TestResults/dialog-3a40d54/results/` as the corrected test reference for the Rust migration. The original reports below document the earlier coverage gap. The production code did not change.

The WPF screenshots confirm the short-code rows, empty slots, symbol and radical groups, and Backspace restoration. The editor retained 到 after an empty slot. It displayed 到，次 after symbol selection and 到次元 after middle insertion. Down opened corrections at the caret. Esc preserved 到元次要. The capture checks composition before commit. Mouse selection, Notepad commits, and the separate issue scenarios below remain open for this revision.

Local evidence resides under `txt/TestResults/3a40d54-rust-core/`. The `results` directory contains test reports, discovery logs, and hashes. The `txt` directory contains screenshots and observations. The reference DLL archive is `txt/TestResults/reference-3a40d54.tar.gz`. Keep these local files out of published documents.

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
