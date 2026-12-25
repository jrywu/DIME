# More codes for the common 倉頡三代 table

LIME sent a list of 1,412 pairs of code and character. LIME has these pairs in its 倉頡三代 table, and the table `cj` of DIME 2.0 does not. This document explains which pairs the common table takes, and how a search uses them. The table is for the version after DIME 2.0. DIME and LIME use the same table.

`Tables/cangjie-more-codes.tsv` has the selected pairs with the source of each pair. `scripts/build_lime_db.py` puts them behind all other rows of `cj`.

## Result

| Group | Pairs |
|---|---:|
| Pairs in the list of LIME | 1,412 |
| **Selected** | **1,012** |
| Not selected: the pairs that wait for the owner (285 with only CNS11643, 102 without a written license) | 387 |
| Not selected: only in the ibus table, and its license is not clear | 13 |

So 400 pairs wait for the owner. `txt/cangjie-codes-not-selected.tsv` lists them. All other pairs have a source with a free license, and all of them are in the table. A bad effect in a list is no reason to leave a pair out. The rules below prevent such an effect in the code that searches.

## Rule 1: the added rows

**The sign.** An added row has the `basescore` -1. The present table has no value below 0. The value 0 is not a sign, because 106,427 present rows also have it. The sign needs no new column. The builder, an upgrade, a backup, and a restore copy `basescore`, so they keep the sign.

**The rule.** An added row never takes the place of a present row.

| Search | Place of the added rows |
|---|---|
| One code | Last. The order is `score`, `basescore`, and `_id`, and the present rows have a `basescore` of 0 or more. |
| A pattern with `*` or `?` | Last, by the same order |
| Live list of an incomplete code | Last. First come all present rows in the order of the codes. Then come the added rows in the order of the codes. |
| 智慧選字 | Last. An added row is left out if the language model has its word and the code has a present row. |
| Codes of a character | Last |

- If the user selected an added row, `ngram` has a row with the count. Then it has the usual place of a learned character, and it can come first.
- Only one row is left out in 智慧選字: 丶 `xi`. The language model has 丶 but not 、, so it could prefer 丶.
- A program without this rule, for example DIME 2.0, can read the table. Only its live list shows some added rows before present rows.

lime-core has the rule in `src/reader.rs` and `src/cj.rs`. DIME has no own code for these lists.

**Checks of the sign.**

1. LIME 6 shows the added rows last. We ran its SQL statement for a code on the new table, with 4,900 queries. No row was hidden, and no first candidate changed. The app itself did not run.
2. No code uses the `basescore` of `cj` as a weight. 智慧選字 uses only the language model. LIME 6 only tests if the value is above 0, or 2 or more, and sorts by it. We also typed 2,616 texts through 智慧選字 of DIME. Each text had one of the 218 codes with a longer list. All texts were the same with both tables, and so were the words and the order of the menus.
3. A renewal, a backup, a restore, and a merge of the scores of LIME keep the sign. lime-core has tests for them.

**For the builder of LIME packages.** `whole_number` in `scripts/lime_values.py` of lime-core changes -1 to 0 or to a positive value. So set the sign after this step.

## Rule 2: the reverse lookup

The reverse lookup shows the codes of a character with the names of the keys. This rule is for each table of each input method:

1. A key without a name shows itself.
2. A digit does not need a name. For example, 行列 has the codes `w0` to `w9` and `hg0` to `hg9` for symbols.
3. A code is left out if it has another key without a name, and if the character has another code.
4. If each code of a character has such a key, the lookup shows all its codes.

Examples:

| Character | Codes | DIME 2.0 shows | Now |
|---|---|---|---|
| 、 in 倉頡 | `xi`, `,` | 難戈 | 難戈 |
| ！ in 倉頡 | `!` | nothing | `!` |
| ㄅ in 行列 | `w0` | 2^ | 2^0 |

The names of the 倉頡 keys stay as they are: 日, 月, 金, and so on. We compared the text for each character of the 倉頡 table of DIME 2.0. For 101,628 characters, it is the same. For the other 522 characters, the new codes follow the present text. In 行列, the text of 991 characters now also shows the digit. In 行列40, no text changes.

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
| [ibus-table-chinese](https://github.com/mike-fabian/ibus-table-chinese), `cangjie3.txt` | Not clear. See below. | **No** | |

**The origin of the libcangjie table.** The first data came from the [earlier libcangjie](https://github.com/wanleung/libcangjie). Its file `tables/COPYING.tables` names 倉頡之友·馬來西亞 as the owner of the copyright and says: "All Cangjie tables included in libcangjie are in the Public Domain." The two statements agree. All selected pairs of version 3 from libcangjie are also in the earlier tables.

**The ibus table is not clear.**

- The header of `cangjie3.txt` says "LICENSE = Freely redistributable without restriction". This permits copies. It does not say that a changed table is permitted. The header also says "File header must not be modified."
- The `README` of the package says: "This package is released under GPLv3."
- `cangjie-big.txt` in the same folder says "GPL-2.0-only".

So no pair comes from this package. But 100 of the 113 pairs that LIME proposed with this source are also in Unihan, which has a free license. The other 13 stay out: 難 `x`, 重 `z`, 鋳 `cqji`, 寗 `jhgb`, 甎 `jimvi`, 瓰 `micsh`, 瓱 `mihqu`, 瓧 `mij`, 瓸 `mima`, 甅 `mimwg`, 瓲 `mipu`, 氹 `nue`, 乪 `nuw`.

**The 387 waiting pairs.** No free source above has any of them. `cangjie-big.txt` has most of the pairs with only CNS11643, but it has the GPL.

## Effect in DIME

### Punctuation keys

In 倉頡, only the letters A to Z are keys for a code. DIME never looks for a punctuation key in the table.

| Key | Today, and also with the new table |
|---|---|
| `!` `"` `#` `,` `.` `[` and the other punctuation keys, without a code before them | Half-width mode: the program gets the key. Full-width mode: DIME types the full-width form of the same key. |
| The same keys after the start of a code | DIME ignores them |
| `*` and `?` | Wildcards. Alone, each one types itself, in half width or full width. |
| `'` | No special function in 倉頡. Only 行列30 uses it for phrases. |

A row with such a code changes no key. It has an effect only in the reverse lookup, and rule 2 is for this case. The column "short code" of the libcangjie table supplies these 48 pairs. More 41 pairs with a punctuation key are in the 387 that wait for the owner.

### Codes that start with z

All 497 symbols of Cangjie3-Plus are in the table, for example ※ `za`, ① `zbc`, あ `zc`, and Α `zf`. Today no code starts with z, so these codes give no candidate. The new rows replace nothing.

### Place in the lists

The new rows come last in each list, see rule 1. The place of each present candidate stays the same.

Some added characters are radicals or simplified characters that a user can need, such as 门 `ils`, 车 `jq`, 长 `lhmo`, 氵 `xe`, and 艹 `xt`. A list for the complete code shows them directly. In the live list, they come after all present candidates. For example, the live list for `jq` still shows 𣋀 `jqahm` first. The live list is off by default in 倉頡.

智慧選字 selects with the language model. The model has no other added character with a present code, so the sentences stay the same.

The reverse lookup shows more codes for some characters. The present codes come first. Symbols now also have codes there.

### Upgrade

The `version` of `cj` in the table `im` contains the SHA-256 value of all rows. The new value tells DIME to add the new rows to a personal database. The selections of the user stay.

## Comparison with the table of DIME 2.0

| Comparison of `cj` | Number |
|---|---:|
| Rows before | 117,944 |
| Rows after | 118,956 |
| Added rows | 1,012 |
| Codes before | 92,212 |
| Codes after | 92,566 |
| New codes | 354 |
| New codes that start with z | 86 |
| Codes with a changed first candidate | 0 |
| Codes with a longer list | 218 |
| New characters and symbols | 415 |
| Characters with more codes | 522 |
| Incomplete codes, checked | 116,830 |
| Incomplete codes with another first candidate in the live list | 0 |
| Incomplete codes with another place of a present candidate | 0 |
| Patterns with `*` or `?`, checked | 449 |
| Patterns with another first candidate | 0 |

The live list was checked with all characters and with the Big5 characters only.

The Rust core of DIME gave the same result for all codes and all incomplete codes: the list of DIME 2.0 is always the start of the new list, and only added rows follow. The C++ code of DIME showed all 92,212 codes of DIME 2.0 in the same order, with the candidate list and with 智慧選字.

A personal database with 501 scores got the new table in an upgrade. All scores stayed, and all 1,012 rows had the sign.

These checks do not open a window. We did not type with an installed DIME.

## Make the table again

1. Select the pairs. `--seed` needs the `lime.db` of DIME 2.0, because the script stops if the table already has a pair.

   ```powershell
   python scripts/select_cangjie_codes.py --pairs <list of LIME> --libcangjie <table.txt> --unihan <Unihan.zip> --seed <lime.db of DIME 2.0> --report <file>
   ```

2. Make `installer/lime.db`. [LIME_DB_SEED.md](LIME_DB_SEED.md) has the command.
3. Compare the two files:

   ```powershell
   python scripts/compare_cangjie_tables.py <lime.db of DIME 2.0> installer/lime.db
   ```

4. Run the tests:

   ```powershell
   python scripts/test_cangjie_codes.py
   ```
