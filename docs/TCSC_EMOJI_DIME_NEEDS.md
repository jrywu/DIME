# 繁簡 conversion and emoji in lime-core: what DIME needs

Base: commit `cc37be2`. lime-core submodule: commit `d1a5536`. No source code changed.

Words in this report:

- **Proven** means that a file, a header, or a comparison shows it.
- **Probable** means an inference.

Line numbers refer to files in `src/`.

## Change in DIME 2.0

The next sections describe the state before DIME 2.0. DIME 2.0 has a new `TCSC.cin`.

- [build_tcsc_table.py](../scripts/build_tcsc_table.py) makes the file from the 繁簡 table of lime-core. The data is from OpenCC 1.4.2, with 69 corrections for this direction. The file has 3,012 rows. [OpenCC-LICENSE.txt](../installer/OpenCC-LICENSE.txt) has the notice and the license.
- Known limit: DIME looks up one UTF-16 unit at a time. The script leaves out the rows with a character above U+FFFF. There are 66 such rows. These characters do not change.
- The file contains only the characters that change. A character without a row stays as it is.
- If the installed file is newer, DIME replaces the copy in `%APPDATA%\DIME`. If the old copy is not a table of an earlier version, DIME saves it first as `TCSC.old.cin`. If this file has other content, DIME uses `TCSC.old.2.cin`, and so on. DIME does not read these files. If DIME cannot save the copy, it keeps the copy and reads the installed table.
- The model scripts continue to use the table of 2015, because the new table selects some other sentences. Thus the language model stays the same.

## Summary

- DIME converts only 繁 to 簡. It converts one UTF-16 unit at a time, and only at output.
- The first `TCSC.cin` (2013) is a copy of Perl `Encode::HanConvert` 0.35. This is proven.
- The mappings of the present `TCSC.cin` (2015) are equal to the 繁簡 table of the LIME project from May 2010. This is proven. The source and the license of the 2010 table are not recorded.
- The source of `TCFreq.cin` is not identified.
- The present file has no copyright notice. `installer/Phrase-LICENSE.txt` names its source. It states no license.
- Emoji text can be committed. The candidate window draws it in one color.
- An emoji list is a **medium** task in one color. It is a **large** task in color.
- DIME has no blocker against the plan.

## 1. 繁簡 conversion today

### Directions and unit

- 繁 to 簡 only. `GetSCFromTC` is in `SetupCompositionProcesseorEngine.cpp:1559-1592`.
- 簡 to 繁 does not exist. `GetTCFromSC` returns `FALSE` (`SetupCompositionProcesseorEngine.cpp:1530-1535`).
- The unit is one UTF-16 code unit. DIME does not convert words.
- DIME takes a result only if the table has exactly one match. Otherwise it keeps the character.
- The output length is always the input length (`:1591`). Surrogate pairs pass without change.

### Places of use

`GetSCFromTC` has three callers.

| Place | File and line | Text |
|---|---|---|
| Commit of a candidate | `CandidateHandler.cpp:602-605` | Ordinary, phrase, and associated phrase candidates |
| Commit of a smart composition | `CandidateHandler.cpp:253` | The whole composition |
| Composition that ends without a user commit | `EndComposition.cpp:200-201` | The converted text that DIME keeps |

- The candidate list shows 繁. The composition shows 繁.
- Reverse lookup, the 行列 special code notice, and associated phrase lookup use the 繁 text (`CandidateHandler.cpp:553-643`).
- With conversion on, DIME does not commit a smart composition in parts (`CandidateHandler.cpp:293`).
- Full-width characters and Shift punctuation do not pass through the converter (`KeyHandler.cpp:1065-1075`, `:1161-1170`). The table has no punctuation.
- One memory item stores the converted text: the preselection context (`CandidateHandler.cpp:629`).

### Settings

- Key: `DoHanConvert` in the config file (`Config.cpp:425`, `DictionarySearch.cpp:454`).
- Settings window and CLI: `DIMESettings/SettingsController.cpp:615`, `DIMESettings/CLI.cpp:42`.
- Hotkey Ctrl+Shift+\ (`SetupCompositionProcesseorEngine.cpp:1173-1176`, `:1384-1413`).
- The backup page lists `TCSC.cin` (`DIMESettings/Backup.cpp:58`).
- No input method has its own conversion rule.

### Load time and cost

- DIME loads the table at the first conversion, or when the hotkey turns conversion on (`:1425-1478`, `:1564`).
- Each application process loads its own copy.
- DIME copies `TCSC.cin` from Program Files to `%APPDATA%\DIME` only if the user has no copy (`:1456-1457`). **An upgrade therefore does not replace an old copy of the user.**
- Memory: the file is 67,348 bytes of UTF-16. The buffer has about the same size.
- Time: the engine has no index for this table. Probable: each character scans all 6,729 rows (`TableDictionaryEngine.cpp:109-160`). The time was not measured.

## 2. `TCSC.cin`

| Item | Value |
|---|---|
| Format | UTF-16 LE with BOM, CRLF, `%chardef begin` / `%chardef end`, tab between key and value |
| Rows | 6,729 |
| Rows that change the character | 2,156 |
| Rows with value equal to key | 4,573 |
| Duplicate keys | 0 |
| Characters outside the BMP | 0 |
| Private use characters | 0 |
| Compatibility characters | 1 (`兀`, mapped to itself) |

- One 繁 character is never mapped to several 簡 characters.
- Many 繁 characters can share one 簡 character. This occurs for 283 targets, with at most 4 sources (`干`, `台`, `蒙`).
- All keys are Big5 characters.
- The row order is the order of `TCFreq.cin`. Both files have the same keys.
- Standard mappings are missing, for example `檔` to `档`. The 2013 file had this mapping.

## 3. Source and license

### History in DIME

| Commit | Date | `TCSC.cin` |
|---|---|---|
| `048fea6` | 2013-08-27 | 2,740 rows. Header: `The data is derived from Perl's Encode::HanConvert b2g_map.utf8(0.35),` |
| `6745e18` | 2015-09-22 | 6,729 rows in frequency order. The header is gone. `TCFreq.cin` is new. |

### The 2013 file is `Encode::HanConvert` 0.35 (proven)

All 2,740 rows are equal to `map/b2g_map.utf8` of version 0.35. The order is also equal.

- Package: <https://cpan.metacpan.org/authors/id/A/AU/AUDREYT/Encode-HanConvert-0.35.tar.gz>
- License in its README: "under the same terms as Perl itself". These are the Artistic License or the GPL.
- Copyright: 2002-2009 Audrey Tang, 2006 Kuang-che Wu.
- The module documentation names more data sources: Doggy Digital Creative, Rei-Li Chen, the Unicode Character Database, and libiconv.

### The present file

The source is the table `TCSC` in [`hanconvert.db` of LIME](https://github.com/lime-ime/limeime/blob/63bc7259967bd99961b2e2213441235dfce39c96/res/raw/hanconvert.db), commit `63bc7259`, 2010-05-14. The table has 2,728 rows.

- All 2,156 changed rows of `TCSC.cin` are in the 2010 table with the same value.
- The 2010 table changes none of the 4,573 characters that `TCSC.cin` keeps.
- The other 572 rows of the 2010 table have keys that are not in `TCSC.cin`.
- Probable: the 2015 file was made by converting the character list of `TCFreq.cin` with the 2010 table.
- The database names no source and no license. The commit has no license file. The GPL header of `LimeHanConverter.java` is in the program file. It does not mention the data.
- **The source and the license of the 2010 table are unknown.**

164 of the 6,729 rows differ from the `Encode::HanConvert` 0.35 result. The 2010 table explains all of them:

| Difference from 0.35 | Rows | Equal to the 2010 table |
|---|---|---|
| The change of 0.35 is gone | 85 | 85 |
| The change is new | 59 | 59 |
| The change gives another character | 20 | 20 |

Other public tables agree with only a part of these 164 rows:

| Public table | Rows that agree |
|---|---|
| OpenCC | 123 |
| MediaWiki `ZhConversion` | 94 |
| Windows `LCMapStringEx` on this PC | 66 |
| OpenVanilla | 0 |
| None of these four tables | 23 |

### OpenVanilla

OpenVanilla has the table `VXHCTC2SCTable.c`. It also has the reverse table `VXHCSC2TCTable.c`.

- [KeyKey at `81e05f07`](https://github.com/YahooArchive/KeyKey/blob/81e05f070c070af65cac21e8da28ca4ff2d58905/YahooKeyKey-Source-1.1.2528/ModulePackages/OVOFHanConvert/VXHCTC2SCTable.c): BSD-3 text, Copyright 2004-2007 The OpenVanilla Project.
- [openvanilla at `376b5d12`](https://github.com/openvanilla/openvanilla/blob/376b5d12b8c3a7e8332534f0db89e7a38962782f/Packages/VXHanConvert/Sources/VXHanConvert/VXHCTC2SCTable.c): BSD-3 text, Copyright 2004-2008. This is the last commit with the file.
- Both headers say: "The data is derived from Perl's Encode::HanConvert (0.31), Copyright (c) 2002-2004 by Autrijus Tang".
- The first copy is from December 2004 (`af539ca`). The header came in January 2006 (`a7efc0b`).
- The repository `LICENSE.txt` is now MIT. It says that data has its own license.

LIME's candidate source is correct as a relative of the DIME table. Its data is version 0.31. The header of the 2013 DIME file names version 0.35.

Not established: the right of OpenVanilla to publish data from a Perl module under BSD-3 terms.

### Row by row comparison

"Changed rows" are the 2,156 rows of `TCSC.cin` that change a character.

| Source | Changed: equal | Changed: different value | Changed: only in `TCSC.cin` | Source changes, `TCSC.cin` keeps | Source key not in `TCSC.cin` | All 6,729 rows equal |
|---|---|---|---|---|---|---|
| LIME `hanconvert.db`, May 2010 | 2,156 | 0 | 0 | 0 | 572 | 6,729 |
| `Encode::HanConvert` 0.35 | 2,077 | 20 | 59 | 85 | 558 | 6,565 |
| `Encode::HanConvert` 0.31 | 2,077 | 22 | 57 | 129 | 982 | 6,521 |
| OpenVanilla 2004 and `376b5d12` | 2,077 | 22 | 57 | 129 | 981 to 986 | 6,521 |
| KeyKey `81e05f07` | 2,077 | 22 | 57 | 125 | 834 | 6,525 |
| [OpenCC `6ec93bf`](https://github.com/BYVoid/OpenCC/blob/6ec93bf4313c660b3e47ae275670c28eebde6aff/data/dictionary/TSCharacters.txt) | 2,072 | 9 | 75 | 61 | 1,079 | 6,584 |
| Unihan 16.0 `kSimplifiedVariant` | 1,956 | 41 | 159 | 157 | 4,330 | 6,372 |

- A high number of equal rows is no proof. Many public tables share simple rows. Only the 2010 table of LIME is equal in all rows. OpenCC has more equal rows than version 0.35.
- Row order: the OpenVanilla tables are sorted by code point. `TCSC.cin` is sorted by frequency. The orders are not equal.
- There are 101 rows where `TCSC.cin` differs from OpenCC and from MediaWiki. Version 0.35 agrees with 67 of them. OpenVanilla agrees with 65.
- Some of these unusual rows are `砲→炮`, `珮→佩`, `燄→焰`, `槃→盘`, `甦→苏`, `鼇→鳌`. Probable: the 2010 table of LIME and `Encode::HanConvert` have a common origin. This is not proven.
- OpenVanilla has errors that `TCSC.cin` does not have, for example `屌→裙`. Version 0.35 does not have this error.

### `TCFreq.cin`

- 6,729 rows: a character and a count. The counts decrease from 310,665 to 1. The sum is 8,127,376.
- It has no header. The 2015 commit does not name a source.
- OpenVanilla and KeyKey have no equal file. A search for the two largest counts in their current trees and on the web found nothing.
- **The source and the license are unknown.**

### Advice

Replace the table with one that has a known source and license. OpenCC is one candidate. Keep a notice with the data.

## 4. Emoji

### What works today

| Function | Result |
|---|---|
| Table load | Emoji values load. The Big5 filter keeps surrogate pairs below U+20000, multi-unit values, and symbols (`File.cpp:796-851`). |
| 行列30 Big5 scope | Removes all emoji (`File.cpp:759-776`). |
| Commit | The whole UTF-16 string goes to the application. Game mode sends one `WM_CHAR` for each unit (`Composition.cpp:277-290`). |
| 繁簡 | Emoji pass without change. |
| Vertical window width | Measured with the drawing font. Truncation above 13 units keeps 6 + `…` + 6 units (`CandidateWindow.cpp:1214-1222`). It can cut a surrogate pair or a ZWJ sequence. |
| Horizontal window width | Each item is measured (`HorizontalCandidateWindow.cpp:145-165`). Long items end with an ellipsis. |
| Associated phrase | Uses only the last code point of a sequence (`KeyHandler.cpp:640`, `CandidateHandler.cpp:559-560`). |
| Smart selection learning | Emoji are not learned and are not context (`SmartSelection.h:55-70`, `:1048-1051`). |
| Smart composition | The core splits words by code point (lime-core `src/selection.rs:103`). A multi-code-point candidate needs a test. |
| Wildcard frequency sort | A multi-unit string gets its length as frequency (`SetupCompositionProcesseorEngine.cpp:1544`). |

### Color and drawing interface

- The windows draw with GDI: `ExtTextOut` (`CandidateWindow.cpp:1236`) and `DrawTextW` (`HorizontalCandidateWindow.cpp:268`).
- The default font is `微軟正黑體` (`Config.cpp:137`). Windows supplies emoji glyphs by font fallback.
- GDI draws emoji in one color.

A test outside DIME used the same GDI calls and font at 32 px on this PC:

| Input | Picture |
|---|---|
| One emoji (surrogate pair) | Correct, one color |
| With variation selector | Correct, one color |
| With skin tone | One glyph. The tone is not visible. |
| ZWJ family | One composed glyph |
| Flag | The letters `TW` |
| Keycap | Broken |

The test did not use the DIME window. Other Windows versions were not tested.

### Changes for an emoji list like LIME

1. Query emoji from lime-core by the typed word. Add them to the candidate list.
2. Mark each emoji candidate. Record its use in `emoji_user`. Keep it out of word learning.
3. Truncate by grapheme cluster.
4. Test smart composition with multi-code-point items.
5. Add a setting.
6. For color: draw candidate text with DirectWrite and Direct2D, with `D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT`. Measure with the same interface.

Size:

- **Medium** in one color (items 1 to 5). The GDI windows stay. The work is in candidate data, learning rules, and truncation.
- **Large** in color (items 1 to 6). Two candidate windows and the settings preview draw text. Width, DPI, selection colors, and dark theme need new tests. Each host process also loads Direct2D.

## 5. Reasons against the plan

No reason blocks the plan. Check these points.

1. **Rust in the build.** The project default build is C++ (`docs/LIME_CORE.md`). The release script sets `DimeRustSession=true` (`installer/deploy-wix-installer.ps1:121`). Conversion in lime-core needs the core in every shipped build.
2. **Length.** DIME assumes that conversion keeps the length. A word conversion that changes the length needs changes in `GetSCFromTC` and in the composition handling.
3. **Each process.** DIME runs inside each application. Load data only on first use. Query SQLite. Do not copy whole tables into memory.
4. **AppContainer.** DIME reads only the installed `lime.db` there (`SmartSelection.h:73-84`, `:953`). A read-only data file in Program Files fits this design. `emoji_user` cannot be written there.
5. **Installer.** A new data file needs a WiX component in both `.wxs` files (as `installer/wix/DIME-32bit.wxs:439-440`).
6. **User table.** A user copy of `TCSC.cin` has priority today. Decide whether lime-core keeps this override.
7. **Full text search.** LIME's `emoji_fts` uses FTS4. `winsqlite3` 3.53.4 on this PC creates FTS4 and FTS5 tables. Older Windows 10 builds were not tested.
8. **Data licenses.** Emoji names and tags need a notice, as `installer/Phrase-LICENSE.txt` does for `lime.db`.

## 6. Fixed filter steps

Proposed steps: typed keys → key filter → search → candidate filter → pick → text filter → output.

### 6.1 Key filter

**注音.** DIME has two keyboards: 標準 and 倚天 (`BaseStructure.h:103-107`, `ConfigDialog.cpp:2389-2390`). DIME has no 許氏 and no 倚天 26.

- 倚天 maps one key to one 標準 key with `vpEtenKeyToStandardKeyTable` (`PhoneticComposition.h:78`).
- The mapping occurs in two places: `KeyProcesser.cpp:254-257` and `:993-997`.
- No key has two meanings. The position of the symbol in the syllable comes from its class (`KeyProcesser.cpp:262-311`). A later symbol of the same class replaces the earlier one.
- The punctuation table receives the keyboard type separately (`CompositionProcessorEngine.cpp:567-573`).

**Shift keys.** Shift with a letter gives English output (`KeyProcesser.cpp:1003-1004`). Other shifted keys can be radicals or English (`KeyProcesser.cpp:701-760`).

**行列.** Number keys pick candidates. `w` or `hg` with a digit are symbol codes (`File.cpp:760-764`). The maximum code length is 5 (`SetupCompositionProcesseorEngine.cpp:62`).

**大易.** The keys `` ` `` `'` `[` `]` `-` `\` can be direct address characters (`KeyProcesser.cpp:579-590`). 二碼 mode is in `DayiTwoCode.cpp`.

**倉頡.** Space ends the code. Number keys pick. The table of the user has priority over the built-in table.

### 6.2 Candidate filter

DIME hides characters before the list exists. It does not mark them.

| Filter | Step | Place |
|---|---|---|
| Big5, 行列30 Big5 scope and general Big5 option | At table load: a filtered copy of the table. At search: DIME selects that copy. | `SetupCompositionProcesseorEngine.cpp:93-135`, `File.cpp:725-851`, `CompositionProcessorEngine.cpp:265-276` |
| 注音 character set | At table load | `File.cpp:475-520` |
| Database lookups for 大易 | At query | `TableDictionaryEngine.cpp:486`, `:780` |
| 大易二碼 | At candidate build | `DayiTwoCode.cpp:150` |
| 行列 Unicode extension scopes | At search. They add more tables. | `CompositionProcessorEngine.cpp:513-545` |

This report did not verify whether each filter also applies to custom tables and phrases.

### 6.3 Text filter

- 繁簡 applies only to output. See section 1.
- Smart learning stores the 繁 text (`CandidateHandler.cpp:267-285`, `:631-636`).
- Full-width mode maps ASCII at output (`KeyHandler.cpp:1069`, `:1161-1162`).
- 注音 punctuation is a candidate source from `bpmf-punctuations.cin`.

A text filter at the three call sites of section 1 fits the plan. Learning must run on the text before the filter.

### 6.4 lime-core or C++ today

| Step | Place today |
|---|---|
| Key filter (注音, Shift, 行列, 大易, 倉頡) | C++ |
| Table search | C++. lime-core supplies database rows for 大易, 倉頡 and smart selection. |
| Candidate filter | C++ |
| Smart selection, ranking, learning | lime-core with `DimeRustSession`. C++ (`SmartSelection.h`) otherwise. |
| 繁簡, full-width, punctuation | C++ |

## What DIME asks of lime-core

1. A C function that converts UTF-16 text 繁 to 簡. State if the length can change.
2. A table with a known source and license.
3. A C query for emoji by word or tag, with a limit and a stable order.
4. A C call that records emoji use. It must do nothing in an AppContainer.
5. Lazy load and small memory use in each process.
6. Read-only use of installed data.
