# Content of `installer/lime.db`

`installer/lime.db` is the database that the DIME installer supplies. DIME and LIME use the same format. A new user gets a copy of this file. An earlier personal database gets the missing tables from it.

The language model is not final. Make this file again when an input changes. See [Make the file again](#make-the-file-again).

## Format

| Value | Number |
|---|---|
| `user_version` | 105, the version of the LIME tables |
| `ngram_schema` in `metadata` | 3, the version of `ngram` |
| `ngram_data` in `metadata` | 3, the version of the supplied model rows |
| `related_rows` in `metadata` | 93396, the number of supplied rows in `related` |

DIME needs the first two values to accept the file.

## Content, sources, and licenses

| Table | Rows | Source | License |
|---|---:|---|---|
| `ngram` | 603,881 | The language model of DIME. [Phrase-LICENSE.txt](../installer/Phrase-LICENSE.txt) lists each source. | CC BY 4.0. The sources keep their own licenses. |
| `related` | 93,396 | Pairs that lime-core calculates from this language model. No row comes from the old `related` table of LIME. | CC BY 4.0, the same as the model |
| `cj` | 119,089 | [Cangjie3-Plus](https://github.com/Arthurmcarthur/Cangjie3-Plus) at `41ff4f3`. Some codes come from [libcangjie](https://gitlab.freedesktop.org/cangjie/libcangjie) 1.4.0, [Cangjie5](https://github.com/Jackchows/Cangjie5) at `c9b64e7`, [Unihan](https://www.unicode.org/Public/18.0.0/ucd/Unihan.zip) 18.0.0, and [CNS11643中文標準交換碼全字庫](https://data.gov.tw/dataset/5961) 20260805 (16 codes). 115 more codes come from the old table `cj_CJK.lime` of [LIME](https://github.com/lime-ime/limeime). [CANGJIE_COMMON_TABLE.md](CANGJIE_COMMON_TABLE.md) has the details. | MIT. The table of libcangjie is in the public domain. The codes of Unihan have the Unicode License V3. The codes of CNS11643 have the [政府資料開放授權條款第1版](https://data.gov.tw/license). The old table of LIME has no license text. The `basescore` values are CC BY 4.0, the same as the model. |
| `array` | 32,851 | 行列30: `installer/Array.cin` | See the [table of licenses in README.md](../README.md). |
| `array40` | 14,738 | 行列40: `installer/Array40.cin` | See the [table of licenses in README.md](../README.md). |
| `phonetic` | 97,925 | 注音: `installer/bpmf-ext.cin` | See the [table of licenses in README.md](../README.md). |
| `array_ext_b` | 49,417 | 行列30, Unicode Ext. B: `installer/Array-Ext-B.cin` | See the [table of licenses in README.md](../README.md). |
| `array_ext_cd` | 4,985 | 行列30, Unicode Ext. C and D: `installer/Array-Ext-CD.cin` | See the [table of licenses in README.md](../README.md). |
| `array_ext_ej` | 29,948 | 行列30, Unicode Ext. E to J: `installer/Array-Ext-EF.cin` | See the [table of licenses in README.md](../README.md). |
| `array_shortcode` | 9,300 | 行列30 簡碼: `installer/Array-shortcode.cin` | See the [table of licenses in README.md](../README.md). |
| `array_special` | 394 | 行列30 特別碼: `installer/Array-special.cin` | See the [table of licenses in README.md](../README.md). |
| `array_phrase` | 60,368 | 行列30 詞庫: `installer/Array-Phrase.cin`. Only a 行列 input method can use this table. | See the [table of licenses in README.md](../README.md). |
| `phonetic_symbol` | 1,141 | 注音標點: `installer/bpmf-punctuations.cin` | See the [table of licenses in README.md](../README.md). |
| `im` | 61 | The name, the version, the number of rows, and the key names of the input tables | The same as the table |
| `emoji_data` | 1,914 | The emoji with their names and tags: `src/rust/txt/emoji_rows.txt`, from Unicode 17.0 and emojibase-data 17.0.0. `emoji_fts` has the search index of these rows. | `installer/Emoji-LICENSE.txt` |
| `keyboard` | 22 | `Database/lime.db` of [LIME](https://github.com/lime-ime/limeime): the names and the settings of its keyboards | GPL v3. The installer supplies the text of this license as [GPL-3.0.txt](../installer/GPL-3.0.txt). |
| `metadata`, `android_metadata` | 4, 1 | Version numbers and the locale | None necessary |

These data sets help to select the codes and the order of `cj`:

- The list of characters in CNS11643 of 數位發展部 (Open Government Data License, version 1.0)
- `IDS.TXT` of BabelStone (free use)
- `phrase.occ` of McBopomofo (MIT)

lime-core calculates the `basescore` values of `cj` from the language model of DIME (CC BY 4.0). The values follow the supplied order in each code.

The last rows of `cj` come from `Tables/cangjie-more-codes.tsv`. They have codes and symbols that LIME has and the other sources of `cj` do not give. Their `basescore` is -1. This value is the sign of an added row, and it keeps them behind the other candidates. [CANGJIE_COMMON_TABLE.md](CANGJIE_COMMON_TABLE.md) explains the selection.

All other tables are empty. The empty tables let DIME keep the data of a LIME user.

The tables of 行列 and 注音 have the rows of the `.cin` files in `installer`, in the same order. `array`, `array40`, and `phonetic` have the columns of LIME. The other seven tables have the place of each row in the column `position`. [TABLES_IN_LIME_DB.md](TABLES_IN_LIME_DB.md) describes the tables. The installer also supplies the `.cin` files. DIME reads them only if it cannot read `lime.db`.

`scripts/add_input_tables.py` calculates the `basescore` of `array`, `array40`, and `phonetic` from the language model, with the rule of `cj`. LIME sorts by these values, and DIME uses the order of `_id`. [TABLES_IN_LIME_DB.md](TABLES_IN_LIME_DB.md#the-scores) has the rule.

The file has no row of the Windows Dayi table (大易). DIME reads that table from the Windows file on the PC of the user. The seed script stops if a table without a known source has rows. The test `InstalledDatabaseHasTheCommonTables` also checks this rule.

DIME uses `ngram` for 智慧選字 and `cj` for the 倉頡 input method. It keeps the other rows for LIME.

The column `basescore` of `cj` holds the supplied order. The column `score` holds the selection counts of LIME. DIME keeps these counts and does not use them for the order. The seed has no such counts. DIME copies `cj` into an older personal database that does not have this table.

If a personal database already has `cj`, DIME compares the `version` of `cj` in the table `im` with the version in the installed file. If the versions are different, DIME takes the new `basescore` values and the new pairs. It keeps the selections of the user. It removes an old pair only if the new file does not have this pair and the user did not select it. This step does not depend on `ngram_data`. Each supplied row gets the place (`_id`) that it has in the installed file, so characters with the same code keep the supplied order. The pairs of the user come after them.

DIME does this only for a table that DIME supplied. The version of such a table starts with `lime-core-cj-`, and it does not end with `-lime`, the mark of the download files of LIME. Any other `cj` stays as it is. The tables `cj5`, `lime_cj`, and `lime_cj5` also stay as they are.

## Make the file again

1. Get the Rust core and its branches:

   ```powershell
   git submodule update --init
   git -C src/rust fetch origin
   ```

2. Make the file. This one command also changes the numbers and the SHA-256 values in this document. Give the language model, the `lime.db` of LIME, and `cj.tsv`:

   ```powershell
   python scripts/build_lime_db.py --model <model.db> --keyboards <limeime>\Database\lime.db --cj <cj.tsv>
   ```

   If only a `.cin` file of 行列 or 注音 changed, this command is sufficient. After `build_lime_db.py`, this command is also necessary, because it adds the tables of 行列 and 注音 with their scores. It compares each code with the `.cin` files, and it writes `Tables/array-common-table.tsv` and `Tables/phonetic-common-table.tsv` for LIME:

   ```powershell
   python scripts/add_input_tables.py
   ```

3. Read the output. It has the SHA-256 value of each input and the number of rows in each table.
4. If the sources of the model changed, change the notices in `installer/Phrase-LICENSE.txt`.
5. Run `python scripts/build_tcfreq_table.py`, and commit `installer/TCFreq.cin`. Then run `python scripts/list_supplied_table_hashes.py`, and build the programs again. The programs contain a list of all supplied tables, and `TCFreq.cin` changes with the model.
6. Run the tests again. See [Tests after a new language model](#tests-after-a-new-language-model).

`cj.tsv` comes from `scripts/pack_lime_tables.py` of lime-core. That script needs the present table packages of LIME, so this repository cannot make the file. `data/README.md` of lime-core explains the values. The seed script puts the rows of `Tables/cangjie-more-codes.tsv` behind the rows of `cj.tsv`. It adds the start of the SHA-256 value of all these rows to the `version` of `cj`. After a change of these rows, run `python scripts/test_cangjie_codes.py`.

`--tables <commit>` selects the commit of lime-core with the scripts for `cj` and `related`. A release with different model rows needs a larger `--ngram-data`. Give the last released file with `--previous`. The script then checks this number.

The present number is 3. The test versions of DIME 2.0 with the number 1 had a filter for names of persons in the model. The test versions with the number 2 had a filter for contact lines and a filter for names of events and offices. The larger number gives the new rows to a profile that already has the number 1 or 2. The learning of the user stays.

## Tests after a new language model

The programs read `lime.db` from the installation folder, so you do not need to build them again for a new `lime.db`. A new `TCFreq.cin` needs a new build, see step 5 above. The tests of the settings window, the MSI actions, and the other parts of the program do not use the model.

Run these tests in a test VM. The groups in one row can run at the same time.

| Group | Command | Reason |
|---|---|---|
| DIME tests that read the model, both cores, x64 and Win32 | `vstest.console.exe DIMETests.dll "/TestCaseFilter:FullyQualifiedName~CommonDatabaseTest\|FullyQualifiedName~DayiTwoCode\|Name~Smart"` | Selection, learning, and the content of the file |
| Upgrade and backup | `test_common_database.py --only upgrade table lime-table restore trip states`, `test_backup_commands.py` | The candidates before and after, and the exchange with LIME |
| Replacement of the old model | `test_common_database.py --only renew --old-seed <released lime.db>` | The new rows and the data of the user |
| Comparison of the cores | `test_rust_model.ps1` | Equal rows and equal selections in C++ and Rust |
| Times, alone | `test_common_database.py --only measure --old-seed <released lime.db>` | The number of rows changes the time |
| Real keys, alone | `Test-RenewalTyping.ps1` | The text of the test sentences and the replacement during typing |

The present file has these inputs:

| Input | Value |
|---|---|
| Language model | `lime-fewer-filters.db`, SHA-256 `a91f1251e6493da0c470169b7c7cce919c6cd9ec5b9e3e472fa0bbcdfb13af6a` |
| Scripts and data for `cj` and `related` | lime-core `5d77eb5` |
| `cj.tsv` | SHA-256 `42b3d3770f02545849de8e04c32cbcbe5fadf7b74889c03c8b4701bc8f1e86ed` |
| `cangjie-more-codes.tsv` | SHA-256 `64eb6f6e18af0770a0c2261e183cfa1f4cc1c780451207023fbbdd7afab8244f` |
| `related.tsv` | SHA-256 `9db2494cfccb2ae1d724f8664dc85505ad1c84dbf713bbf0fa78e460172301e0` |
| `lime.db` of LIME | SHA-256 `282b19096a705d3f82e9b5b96a0e968e33e0b6bdf6a3ef705cd46e931baa41f5` |
| Result | SHA-256 `dbfd8708bb7bb1df1f30e103cfd2b00061c5b31344a0bc336df3a1807f82a307` |
