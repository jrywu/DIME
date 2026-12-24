# More codes for the common 倉頡三代 table

LIME sent a list of 1,412 pairs of code and character. LIME has these pairs in its 倉頡三代 table, and the table `cj` of DIME 2.0 does not. This document explains which pairs the common table takes. The table is for the version after DIME 2.0.

`Tables/cangjie-more-codes.tsv` has the selected pairs with the source of each pair. `scripts/build_lime_db.py` puts them behind all other rows of `cj`.

## Result

| Group | Pairs |
|---|---:|
| Pairs in the list of LIME | 1,412 |
| **Selected** | **899** |
| Not selected: the pairs that wait for the owner (285 with only CNS11643, 102 without a written license) | 387 |
| Not selected: only in the ibus table, and its license is not clear | 13 |
| Not selected: the code is a punctuation key (more 41 such pairs are in the 387) | 48 |
| Not selected: another first candidate in the live list | 64 |
| Not selected: 智慧選字 can select it in place of 、 | 1 |

[cangjie-codes-not-selected.tsv](../txt/cangjie-codes-not-selected.tsv) lists the 113 pairs of the last three groups. They have a source with a free license.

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

A row with such a code changes no key, but it has no use in DIME, and it makes the reverse lookup worse. The reverse lookup shows all codes of a character with the names of the letters. A punctuation key has no such name, so the window shows an empty part, for example `|` before the real code. For this reason, the common table does not have these 48 pairs. LIME can add them to its own files, as `data/cj_punctuation.tsv` in lime-core does now.

### Codes that start with z

All 497 symbols of Cangjie3-Plus are in the table, for example ※ `za`, ① `zbc`, あ `zc`, and Α `zf`. Today no code starts with z, so these codes give no candidate. The new rows replace nothing.

### Place in the lists

All new rows have the `basescore` 0 and the last places in the table. DIME sorts by `score`, `basescore`, and `_id`, so they come last in these lists:

- the candidates of a code
- the candidates of a pattern with `*` or `?`
- the codes of a character in the reverse lookup

**The live list is different.** It shows the candidates of an incomplete code and sorts them by code. A new code can thus come before the present first candidate, and the key `1` then types another character. Example: `jq` shows 𣋀 `jqahm` first, and 车 `jq` would replace it. So 64 pairs stay out. Some of them are radicals or simplified characters that a user can need, such as 门 `ils`, 车 `jq`, 长 `lhmo`, 氵 `xe`, and 艹 `xt`. Their license is clear. If the owner accepts another first candidate in the live list, they can go into the table. The live list is off by default in 倉頡.

A later place in the live list can change, because new codes come between the present codes.

**智慧選字** selects with the language model. The model does not know the new characters of the present codes, so the sentences stay the same. One pair is an exception: 丶 `xi` could replace 、. It stays out.

**The reverse lookup** shows more codes for some characters. The present codes come first. Symbols now also have codes there.

### Upgrade

The `version` of `cj` in the table `im` contains the SHA-256 value of all rows. The new value tells DIME to add the new rows to a personal database. The scores of the user stay.

## Comparison with the table of DIME 2.0

| Comparison of `cj` | Number |
|---|---:|
| Rows before | 117,944 |
| Rows after | 118,843 |
| Added rows | 899 |
| Codes before | 92,212 |
| Codes after | 92,477 |
| New codes | 265 |
| New codes that start with z | 86 |
| Codes with a changed first candidate | 0 |
| Codes with a longer list | 218 |
| New characters and symbols | 395 |
| Characters with more codes | 462 |
| Incomplete codes with another first candidate in the live list | 0 |
| Patterns with `*` or `?`, checked | 449 |
| Patterns with another first candidate | 0 |

The live list was checked with all characters and with the Big5 characters only.

The Rust core of DIME gave the same results with both files: 218 longer lists, and no change of the present candidates, codes in the reverse lookup, or first candidates in the live list. A personal database with 502 scores kept all scores in the upgrade.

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
