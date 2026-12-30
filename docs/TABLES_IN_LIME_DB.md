# The tables of 行列 and 注音 in lime.db

The owner decided on 2026-12-25: "Move them into lime.db, but keep cin as fallback". The branch `jrywu/tables-in-lime-db` has this work.

The rule of the owner: one engine, one model, one `lime.db`, and one learned context for DIME and LIME.

## The answer in short

- Ten `.cin` files are also ten tables of `lime.db`. No code and no place changes.
- `src/rust/src/reader.rs` of lime-core is the one search function for these tables. DIME, the one engine, and LIME use the same file.
- The supplied `.cin` files stay in the installation. DIME reads them if it cannot read a table in `lime.db`. The lists of candidates for a code are the same.
- The reverse lookup of some symbols is different. The file search uses a comparison of Windows, which sees some symbols as equal, for example `Τ` and `τ`. `lime.db` finds only the same symbol, so the new result is more exact.
- A `.cin` file of the user stays a file outside the database and comes first, as for 倉頡 and 大易.
- DIME never changes and never deletes a table file of the user in `%APPDATA%\DIME`.

## The order of the sources

DIME looks for each of the ten tables alone:

1. The file of the user in `%APPDATA%\DIME`, for example `Array.cin` or `Phone.cin`
2. The personal `%APPDATA%\DIME\Private\lime.db`, through a read-only connection
3. The installed `lime.db`, read-only
4. The installed `.cin` file

If a database is missing, damaged, or busy, or if it does not have the table, DIME uses the next source. After an error, DIME waits 2 seconds before it tries this database again. So a locked database does not delay each key.

DIME closes the installed `lime.db` after each read. An open file would make the next upgrade or removal need a restart. With 手動選字, a user can have no personal `lime.db`, so DIME always uses the installed file. Only a program in a sandbox keeps the file open, because it cannot use the personal `lime.db`.

`src/TableDatabase.cpp` reads steps 2 and 3. `CreateSuppliedEngine` in `src/SetupCompositionProcesseorEngine.cpp` connects the steps. The C++ build has no lime-core and starts at step 4.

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

The growth is a measurement with an index on `word`. The final file has no such index, so `installer/lime.db` grows from 25.8 MB to 39.8 MB. The emoji later add 0.5 MB, see [EMOJI_CANDIDATES.md](EMOJI_CANDIDATES.md).

**Columns**

- `array`, `array40`, and `phonetic` have the columns of a LIME table: `code`, `code3r`, `word`, `related`, `score`, `basescore`.
- The other seven tables have `code`, `position`, and `word`.
- `phonetic.code3r` has the code without the tone. The search without a tone uses it.
- `%selkey`, `%endkey`, and `%keyname` go to the rows `selkey`, `endkey`, `imkeys`, and `imkeynames` of the table `im`.
- `im` also has `version`, `source`, and `amount` for each table. The version has a hash of the rows.

**Order**

- DIME lists the rows of each table in the order of `_id`. This is the order of the file.
- LIME sorts by `basescore`, the largest value first, and then by `_id`. Inside a code, this is also the order of the file.
- The order of the other tables is `position`. It starts at 1 for each code.
- All rows of a code are together in all ten files. In `array`, `array40`, and `phonetic`, the rows of different codes alternate in the order of `basescore`.
- A selection of the user moves no row of 行列 or 注音. The search does not read `score`.
- `array40` keeps its 8 repeated rows.
- `array_shortcode` keeps its 5,969 empty places as rows with `⎔`.

<a id="the-scores"></a>**The scores.** The `basescore` of `array`, `array40`, and `phonetic` comes from the language model in `lime.db`. `src/rust/scripts/lime_values.py` has the rule, which is also the rule of `cj`.

- The amount of a character is the sum of the probabilities of all words of the model that contain it. No word is left out.
- The most common character, 的, has 310,665 in `array` and `array40`. The value of another character is 20 plus a part in proportion to its amount.
- In `phonetic`, a character with several readings has a value for each reading.
- A character without an amount in the language model has 0. 0 is the value of 24,652 rows of `array`, 6,790 rows of `array40`, and 84,996 rows of `phonetic`.
- **The order of the rows wins.** If a later row of a code has a higher value than a row before it, these rows get a common value. So a list for one complete code does not change.
- LIME has no file of 行列40. Its values have the same rule, so all tables have one scale.

The scores are for LIME, which joins the characters of several codes in one list and sorts them by the score. DIME does not use them: its lists keep the order of the table. The test `ScoresChangeNoList` and `scripts/test_table_scores.py` check this.

**The test.** `scripts/add_input_tables.py` reads the finished database again. For each code of each file, it compares the words and their order with the `.cin` file. One difference stops the script. `scripts/compare_table_lists.py` compares the lists of DIME before and after this work.

**Files without a table**

- `TCSC.cin` is the fallback of the 繁簡 table in lime-core. The table is in the code, so no table of `lime.db` is necessary. `scripts/build_tcsc_table.py` makes the file and compares it with lime-core. A `TCSC.cin` of the user that differs from all supplied versions has priority.
- `TCFreq.cin` is the fallback of the scores for `*` and `?`. `scripts/build_tcfreq_table.py` makes the file from the language model. DIME reads it if it cannot read the installed `lime.db`. The source of the earlier file was unknown. For `*` and `?`, lime-core calculates the order from `ngram`: for each character, the sum of `10^basescore` of all words that contain the character. `lime_scores_order` gives the order of a list, so LIME macOS can use the same function. [WILDCARD_ORDER_COMPARISON.md](WILDCARD_ORDER_COMPARISON.md) compares the present order with the order of the earlier file. A `TCFreq.cin` of the user that differs from all supplied versions stays in use.
- `Generic.cin`, `Phrase.cin`, and the files of 自建詞庫 belong to the user. They stay files. 自建 can also use another input table in the personal `lime.db`, see [section 6](#6-自建-with-a-table-of-limedb).

**License.** `array_phrase` serves only 行列. No import and no search may use it for `ngram`, `related`, the next words, or another input method. `lime.db` and the notices name gontera/array30 and gontera/array40.

The `.cin` files stay in the repository and in the installer.

## 2. The search

`reader::rows` gets a list of tables, the type of the search, and the text. It gives the code, the word, the place, and the scores of each row.

| Search in DIME | Search of lime-core |
|---|---|
| Exact code, 特別碼, 簡碼 with its empty places, 行列詞庫, 注音標點 | `Exact` |
| `*` and `?` | `Pattern`, in the order of the table |
| Reverse lookup, 特別碼 of a character | `Word` |

- All searches use the order of `_id`, which is the order of the file. The scores and the selections of the user move no row. For `*` and `?`, DIME then sorts the characters with the language model.
- `state` tells if a table has all its rows. A table of another supplier, such as the 行列 table of a LIME backup, does not count.
- The filters stay in C++: the characters of 字集查詢範圍, and the smaller set for 打滿四碼自動上字. `CMemoryFile` and `CPhoneticFile` have one function for each filter. The database and the files use the same function.
- The rules around the list stay in C++: 自建詞優先, the removal of repeated words, the options for 特別碼, and the hints.
- `ReadingShare` for 智慧選字 calculates the share of a reading from the place of the word in each code. It reads all rows in the order of `_id`, because the rows of a code must be together.

**No index on `word`.** A reverse lookup without an index needs 1.5 ms in `array` and 7.2 ms in `phonetic` on the development PC.

## 3. The files of the user, the upgrade, and the backup

**An own file replaces only its own table.** An own `Array-Ext-B.cin` replaces `array_ext_b`, and the other tables still come from `lime.db`.

**A copy of a supplied file is not an own file.** DIME before this work copied the 行列 files to `%APPDATA%\DIME`. `src/DIMESettings/SuppliedTables.h` has the SHA-256 of all supplied versions. DIME does not read a file with such a value, and it does not delete the file. DIME copies no 行列 file now.

**The installed 行列 files are in the folder `Tables`.** DIME 1.3.x copies an installed `Array*.cin` over the own file of the user if the installed file is newer. It saves no copy. A program can keep the old DLL open after the upgrade. This old code looks for the files directly in `%ProgramFiles%\DIME`. There it finds nothing to copy, so the own file is safe. The two 注音 files keep their place, because no version copies them.

This occurs in practice. In a test VM, Explorer, SearchHost, and Edge WebView kept the DLL of 1.3.644. After the upgrade to 2.0.940, which has the files directly in `%ProgramFiles%\DIME`, this old code replaced an own `Array.cin` before the new DLL could save it. With the folder `Tables`, the file did not change.

**A program with the old DLL after the upgrade.** The old code uses the copies in `%APPDATA%\DIME`. 行列 and 注音 then give the same texts as before the upgrade. The copies are missing if the user did not use the method before the upgrade. 行列 then uses the table of Windows and gives only a part of the texts, and 注音 gives no Chinese text. Start the program again to correct this. The program does not stop with an error.

**The upgrade.** The renewal of lime-core adds the rows to the personal `lime.db` in short transactions, as for `cj`. Until a table is complete, DIME reads it from the installed `lime.db`.

**A restored LIME backup** can have rows of LIME in `array` and `phonetic`. The renewal keeps them under the names `lime_array` and `lime_phonetic`, as `lime_cj`. It keeps `array_shortcode` and `array_special` of a package as `lime_array_shortcode` and `lime_array_special`.

**The backup** does not contain the supplied tables. It contains the own `.cin` files, the settings, and the learned data.

## 4. The size

| Content | Before | After |
|---|---:|---:|
| `lime.db` | 25.8 MB | 40.3 MB, with 0.5 MB for the emoji |
| Each MSI file | | about 4.9 MB more |

The size of the installed `.cin` files does not change. DIME no longer makes copies of the 行列 files in `%APPDATA%\DIME`. They have up to 5.1 MB.

## 5. The time and the memory

`scripts/test_table_upgrade_vm.ps1` types with real keys in a VM. The table compares 2.0.940 with this work.

| Measurement | 2.0.940 | This work |
|---|---:|---:|
| Median time of a key, 手動選字, 行列 | 7.4 ms | 8.5 ms |
| Median time of a key, 手動選字, 注音 | 9.6 ms | 10.2 ms |
| Median time of a key, 智慧選字, 行列 | 9.4 ms | 8.6 ms |
| Median time of a key, 智慧選字, 注音 | 6.1 ms | 6.2 ms |
| Start of DIME and first key, 手動選字, 行列 | 17 ms | 19 ms |
| Start of DIME and first key, 手動選字, 注音 | 21 ms | 22 ms |
| Start of DIME and first key, 智慧選字, 注音 | 34 ms | 68 ms |
| Memory of the test program after all inputs | 53 to 54 MB | 50 to 51 MB |

- 手動選字: the user of this test has no personal `lime.db`. DIME opens the installed `lime.db` for each read. This adds about 1 ms to a key.
- 智慧選字: all 96 sentences are the same in both versions.
- With 智慧選字, 注音 reads all rows of its table one time at the start, because it needs the share of each reading. This adds about 34 ms to the start. It adds no time to a key.

## 6. 自建 with a table of lime.db

The user can select an input table with rows in `lime.db` for 自建. The setting is 使用的碼表, or `GenericTable` in `GenericConfig.ini` and in `--set`. The default is the own `Generic.cin`.

**The list.** `lime_model_tables` gives the tables with rows of the personal database, and then the tables that only the installed database has (`CTableDatabase::InputTables`). 大易, 行列, 行列40, 注音 and 倉頡 have their own input method, so their tables are not in the list. The installed `lime.db` has no other table with rows. So the list has more than `Generic.cin` only after the restore or the merge of a LIME backup.

**The label** is the value `name` in `im`. Without it, the label is the name in `src/DIMESettings/InputTableNames.h`, and else the name of the table. Two equal labels get the name of the table in parentheses.

**The keys.** `selkey`, `endkey`, `imkeys` and `imkeynames` come from `im`. A key without a name has the name of 倉頡 in the tables `cj4`, `cj5`, `scj` and `ecj`. In other tables, it shows itself. A key that is only in the codes is valid too. `*` and `?` stay wildcards.

**The order** of each list is the order of the rows (`_id`), also for `*`, `?` and the live list. `basescore`, `score` and the selections move no row. Only an own `TCFreq.cin` of the user sorts a list with a wildcard, as for 倉頡.

**The learning.** DIME gives each selection to lime-core with the context `^#code/keys`. The code is the name of the input method, for example `cj5`. lime-core adds one to the row `@#cj5/keys` in `ngram`. 智慧選字 uses the prefix `#cj5/`. Its correction of one character is in the row `@#cj5/keys #cj5/`, so the row of the list keeps the number of each character. 行列40 has the same two rows with `#array40/`. Earlier versions wrote the correction to the row of the list. DIME reads such a row as a correction while the new row has no uses. The table `custom` uses `#g/`, as in LIME.

**A missing table.** If the table is not there, or DIME cannot read it, 自建 uses the own `Generic.cin` and shows one message. DIME looks for the table again at the next use, after two seconds at the earliest. While the table is in use and the database is busy, DIME keeps the table.

**Limits.** An app container cannot read the personal `lime.db`, so 自建 uses `Generic.cin` there, with a message. 組字區最大長度 has the maximum 20. DIME raises the value to the longest code when the user selects a table, and never makes it smaller.
