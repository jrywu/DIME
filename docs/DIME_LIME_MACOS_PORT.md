# A shared Rust input engine for DIME and LIME

Build one Rust core for macOS, Windows, iOS, and Android. Give it exclusive responsibility for access to `lime.db`. Replace the search, ranking, and learning logic in both LIME `SearchServer` implementations. Support desktop smart composition and mobile LD and QP prediction through separate session types.

Start with Windows and retain the existing C++ implementation as the behavioral reference. Follow the [Windows replacement and common database plan](LIME_CORE.md). All current tests must pass without behavior changes before the common database migration.

The first useful application of the shared language model is **associated phrase prediction after a commit**. DIME and LIME both know the committed text at that point. Neither needs to decode an unfinished mobile key sequence to predict what comes next.

This document describes a proposed design. The comparisons below use DIME revision `f84aeda` and LIME revision `be9fa5ad`. DIME implements the optional Windows core and the file rename. The common schema and the other platforms are planned.

## 1. What the platforms share

Use one implementation of lookup, scoring, learning, and database transactions. Native clients supply events, permissions, storage locations, and application context. They display results, apply edits, and report the outcome. They do not issue SQL or infer which keys a candidate consumes.

| Platform | Input and editing | Data and learning |
|---|---|---|
| Windows DIME | Retain C++ Text Services Framework (TSF), COM, and Windows UI code. | Call the desktop session through the C interface. Rename the personal database and keep its learning. Preserve external CIN tables and settings. |
| macOS DIME | Use Swift and InputMethodKit for marked text, application edits, candidate windows, and settings. | Call the desktop session through the C interface. Use Rust to import dictionaries and the model into the working store. |
| Android LIME | Keep the Java keyboard, input connection, and settings UI. | Use a Java Native Interface (JNI) adapter. Replace the Java search implementation behind its existing callers. |
| iOS LIME | Keep the Swift keyboard, Settings app, and cross-process communication. | Give each process a Rust store for its own copy of `lime.db`. Use the mobile session in the keyboard. |

Use one [model generator](../scripts/build_phrase_db.py). Treat the v3 schema as a legacy Windows format and model input. Its file name was `Phrase.db` through v1.3.730. The file name is now `lime.db`, and the schema is still v3. DIME and LIME will share one user database schema, one migration history, and one Rust DBServer workflow. Each installation retains its own personal data. DIME 2.0 ships only `lime.db`. See [profile upgrade rules](LIME_CORE.md#dime-20-database).

### Why the larger scope changes the decision

The Windows source estimate covered about 25,400 nonblank, noncomment C++ and header lines. It excluded tests, the installer, generated headers, and the separate settings application.

| Responsibility | Estimated share |
|---|---:|
| Input engine and dictionary | 19% |
| Mixed input and Windows logic | 22% |
| TSF and COM integration | 19% |
| Windows interface and settings | 37% |
| DLL loading and registration | 3% |

Allocating part of the mixed code to the engine gives a rough portable share of 30%. This estimate covers only Windows. It excludes both mobile search implementations, their database code, and the new mobile decoder. The strongest reason to separate the core is to implement each search and learning rule once. The cost is a stable native interface, four build targets, and a coordinated database migration.

### What replacing SearchServer requires

Both mobile keyboards currently decide how much input to remove and when to request learning. Both search servers also manage caches, phrase history, and partial results. Replacing only their lookup functions would leave competing decisions about candidate selection and learning.

| Current responsibility | Rust owner | Native responsibility |
|---|---|---|
| Input method (IM) query | Normalize keys, interpret layout rules, perform exact, partial, wildcard, and reverse searches, and order candidates. | Supply physical or touch events, layout, active IM, and settings. |
| Smart IM | Maintain the editable conversion path, readings, locked corrections, and segment boundaries. | Apply marked text and selection ranges to the host application. |
| LD and QP | Maintain raw key ranges, evaluate alternative readings, and calculate the consumed prefix. | Show raw input and candidates. Apply the chosen edit and display the remaining input. |
| Associated phrases and learning | Rank continuations, distinguish confirmed words from shortcuts, and update counts and caches once. | Supply permitted context, report successful edits, and signal session termination. |
| Database administration | Own connections, migrations, import, export, editing, backup snapshots, synchronization SQL, and cache invalidation. | Select files, obtain permissions, schedule work, transfer snapshots, and report errors. |

Keep the following interfaces separate within the same Rust library. Names are provisional.

- **Store** owns the SQLite connection policy, schema, indexes, and transactions. It exposes typed operations for data management. No client receives a database handle or an arbitrary SQL interface.
- **Search and language model** retrieves candidates and scores word sequences. It can run against fixed test data without a keyboard or application.
- **Desktop session** maintains each document’s composition. **Mobile session** maintains each field’s unconverted prefix and pending alternatives. Both use the same search and scoring implementation.
- **Native bindings** convert strings, ranges, errors, and owned result buffers. Return a complete candidate page in one call. Avoid a native call for every candidate.

Each process creates its own Rust instance. Ordinary keyboard queries use only the hot database. The iOS synchronization module controls temporary access to the live cold database.

### One selection from query to learning

1. Open a session with its mode, IM, layout, settings, and learning permissions.
2. Submit a query with a session revision. Return candidate IDs, text, original key ranges, and a continuation token for paging.
3. Select a candidate by ID. Return an edit plan with an action ID, replacement range, text, and proposed remaining input.
4. Apply the edit in the native client. Report success, rejection, or cancellation with the action ID.
5. Advance the session and record eligible learning once on success. Reject stale selections after an edit, dictionary replacement, or focus change.
6. If learning fails after a successful edit, preserve the committed text. Retry only the pending learning operation when safe.

Keep queries, prefetch, pagination, and key tests free of learning side effects. Scope caches by IM, layout, relevant preferences, and store revision. Keep pending selections local to their session.

For a concrete shared test, LIME’s Array 30 table maps `k` to `人` and `q` to `工`. DIME’s model also contains the phonetic reading `@bp6 ej/` for `人工`. Once either session confirms `人工`, the base model ranks `智慧` first among ordinary transitions. Test that result before applying personal preferences. Do not assume an unsegmented `kq` always means `人工`.

### Paths that bypass SearchServer

The final database boundary includes more than keyboard queries. Review these callers before declaring the migration complete.

| Platform | Current paths to cover |
|---|---|
| Android | [SearchServer.java](https://github.com/lime-ime/limeime/blob/be9fa5adf4600e74829076775bfd1ed3b8d1eb41/LimeStudio/app/src/main/java/org/limeime/SearchServer.java), `LIMEService`, `LimeDB`, `LimeSQLiteOpenHelper`, and `DBServer` handle search, commit bookkeeping, upgrades, and database management. |
| iOS | [SearchServer.swift](https://github.com/lime-ime/limeime/blob/be9fa5adf4600e74829076775bfd1ed3b8d1eb41/LimeIME-iOS/Shared/Search/SearchServer.swift), `KeyboardViewController`, `LimeDB`, `DBServer`, `SetupImController`, `SyncConnection`, and `TableSyncEngine` cover typing, editors, imports, snapshots, and synchronization. |

Inventory every reader and writer of `lime.db`, including keyboard metadata, emoji, and English suggestions. Verify SQLite full-text search support against existing Android and iOS fixtures. A separate asset file needs no migration solely because a search server calls it. Move any access to `lime.db` behind the store even when presentation remains native.

## 2. First delivery — associated phrases

Today, [CandidateHandler.cpp](../src/CandidateHandler.cpp) passes the last character to [GetCandidateStringInConverted](../src/CompositionProcessorEngine.cpp). The vocabulary completion helper in [SmartSelection.h](../src/SmartSelection.h) is available only in unit tests. The production change needs a query path that also handles word transitions.

Use the most recent confirmed text that the application permits the input method to read. Try the longest recognized suffix first. Fall back to shorter suffixes and finally the existing last-character lookup. Clear context when the user changes documents or moves to an unrelated insertion point.

| Committed text | Vocabulary completions | Next words from the model |
|---|---|---|
| 人工 | 湖、化、島、島礁 | 智慧、引種、審核、幫忙 |
| 中華 | 民國、隊、民族、路 | 人民、民國、電信、路口 |
| 經濟 | 部、學、體、學家 | 發展、的、地位、學 |
| 國際 | 化、級、法、性 | 機場、會議、交流、合作 |

These examples come from separate queries against the bundled DIME model, ordered by base score. They show available candidates. They do not establish the best combined ranking.

1. Preserve explicit custom phrase priority and the existing user settings.
2. For vocabulary completion, remove the prefix that the user already committed. For a transition, return the next word.
3. Merge identical output strings. After `中華`, show `民國` once, even when both queries return it.
4. Compare source rankings on held-out examples before combining scores. Keep the existing lookup available when the model is unavailable.
5. Record an accepted suggestion once. Dismissing the list must leave learning unchanged.

Keep DIME’s current display rules. Smart selection does not open a separate associated phrase list. Preserve the command-shell exception and the key handling from [#142](https://github.com/jrywu/DIME/issues/142) and [#160](https://github.com/jrywu/DIME/issues/160). Test contextual preselection separately because it also calls the lookup function.

Measure the first suggestion hit rate, the first-page hit rate, and the 95th percentile of response time. Compare both platforms against their existing lists with identical committed contexts. Include custom phrases, unseen words, and empty results.

## 3. Common DIME and LIME user database

Keep LIME’s IM tables and legacy `related` associations alongside DIME’s `ngram` model in one `lime.db` per owner. DIME adds the IM tables to its existing model database. LIME adds the model tables to its existing IM database. Both products use the same operations for downloads, imports, upgrades, edits, backup, restore, and reset.

### Model compatibility

DIME v3 stores 509,252 rows in `ngram`. Its primary key is `(context, word)`. The following mapping makes the meaning of each record explicit in LIME.

| Source or context | Rows | Record type | Meaning of the two text fields |
|---|---:|---|---|
| Empty | 167,060 | Vocabulary | Empty context and a word or phrase |
| Ordinary text | 106,796 | Transition | Previous word and next word |
| `@` prefix | 147,275 | Reading | Tone-specific reading sequence and matching word |
| `~` prefix | 88,121 | Supplementary transition | Prior character and continuation |
| Existing LIME `related` rows | 64,326 in the bundled database | Association | Original `pword` and `cword` |

The first four counts describe the bundled DIME model before personal learning. Keep the original keys available for a lossless round trip. DIME can also learn a reading-specific correction after a previous word. Preserve that distinction when decoding personal records.

LIME and DIME share vocabulary, but their pairs differ. Of 64,313 distinct non-null LIME pairs, 41,548 form a DIME vocabulary entry when joined. Only 1,256 match an ordinary DIME transition directly. Joining two strings does not establish a word boundary or a transition probability.

### Proposed storage rules

- Keep legacy associations in `related` with `pword` and `cword`. Keep model transitions in `ngram` with `context` and `word`. The same text pair can occur in both tables.
- Preserve legacy integer ranking scores. Store model base scores as real numbers with DIME’s logarithmic meaning. Keep personal counts and explicit custom order separate.
- Use the existing `ngram` primary key. Preserve duplicate handling and null sentinel rows in `related`. Audit duplicates before adding uniqueness constraints.
- Limit association edits, imports, exports, and clearing to `related`. Search can use both tables without changing either one.
- Store the model revision separately from SQLite’s `user_version`. The shared Rust store owns the schema version for both products. A model refresh must preserve IM tables, personal entries, scores, corrections, and custom order.
- Compare direct table changes with a replacement table and compatibility views before deciding the final SQL. Check Android and iOS runtime schemas separately. Their bundled score column names differ.

Keep application code independent of physical column names. Test the same word, reading, transition, and correction queries against DIME and LIME. Include unknown words and missing scores.

### Centralize learning without losing input-method preferences

Use one learning policy and one transaction for each confirmed action. Language preferences can apply across input methods. A preference for a particular input code belongs to its input method.

| Evidence | Scope | Proposed treatment |
|---|---|---|
| Confirmed words, phrases, and word transitions | All input methods | Update language records once per confirmed event. |
| Explicit pronunciation choice | Reading and word | Preserve syllable boundaries and tone when known. |
| Candidate order for a code | Input method, code, and output | Store a scoped preference in `lime.db`. Keep dictionary base data independent. |
| Learned continuous input and abbreviation codes | Input method, code type, code, and output | Retain the mappings and their personal weights. |

For example, learning `半導體` in Dayi can improve phrase predictions in Array and Phonetic. Dayi key preferences must stay local to Dayi.

Existing LIME scores cannot reconstruct every commit. One action can update a mapping, a related pair, and two phonetic shortcuts. Adding those scores would count the same evidence several times. Preserve source scores by input method. Import validated vocabulary separately. Defer conversion of historical frequencies until a replay test supports the weighting rule.

Make migration repeatable. Record the source revision and migration state in the same transaction as the imported data. Retain a rollback copy. Stop duplicate writes when the new learning path takes over. Preserve the distinction between recording scores and using them for sorting. Respect learning settings and exclude protected fields.

### iOS cold and hot databases

Follow [LIME’s iOS database ownership rules](https://github.com/lime-ime/limeime/blob/be9fa5adf4600e74829076775bfd1ed3b8d1eb41/docs/IOS_DB_COLD_HOT.md). Settings owns the canonical cold database in the App Group. The keyboard owns its working hot database in its private container. Both processes link the same Rust library. Each has its own connections and caches.

Put the cold and hot synchronization protocol in an iOS-specific Rust module beside the shared store. The decoder uses the same store interface on all platforms. It never schedules synchronization or chooses which database to open.

| Event | Swift | Rust |
|---|---|---|
| Settings saves an edit | Request the edit and publish the resulting snapshot atomically. | Commit the edit, revision, and conflict markers together. Create a consistent snapshot. |
| Keyboard appears | Supply the published snapshot and current Full Access state. Read the published `im.json` metadata. | Apply restores before incremental changes. Reconcile newer edits with pending learning. Advance applied revisions only on success. |
| User types or selects text | Display candidates and report confirmed edits. | Query hot only. Write learning and its pending delivery record in one hot transaction. |
| Keyboard closes or reappears | Complete queued learning. With Full Access, try the existing nonblocking delivery lock. | Under the lock, deliver a bounded batch to live cold. Close synchronization connections before Swift releases the lock. |

Without Full Access, keep learning in hot and retain pending records. Continue to apply published snapshots. Do not open live cold from the keyboard. If the lock is busy, defer delivery. Never block typing on a cold write.

Preserve the ordering in [TableSyncEngine.swift](https://github.com/lime-ime/limeime/blob/be9fa5adf4600e74829076775bfd1ed3b8d1eb41/LimeIME-iOS/Shared/Database/TableSyncEngine.swift). Capture each pending key, its version, current value, and database generation together. Check the restore epoch and newer editor changes inside the cold transaction. Commit cold before acknowledging the captured versions in hot. Replaying a batch after a crash must not add the same score twice. A newer version of the same key must remain pending.

| Existing constraint | Required change or test |
|---|---|
| The learning outbox requires two nonempty keys. | Define a reversible, nonempty synchronization key for empty vocabulary contexts. Test round trips and collisions. |
| Related rows synchronize by `(pword, cword)`. | Synchronize `ngram` separately by `(context, word)`. Preserve IM scope for mapping changes. Exclude legacy null sentinels from row synchronization. |
| Keyboard learning and its outbox entry share a transaction. | Preserve atomic writes and retries. A failed journal update must roll back learning. |
| Settings can edit or replace a table while the keyboard has pending learning. | Distinguish a model refresh from a user edit, deletion, or full restore. Test pending changes in each case. |
| A restore or factory reset rebuilds the hot copy. | Restore the backup’s personal records. A factory reset must keep the bundled model and remove personal learning. |

Keep App Group paths, permission checks, file transport, lifecycle callbacks, and notifications in Swift. If publication fails, retry publication without applying the edit again. Test termination between cold commit and hot acknowledgement, concurrent learning of the same key, and a restore with pending learning.

The bundled DIME model occupies 15.48 MiB. The iOS seed occupies 3.05 MiB. Measure the resulting size of both copies, temporary migration space, keyboard memory, first-key delay, and update time. Do not copy the full model for routine learning. Test with Full Access both enabled and disabled. Android does not use the iOS synchronization protocol.

### Database maintenance and DBServer

Move the database operations of both `DBServer` implementations into a Rust maintenance module. Keep the native entry points while callers migrate. The maintenance module and search sessions must use the same store. A restore must invalidate open sessions, cached statements, and candidate IDs from the previous database.

| Operation | Rust maintenance module | Native application |
|---|---|---|
| Open and upgrade | Check the schema, apply migrations, refresh bundled data, and rebuild derived indexes. Detect file replacement before reusing connections. | Supply the database location, bundled assets, permissions, and startup schedule. |
| Install or replace an IM | Validate and stage the source. Replace mappings and metadata together. Preserve selected learning and invalidate affected caches. | Download or select files. Ask whether to retain previous learning. Report progress. |
| Edit or export | Apply typed edits and conflict checks. Export the selected IM or legacy association records only. | Present the editor and destination picker. Publish iOS metadata and snapshots. |
| Full backup | Produce a consistent SQLite snapshot and validate the portable archive contents. | Collect permitted preferences, obtain a destination, and deliver the archive. |
| Restore or factory reset | Validate and migrate a staged database. Coordinate replacement, reopen, recovery, and version changes. | Obtain source access, confirm replacement, apply compatible preferences, and notify clients. |

Keep the archive layout and validation rules common. Native code owns Android document URIs, iOS security-scoped URLs, file coordination, preference codecs, and sharing. Rust accepts staged files or streams. It reports separate outcomes for database replacement, preference restoration, and snapshot publication.

#### Desktop DBServer for macOS and Windows

Provide the same Rust `DBServer` maintenance API on all four platforms. Start with a library that the settings application calls on demand. Keep input sessions independent of the settings application. Decide whether Windows needs a separate background process after testing concurrent access.

| Client | Responsibilities |
|---|---|
| macOS settings application | Use Swift to select files, request permissions, display progress, and present the dictionary and personal phrase editors. Call Rust for database operations. |
| Windows [DIMESettings](../src/DIMESettings/SettingsWindow.cpp) and [command line](../src/DIMESettings/CLI.cpp) | Route both interfaces through the same maintenance operations. Preserve existing CIN commands, validation, and exit codes. Add backup and restore through the same API. |
| InputMethodKit and Windows TSF clients | Query and learn through Rust sessions. Release obsolete connections, discard stale candidate IDs, and reopen the current store after replacement. |

Expose dictionary installation, update, removal, import, and export. Include main tables, supplementary Array tables, custom mappings, and associated phrases. Support model upgrades, personal learning management, full backup, restore, and factory reset. Keep [deleting an explicit phrase and forgetting a selection preference](PHRASE_EDITOR.md) separate.

**Windows migration.** During upgrade, the old MSI removes `Phrase.db` from Program Files. The new MSI installs the bundled `lime.db` there. AppContainer clients retain read-only access to the seed.

The installer renames the personal `Phrase.db` for users who are signed out. Active Setup runs at the next sign-in for users who are signed in. DIME Settings also tries the rename in the background when its window opens. The rename keeps the v3 schema and learning. See [the file rename](LIME_CORE.md#step-1-file-rename).

The change to the common schema is the second step. If no personal `lime.db` exists, DBServer initializes one from the seed. After the first step, a personal `lime.db` can have the v3 schema. The owner must decide if the second step resets that learning or upgrades it. Preserve external CIN tables, settings, and common-schema `lime.db` profiles. Follow the [installer cleanup rules](LIME_CORE.md#dime-20-database).

**Desktop concurrency.** Several Windows applications can load the input method at once. A library instance in Settings cannot close another process’s SQLite connection. Use a per-user maintenance lock to serialize maintenance requests. Coordinate replacement with readers and learning writers across processes.

1. Stage and validate an update while clients continue to use the current store.
2. For a full replacement, pause new writes and request that clients finish pending transactions and release their connections.
3. If a client cannot release the store, defer replacement and report the reason. Never force the host application to exit.
4. Publish a new store generation after a successful replacement. Check it when a session resumes, even if the client missed the notification.
5. Reject writes from the old generation. Preserve text that the host already accepted. Never replay old learning into a restored backup.

Use ordinary transactions and targeted cache invalidation for individual edits. Full backup should capture a consistent snapshot while typing continues. Desktop clients do not need the iOS keyboard export handshake. Preserve each platform’s file permissions and keep device-specific settings separate from portable data.

#### Three operations called backup

| Operation | What it preserves | Effect on restore |
|---|---|---|
| Full application backup | A consistent `lime.db` snapshot with installed tables, the integrated model, personal data, and permitted preference files | Replace the destination data. Do not add the backup’s scores to current scores. |
| Per-IM learning backup | Selected codes, words, and learned scores for one IM during removal or replacement | Reapply eligible preferences to that IM once. Leave global language learning unchanged. |
| Dictionary exchange | One IM and its metadata, or the legacy association list, in the supported exchange format | Import only the requested data. Keep other IMs, internal model records, and synchronization state intact. |

Today, some per-IM learning operations pass through `SearchServer` and `LimeDB`. Include those callers in the maintenance migration. A full backup and a single-table `.limedb` export are different formats.

#### Current backup and restore paths

**Android.** [SetupImController.java](https://github.com/lime-ime/limeime/blob/be9fa5adf4600e74829076775bfd1ed3b8d1eb41/LimeStudio/app/src/main/java/org/limeime/ui/controller/SetupImController.java) calls [DBServer.java](https://github.com/lime-ime/limeime/blob/be9fa5adf4600e74829076775bfd1ed3b8d1eb41/LimeStudio/app/src/main/java/org/limeime/DBServer.java). Backup holds and closes the database, packages the files, copies the archive to the selected URI, and reopens the database. Restore checks for a database entry, then extracts accepted entries directly to their destinations. A failed copy can therefore leave a partial live file. Preserve the existing emoji full-text index compatibility checks and cache reset.

**iOS.** The Settings backup path starts in [SetupImController.swift](https://github.com/lime-ime/limeime/blob/be9fa5adf4600e74829076775bfd1ed3b8d1eb41/LimeIME-iOS/LimeSettings/Controllers/SetupImController.swift). Its source is the keyboard’s hot snapshot. The separate [DBServer.swift](https://github.com/lime-ime/limeime/blob/be9fa5adf4600e74829076775bfd1ed3b8d1eb41/LimeIME-iOS/Shared/Database/DBServer.swift) backup helper can archive its local database. Substituting that helper in Settings could omit recent learning.

1. Require Full Access for the keyboard to publish a backup. Settings sends a request ID and expiry time.
2. The keyboard creates a hot snapshot with `VACUUM INTO` and publishes it by atomic rename.
3. The keyboard copies permitted keyboard preferences to shared storage and returns a matching receipt.
4. Settings checks the request ID and snapshot freshness before packaging the archive. Report a timeout if either check fails.

Check snapshot consistency across owners. The current keyboard checks export requests before applying the latest cold snapshot. Settings also owns IM metadata that the keyboard reads through `im.json`. A fresh receipt identifies the request. It does not prove that the snapshot includes every recent Settings edit. Test an IM edit immediately followed by backup. For the new protocol, verify the applied cold revision and include authoritative IM metadata before accepting the backup.

**Archive compatibility.** Preserve `lime.db`, the portable `preferences/lime_prefs.json` manifest, and supported legacy `shared_prefs.bak` files. Prefer the manifest. Keep native allowlists for legacy preferences. Support existing Android database subdirectories and journal entries during import. New backups should contain a self-contained SQLite snapshot. Never apply a source device’s pending delivery queue or synchronization identity as new learning.

#### Restore and recovery contract

The current iOS controller checks the archive, SQLite integrity, and schema version before calling `DBServer`. The replacement code removes the old file before moving the staged file. Some move and reopen errors use `try?`. The Rust implementation must surface those failures and retain a recovery copy.

1. Stage the archive in private storage. Reject unsafe paths, repeated database entries, missing data, and excessive expansion.
2. Check SQLite integrity and required tables. Validate the application schema and model version independently. Reject unsupported newer formats before changing live data.
3. Upgrade older backups in staging. For pre-model backups, retain legacy associations and personal scores when installing the bundled model.
4. Prepare compatible preferences separately. Preserve current preferences if the backup lacks a supported preference file.
5. Pause new operations and finish pending transactions. Close connections before replacing the database. Keep the original database recoverable.
6. Install the staged database and reopen it. Verify representative queries and the expected model revision before releasing the recovery copy.
7. Recreate sessions and refresh IM metadata. Apply permitted preferences. Report any unfinished work separately so a retry cannot repeat the restore.
8. On iOS, assign a fresh restore epoch and publish cold plus `im.json`. The keyboard rebuilds hot on its next scan. Restore works with Full Access off.

If publication fails after replacement, retry publication. Never replay pending pre-restore learning into the restored database. A factory reset uses the bundled seed and the same replacement protocol. A routine model update preserves learning and does not start a new restore epoch.

#### Protect the integrated model during maintenance

The current iOS [LimeDB.restoredToDefault()](https://github.com/lime-ime/limeime/blob/be9fa5adf4600e74829076775bfd1ed3b8d1eb41/LimeIME-iOS/Shared/Database/LimeDB.swift#L4784) contains `DELETE FROM related`. With separate tables, this statement clears legacy associations and leaves `ngram` intact. Specify which data each reset operation clears. Audit both platforms for table replacement, association imports, export, clear, and reset before upgrading the schema.

- **Clear learned scores** removes personal counts and learned-only entries in the requested scope. Preserve pretrained scores and explicit custom phrases.
- **Replace associations** changes only association records. Preserve vocabulary, transitions, readings, and IM preferences.
- **Refresh the model** updates pretrained data while preserving personal records. Rebuild derived LD and QP indexes for the new revision.
- **Factory reset** replaces all user data with the bundled defaults after confirmation.

Extend both platforms’ `DBServerTest`, `IntegrationTestBackupRestore`, and `PreferenceBackupAdapterTest` suites. Include Android’s `SetupImControllerFlowsTest` and iOS’s `SetupImControllerTest` and `FABackupRestoreFlowUITest`. Test both directions of Android and iOS archive exchange. Verify mappings, IM metadata, preferences, personal scores, and representative predictions after reopening. Inject failures during extraction, replacement, reopen, and publication. Verify recovery after process termination and insufficient storage.

## 4. Desktop composition and mobile prediction

Desktop Smart IM converts words inside an editable composition. Mobile LIME keeps the unconverted keys visible and offers candidates. Selecting a candidate can commit part of the input and leave the remaining keys available.

| Desktop DIME | Mobile LIME |
|---|---|
| Keep readings, converted text, cursor position, and locked corrections in the composition. | Keep raw keys and a history of confirmed text. |
| Select the best sequence of words and permit corrections before committing. | Return ranked candidates with the number of original keys each consumes. |
| Update marked text separately from committing text. | Consume only the selected prefix. Recalculate candidates for the remaining keys. |

The shared model scores words. A mobile decoder must first determine which words could match the unfinished keys. This is a separate problem from prediction after a commit.

### LD and QP

LIME’s continuous input (LD, 連打) concatenates codes. Phonetic LD removes tone keys. Quick Phrase (QP, 快拼) uses the first key of each character code. LIME currently learns QP for Phonetic only. See [LIME’s learning paths](https://github.com/lime-ime/limeime/blob/be9fa5adf4600e74829076775bfd1ed3b8d1eb41/docs/CHN_SMART_INPUT.md).

For `電腦`, phonetic LD can use `ㄉㄧㄢㄋㄠ` and QP can use `ㄉㄋ`. Neither shortcut establishes the full reading `ㄉㄧㄢˋ ㄋㄠˇ`. Preserve explicit shortcuts as evidence of user preference.

1. Derive toneless and initial-key indexes from verified model readings. Preserve multiple readings for the same word.
2. Combine direct dictionary matches, learned shortcuts, and possible syllable boundaries. Track the original key range of each match.
3. Rank alternative word sequences using the preceding text, model scores, and personal choices. Limit the search to meet keyboard latency and memory targets.
4. Return full and partial candidates. For example, selecting `人工` from `ㄖㄍㄓㄏ` leaves `ㄓㄏ`. This example describes a target behavior.
5. Test mixed tones, ambiguous initials, deletions, and partial commits. Preserve Android’s dual-mapped code behavior where it differs from iOS.

Measure prediction quality on shortcuts absent from the learned mapping tables. Evaluate shape-based continuous input separately with each dictionary’s actual codes. A phonetic index cannot supply Dayi or Array readings.

## 5. macOS implementation

### SQLite dictionaries

Move the generated Dayi three-code shortcuts to the [`dayi` table in `lime.db`](LIME_CORE.md#dayi-shortcut-table). Use the common LIME schema. Generate the table one time and keep native lookup in Windows TTS. Compare candidate order and lookup time with the existing implementation.

Use SQLite for runtime dictionary lookup. Accept CIN as an import and export format. Support [LIME’s portable dictionary format](https://github.com/lime-ime/limeime/blob/be9fa5adf4600e74829076775bfd1ed3b8d1eb41/docs/LIMEDB_SPEC.md) and verified legacy archives. Open the extracted SQLite database after validating its format and expected tables.

- Read the `custom` mapping table or the legacy input-method table. Read `im` metadata for keys, radical labels, selection keys, and termination keys.
- Preserve source order explicitly during import. Validate duplicate handling, custom table priority, short codes, character filters, and punctuation. Keep ranking rules separate from the database’s default row order.
- Index exact codes, prefixes, and reverse lookups. Measure leading wildcards separately. Preserve DIME’s wildcard and literal punctuation semantics.
- Verify redistribution rights for each dictionary. Keep Windows Table Text Service data on Windows. Provide an import path when a table cannot ship with macOS.

The inspected LIME `array.limedb` contained 32,850 mappings. DIME’s `Array.cin` contained the same mappings plus `hg8` → `㇯`. Candidate lists matched in source order for 29,494 of 29,495 codes. This comparison covers those two versions only.

An exploratory Python test used in-memory SQLite and fetched the results. The table shows median time in milliseconds. Prefix queries returned up to 50 results. Leading wildcard queries returned all matches.

| Dictionary | Exact | Reverse | Prefix | Leading wildcard |
|---|---:|---:|---:|---:|
| Array 30 | 0.002 | 0.002 | 0.017 | 1.94 |
| Extended Phonetic | 0.045 | 0.002 | 0.029 | 15.06 |

Repeat these measurements with the Rust implementation, file-backed databases, cold starts, and representative typing sessions. The preliminary test does not compare SQLite with the C++ engine.

### Rust and Swift responsibilities

Keep the Rust engine independent of Windows and Apple headers. Expose a small C interface with explicit text lengths, memory ownership, and error results. Swift owns [InputMethodKit](https://developer.apple.com/documentation/inputmethodkit), application callbacks, candidate windows, and settings. Rust owns input rules and the desktop composition state.

- Give each document its own input state. Keep the current reading separate from converted text. For `天氣ㄊ`, switching to English commits only `天氣`.
- Return explicit actions to update marked text, commit a prefix, cancel, or pass a key to the host. Record learning only after the host accepts the edit.
- Reject stale callbacks after a focus change. Never repeat a successful prefix commit when a later operation fails.
- Distinguish input units, Rust byte offsets, and application UTF-16 ranges. For `天`, `𠀀`, and `氣象`, the cumulative UTF-16 offsets are 1, 3, and 5.
- Preserve manual selection, contextual preselection, and smart selection. Compare character filtering with the Windows CP950 round-trip check.

Use [SmartBuffer.h](../src/SmartBuffer.h), [SmartSelection.h](../src/SmartSelection.h), and [the smart selection design](SMART_SELECTION.md) as behavioral references. Reuse the algorithms where appropriate. The macOS implementation does not require a preliminary rewrite of the Windows loader or dictionary parser.

## 6. Delivery and acceptance

| Stage | Evidence required before wider use |
|---|---|
| 0. Establish the Rust boundary | Capture Windows, Android, and iOS behavior with fixed databases. Run the same query and commit traces through a standalone Rust test client. |
| 1. Windows replacement | Run every existing test against Rust. Preserve Smart IM behavior and the legacy profile before changing storage or prediction. |
| 2. Common database | Verify fresh DIME initialization and in-place LIME upgrades. Verify repeatable migration, download, import, updates, backup, restore, concurrent Windows clients, and iOS synchronization. |
| 3. Associated phrases | Compare vocabulary completion and next-word prediction on copies of both products’ data. Verify custom order, fallback, and keyboard behavior. |
| 4. macOS desktop port | Start with Array 30 in TextEdit. Add Array 40, Phonetic, Dayi, and custom tables. Exercise the Rust DBServer from Swift Settings. Compare complete input sequences with Windows. |
| 5. Replace mobile search | Keep Java and Swift entry points as temporary adapters. Compare exact lookup, ordering, paging, LD, QP, and consumed key ranges. Measure new predictions separately. |

The macOS port can proceed alongside mobile work once the query and session interfaces are stable. A mobile release is not a prerequisite. Keep the platform release schedules independent.

### How to transfer ownership safely

1. Compare the old and new implementations on separate database copies. Only the existing implementation writes live learning during comparison.
2. Test the Rust store behind the existing native interfaces. Exercise reads, learning, editing, migration, synchronization, and recovery together.
3. Close outstanding connections and drain pending learning before switching the database owner. Invalidate native caches and pending result tokens.
4. Switch each live store as a unit. Do not leave Java or Swift database writers active alongside Rust.
5. Retain a compatible rollback snapshot. Test how to preserve subsequent learning before permitting a downgrade.

Run the Android and iOS `SearchServerTest` and `LimeDBTest` suites against the adapters. Include Android’s `LimeDB105IntegrationTest` and iOS’s `TableSyncEngineTest`. Verify canceled queries, repeated callbacks, simultaneous editor changes, and interrupted migrations. Audit production call sites for direct SQLite access to `lime.db` before retiring the native implementations.

The first prototype should exercise one complete operation through both bindings. Query a candidate, commit it, request associated phrases, and accept one suggestion. Reopen the store and check the score change. Repeat with a canceled selection and an expired result token. Neither should change learning.

### Desktop regression checks

Use DIME v1.3.728 as the original behavior baseline. Record the exact Windows build, settings, dictionaries, and database copy for each replay. Track intended prediction changes separately. Extend the [integration tests](../src/tests/TSFCoreLogicIntegrationTest.cpp) with the following cases.

| Scenario | Expected result |
|---|---|
| Candidate pages | Contextual preselection uses the first page. Smart selection considers all pages and hides the list until the user presses ↓. |
| Switch language during composition | Test Shift and Ctrl+Space with `天氣` and `天氣ㄊ`. Move the caret into the middle. The next English key produces `天氣a`. |
| Invalid code and Backspace | When error clearing is enabled, clear only the invalid code. Preserve previous text and recalculate the preview. |
| Associated phrase list | Test Shift+/, digits, navigation, and both grid states. Pass application keys through after dismissal. Handle repeated TSF callbacks once. |
| Corrections and privacy | Learn a confirmed correction once. Ignore cancellations, rejected edits, protected fields, and stale callbacks. |
| Buffer limit and document changes | Verify the committed prefix, remaining composition, and caret. Test rejected range changes and Windows game mode. |
| Desktop backup and restore | Back up during typing. Restore to a clean profile. Compare dictionary versions, custom order, learned scores, and predictions. Verify which settings transfer between platforms. |
| Concurrent maintenance | Open two host applications. Hold one connection during restore. Verify safe deferral, retry, cache invalidation, and rejection of stale writes. Test a read-only Windows client. |

Use temporary database copies. Only one implementation may commit text or update learning during comparisons. Report missing fixtures separately from successful tests. Before a Windows rollout, verify Win32, x64, ARM64, and ARM64EC builds and test real applications.

### Decisions still open

- Select the final table layout and synchronization key encoding after testing upgrades on both mobile platforms.
- Set ranking weights and performance targets from baseline measurements. Decide how much historical learning can transfer without distorting frequency estimates.
- Confirm which dictionary assets can ship with macOS. Review the macOS settings, installer, and release process separately.
