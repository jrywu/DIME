# Design: the tables of DIME in lime.db

State on 2026-12-25: a design. No code exists. The owner decides if this work comes before or after the release of DIME 2.0.

The rule of the owner: one engine, one model, one `lime.db`, and one learned context for DIME and LIME.

Sources: `docs/DESIGN_MACOS_DESKTOP.md` and `docs/DESIGN_ONE_DATABASE.md` of lime-core (branch `jrywu/macos-plan`), and the code of DIME on this branch. `docs/DESIGN_ONE_ENGINE.md` of the branch `jrywu/one-engine` did not exist at this time. Compare section 2 with it before the work starts.

## The answer in short

- Ten `.cin` files go into ten tables of `lime.db`. No code and no place changes.
- lime-core gets one new search function for these tables. DIME then stops its own search in the supplied tables.
- A `.cin` file of the user stays a file outside the database and comes first, as for 倉頡 and 大易.
- Each MSI file grows by about 3.7 MB. The personal `lime.db` grows by about 15 MB.
- lime-core plans the tables for `v0.8.0` and the search for `v0.9.0`. Both do not exist now.
- **Recommendation: release 2.0 first. Do this work in the version after it.**

## 1. The files and the tables

| File | Table | Rows | Codes | Growth of `lime.db` |
|---|---|---:|---:|---:|
| `Array.cin` | `array` | 32,851 | 29,495 | 1.18 MB |
| `Array-Ext-B.cin` | `array_ext_b` | 49,417 | 38,811 | 2.50 MB |
| `Array-Ext-CD.cin` | `array_ext_cd` | 4,985 | 4,845 | 0.25 MB |
| `Array-Ext-EF.cin` (content: E to J) | `array_ext_ej` | 29,948 | 25,920 | 1.48 MB |
| `Array40.cin` | `array40` | 14,738 | 13,458 | 0.52 MB |
| `Array-shortcode.cin` | `array_shortcode` | 9,300 | 930 | 0.41 MB |
| `Array-special.cin` | `array_special` | 394 | 394 | 0.04 MB |
| `Array-Phrase.cin` | `array_phrase` | 60,368 | 51,848 | 3.46 MB |
| `bpmf-ext.cin` | `phonetic` | 97,925 | 1,541 | 5.05 MB |
| `bpmf-punctuations.cin` | `phonetic_symbol` | 1,141 | 6 | 0.07 MB |

We measured the growth in a copy of `installer/lime.db`. The file grows from 25.8 MB to 40.8 MB.

**Columns**

- `array`, `array40`, and `phonetic` have the columns of a LIME table: `code`, `code3r`, `word`, `related`, `score`, `basescore`.
- The other seven tables have `code`, `position`, and `word`.
- `phonetic.code3r` has the code without the tone. The search without a tone uses it.
- `%selkey`, `%endkey`, and `%keyname` go to the rows `selkey`, `endkey`, `imkeys`, and `imkeynames` of the table `im`.
- `im` also has `version`, `source`, and `amount` for each table. The version has a hash of the rows.

**Order**

- The order of a LIME table is `basescore`, the largest value first, and then `_id`. The seed script gives the first row of a file the largest `basescore`.
- The order of the other tables is `position`. It starts at 1 for each code.
- All rows of a code are together in all ten files. So `_id` also gives the order of the file.
- A selection of the user moves no row of 行列 or 注音. The search does not read `score`.
- `array40` keeps its 8 repeated rows.
- `array_shortcode` keeps its 5,969 empty places as rows with `⎔`.

**The test.** The seed script reads the finished database again. For each code of each file, it compares the words and their order with the `.cin` file. One difference stops the script. A test in DIMETests repeats this comparison with the search function.

**Files without a table**

- `TCSC.cin`: the 繁簡 data is in the code of lime-core. This branch uses it already. No table is necessary.
- `TCFreq.cin`: its source and its license are unknown. It gets no table. An order from `ngram` replaces it: for each character, the sum of `10^basescore` of all words that contain the character. The comparison exists: `txt/character-counts-report.md` on the branch `jrywu/character-counts`. This order is a little better than `TCFreq.cin` in all four input methods. The base score of the character alone is worse, so do not use it. 85 to 94 percent of the first ten characters stay the same.
- `Generic.cin`, `Phrase.cin`, and the files of 自建詞庫 belong to the user. They stay files.

**License.** `array_phrase` serves only 行列. No import and no search may use it for `ngram`, `related`, the next words, or another input method. A test in lime-core checks this. `lime.db` and the notices name gontera/array30 and gontera/array40.

The `.cin` files stay in the repository. The seed script and the tests read them. The installer no longer has them.

## 2. The search

**What goes away in the Rust build, for the supplied tables**

| Search in DIME today | Function of lime-core |
|---|---|
| Exact code: `CollectWord` | New: exact |
| `*` and `?`: `CollectWordForWildcard` | New: pattern, with the sums from `ngram` |
| Reverse lookup: `CollectWordFromConvertedString` | New: word |
| 字集查詢範圍: the engines for Extensions B, CD, and EF, one after the other | New: the same functions with a list of tables |
| Big5 filter: `CMemoryFile` and its `-Big5.cin` files | New: filter for the characters |
| 特別碼: `CollectWordFromArraySpeicalCode`, `GetArraySpeicalCodeFromConvertedText` | New: exact and word in `array_special` |
| 簡碼 with the empty places | New: exact in `array_shortcode`. The result has the place. |
| 行列詞庫 with the key `'` | New: exact in `array_phrase` |
| 注音: `CPhoneticFile` with its filter for 字集查詢範圍 | New: filter for the characters |
| 注音 without a tone | New: search in `code3r` |
| 注音標點, also with the additional `e` for 倚天 | New: exact in `phonetic_symbol` |
| 智慧選字: `ReadingShare` | New: the share of a reading in `phonetic` |

One function answers these rows. The plan for one engine also has one reader for all input tables, so only one function is written. DIME needs these points:

1. Input: a list of tables in their order, the type of the search, a filter for the characters, and the text.
2. Types: exact, exact without the tone (`code3r`), codes (a pattern in the order of the codes), pattern (a pattern in the order of the sums), and word (all codes of a word).
3. Each result has the code, the word, the place, and the number of its table. An empty place of 簡碼 is a result.
4. The order of a table is `basescore`, the largest value first, and then `_id`. Tables with `position` use it. Only `cj` and `cj5` put the selected rows first, and only for a list. 智慧選字 always gets the order of the table.
5. The result tells three states: complete, table missing or not finished, and database busy. DIME then reads the installed `lime.db`.
6. The same reader works with a read-only connection.
7. The names of tables come from a fixed list. `array_phrase` is only available with its own type.

The present readers do not fit. `Mapping` in `src/table.rs` serves 連打: it reads `score` first in each table, and it has only exact searches. `lime_model_cj_rows` has the types, but only for `cj`.

**What stays in C++**

- The parser and the search for `.cin` and TTS files. The files of the user need them.
- The rules around the list: 自建詞優先, removal of repeated words, the options for 特別碼, and the hints. They move later with the desktop session of `v0.9.0`.
- The C++ build, as long as the tests need it as the reference. It reads the `.cin` files.

**What lime-core lacks now**

1. The names and the columns of eight tables. `EXTRA` knows only `array_shortcode` and an old form of `array_special`.
2. The function above. Today lime-core searches only `cj` and `dayi` for DIME, and all tables only inside 連打.
3. The filters of DIME. The Big5 filter of DIME asks Windows for code page 950 and for the type of a symbol. The 四碼 mode has its own, smaller set. lime-core needs both as fixed data, because macOS has no such function. A test must compare each character.
4. A general renewal of supplied tables, and `removed_tables`. Today only `cj` has a renewal.
5. The order of a wildcard list by the sums from `ngram`. The query needed 0.12 to 0.14 s in Python for all words, so one calculation for each process is enough. It must not delay a key.
6. The share of a reading.

**Two indexes.** A reverse lookup without an index on `word` needs 1.5 ms in `array` and 7.2 ms in `phonetic`. An index makes the file larger. Decide this after a measurement with the hint for the codes.

## 3. The files of the user, the upgrade, and the backup

**A `.cin` file of the user**

- It stays in `%APPDATA%\DIME` and comes first. DIME searches it with the present C++ code.
- It replaces only its own table. An own `Array-Ext-B.cin` replaces `array_ext_b`, and the other tables still come from `lime.db`.
- An import into `lime.db` is possible later. It needs a second set of names, because a supplied table and an own table must not mix. We do not recommend it for the first version.

**The difficulty: DIME copied its own files to the same place.** Today DIME copies the 行列 files to `%APPDATA%\DIME`. A supplied copy and an own file have the same name. If DIME reads each file there first, no user of 行列 gets the tables of `lime.db`.

- `src/DIMESettings/SuppliedTables.h` has the SHA-256 of all supplied versions. With it, DIME knows a supplied copy.
- On the first start, DIME deletes each copy with a known hash. Each other file is an own file and stays.
- An app container cannot delete a file. There, DIME compares the hash and ignores the copy.
- An earlier version of DIME copies the files again if they are missing. So a return to 2.0 works.
- 注音 has no copy. `Phone.cin` is a file of the user, or the old table that DIME knows already.

**A defect of today.** If an installed 行列 file is newer than the own file, DIME overwrites the own file without a copy. This is true for 1.3.x. The final build of 2.0 corrects it. In the new design DIME never writes to an own file.

**Upgrade from 1.3.x.** The user has no `lime.db`. DIME copies the installed file, as 2.0 does. The learned phrases go into it as today.

**Upgrade from 2.0.** The personal `lime.db` has the tables `array` and `phonetic` without rows. The renewal of lime-core adds the rows in short transactions, as for `cj`. Until a table is complete, DIME reads this table from the installed `lime.db`.

- One case needs care. A user of 2.0 can restore a LIME backup. Then `array` and `phonetic` have the rows of LIME. The renewal must not delete them, and DIME must not use them as its own table. They get the names `lime_array` and `lime_phonetic`, as `lime_cj` today. The two apps can drop these names together later.

**A missing, damaged, or busy `lime.db`**

- DIME reads the supplied tables from the installed `lime.db`, read-only. This is the present rule for 倉頡. The user can type, but DIME learns nothing.
- If the installed file is also damaged, 行列 can use the table of Windows, as today. 注音 has no table then. The user must repair the installation. The settings show this state.
- This is a real change. Today a damaged `lime.db` does not stop 行列 or 注音.

**Backup.** A package does not contain the supplied tables. It contains the own `.cin` files, the settings, and the learned data, as today. 2.0 already leaves out a supplied `.cin` when it makes a package. The restore must do the same check, because an older package can have such a file. A package for a phone has none of the desktop tables.

## 4. The steps

S is less than about 200 lines of code, M is about 200 to 800 lines. The numbers are estimates and do not include the tests.

| Step | Work | Where | Size |
|---:|---|---|---|
| 1 | Write the lists of today to a file: each code of each table, each 字集查詢範圍, and a fixed set of patterns and words. This is the reference for all later steps. | DIME | S |
| 2 | Names, columns, merge, general renewal, `removed_tables` | lime-core `v0.8.0` | M |
| 3 | The seed script fills the ten tables and compares each code | DIME | S |
| 4 | The search function, the filters, and their tests | lime-core `v0.9.0` | M |
| 5 | The small tables: 注音標點, 特別碼, 簡碼, 行列詞庫 | DIME | S |
| 6 | 行列30, the extensions, 行列40, the Big5 filter, the 四碼 mode | DIME | M |
| 7 | 注音 with 字集查詢範圍, the search without a tone, and the share of a reading | Both | M |
| 8 | Own files: known copies, load buttons, `DIMESettings` commands, backup, text of the settings | DIME | M |
| 9 | Upgrade from 1.3.x and 2.0, LIME rows in `array` and `phonetic`, damaged files, app containers | Both | M |
| 10 | Remove the `.cin` files from both WiX files, the NSIS file, and their tests | DIME | S |
| 11 | The sums from `ngram` instead of `TCFreq.cin` | Both | S |

- Steps 5, 6, and 7 can each go into a build alone. The `.cin` files stay in the installer until step 10.
- Steps 5 to 7 change no list. Each difference from step 1 is a defect. Only step 11 changes an order.
- Steps 2 and 4 are the work of other people, and most of the time depends on them.

**The size of the installer.** We compressed the files with LZX, the method of the MSI files.

| Content | Now | After |
|---|---:|---:|
| `lime.db`, compressed | 8.38 MB | 13.31 MB |
| The ten `.cin` files, compressed | 1.28 MB | 0 |
| `DIME-64bit.msi` (the file in the repository has 11.87 MB) | 11.9 MB | about 15.5 MB |
| The bundle with both MSI files | | about 7.3 MB more |
| `Program Files\DIME` | | about 7.6 MB more |
| `%LOCALAPPDATA%\DIME\lime.db` | 25.8 MB | 40.8 MB |

The copies of the 行列 files in `%APPDATA%\DIME` go away. They have up to 5.1 MB.

**The time until the first key**

- We have no measurement for 行列 and 注音 in DIME. Do it before step 5 starts.
- 大易 already made the same change. The first key with one code went from 31.7 ms to 0.92 ms on this PC (`docs/LIME_CORE.md`, medians).
- A test with Python and SQLite on a warm file gave these times on this PC:

| Search | `array` | `phonetic` | `array_ext_b` |
|---|---:|---:|---:|
| Exact, median / longest | 0.04 / 0.3 ms | 0.09 / 1.0 ms | 0.04 / 0.5 ms |
| One key and `*`, median / longest | 0.8 / 1.6 ms | 2.9 / 6.0 ms | 1.0 / 2.3 ms |
| `*` and one key, median / longest | 2.9 / 6.2 ms | 18 / 26 ms | 27 / 32 ms |

- A `*` at the start reads the complete table. With Extensions A to J, this can need about 50 ms. This is an estimate from the row counts. Compare it with the present search in the files.
- To insert all rows in one transaction for each table needed about 2 s. The upgrade uses short transactions and is slower. It runs in the background. In the upgrade with `cj`, a key needed 1.5 ms (median) and 34 ms at most.
- Each program no longer keeps the 行列 files in its own memory. All programs share the pages of the database file.

## 5. If this goes into 2.0 now

The risks, in their order:

1. **The base does not exist.** Eight table names, the general renewal, the search function, and the filters are only a plan for lime-core `v0.8.0` and `v0.9.0`. DIME 2.0 would wait for two versions of lime-core.
2. **The two most important input methods change at the same time.** 行列 has many options that work together. An error in one combination gives a wrong list or a wrong character.
3. **All tests start again.** 2.0 is in its last tests. The typing tests, the upgrade tests, and the installer tests for three platforms must run again.
4. **One file carries everything.** Today a problem with `lime.db` affects learning, 倉頡, and 大易. Then it can stop 行列 and 注音 too. The read-only installed file reduces this risk, but this path needs its own tests with a lock, an app container, and a full disk.
5. **The own files of users.** An error in the check of the copies can hide or delete the table of a user. This is the only step that deletes a file.
6. **The time is not measured** for 行列 and 注音, for a cold disk, and for a `*` at the start.

What 2.0 would win: the user has one upgrade and not two, and `%APPDATA%` gets no new copies.

What it costs to wait: little. 2.0 already has version 105 with the empty tables, so the format does not change later. The upgrade from 2.0 uses the same renewal as `cj`. The case with LIME rows in `array` and `phonetic` is the only additional work.

**Recommendation.** Release 2.0 with the `.cin` files. Do steps 1 to 11 in the version after it. If the owner wants the rule of one database in 2.0, wait for `v0.8.0` and `v0.9.0`, and plan a new complete test of 2.0. A half change, with some tables in the database and the others in files, is possible after each step. It is safe, but it does not fulfil the rule.

## Answers and the open question

The coordinator gave these answers for the plan. The owner can change them.

- An own `.cin` file stays outside the database and comes first.
- DIME deletes a copy in `%APPDATA%\DIME` only if its SHA-256 is that of a supplied version.
- The C++ build stays only as long as the tests need it, because the rule is one engine.
- 15 MB more for each user is acceptable. The coordinator tells the owner.
- The sums from `ngram` replace `TCFreq.cin`. If the user has a `TCFreq.cin` with a different SHA-256 from all supplied versions, DIME keeps reading it.
- The common reader has an option for each table: selected rows first, or the order of the table. 行列 and 注音 use the order of the table.
- DIME 2.0 keeps a copy of an own 行列 file before it overwrites it. The release worker of 2.0 makes this correction. This branch gets it from the branch of 2.0.

**Open for the owner:** this work before or after the release of 2.0. We recommend after.
