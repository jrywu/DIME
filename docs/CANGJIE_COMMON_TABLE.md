# More codes for the common 倉頡三代 table

LIME sent a list of 1,412 pairs of code and character. LIME has these pairs in its 倉頡三代 table, and the first table `cj` for DIME 2.0 did not have them. This document explains which pairs the common table takes, and how a search uses them. DIME 2.0, LIME 7, and LIME for macOS use the same table. In this document, "the earlier table" is the table `cj` before this work, with 117,944 rows.

`Tables/cangjie-more-codes.tsv` has the selected pairs with the source of each pair. `scripts/build_lime_db.py` puts them behind all other rows of `cj`.

The file also has two codes that are not in the list of LIME: `viyuz` for 𢇖 and `yzylm` for 𣥒. They come from Cangjie3-Plus. A rule of the build left out codes with the letter z until 2026-12-26, so the earlier tables did not have them. The two codes are at the end of the file, so no other row moves.

## Result

| Group | Pairs |
|---|---:|
| Pairs in the list of LIME | 1,412 |
| **Selected from the list** | **1,143** |
| - from a source with a free license | 1,028 |
| - from the old table of LIME, without a license text | 115 |
| Left out: only in the edition 94.2 of CNS11643 | 269 |
| Two more codes with z from Cangjie3-Plus | 2 |
| **Added rows in `cj`** | **1,145** |

The section [The removed codes](#the-removed-codes-of-cns11643-edition-942) explains the 269 pairs. A bad effect in a list is no reason to leave a pair out. The rules below prevent such an effect in the code that searches.

## Rule 1: the added rows

**The sign.** An added row has the `basescore` -1. The present table has no value below 0. The value 0 is not a sign, because 106,425 present rows also have it. The sign needs no new column. The builder, an upgrade, a backup, and a restore copy `basescore`, so they keep the sign.

**The rule.** An added row never takes the place of a present row.

| Search | Place of the added rows |
|---|---|
| One code | Last. The order is `basescore` and `_id`, and the present rows have a `basescore` of 0 or more. |
| A pattern with `*` or `?` | Last, by the same order |
| Live list of an incomplete code | Last. First come all present rows in the order of the codes. Then come the added rows in the order of the codes. |
| 智慧選字 | Last, by the same order |
| Codes of a character | Last |

- A selection does not change the order. DIME keeps the `score` values of LIME for a restore in LIME.
- 智慧選字 shows all rows in the list. It does not select six added characters by itself: 丶 and 广 `xi`, 痲 `kdd`, 憙 `grp`, 䢏 `iyyj`, and 㷳 `mogf`. The user can select them in the list. After that, 智慧選字 can use the character for this code. The rule for these characters is in `src/cj.rs` of lime-core:
  - The language model has the word. So 智慧選字 gives 、 for `xi`, because the model has 丶 but not 、.
  - The word is a Chinese character, and the present rows of the code have only marks or characters newer than Unicode 15. A phrase ends at such a code.
- A program without this rule, for example LIME 6, can read the table. Only its live list shows some added rows before present rows.

lime-core has the rule in `src/reader.rs` and `src/cj.rs`. DIME has no own code for these lists.

**Checks of the sign.**

1. LIME 6 shows the added rows last. We ran its SQL statement for a code on the table with 1,012 added rows, with 4,900 queries. No row was hidden, and no first candidate changed. The other 133 rows have the same sign. The app itself did not run.
2. No code uses the `basescore` of `cj` as a weight. 智慧選字 uses only the language model. LIME 6 only tests if the value is above 0, or 2 or more, and sorts by it. We also typed 9,440 texts through 智慧選字 of DIME. Each text had one of the 236 codes with a longer list. All texts, menus, and scores were the same with both tables.
3. A renewal, a backup, a restore, and a merge of the scores of LIME keep the sign. lime-core has tests for them.

**For the builder of LIME packages.** `whole_number` in `scripts/lime_values.py` of lime-core changes -1 to 0 or to a positive value. So set the sign after this step.

## Rule 2: the reverse lookup

The reverse lookup shows the codes of a character with the names of the keys. This rule is for each table of each input method:

1. A key without a name shows itself.
2. A digit does not need a name. For example, 行列 has the codes `w0` to `w9` and `hg0` to `hg9` for symbols.
3. A code is left out if it has another key without a name, and if the character has another code.
4. If each code of a character has such a key, the lookup shows all its codes.

This rule leaves out codes in the lookup. It leaves out no character, and the user can type each code. It applies to 45 signs in 倉頡, such as 、 and 「, and to one symbol in 注音.

Examples:

| Character | Codes | Before | Now |
|---|---|---|---|
| 、 in 倉頡 | `i`, `xi`, `zxac`, `zzac`, `'`, `,` | 戈, 難戈 | 戈, 難戈, 重難日金, 重重日金 |
| ！ in 倉頡 | `zxaj`, `zxau`, `zzf`, `!` | nothing | 重難日十, 重難日山, 重重火 |
| ㄅ in 行列 | `w0` | 2^ | 2^0 |

The names of the 倉頡 keys stay as they are: 日, 月, 金, and so on. We compared the text for each character of the earlier 倉頡 table. For 101,589 characters, it is the same. For the other 561 characters, the new codes follow the present text. In 行列, the text of 991 characters now also shows the digit. In 行列40 and 注音, no text changes.

DIME has the rule in `src/ReverseCodeNames.h`. lime-core has it in `src/reader.rs`, for the search of a word. There the names come from `imkeys` and `imkeynames` in the table `im`. The 倉頡 tables do not have these rows, so lime-core uses the letters a to z for them. If the names of a table are not known, all its codes stay.

With this rule, LIME does not need a file of its own for the punctuation keys, such as `data/cj_punctuation.tsv` of lime-core.

## Licenses

We read the license of each source in the source itself on 2026-12-25.

| Source | What the source says | Common table | Notice |
|---|---|---|---|
| [Cangjie3-Plus](https://github.com/Arthurmcarthur/Cangjie3-Plus) `41ff4f3` | `LICENSE` is the MIT license | Yes | Copyright line and MIT text. DIME already has them. |
| [libcangjie](https://gitlab.freedesktop.org/cangjie/libcangjie) 1.4.0, `data/table.txt` | `data/README.table.md`: "The data in the `table.txt` file is hereby placed under the Public Domain". The program has the LGPL, but the table does not. | Yes | None necessary. DIME names the source. |
| [Cangjie5](https://github.com/Jackchows/Cangjie5) `c9b64e7` | `LICENSE` is the MIT license, with another copyright line than Cangjie3-Plus | Yes | Copyright line and MIT text |
| [Unihan](https://www.unicode.org/Public/18.0.0/ucd/Unihan.zip) 18.0.0, `kCangjie` | [Unicode License V3](https://www.unicode.org/license.txt): use, change, and distribution are free with the notice | Yes | Full text of the license |
| 數位發展部 2026 [CNS11643中文標準交換碼全字庫](https://data.gov.tw/dataset/5961) 20260805, `CNS_cangjie.txt` | [政府資料開放授權條款第1版](https://data.gov.tw/license): use, change, and distribution are free with the credit | Yes, 16 pairs | Credit text of the license |
| [LIME](https://github.com/lime-ime/limeime), `cj_CJK.lime` in `cce963c6a` | No license text | Yes, 115 pairs. The owner decided this. | DIME names the source and says that it has no license text. |
| CNS11643, edition 94.2 | Not known. See [The removed codes](#the-removed-codes-of-cns11643-edition-942). | **No** | |
| [ibus-table-chinese](https://github.com/mike-fabian/ibus-table-chinese), `cangjie3.txt` | Not clear. See below. | **No** | |

**The origin of the libcangjie table.** The first data came from the [earlier libcangjie](https://github.com/wanleung/libcangjie). Its file `tables/COPYING.tables` names 倉頡之友·馬來西亞 as the owner of the copyright and says: "All Cangjie tables included in libcangjie are in the Public Domain." The two statements agree. All selected pairs of version 3 from libcangjie are also in the earlier tables.

**The ibus table is not clear.**

- The header of `cangjie3.txt` says "LICENSE = Freely redistributable without restriction". This permits copies. It does not say that a changed table is permitted. The header also says "File header must not be modified."
- The `README` of the package says: "This package is released under GPLv3."
- `cangjie-big.txt` in the same folder says "GPL-2.0-only".

So no pair comes from this package. But 100 of the 113 pairs that LIME proposed with this source are also in Unihan, which has a free license. The other 13 come from the old table of LIME: 難 `x`, 重 `z`, 鋳 `cqji`, 寗 `jhgb`, 甎 `jimvi`, 瓰 `micsh`, 瓱 `mihqu`, 瓧 `mij`, 瓸 `mima`, 甅 `mimwg`, 瓲 `mipu`, 氹 `nue`, 乪 `nuw`.

**The old table of LIME.** The 115 pairs are the 13 pairs above and 102 other pairs. Most of them are symbols. All of them are in the file `cj_CJK.lime` of 2012. 55 of them are already in the file `cj.cin` of OpenVanilla, which LIME has had since 2010. No file has a license text. A single code of a character is a fact, and the owner decided to keep these codes.

## The removed codes of CNS11643 edition 94.2

LIME 6 has 269 codes that are only in the edition 94.2 of CNS11643. The common table does not have them. The owner decided this on 2026-12-25 for DIME and LIME.

**Reasons**

- No license of the agency is known for the edition 94.2:
  - The open data license is from 2015. It covers the data that an agency releases under it. The website uses it for its present data, and no page names the older editions.
  - In 2009, the website had [other terms](https://web.archive.org/web/20090205142015/http://www.cns11643.gov.tw:80/AIDB/copyright.do). They did not permit commercial use of the data alone.
  - The file says "Public Domain", but a person who converted the file wrote this. We found no such statement of the agency.
- The agency later changed these codes. The present data has other codes for each of the 269 characters, and it has none of the 269 old codes. For example, 晓 had `apku`, and it has `ajpu` now.

**What this means**

- Each of the 269 characters has one or more other codes in the common table. All of them also had a code in the earlier table of DIME.
- DIME never had the 269 old codes. This is a difference from LIME 6. DIME loses nothing.
- A user of LIME 6 who types an old code does not find the character. For 195 of the 269 pairs, the old code finds nothing. For the other 74 pairs, the old code finds only other characters.

Some common characters are in the list:

| Character | Old code in LIME 6 | Codes that work now |
|---|---|---|
| 機 | `dvio` | `dvii`, `dvik` |
| 幾 | `vio` | `vihi`, `vik`, `xvik` |
| 華 | `tmtq` | `tmtj` |
| 充 | `pihu` | `yihu` |
| 育 | `pib` | `yib` |
| 統 | `vfpiu` | `vfyiu` |

[`txt/cangjie-removed-cns-94.2-codes.tsv`](../txt/cangjie-removed-cns-94.2-codes.tsv) lists all 269 characters. Each row has the old code, the codes that work now, and the other characters at the old code. `scripts/list_removed_cangjie_codes.py` makes the list, and it stops if a character has no code.

The old table of LIME also has these 269 pairs. The selection script looks at the edition 94.2 first, so they do not get the wrong origin. `txt/cangjie-codes-not-selected.tsv` is its report.

## Effect in DIME

### Punctuation keys

In 倉頡, only the letters A to Z are keys for a code. DIME never looks for a punctuation key in the table.

| Key | Today, and also with the new table |
|---|---|
| `!` `"` `#` `,` `.` `[` and the other punctuation keys, without a code before them | Half-width mode: the program gets the key. Full-width mode: DIME types the full-width form of the same key. |
| The same keys after the start of a code | DIME ignores them |
| `*` and `?` | Wildcards. Alone, each one types itself, in half width or full width. |
| `'` | No special function in 倉頡. Only 行列30 uses it for phrases. |

A row with such a code changes no key. It has an effect only in the reverse lookup, and rule 2 is for this case. The column "short code" of the libcangjie table supplies 48 of these pairs. The old table of LIME supplies the other 41.

### Codes that start with z

All 497 symbols of Cangjie3-Plus are in the table, for example ※ `za`, ① `zbc`, あ `zc`, and Α `zf`. The symbols of the old table of LIME come after them, for example ℃ `zzai`. 重 has the code `z`. In the earlier table, no code starts with z, so the new rows replace nothing.

### Place in the lists

The new rows come last in each list, see rule 1. The place of each present candidate stays the same.

Some added characters are radicals or simplified characters that a user can need, such as 门 `ils`, 车 `jq`, 长 `lhmo`, 氵 `xe`, and 艹 `xt`. A list for the complete code shows them directly. In the live list, they come after all present candidates. For example, the live list for `jq` still shows 𣋀 `jqahm` first. The live list is off by default in 倉頡.

智慧選字 selects with the language model. The sentences stay the same for a user who has not learned an added character. The next section explains the other case.

The reverse lookup shows more codes for some characters. The present codes come first. Symbols now also have codes there.

### Known limit in DIME 2.0: a learned added character

智慧選字 can prefer an added character that the user learned with another code or another input method. For example, the code `by` gives 丹. After the user selects 円 one time in another place, `by` gives 円 in 智慧選字. The candidate list does not change in this case.

The reason is that 智慧選字 reads the learned uses of the character, and they do not say which code the user typed.

For the version after 2.0, with lime-core 0.8.0: an added row must come before a present row only if the user selected it with this code. The rows `@#<table>/<code>` of lime-core 0.8.0 make this possible, because they keep the code of each selection.

### Upgrade

The `version` of `cj` in the table `im` contains the SHA-256 value of all rows. The new value tells DIME to add the new rows to a personal database. The selections of the user stay.

## Comparison with the earlier table

| Comparison of `cj` | Number |
|---|---:|
| Rows before | 117,944 |
| Rows after | 119,089 |
| Added rows | 1,145 |
| Codes before | 92,212 |
| Codes after | 92,625 |
| New codes | 413 |
| New codes that start with z | 130 |
| Codes with a changed first candidate | 0 |
| Codes with a longer list | 236 |
| New characters and symbols | 442 |
| Characters with more codes | 561 |
| Incomplete codes, checked | 116,830 |
| Incomplete codes with another first candidate in the live list | 0 |
| Incomplete codes with another place of a present candidate | 0 |
| Patterns with `*` or `?`, checked | 449 |
| Patterns with another first candidate | 0 |

The live list was checked with all characters and with the Big5 characters only.

The Rust core of DIME gave the same result for all codes and all incomplete codes: the earlier list is always the start of the new list, and only added rows follow. The C++ code of DIME showed all 92,212 codes of the earlier table in the same order, with the candidate list and with 智慧選字.

The database of the test version 2.0.940 got the new table in an upgrade. Before it, the user had learned 300 characters of 倉頡. All scores and all learned words stayed, and all 1,143 rows of that version had the sign.

The tables of 行列 and 注音 have the same rows as before. Only `cj` and its rows in `im` changed.

These checks do not open a window. We did not type with an installed DIME.

## Proof that two tables are equal

A SHA-256 value shows that DIME and LIME have the same rows in the same order. The rows are in the order of `_id`. Each line has the code, a tab, the word, and a line feed, in UTF-8. The second value also has a tab and `basescore` after the word.

| Table | Rows | Code and word | Code, word, and `basescore` |
|---|---:|---|---|
| `cj` | 119,089 | `da025d4397c34a2cd4b00479734e0f52d285487bdca4ef7edcd0f004ff0654fc` | `0200d3b465a07563f56d55b0c7465743d3718c95e01854b2a46e7b69761e277b` |
| `array` | 32,851 | `2f8b3c1e0509c29e4b65fd2316dc35134685f8acde25b63ee39da2147cb16571` | `e91e673b2664e206799463c99d095c07a2cda0d9ca9ee2e88599145472413fbf` |
| `phonetic` | 97,925 | `c8bfdd1fa22f7b4452f2a0d83cb0c09a686237b333992308691a04d2939f705d` | `a83eccfd5b81536306cde1f03a9524c161e3ab39307d1250ccf95157105491c4` |

The folder `Tables` has all rows with the `basescore`: `cangjie-common-table.tsv` has the rows of `cj`, `array-common-table.tsv` has the rows of `array`, and `phonetic-common-table.tsv` has the rows of `phonetic`. The files have no byte order mark, so the SHA-256 value of a file is the second value of its table. `scripts/add_input_tables.py` writes the files of `array` and `phonetic`. The scores follow the language model. With another model, the second values change.

## Make the table again

1. Select the pairs. `--seed` needs the earlier `lime.db`, because the script stops if the table already has a pair.

   ```powershell
   python scripts/select_cangjie_codes.py --pairs <list of LIME> --libcangjie <table.txt> --unihan <Unihan.zip> --cns <folder> --lime <repository of LIME> --seed <earlier lime.db> --report <file>
   ```

2. Make `installer/lime.db`. [LIME_DB_SEED.md](LIME_DB_SEED.md) has the command.
3. Compare the two files:

   ```powershell
   python scripts/compare_cangjie_tables.py <earlier lime.db> installer/lime.db --rows Tables/cangjie-common-table.tsv
   ```

4. Run the tests:

   ```powershell
   python scripts/test_cangjie_codes.py
   ```
