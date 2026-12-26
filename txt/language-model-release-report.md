# Language model without UD Chinese-GSD: release candidate

## Result

**This section describes the first model without GSD (commit `cd11bdf`). A newer model replaced it. See the next section.**

The new model is ready for a release. It has no data from UD Chinese-GSD and no share-alike data.

- File: `installer/lime.db`, commit `cd11bdf`. `build/lime.db` has the same bytes.
- Size: 17,035,264 bytes. The present model has 16,232,448 bytes.
- SHA-256: `1005ec3e4739804c834594b9b6e389200d62717316af6cbbda12ecdd24eba3de`
- Versions: `user_version` 3 and `model` 3, as before. `ngram_data` is 1.
- Contents: 188,401 words, 80,195 word pairs, 147,275 readings and 115,575 extra character pairs.
- On neutral text there is no loss outside the range of chance for the four input methods. On news it is better.
- Two builds gave the same bytes. The network was blocked during these builds. One build takes about 55 seconds.

Build it again with `python scripts/build_phrase_db.py`.

## The model without the filters for contact lines, events, and offices (2026-12-26)

**This model is now in `installer/lime.db`. The sections below describe the models before it.**

The builder no longer has these two filters:

- The filter for contact lines (`contact_line`). It left out lines with a telephone number or an address.
- The filter for names of events and offices (`EVENT` with `OFFICES`).

Good words such as 聯絡電話, 統一編號, and 新北市政府 were missing because of them. The filter for names of private persons stays.

- Model: 19,275,776 bytes, SHA-256 `a91f1251e6493da0c470169b7c7cce919c6cd9ec5b9e3e472fa0bbcdfb13af6a`. Two builds gave the same bytes.
- `installer/lime.db`: 40,361,984 bytes, SHA-256 `c32a874e2df9baf7d3d49d42b07b4e2facb01d9603e1b89a6825ae32a6cc8ae6`. Two builds gave the same bytes. `ngram_data` is 3.

| Part | Before | Now | Change |
|---|---:|---:|---|
| Words | 188,782 | 188,812 | 35 new, 5 gone |
| Word pairs | 156,480 | 156,525 | 65 new, 20 gone |
| Extra character pairs | 111,226 | 111,274 | 170 new, 122 gone |
| Readings | 147,270 | 147,270 | 10 with another value |
| `ngram`, all rows | 603,758 | 603,881 | Most scores change by a very small amount, because the total count is larger. |
| `related` | 93,393 | 93,396 | 97 new, 94 gone |
| `cj` | 119,087 | 119,089 | 2 new codes: `viyuz` and `yzylm`. 291 rows have another `basescore`. |
| `TCFreq.cin` | 8,790 | 8,790 | 245 characters with another value |

**New words:** 不要相信、丹娜絲颱風、全民參與、卓院長、南投縣政府、可洽、唐部長、執行成效、客服專線、專案辦公室、尋求專業、屏東縣政府、彰化縣警察局、應立即、新北市政府、林部長、業務專區、檢舉專線、統一編號、總統賴清德、聯絡資訊、聯絡電話、自身財產安全、臺中市政府、臺南市政府、苗栗縣三義鄉、蔡英文總統、賴清德總統、賴總統、跨縣市、逕洽、選舉期間、鄭副院長、青年返鄉、高雄市美濃區.

**Words that are gone:** 小撇步, 開幕儀式, 立即通知, 資訊透明, and 非必要. They are normal words. Another rule now leaves them out: a word from the texts needs 12 places and a cohesion of 2 or more.

- 小撇步 and 開幕儀式 have 11 places. The limit for the text of each source is the same, and the contact lines now use a part of it. So the last articles do not count.
- 立即通知 (1.992), 資訊透明 (1.995), and 非必要 (1.989) have a cohesion just below 2.

The present rows of `cj`, `array`, `array40`, and `phonetic` have the same place as before. The two new codes are at the end of `cj`.

**Accuracy:** the eight texts have 131,073 characters in total. Each number is the change of the correct characters.

| Text | Characters | 注音 | 大易 | 大易, two keys | 行列 |
|---|---:|---:|---:|---:|---:|
| gsd-dev | 16,513 | 0 | 0 | 0 | 0 |
| gsd-test | 15,588 | 0 | 0 | −1 | 0 |
| MozTW, held out | 19,796 | −4 | 0 | −2 | 0 |
| News | 20,014 | +6 | 0 | +2 | 0 |
| Tatoeba | 16,155 | −1 | 0 | +1 | 0 |
| Stories | 20,009 | −1 | 0 | 0 | 0 |
| News of four more agencies | 20,045 | +2 | 0 | 0 | 0 |
| Tatoeba, new sentences | 2,953 | +1 | 0 | +1 | 0 |

Of the 32 groups, 6 are better, 21 are equal, and 5 are worse. All changes are inside the range of chance. The largest loss is 4 of 19,796 characters.

**Tests:** the DIME tests and the upgrade tests ran in a test VM with the new `lime.db`.

| Test | Result |
|---|---|
| DIME tests that read the database or the tables, x64 and Win32 | 189 of 189 on each platform |
| Upgrade from a used database with `ngram_data` 1, and from one with 2 | The learning, the phrases, and the own words stay. This includes the learning of the 5 words that are gone. |
| Backup and restore | All checks passed |
| Unit tests of lime-core | 423 of 423 |

- One check of the group `renew` in `test_common_database.py` needs more than 500 old words that the new model does not have. Here only 5 are gone, so this check cannot pass. The check with a learned old word needed a small change of the script, because the 5 words have three or four characters.
- Two checks of the group `pairs` fail with the message `no-list`. They fail in the same way with the `lime.db` before this change. The supplied file has no list of the LIME pairs.
- The new `TCFreq.cin` needs a new entry in `src/DIMESettings/SuppliedTables.h`. Without it, the test `WildcardOrderComesFromTheModel` fails. So build the programs again for a release.

## The model without the filter for names (2026-12-25)

**A newer model replaced this model. See the section above.**

The builder no longer has the filter for names of persons (`like_name`). All other rules are the same.

- Model: 19,271,680 bytes, SHA-256 `5737f4a05a05f8a2ca78b80d5bec364a3b05629adf69e18ee838037dd9526b6c`. Two builds gave the same bytes.
- `installer/lime.db`: SHA-256 `a404b44eb1b8058a0efcc4899f5e103444a9c2f5090e2644a8fe4d850f7c912e`. Two builds gave the same bytes. `ngram_data` is 2.

| Part | Before | Now | Change |
|---|---:|---:|---|
| `ngram` | 603,371 | 603,758 | 387 new words, 391 readings with a higher score. No row is gone, and no score is lower. |
| `related` | 93,301 | 93,393 | 104 new rows, 12 rows gone, 10 rows with another value |
| `cj` | 119,087 | 119,087 | 492 rows with another `basescore`. The order of the rows is the same. |
| `TCFreq.cin` | 8,788 | 8,790 | 2 new characters |

The code, the word, and the place of each row are the same in `cj`, `array`, `array40`, and `phonetic`.

**Accuracy:** the eight texts have 131,073 characters in total. Each number is the change of the correct characters.

| Text | Characters | 注音 | 大易 | 大易, two keys | 行列 |
|---|---:|---:|---:|---:|---:|
| gsd-dev | 16,513 | +2 | 0 | +1 | +1 |
| gsd-test | 15,588 | 0 | 0 | 0 | 0 |
| MozTW, held out | 19,796 | 0 | 0 | 0 | 0 |
| News | 20,014 | +1 | 0 | +9 | 0 |
| Tatoeba | 16,155 | 0 | 0 | 0 | 0 |
| Stories | 20,009 | 0 | 0 | 0 | 0 |
| News of four more agencies | 20,045 | 0 | 0 | +8 | +2 |
| Tatoeba, new sentences | 2,953 | 0 | 0 | 0 | 0 |

No group is worse. Only the change of +8 is outside the range of chance.

## The shipped model and its tests

`installer/lime.db` is now the version without our own words (commit `70d21b9`). It has 19,255,296 bytes and the SHA-256 `36a4ebf55c1fad3a5f073e89f827a66f093e0619f546c8c33734fb8c3183cc67`. The same commit has the notices.

All tests ran in a test VM with the Release files of this PC.

| Test | x64 | Win32 |
|---|---|---|
| Full suite, C++ core | 817 of 817 | 817 of 817 |
| Full suite, Rust core | 851 of 851 | 851 of 851 |
| COM, TSF and table file tests again, C++ core, DIME.dll registered | 79 of 79 | 79 of 79 |
| COM, TSF and table file tests again, Rust core, DIME.dll registered | 79 of 79 | 79 of 79 |
| Rust unit tests, all features | 89 passed, 1 ignored | 89 passed, 1 ignored |
| Rust unit tests, release | 52 of 52 | 52 of 52 |
| Interface test | passed | passed |
| C++ and Rust, model entries | 603,371 equal | 603,371 equal |
| C++ and Rust, selection trace | 952 lines equal | 952 lines equal |

- **No test failed, and no expected value changed.**
- `SmartPhoneticPassage` gives 93 of 95 in all four suites. It needs 91.
- Some COM and TSF tests skip themselves in the full suites, because DIME is not installed in the VM. In the run with the registered DLLs, no test skipped itself. The registration is removed again.
- `RowLabels_Dpi200` failed one time in the test of the model before this one. No suite had this failure now.
- The ignored Rust test needs its own seed file. Debug files were not tested.

## Rare readings of phrases in 注音: cause and proposal

**Recommendation: correct the engine in this release, if the full VM test runs again after the change.** The correction is about 25 lines in each core. It needs no change of the data. On all three neutral texts, 注音 gets 0.37 to 0.45 points better, outside the range of chance. The other input methods do not change, because DIME gives reading shares only in 注音. lime-core and DIME are not changed now. lime-core has the final correction since commit `a481eba`. The patch of the prototype is removed.

### Cause

DIME gives each single character a share for its reading. For example, 他 has two readings in `installer/bpmf-ext.cin`: ㄊㄚ (share 0.88) and ㄊㄨㄛ (0.12). 的 has ㄉㄜ˙ (0.47), ㄉㄧˊ (0.47) and ㄉㄧˋ (0.07). The share comes from the place of the character in the list of each reading. Two paths in the engine lose this share:

1. **Phrases of the empty context.** `Graph::extend` in `src/rust/src/selection.rs` and `extend` in `src/SmartSelection.h` accept a phrase if each character is in the list of its key. They do not look at the reading. The phrase gets its full score.
2. **Pairs.** `Graph::add` replaces the score of the second word with the score of the pair. The share of the second word is then lost.

The model has the correct readings: 他的 has only the row ㄊㄚ ㄉㄜ˙, and 拖地 has ㄊㄨㄛ ㄉㄧˋ. But a reading row only adds a path with a bonus of 0.75. It does not stop the path without a reading.

**The trial (DIME 38de728) has the fault too.** Its engine has the same code. In its `lime.db`, 他的 has no row in the empty context, so there the pair 他 → 的 causes the error. In the new model, the phrase and the pair both cause it.

### How often

I typed each key sequence of a listed word alone (133,847 sequences). "Lost" means: the result is a phrase of the empty context with a rare reading, and the word list does not have it for these keys.

| Words with a score of | New model: words | Lost | Trial: words | Lost |
|---|---:|---:|---:|---:|
| -5 or more (10 in a million) | 7,048 | 24 | 6,846 | 22 |
| -6 or more (1 in a million) | 33,777 | **276** | 31,286 | **221** |
| All | 133,847 | 2,640 | 133,847 | 2,535 |

The pairs cause 43 more losses at -6 or more in the new model, and 46 in the trial.

The 30 most common in the new model (一向 has two key sequences):

實踐 → 時間, 有些 → 那些, 近日 → 進入, 大地 → 大的, 一向 → 一樣 (two times), 適用 → 使用, 到的 → 到底, 義務 → 食物, 快要 → 快樂, 報到 → 報導, 意象 → 一樣, 移植 → 一直, 十七 → 時期, 座位 → 作為, 魔法 → 無法, 低聲 → 提升, 公公 → 公共, 常態 → 長大, 負債 → 負責, 熱血 → 熱解, 預言 → 語言, 計時 → 其實, 攻勢 → 共識, 福氣 → 夫妻, 不盡 → 不僅, 一篇 → 一片, 小弟 → 小的, 領到 → 領導, 視障 → 市長.

The proposal corrects all of them except 熱血.

### Solutions

Change of the correct characters in points, new model, 36,731 + 40,054 + 32,392 characters. "Wrong words" are words with a score of -6 or more that give a result outside the word list.

| Solution | MozTW | News | Tatoeba | Wrong words | Change |
|---|---:|---:|---:|---:|---|
| Now | 94.81 % | 94.87 % | 95.48 % | 501 | |
| Only phrases with a reading row | -0.31 ± 0.15 | -0.42 ± 0.17 | -0.05 ± 0.12 | 236 | engine |
| The same, but only if the word has a reading row | +0.35 ± 0.08 | +0.35 ± 0.10 | +0.23 ± 0.08 | 242 | engine and data |
| Data only: higher reading rows for the correct words | +0.16 ± 0.06 | +0.06 ± 0.07 | +0.06 ± 0.05 | 230 | data |
| Deduction for phrases | +0.31 ± 0.08 | +0.28 ± 0.09 | +0.21 ± 0.07 | 289 | engine |
| **Deduction for phrases and pairs** | **+0.45 ± 0.10** | **+0.41 ± 0.09** | **+0.37 ± 0.10** | **203** | engine |

- **Only reading rows is worse.** 15,102 phrases with a score of -6.5 or more have no reading row. Only 5,984 of them stay correct. Now it is 12,445, and with the proposal 12,728.
- **Data only is weak.** It also gives wrong scores to the reading rows of rare words. The scores of the empty context cannot change for this, because 大易, 二碼 and 行列 use them. To remove rare readings from the table is not possible, because then the user cannot type the character.
- With the plain tones of 一 and 不 the proposal gains the same: +0.45, +0.40 and +0.36.
- In the trial model the proposal gains +0.48 ± 0.10, +0.44 ± 0.11 and +0.32 ± 0.10. In the candidate with the joined scores it gains +0.46 ± 0.10, +0.41 ± 0.09 and +0.36 ± 0.10.
- Of 541 changed places in the texts, 373 are better, 68 are worse and 100 are equal. Some of the worse ones are only 台 and 臺.

**Phrases with a real second reading still work.** They have a reading row, and a reading row gets no deduction. 重慶, 音樂, 銀行, 目的 and 似的 are correct before and after. So are 睡覺, 會計, 歸還, 愛好, 參加, 處長 and 傳記. I tested 1,273 key sequences of common words with a second reading: 1,177 are correct now and 1,188 with the proposal. One is new wrong: 看得 gives 看的. Of all listed words, 6 rare ones are new wrong and 2,063 are repaired. 人參 gives 人身 before and after.

### Real engine and time

I put the proposal into a temporary copy of lime-core 7c7c569. The accuracy is the same as in the Python copy: 95.26, 95.28 and 95.85 percent. All unit tests of the core pass (52, and 89 with all features, 1 ignored).

Time for each key, with the full table and 5,395 keys, six alternating runs of each program:

| Program | Median of a run, lowest to highest | Lowest mean |
|---|---|---:|
| Now | 0.74 to 1.87 ms | 0.93 ms |
| Proposal | 0.73 to 2.03 ms | 0.90 ms |
| Only reading rows | 0.72 to 1.16 ms | 0.94 ms |

The PC had other work, so the runs differ much. I see no difference between the programs. The data solution uses the present engine. I did not measure the time of the solution that needs a list of the words with a reading row.

### The rule of the proposal

- A phrase of the empty context gets the sum of the reading shares (as logarithms) of its characters.
- A pair gets the shares of its second word.
- There is no deduction for reading rows, for phrases that the user imported, for words and pairs that the user taught, and for a character that the user selected.

### The shares of LIME

LIME calculates the shares from the phrases with a known reading. I did the same with this model, with six rounds, 1/1000 as the minimum, and the five characters 的, 個, 了, 一 and 不.

- **The shares alone do not correct 拖地 in the new model.** The phrase 他的 does not use them. They correct it in the trial, because there only the pair causes it. On the texts they do not help: -0.08 ± 0.08, -0.02 ± 0.07 and -0.17 ± 0.10.
- **With the proposal they also correct 拖地, but the texts do not get better.** The changes against the proposal with the shares of the table are -0.04 ± 0.09, +0.06 ± 0.08 and -0.23 ± 0.13. The loss on Tatoeba is outside the range of chance. For words typed alone they are better: 149 wrong words and not 203.
- **One table can serve both, but it is not necessary now.** The model can store a share as a reading row of one character, for example `@2u4` with 的. The present engine ignores such a row if the user did not teach it. Before 智慧選字 uses it, the minimum needs new measurements. Full shares for one reading are a risk for 一 and 不, because many people type them with the changed tone. With these tones, the shares lose 0.38 ± 0.13 points on Tatoeba against the proposal.

### Work and risk

1. Make the same change in lime-core and in `src/SmartSelection.h`. The parity tests compare them.
2. Add tests: 拖地, 義務, 適用, 重慶, a taught pair, an imported phrase and a selected character.
3. Run the full VM test. `SmartPhoneticPassage` can give a different number.
4. LIME uses the same core. It gets the correction only if it gives the reading shares to the core.

I did not test the C++ core. The order of the menu can change too, and I did not measure this.

Repeat: `python scripts/evaluate_rare_readings.py`, and `--model A` for the trial.

## Joined scores of common phrases: a candidate for a later release

國家教育研究院 counts 不 + 是 as two words. So the phrase 不是 had the score -7.22, but the word 不 and the pair 不 → 是 together have -2.91. The new switch `--joined` corrects such scores.

**Recommendation: use it in a later release of DIME.** The conversion does not change in a measurable way. The gain is in the associated phrases, but DIME does not show that list from `lime.db` now. Only the tests call `complete` in `src/SmartSelection.h`. The change is ready for the version that shows the list. A release needs the full VM test. If the present model is released first, the new model also needs `ngram_data` 2.

| Item | Value |
|---|---|
| File | `build/lime-candidate-joined-1.db` (`-2.db` is the second build, with the same bytes) |
| Command | `python scripts/build_phrase_db.py build/lime.db --joined` |
| Size | 19,255,296 bytes, the same as the present model |
| SHA-256 | `b180eae5e572969d1dc5f20f0778e8b1eedaf09596bd4da1643bff98dc65bfd9` |
| Changed rows | 926 of 603,371. All are phrases of 2 to 4 characters in the empty context. No score is lower. |
| Not changed | Sources, pairs, reading rows, `ngram_data` 1 |

Without the switch, the builder still makes the present model `36a4ebf5…`. `installer/lime.db` and `build/lime-candidate-1.db` are not changed.

### The rule

1. The phrase is a row, has 2 to 4 characters, and occurs 3 times or more in the texts as two or more words.
2. It occurs at the start of 2 sentences or more and at the end of 2 sentences or more, and each number is 1 percent of all its places or more. 的人 never starts a sentence and 是不 never ends one. A place next to a number or a removed name does not count.
3. It does not start with 的, 年, 月, 日 or 並 as a word. It does not end with a word such as 不, 於, 以 or 將.
4. Each join has a pair in the model. The score is the best way to build the phrase, with the rule of the engine for a missing pair.
5. The remaining mass of the last word is deducted. The engine deducts it after 是, but not after the phrase 不是. With this deduction, both ways cost the same before the next word, so the same evidence does not count two times.
6. The score stays below a word that has the same keys, if the higher score causes a new error in 注音.

Rule 5 also gives the correct scale. I compared the scores with the real number of places in the texts. The median difference is -0.41 for normal words, -1.00 for these phrases before, -0.39 with rule 5 and -0.18 without it. So 不是 gets -3.47 and not -2.91.

### Variants that I did not use

Development texts, change of correct characters in points for 注音. News has 116,000 characters.

| Variant | News | Result |
|---|---:|---|
| No deduction | -0.022 ± 0.013 | worse |
| Fixed deduction of 0.35 | -0.014 ± 0.011 | worse |
| Fixed deduction of 0.5 | -0.011 ± 0.010 | worse |
| Rule 5, without rule 6 | -0.012 ± 0.010 | worse: 有個 became 那個, 亦可 became 一顆 |
| Without rule 2 (4,143 phrases, deduction 0.25, 45,000 characters) | -0.09 ± 0.04 | worse |
| Also the reading rows (no deduction, 12,000 characters) | -0.05 ± 0.05 | worse on MozTW: -0.07 ± 0.06 |
| **Rules 1 to 6** | -0.006 ± 0.008 | used |

A minimum of 10 places gave the same result as 3. Phrases of up to 8 characters gave the same result as 4.

### Conversion against the present model

Test texts, change of correct characters in points. The numbers of characters are 36,731 (MozTW), 40,054 (news) and 32,392 (Tatoeba).

| Method | MozTW | News | Tatoeba |
|---|---:|---:|---:|
| 注音 | -0.003 ± 0.005 | +0.005 ± 0.007 | +0.006 ± 0.012 |
| 大易 | 0 | 0 | 0 |
| 二碼 | 0 | 0 | 0 |
| 行列 | 0 | 0 | 0 |

- Only four places in these texts are different, all in 注音. Three are better (for example 不適感你說 → 不是和你說), and one is worse (有天 → 那天).
- **The pair to the next word is safe.** The four characters after a changed phrase have 8,260 correct characters before and 8,261 after, of 8,584. In the other methods they are equal.
- **Words typed alone in 注音.** I converted all 130,282 key sequences of listed words with 2 to 4 characters. Five results are different. One word is a new error: 不識時務 gives 不是食物, with two key sequences. The other three were wrong before or have the same keys (翌年 and 一年).
- I looked at the test texts two times. The first version was also inside the range of chance, but it changed 打錯號碼了 to 打錯好嗎了. I corrected rule 6 with the development texts and the word list, and then repeated the test.
- These numbers come from the Python copy of the conversion rules. The new file had no test in DIME.

### Places of the phrases

"Same start" is the place in the list of words with the same first character.

| Phrase | Score before | Score after | Place in all words | Same start |
|---|---:|---:|---|---|
| 不是 | -7.22 | -3.47 | 139,773 → 158 | 923 → 6 |
| 他的 | -4.35 | -3.56 | 1,764 → 198 | 3 → 2 |
| 還有 | -5.36 | -3.66 | 14,057 → 284 | 18 → 2 |
| 都會 | -5.13 | -3.97 | 9,008 → 741 | 13 → 2 |
| 很好 | -7.74 | -4.17 | 178,476 → 1,274 | 95 → 6 |
| 你好 | -5.68 | -5.21 | 24,219 → 10,863 | 15 → 11 |
| 就是 | -3.64 | -3.64 | 255 → 261 | 2 → 2 |
| 部長 | -4.55 | -4.55 | 2,701 → 2,861 | 6 → 6 |
| 委員 | -4.22 | -4.22 | 1,320 → 1,401 | 2 → 2 |
| 那麼 | -3.31 | -3.31 | 89 → 90 | 1 → 1 |
| 表示 | -2.94 | -2.94 | 18 → 18 | 1 → 1 |
| 不少 | -3.67 | -3.67 | 295 → 303 | 7 → 8 |

- **Parts of sentences get no higher score.** 是不, 的問題, 我不, 天都 and 日至 keep their scores. 的人 is not a row. 是不 goes from place 2 to 5 after 是.
- I read the 100 phrases with the largest change. No part of a sentence is in the list. The weakest ones are 自今, 下同 and 項次, which are formal words. The list starts with 不是, 很好, 兩年, 環境部, 一年, 極大, 正是, 少用, 跟風 and 本局.
- Rule 6 holds back some common phrases: 這個 gets -3.75 (the full score is -3.13), 那個 -4.19 (-3.50) and 好嗎 -4.10 (-3.49).
- Rule 2 is careful. For example, 這是 keeps -4.36, because only 4 of its 997 places are at the end of a sentence. This can be one reason for 926 phrases here and 1,173 in the count of the other worker. I did not compare the two lists.

### Associated phrases

How often does the text continue with one of the first items of the list for the last character? Percent, with the change in points.

| Text | First item | First 5 | First 10 |
|---|---:|---:|---:|
| News | 16.66 (+0.08 ± 0.03) | 33.57 (+0.18 ± 0.09) | 39.35 (+0.12 ± 0.11) |
| MozTW | 14.78 (+0.16 ± 0.07) | 30.51 (+0.34 ± 0.13) | 37.04 (+0.31 ± 0.12) |
| Tatoeba | 15.82 (+0.36 ± 0.08) | 29.70 (+0.79 ± 0.17) | 35.86 (+0.68 ± 0.15) |

All nine changes are better, outside the range of chance.

### A fault of the engine that remains

The section "Rare readings of phrases in 注音" has the full analysis and a proposal.

In 注音, a phrase in the empty context matches also the rare readings of its characters, and the engine does not deduct for this. So the keys of 拖地 (ㄊㄨㄛ ㄉㄧˋ) give 他的, in the present model too. A correction in the engine can make rule 6 unnecessary. Then 這個 and 那個 can get their full scores. I did not test this.

Repeat: `python scripts/evaluate_release_model.py --build F F-held J J-held`, then `--test --joined --size 40000`, then `python scripts/evaluate_joined_phrases.py`. The results are in `txt/language-model-joined-results.json`.

## The last build: two versions

The candidate is now the version without the stories. The owner accepted the loss of 0.09 points for 注音 on News. The version without the words is now in `installer/lime.db`. The version with the words did not have a VM test.

| Version | Command | Bytes | SHA-256 |
|---|---|---:|---|
| Without our own words (default) | `python scripts/build_phrase_db.py build/lime.db` | 19,255,296 | `36a4ebf55c1fad3a5f073e89f827a66f093e0619f546c8c33734fb8c3183cc67` |
| With the 12 words | `python scripts/build_phrase_db.py build/lime.db --own-words` | 19,263,488 | `d7508fe4343d5503ece7ac9e2d8c96d89ed1626c060ada11b033ac34b97e5bad` |

I built each version two times, and the bytes were the same. The files are `build/lime-candidate-1.db` and `-2.db`, and `build/lime-candidate-own-words-1.db` and `-2.db`. The version without the words has the same bytes as the file in the section "The candidate without the stories".

**The words.** They are in `scripts/own_words.txt`, with their readings. The switch adds 12 words and 11 readings. 對等關係 already had a reading. No other row changes.

甲乙丙丁 was the 13th word. I removed it, because in 二碼 it changed 甲乙丙可以參加 to 甲乙丙丁以參加. Without it, this text is correct.

**Difference in the tests.** I measured this with 13 words, before I removed 甲乙丙丁. There is none. All 20 pairs of a text and a method have the same number of correct characters and sentences, and the next-word lists have the same hit rates. The number of correct characters did not change in any test text.

**Same reading or same keys.** No other word in the model has the same reading as one of the words, or can have the same keys in 大易, 二碼 or 行列. I also converted each word alone:

| Method | Without the words | With the words |
|---|---:|---:|
| 注音 | 11 of 12 | 12 of 12 |
| 大易 | 12 of 12 | 12 of 12 |
| 二碼 | 9 of 12 | 10 of 12 |
| 行列 | 12 of 12 | 12 of 12 |

- So most of the words already convert correctly. The switch repairs 洗臉巾 (before: 洗臉今 and 洗臉需).
- In 二碼, 好運來 still gives 好過來, and 對等關係 gives 對的關係. These texts are more common, so this is correct.
- The score is -7.5, the lowest score of the McBopomofo phrases. I first used -7, but then 好運來 replaced 好過來 in 二碼.

**The switch.** The owner decided on 2026-12-23 that the words stay out. The switch stays off. If this decision changes, do these steps:

1. Build with `--own-words`, and compare the SHA-256.
2. Copy the file to `installer/lime.db`. In the same commit, change the counts in `docs/SMART_SELECTION.md`, and add a row for `scripts/own_words.txt` to its table of sources.
3. Run the full test in the VM.

**The stories.** They are not in the builder, the source list or the notices. The two PDF files and their two text files are in `build/model-sources-not-used`. That is four files. `build/model-sources` also has the file `insure`, which is not in the list and which the builder does not read.

The next two sections are the history of this decision. They describe the version with the stories.

## Everyday language: the new candidate

**Recommendation: use this candidate for the last build.** It brings most of the everyday items back, and no input method becomes worse on neutral text. It is not in `installer/lime.db`. `installer/lime.db` is still the file of commit `cd11bdf`.

- File: `build/lime-everyday-1.db`, 19,693,568 bytes. SHA-256: `a4c2260d13c6ee42c52828ba00aea351217a565e61a7f8d45d36e19e171781ba`. Two builds gave the same bytes.
- Contents: 188,448 words, 162,526 word pairs, 147,270 readings and 120,243 extra character pairs.
- It includes the rules for wrong forms (`e99ea72`). It does not include the 13 words. The limit of 20 MB leaves about 300 KB for them.
- Changes: traditional sentences of Tatoeba, five stories of 法務部矯正署, and half weight for pairs from the news.

**Important: DIME does not show these lists now.** The 聯想 window reads `Phrase.cin` or the section `[Phrase]` of Windows. It does not read the pairs of `lime.db`. In DIME, the pairs only help the conversion. LIME makes its list of suggestions from this model, so LIME gets the better lists.

### Next text in the list

The numbers are the percent of places where the text continues with one of the first 1, 5 or 10 items. A place without a list counts as a miss.
"After a word" means a word of two or more characters. The lists have only the pairs of the model.

| Text | Model | After a character, 1 / 5 / 10 | After a word, 1 / 5 / 10 |
|---|---|---|---|
| News | Old model | 1.52 / 3.72 / 5.36 | 4.87 / 9.48 / 11.15 |
| News | Present new model | 1.63 / 3.98 / 5.20 | 7.99 / 16.12 / 19.89 |
| News | N + Tatoeba | 1.64 / 4.18 / 5.42 | 8.09 / 16.79 / 20.61 |
| News | N + Tatoeba + stories | 1.71 / 4.18 / 5.47 | 8.19 / 17.04 / 20.96 |
| News | **Candidate** (news weight 0.5) | 1.60 / 3.98 / 5.34 | 7.73 / 16.99 / 20.79 |
| MozTW | Old model | 3.53 / 8.71 / 11.01 | 11.20 / 21.07 / 24.13 |
| MozTW | Present new model | 2.80 / 6.73 / 8.94 | 10.85 / 20.69 / 24.74 |
| MozTW | N + Tatoeba | 3.33 / 7.39 / 9.63 | 11.51 / 22.53 / 26.93 |
| MozTW | N + Tatoeba + stories | 3.44 / 7.49 / 9.69 | 11.95 / 23.13 / 27.58 |
| MozTW | **Candidate** (news weight 0.5) | 3.54 / 7.59 / 9.91 | 12.31 / 23.61 / 27.95 |
| Tatoeba, test part | Old model | 5.61 / 11.32 / 14.51 | 8.12 / 15.08 / 18.01 |
| Tatoeba, test part | Present new model | 4.16 / 8.91 / 11.13 | 7.05 / 14.01 / 16.73 |
| Tatoeba, test part | N + Tatoeba | 5.64 / 12.52 / 16.24 | 13.82 / 26.43 / 32.08 |
| Tatoeba, test part | N + Tatoeba + stories | 5.85 / 13.02 / 16.61 | 14.01 / 26.90 / 32.71 |
| Tatoeba, test part | **Candidate** (news weight 0.5) | 6.13 / 13.47 / 17.02 | 14.37 / 26.71 / 32.25 |

- Change of the candidate from the old model, first five, in points: News +0.26 ± 0.35 (character); News +7.52 ± 1.24 (word); MozTW -1.12 ± 0.32 (character); MozTW +2.54 ± 0.84 (word); Tatoeba, test part +2.15 ± 0.44 (character); Tatoeba, test part +11.63 ± 1.26 (word).
- On MozTW, after a character, the candidate is still 1.12 points below the old model for the first five. It is above the present new model there.
- The test part of Tatoeba has the same style as the source, so its gain is larger than for other everyday text. I removed test sentences that share more than half of their text with a sentence of the model.
- A fairer sign is the model with the stories and without Tatoeba. On development sentences of Tatoeba it gains 2.3 points after a character and 3.3 after a word, for the first five, from the present new model.

**News weight.** On the development texts I tried 1, 0.5, 0.3 and 0.15. Less weight helps everyday text a little: 13.1, 13.5, 13.6 and 13.8 percent in the first five after a character. After a word, news falls: 17.8, 17.3, 17.1 and 15.8. So I took 0.5.

### Conversion

| Text | Method | Old | Present new | Candidate | Change from old | Change from present new |
|---|---|---:|---:|---:|---:|---:|
| News | 注音 | 94.39 | 95.02 | 95.17 | +0.78 ± 0.24 | +0.15 ± 0.09 |
| News | 大易 | 99.79 | 99.87 | 99.88 | +0.08 ± 0.05 | +0.00 ± 0.03 |
| News | 二碼 | 95.91 | 96.43 | 96.49 | +0.58 ± 0.26 | +0.06 ± 0.13 |
| News | 行列 | 99.41 | 99.67 | 99.68 | +0.27 ± 0.09 | +0.00 ± 0.02 |
| MozTW | 注音 | 94.49 | 94.60 | 94.65 | +0.16 ± 0.21 | +0.04 ± 0.16 |
| MozTW | 大易 | 99.74 | 99.76 | 99.74 | +0.01 ± 0.04 | -0.02 ± 0.03 |
| MozTW | 二碼 | 95.31 | 95.43 | 95.65 | +0.34 ± 0.19 | +0.22 ± 0.14 |
| MozTW | 行列 | 99.60 | 99.64 | 99.66 | +0.07 ± 0.06 | +0.03 ± 0.04 |
| Tatoeba, test part | 注音 | 94.26 | 94.39 | 95.62 | +1.37 ± 0.27 | +1.23 ± 0.26 |
| Tatoeba, test part | 大易 | 99.70 | 99.68 | 99.81 | +0.11 ± 0.07 | +0.12 ± 0.07 |
| Tatoeba, test part | 二碼 | 96.01 | 96.04 | 97.08 | +1.06 ± 0.26 | +1.04 ± 0.23 |
| Tatoeba, test part | 行列 | 99.66 | 99.70 | 99.80 | +0.14 ± 0.07 | +0.10 ± 0.05 |
| GSD test | 注音 | 91.47 | 90.58 | 90.72 | -0.74 ± 0.36 | +0.15 ± 0.23 |
| GSD test | 大易 | 99.62 | 99.53 | 99.60 | -0.02 ± 0.07 | +0.08 ± 0.05 |
| GSD test | 二碼 | 93.28 | 92.49 | 92.89 | -0.39 ± 0.28 | +0.39 ± 0.20 |
| GSD test | 行列 | 99.51 | 99.42 | 99.48 | -0.03 ± 0.09 | +0.06 ± 0.05 |
| GSD development | 注音 | 92.20 | 91.50 | 91.70 | -0.50 ± 0.30 | +0.21 ± 0.20 |
| GSD development | 大易 | 99.53 | 99.47 | 99.44 | -0.09 ± 0.06 | -0.03 ± 0.05 |
| GSD development | 二碼 | 92.79 | 92.23 | 92.56 | -0.24 ± 0.28 | +0.33 ± 0.18 |
| GSD development | 行列 | 99.24 | 99.22 | 99.25 | +0.01 ± 0.08 | +0.02 ± 0.05 |

- News, MozTW and Tatoeba have no loss outside the range of chance, from the old model or from the present new model.
- The GSD texts still show a loss from the old model: 注音 in both, 二碼 in the test set, and 大易 by 0.09 points in the development set. They favor the old model. The candidate is a little better there than the present new model.
- The weather text gives 93 of 95 in the Python copy, as the present new model does. The old model gives 91.
- I ran the complete test twice. After the first run I removed the names 湯姆 and 瑪麗, because they were in 70 lists. The numbers of the first run did not decide any option.
- The tests of DIME in the VM did not run with this file.

### The 30 most frequent characters again

New items are in bold. They were not in the list of the old model.

| Character | Old model | Present new model | Candidate |
|---|---|---|---|
| 的 | 一 人 是 時候 問題 地方 事 時間 生活 東西 | **重要** 一 生活 是 人 **方式** **數位** **關鍵** **發展** **新** | 人 時候 是 一 事 生活 時間 **重要** **說** 問題 |
| 是 | 一 不 在 由 中國 個 我 什麼 以 用 | **真的** 一 在 以 不 什麼 由 **臺灣** **因為** **指** | 一 我 **真的** 個 什麼 在 不 **誰** **你** **因為** |
| 一 | 個 種 次 條 年 位 天 名 個人 路口 | 個 種 次 年 名 **場** 位 **起來** **代** **項** | 個 種 次 天 個人 位 年 條 **場** 名 |
| 我 | 的 覺得 要 也 不 是 在 想 有 都 | 的 要 是 覺得 也 不 在 想 有 都 | 的 不 在 想 **會** 要 是 **很** 有 **一** |
| 不 | 是 知道 太 一樣 在 夠 好 懂 確定 去 | 是 **只是** 知道 **符合** **合格** **受** **建議** **需要** 一樣 **應** | 是 知道 **想** **喜歡** 太 好 在 **知** **只是** 懂 |
| 有 | 一 人 兩 很多 什麼 興趣 機會 一些 人口 多 | 一 人 機會 **許多** **任何** **可能** 興趣 什麼 多 **更多** | 一 人 什麼 很多 **著** **個** 機會 多 兩 **可能** |
| 在 | 一 這 中國 地 他 台灣 哪裡 這裡 美國 做 | 地 這 **此** **臺灣** **全球** **數位** **各** **國際** **本** **家** | 這 **我** 地 哪裡 這裡 一 **家** 他 **此** **那裡** |
| 這 | 個 是 種 一 次 兩 件 句 幾 段 | 是 個 次 種 **項** **場** 一 **類** **份** 兩 | 個 是 種 次 一 件 **本** **場** **條** **份** |
| 個 | 月 國家 問題 是 人 字 很 有 位 小時 | 月 國家 **機關** 問題 **縣市** **工作** 字 是 **以上** **政府** | 月 問題 小時 字 國家 **好** **孩子** 很 是 **小** |
| 人 | 的 在 是 都 會 與 來 和 做 可以 | 的 **機** **說** **之** 都 與 在 **及** **或** 可以 | 的 都 在 **說** 是 會 來 **不** 與 **有** |
| 就 | 會 可以 有 在 要 不 好 沒有 能 像 | 會 能 可以 有 像 在 **可** 要 不 **其** | 會 在 能 可以 像 要 有 不 **這樣** **不會** |
| 了 | 一 嗎 兩 他 這 此 三 什麼 我 許多 | 一 嗎 **讓** 許多 什麼 兩 三 **臺灣** **避免** **新** | 一 嗎 我 他 這 什麼 **她** 兩 **幾** **一下** |
| 們 | 的 都 上課 也 估計 作戰 便 只 只是 合奏 | 的 **在** 都 **一起** 也 **共同** **對** **將** **以** **為** | 的 **在** 都 **對** **很** 也 **去** **每** **一起** **可以** |
| 他 | 的 在 是 就 有 也 曾 說 以 為 | 的 也 **強調** 在 是 **表示** 以 **指出** 說 **更** | 的 在 是 說 **不** **會** **把** 有 **很** **一** |
| 來 | 了 說 自 的 看 一 做 解決 參加 吃 | 說 的 了 **臺** 看 一 參加 **台** **看看** **進行** | 說 了 的 看 **這裡** **嗎** **找** 一 **看看** 參加 |
| 以 | 此 書面 台灣 我 他 供 便 獲取 中 保證 | **確保** **維護** **保障** **避免** **降低** **提升** **強化** 書面 **實際** **一** | **確保** **維護** **避免** **保障** **降低** **一** **提升** **強化** 書面 **實際** |
| 會 | 有 被 在 是 去 的 繼續 以 和 將 | 有 **中** **造成** **產生** **導致** 在 **影響** **持續** 被 將 | 有 在 **來** **說** 去 被 是 **讓** **造成** **中** |
| 大 | 的 部分 多數 規模 了 全 台南 數據 螢幕 總統 | 的 數據 **主題** **面向** **類** **核心** **賣場** **建設** **主軸** **重點** | 的 了 數據 **主題** **面向** **筆** **批** **類** **核心** **賣場** |
| 到 | 了 現在 的 手機 日本 一 台北 家 目前 七 | 了 現在 **府** **餐桌** **位** **各** 日本 **現代** **現場** **付款** | 了 現在 **我** 的 家 **這裡** **那裡** **你** 日本 台北 |
| 要 | 去 有 來 做 怎麼 開始 先 在 是 說 | **注意** **如何** 有 **讓** 去 在 **用** 先 **特別** 來 | 去 是 做 在 有 **我** 來 **如何** **用** **注意** |
| 為 | 了 一 主 中國 此 中華 名 兩 基礎 美國 | 了 **確保** **主題** **核心** **臺灣** **例** **維護** **提升** **因應** **之** | 了 **確保** **主題** **我** **核心** **臺灣** **我們** **例** **自己** **之** |
| 時 | 的 會 至 有 以 可 就 提供 曾 表示 | **應** 表示 的 至 **止** **要** **指出** **能** **之** **許** | 的 **應** 表示 會 至 **止** **要** **指出** **能** **之** |
| 上 | 的 有 最 是 次 都 了 也 看到 還 | 的 有 **之** **所** **開** 都 **一** 是 **半** 最 | 的 有 了 **個** 最 **一** 次 **之** **所** 都 |
| 說 | 的 是 要 不 我 的話 不能 了 他 得 | 是 的 **故事** 不 要 的話 **給** 了 得 **一** | 的 他 了 是 的話 **什麼** 我 不 得 **英語** |
| 可 | 分為 用 達 作 分 見 參考 容納 將 上 | **至** **透過** **於** **依** **在** **供** **處** **撥打** **使用** **向** | **至** **透過** **於** **俗話** **依** **在** **供** **處** **撥打** **使用** |
| 也 | 有 是 可以 不 會 要 很 在 沒 沒有 | 是 **將** 有 **能** 會 可以 要 **讓** **可** 在 | 不 是 會 有 沒有 **能** **將** 可以 沒 要 |
| 中 | 的 文 有 一 被 世紀 醫 投 日 最 | 的 有 **所** **之** **也** **若** **學習** 最 **分享** **含有** | 的 有 最 **所** 一 **也** **之** **發現** **學習** **是** |
| 後 | 的 被 又 不久 在 才 站 三 也 再 | 的 **立即** 再 **之** **會** **發現** **將** **始** 才 **應** | 的 **立即** 再 **之** **會** 才 **發現** **我** **將** **就** |
| 對 | 的 這 他 外 人類 其 她 我們 發票 中 | 外 **人體** **此** **臺灣** **環境** 人類 **未來** 其 **一** **健康** | **我** 他 的 外 **你** 這 她 **此** 我們 **吧** |
| 生 | 於 了 的 孩子 學院 不 人數 小型 小孩 巧克力 | 了 **損害** 的 **老** 不 孩子 小孩 巧克力 **給** **而** | 了 的 **最** **你** **在** 小孩 **吃** **得** **老** **多** |

| Count | Old model | Present new model | Candidate |
|---|---:|---:|---:|
| Items, 30 characters | 300 | 300 | 300 |
| Not in the old list | 0 | 166 | 138 |
| Style of the news, fixed rule | 5 | 47 | 22 |
| Items for each of 2,000 characters | 4.5 | 3.6 | 5.2 |
| Characters of 2,000 without a next word | 419 | 566 | 307 |

- The fixed rule counts words that are 5 times more frequent in the news than in the NAER list. I wrote the count again, and it now gives 47 for the present new model. The earlier count was 39. Compare only the numbers in this table.
- 的時候, 不好 and 在哪裡 are back in the first ten. **要怎麼 is not back.** It is in the model, but not in the first ten.
- The lists of 以, 為, 時 and 可 still have the style of the news. These characters are formal, and everyday text has few pairs for them.

### The rule of LIME

The rule of LIME has two parts. I measured both on the development texts, with one list that has the ends of words and the next words together. "Windows" is the list that DIME shows now without `Phrase.cin`. First five, in percent:

| List | News, character | Tatoeba, character | News, word | Tatoeba, word |
|---|---:|---:|---:|---:|
| Windows `[Phrase]` | 32.25 | 22.71 | 0 | 0 |
| Only next words of the candidate | 3.82 | 13.51 | 17.68 | 26.08 |
| Both, weight 0.1 | 34.24 | 31.22 | 15.31 | 23.99 |
| Both, weight 0.3 | 34.38 | 33.65 | 16.62 | 25.19 |
| Both, weight 0.3, times root of the length | 34.04 | 33.29 | 16.52 | 24.44 |
| Both, weight 1 | 33.37 | 34.22 | 17.92 | 25.91 |

- **The higher weight after a word also helps here.** From 0.1 to 0.3 it gives about 1.2 to 1.3 points. A weight of 1 gives more.
- **The root of the length does not help this number.** It loses 0.1 to 0.8 points. It puts longer items first, and one long item saves more keys. This measurement does not count that.
- The rule decides the order of a list. It does not belong in `lime.db`, because the same scores also decide the conversion.
- So the rule does not fit the 聯想 lists of DIME today. DIME would first need a list from `lime.db`. That is a change of the program, and I did not make it.
- Such a list looks useful: for everyday text it finds 33.7 percent in the first five, and the Windows list finds 22.7. The Windows list has nothing after a complete word. A person with an own `Phrase.cin` sees other lists.

### New sources

| Source | License, read at the source | Use |
|---|---|---|
| Tatoeba, export of 2026-12-19 | CC BY 2.0 FR. The CC0 file has one Chinese sentence. No share-alike. | 31,572 sentences, 337,376 characters |
| 法務部矯正署, 小說文藝創作合輯《長路》, data.gov.tw 14717 | Open Government Data License, version 1 | Five stories, about 223,000 characters |

- **Split of Tatoeba.** The SHA-256 of the sentence decides. The first tenth is for tests and the second tenth is for development. The other eight tenths are for the model. No sentence of the model has the same Chinese characters as a sentence of the other parts.
- Only sentences with a character that is only traditional stay, and only if all characters are in Big5. There is no conversion. A few sentences have the style of older books or of China, for example 玩兒.
- **Attribution.** Tatoeba asks for the author of each sentence. `docs/TATOEBA_CONTRIBUTORS.txt` lists the 202 user names. These are public account names. They are not in the model.
- **The stories.** They have much dialogue in Taiwan Mandarin. The writers were in prison, and one story says that it is true. So a pair needs a second source, and names from one story cannot enter. I looked for 16 names of writers and persons in the stories: none is in the model as a name.
- I left out the sixth story, because it uses text from another book. The license says that the agency has the rights or a permission to give them. I cannot check the contracts with the writers. **If this is a concern, set `novels` to 0.** The list then loses about 0.5 points on Tatoeba, and the conversion does not change.
- The check for names of persons gives the same result as before: two words and four pairs, no private person found.

Sources that I did not use:

- Common Voice, CC0: the same sentences as MozTW, with only about 7,200 other characters.
- 國民記憶庫, data.gov.tw 24967: the link gives only 10 stories. The rights are not clear, and there are private contact data.
- 臺鐵常見問答: small and formal. 花蓮地檢署語料: share-alike. 臺灣客語語料庫: Hakka.

### Before the last build

1. The owner decides on the 13 words and on the stories.
2. Copy the new file and change the notices in one commit. The counts change if words are added.
3. Run the full test in the VM one time.
4. Keep the three new fixed copies (`tatoeba`, `novels_1`, `novels_2`) and the two text files with the others. `build/model-sources` is still the only copy.

Repeat the measurements with `scripts/evaluate_next_words.py` and `scripts/evaluate_release_model.py`.

## The candidate without the stories

**One neutral text becomes worse outside the range of chance: News with 注音, by 0.09 ± 0.07 points.** So I stopped here, as the task says. The stories are still in the source list, the notices and `build/model-sources`. The switch for the word list is not made.

The file without the stories is `build/model-tests/model-F.db` (19,255,296 bytes). It is the same as `build/lime-everyday-1.db`, with the option `novels` set to 0.

| Text | Method | With stories | Without stories | Change |
|---|---|---:|---:|---:|
| News | 注音 | 95.17 | 95.08 | -0.09 ± 0.07 |
| News | 大易 | 99.88 | 99.88 | +0.00 ± 0.00 |
| News | 二碼 | 96.49 | 96.50 | +0.01 ± 0.07 |
| News | 行列 | 99.68 | 99.68 | +0.00 ± 0.01 |
| MozTW | 注音 | 94.65 | 94.68 | +0.03 ± 0.09 |
| MozTW | 大易 | 99.74 | 99.76 | +0.02 ± 0.03 |
| MozTW | 二碼 | 95.65 | 95.70 | +0.05 ± 0.09 |
| MozTW | 行列 | 99.66 | 99.66 | -0.01 ± 0.02 |
| Tatoeba, test part | 注音 | 95.62 | 95.61 | -0.01 ± 0.11 |
| Tatoeba, test part | 大易 | 99.81 | 99.80 | -0.01 ± 0.04 |
| Tatoeba, test part | 二碼 | 97.08 | 97.06 | -0.02 ± 0.11 |
| Tatoeba, test part | 行列 | 99.80 | 99.80 | +0.00 ± 0.02 |

- The other 11 conversion results have no loss outside the range. One small result of this kind among 12 can also occur by chance. This test cannot decide that.
- From the old model, the version without the stories still has no loss outside the range on neutral text. News with 注音 is 0.69 ± 0.23 points better.

Next-word lists, next text in the first five, in percent:

| Text | Position | With stories | Without stories | Change |
|---|---|---:|---:|---:|
| News | after a character | 3.98 | 4.08 | +0.10 ± 0.09 |
| News | after a word | 16.99 | 16.76 | -0.23 ± 0.21 |
| MozTW | after a character | 7.59 | 7.52 | -0.07 ± 0.14 |
| MozTW | after a word | 23.61 | 22.95 | -0.67 ± 0.36 |
| Tatoeba, test part | after a character | 13.47 | 13.02 | -0.45 ± 0.17 |
| Tatoeba, test part | after a word | 26.71 | 26.35 | -0.36 ± 0.46 |

- Three list results are worse outside the range: News after a word, MozTW after a word, and Tatoeba after a character. All are still better than the present new model.
- DIME does not show these lists now. LIME uses them.

**User names.** `docs/TATOEBA_CONTRIBUTORS.txt` has 202 names. Each one is exactly the user name in the author column of the Tatoeba export, and no name is missing. There is no e-mail address, telephone number or link to a person. The list has no other data of the persons, and its order shows only who wrote more sentences. Some persons chose a user name that looks like a real name.

## Accuracy

The table shows the correct characters in percent. "Old" is `installer/lime.db`. "New" includes the phrase scores. The ranges are 95 percent ranges, in points.
Each text has about 20,000 characters. The MozTW rows use models without the test lines.

| Text | Method | Old | New without phrase scores | New | Change, characters | Change, whole sentences |
|---|---|---:|---:|---:|---:|---:|
| News | 注音 | 94.39 | 94.82 | 95.02 | +0.63 ± 0.22 | +4.43 ± 2.31 |
| News | 大易 | 99.79 | 99.87 | 99.87 | +0.08 ± 0.05 | +4.16 ± 2.59 |
| News | 二碼 | 95.91 | 96.40 | 96.43 | +0.51 ± 0.22 | +4.99 ± 3.39 |
| News | 行列 | 99.41 | 99.66 | 99.67 | +0.26 ± 0.09 | +9.42 ± 3.62 |
| Tatoeba | 注音 | 94.38 | 94.20 | 94.56 | +0.18 ± 0.19 | +1.34 ± 1.31 |
| Tatoeba | 大易 | 99.68 | 99.64 | 99.67 | -0.01 ± 0.04 | -0.10 ± 0.35 |
| Tatoeba | 二碼 | 96.02 | 95.86 | 96.09 | +0.07 ± 0.17 | +0.10 ± 1.04 |
| Tatoeba | 行列 | 99.65 | 99.63 | 99.70 | +0.05 ± 0.05 | +0.41 ± 0.45 |
| MozTW | 注音 | 94.49 | 94.48 | 94.60 | +0.12 ± 0.20 | +0.21 ± 0.85 |
| MozTW | 大易 | 99.74 | 99.73 | 99.76 | +0.02 ± 0.04 | +0.11 ± 0.27 |
| MozTW | 二碼 | 95.31 | 95.29 | 95.43 | +0.12 ± 0.18 | +0.50 ± 0.85 |
| MozTW | 行列 | 99.60 | 99.61 | 99.64 | +0.04 ± 0.05 | +0.35 ± 0.33 |
| GSD test | 注音 | 91.47 | 90.52 | 90.58 | -0.89 ± 0.36 | -5.14 ± 2.41 |
| GSD test | 大易 | 99.62 | 99.51 | 99.53 | -0.10 ± 0.07 | -2.57 ± 2.00 |
| GSD test | 二碼 | 93.28 | 92.33 | 92.49 | -0.78 ± 0.29 | -2.96 ± 2.59 |
| GSD test | 行列 | 99.51 | 99.39 | 99.42 | -0.08 ± 0.10 | -2.17 ± 2.00 |
| GSD development | 注音 | 92.20 | 91.40 | 91.50 | -0.70 ± 0.30 | -3.60 ± 2.26 |
| GSD development | 大易 | 99.53 | 99.45 | 99.47 | -0.06 ± 0.06 | -0.60 ± 1.41 |
| GSD development | 二碼 | 92.79 | 92.12 | 92.23 | -0.56 ± 0.29 | -1.40 ± 2.57 |
| GSD development | 行列 | 99.24 | 99.21 | 99.22 | -0.02 ± 0.08 | +0.00 ± 2.00 |

- News, Tatoeba and MozTW are the neutral texts. No change there is a loss outside its range.
- The GSD texts show a loss. The largest is 0.89 points, for 注音. The old model learned from GSD, so these texts favor it. They are not neutral.
- The documented test gives 4,706 of 5,700 and 4,369 of 5,343. The old model gives 4,752 and 4,412. This test also uses GSD texts.
- The weather text gives 93 of 95. The old model gives 91.
- The phrase scores help 注音 and 二碼 on Tatoeba by 0.36 and 0.23 points. Without them, most of the common words such as 為了 stay lost.

The measurement uses a Python copy of the conversion rules. It gives the documented numbers of the old model exactly. The C++ and Rust tests of DIME are in the next section.

## Tests of DIME with the new file

All tests ran in a test VM. The Release files came from this PC, because the VM has no compiler.

| Test | x64 | Win32 |
|---|---|---|
| Full suite, C++ core | 817 of 817 | 817 of 817 |
| Full suite, Rust core | 851 of 851 | 850 of 851 |
| COM, TSF and table file tests again, C++ core, DIME.dll registered | 79 of 79 | 79 of 79 |
| COM, TSF and table file tests again, Rust core, DIME.dll registered | 79 of 79 | 79 of 79 |
| Rust unit tests, all features | 89 passed, 1 ignored | 89 passed, 1 ignored |
| Rust unit tests, release | 52 of 52 | 52 of 52 |
| Interface test | passed | passed |
| C++ and Rust, model entries | 531,446 equal | 531,446 equal |
| C++ and Rust, selection trace | 952 lines equal | 952 lines equal |

- **No expected value changed.** No test failed because of the new model.
- `SmartPhoneticPassage` gives 93 of 95 in all four suites. It needs 91.
- The one failure is `RowLabels_Dpi200`. It compares pixels of the settings window and does not open the model. It is not stable: in repeated runs, one test of this group failed in 1 of 2 runs with the new model and in 2 of 6 runs with the old model. The label was the same each time in the repeated runs.
- In the full suites, 22 tests skipped themselves, because DIME is not installed in the VM. I registered the built DLLs there for the second run. No test skipped itself in that run. The registration is removed again.
- The ignored Rust test needs its own seed file. It is ignored in each normal run.
- Debug files were not tested.

### Tuning and test texts

- Tuning used another part of MozTW, the agencies 經濟部國際貿易署, NCC and 國家發展委員會檔案管理局, and later Tatoeba sentences.
- The test used 中央研究院, 外交部, 行政院 and 陸委會. No model contains texts of these seven agencies.
- 35 test sentences also occurred in the training news. The test does not use them.
- The complete test ran three times. The changes between the runs were rules for names and new words. The reason for them was the content of the word lists, and no option came from a test result.

## Sources

There are 20 files from NAER, MozTW, McBopomofo and 12 national agencies. `scripts/model_sources.json` gives the link, date, license, size and SHA-256 of each file. The licenses are CC0, CC BY 4.0, MIT and the Open Government Data License. New Taipei City is not a source.

**Fixed copies.** They are in `build/model-sources` (about 55 MB). The agencies replace their files, so a later download can be different. Keep this folder.

The owner decided on 2026-12-23 that DIME does not redistribute the source files. `scripts/model_sources.json` keeps the links to the original sources.

## Local names

Each news source gives at most 250,000 characters. A pair counts one time for each article. A pair that is only in the news needs three sources.
After 在 the first ten are now 地, 這, 此, 臺灣, 全球, 數位, 各, 國際, 本 and 家. 新北市 and 板橋 are gone.

The style of the news stays visible. After 在, 哪裡, 這裡 and 他 are no longer in the first ten.

## Associated phrases for 2,000 characters

| List | Places in the old model | Replaced | Characters with a changed first item |
|---|---:|---:|---:|
| Completion of a word | 18,770 | 992 (5.29%) | 15 |
| Next word | 8,911 | 3,925 (44.05%) | 866 |

The next-word lists have 3.6 items on average. The old lists have 4.5. The lists change much, because GSD gave nearly half of the old pairs.

### The 30 most frequent characters

The frequency comes from the NAER list. It decides the choice and the order, and no character was left out. New items are in bold. The lists show the scores of the model only, without the use of a person.

| Character | Old next words | New next words |
|---|---|---|
| 的 | 一 人 是 時候 問題 地方 事 時間 生活 東西 | **重要** 一 生活 是 人 **方式** **數位** **關鍵** **發展** **新** |
| 是 | 一 不 在 由 中國 個 我 什麼 以 用 | **真的** 一 在 以 不 什麼 由 **臺灣** **因為** **指** |
| 一 | 個 種 次 條 年 位 天 名 個人 路口 | 個 種 次 年 名 **場** 位 **起來** **代** **項** |
| 我 | 的 覺得 要 也 不 是 在 想 有 都 | 的 要 是 覺得 也 不 在 想 有 都 |
| 不 | 是 知道 太 一樣 在 夠 好 懂 確定 去 | 是 **只是** 知道 **符合** **合格** **受** **建議** **需要** 一樣 **應** |
| 有 | 一 人 兩 很多 什麼 興趣 機會 一些 人口 多 | 一 人 機會 **許多** **任何** **可能** 興趣 什麼 多 **更多** |
| 在 | 一 這 中國 地 他 台灣 哪裡 這裡 美國 做 | 地 這 **此** **臺灣** **全球** **數位** **各** **國際** **本** **家** |
| 這 | 個 是 種 一 次 兩 件 句 幾 段 | 是 個 次 種 **項** **場** 一 **類** **份** 兩 |
| 個 | 月 國家 問題 是 人 字 很 有 位 小時 | 月 國家 **機關** 問題 **縣市** **工作** 字 是 **以上** **政府** |
| 人 | 的 在 是 都 會 與 來 和 做 可以 | 的 **機** **說** **之** 都 與 在 **及** **或** 可以 |
| 就 | 會 可以 有 在 要 不 好 沒有 能 像 | 會 能 可以 有 像 在 **可** 要 不 **其** |
| 了 | 一 嗎 兩 他 這 此 三 什麼 我 許多 | 一 嗎 **讓** 許多 什麼 兩 三 **臺灣** **避免** **新** |
| 們 | 的 都 上課 也 估計 作戰 便 只 只是 合奏 | 的 **在** 都 **一起** 也 **共同** **對** **將** **以** **為** |
| 他 | 的 在 是 就 有 也 曾 說 以 為 | 的 也 **強調** 在 是 **表示** 以 **指出** 說 **更** |
| 來 | 了 說 自 的 看 一 做 解決 參加 吃 | 說 的 了 **臺** 看 一 參加 **台** **看看** **進行** |
| 以 | 此 書面 台灣 我 他 供 便 獲取 中 保證 | **確保** **維護** **保障** **避免** **降低** **提升** **強化** 書面 **實際** **一** |
| 會 | 有 被 在 是 去 的 繼續 以 和 將 | 有 **中** **造成** **產生** **導致** 在 **影響** **持續** 被 將 |
| 大 | 的 部分 多數 規模 了 全 台南 數據 螢幕 總統 | 的 數據 **主題** **面向** **類** **核心** **賣場** **建設** **主軸** **重點** |
| 到 | 了 現在 的 手機 日本 一 台北 家 目前 七 | 了 現在 **府** **餐桌** **位** **各** 日本 **現代** **現場** **付款** |
| 要 | 去 有 來 做 怎麼 開始 先 在 是 說 | **注意** **如何** 有 **讓** 去 在 **用** 先 **特別** 來 |
| 為 | 了 一 主 中國 此 中華 名 兩 基礎 美國 | 了 **確保** **主題** **核心** **臺灣** **例** **維護** **提升** **因應** **之** |
| 時 | 的 會 至 有 以 可 就 提供 曾 表示 | **應** 表示 的 至 **止** **要** **指出** **能** **之** **許** |
| 上 | 的 有 最 是 次 都 了 也 看到 還 | 的 有 **之** **所** **開** 都 **一** 是 **半** 最 |
| 可 | 分為 用 達 作 分 見 參考 容納 將 上 | **至** **透過** **於** **依** **在** **供** **處** **撥打** **使用** **向** |
| 說 | 的 是 要 不 我 的話 不能 了 他 得 | 是 的 **故事** 不 要 的話 **給** 了 得 **一** |
| 也 | 有 是 可以 不 會 要 很 在 沒 沒有 | 是 **將** 有 **能** 會 可以 要 **讓** **可** 在 |
| 中 | 的 文 有 一 被 世紀 醫 投 日 最 | 的 有 **所** **之** **也** **若** **學習** 最 **分享** **含有** |
| 後 | 的 被 又 不久 在 才 站 三 也 再 | 的 **立即** 再 **之** **會** **發現** **將** **始** 才 **應** |
| 對 | 的 這 他 外 人類 其 她 我們 發票 中 | 外 **人體** **此** **臺灣** **環境** 人類 **未來** 其 **一** **健康** |
| 生 | 於 了 的 孩子 學院 不 人數 小型 小孩 巧克力 | 了 **損害** 的 **老** 不 孩子 小孩 巧克力 **給** **而** |

All 30 characters have ten items in both lists. 166 of the 300 new items were not in the old list.

**Style of government news.** I counted this in two ways:

| Count | 30 characters | 2,000 characters |
|---|---:|---:|
| Items in the old model | 300 | 8,911 |
| Items in the new model | 300 | 7,226 |
| Items that were not in the old list | 166 | 2,240 |
| Of these, the pair does not occur in MozTW, so it comes only from the news | 67 | 1,310 |
| Of these, the word is 5 times more frequent in the news than in the NAER list | 39 | 472 |
| By reading, the item looks like official text | about 80 | not read |

- The third count is a fixed rule. Examples are 不符合, 以確保, 以維護, 為因應, 可撥打 and 後始. The old model has 5 such items among its 300.
- The count by reading is my own judgment. It includes words that are frequent in all texts but typical here, for example 他強調, 他表示, 他指出, 會造成 and 個機關.
- So about half of the new items for these characters have the style of government news. The other half is general, for example 有許多, 有可能, 是因為, 一起來, 我的 and 這類.
- Useful everyday items are gone from the first ten: 的時候, 的東西, 是我, 不好, 不去, 不懂, 有兩, 在哪裡, 在這裡, 在做, 要做, 要怎麼, 他曾, 對我們. The old lists also had bad items from GSD, for example 們估計, 們作戰, 可容納 and 以供.
- Of the 2,000 characters, 565 have no next word now. Before it was 418.

This is a loss for the next-word list in everyday text. The accuracy tests do not show it, because they measure the conversion of complete texts. A free source with everyday language would help. MozTW is the only such source now.

## Missing words

- Of the 421 lost list items, 80 are words again and 53 are in the first ten again. 為了, 也是, 都是, 很大, 每個, 各種, 而非 and 又稱 are back.
- Without the phrase scores, 19 are words again and 17 are in the first ten.
- Most of the other items are foreign names from GSD. 亦是, 亦為, 此案, 較長 and 該區 are still missing.
- The rule for new words found about 1,250 words. A word needs 12 occurrences, three sources, different neighbors, and parts that occur together 100 times more often than by chance. The last limit is 30 times for words with 50 occurrences and six sources.
- Some results are official phrases, for example 提醒民眾. A few are parts of words, for example 日起. They have low scores.

## Size

The table uses the tuning models, which are about 0.5 MB smaller. The correct characters are the sum of three texts with 36,061 characters. These numbers come from before the last rules for names and new words.

| Step | MB | 注音 | 二碼 |
|---|---:|---:|---:|
| All pairs, also with one source | 33.3 | 34,189 | 34,618 |
| Two sources for each news pair | 18.7 | 34,091 | 34,548 |
| Three sources for word pairs (selected) | 17.6 | 34,059 | 34,557 |
| Also three sources for character pairs | 16.6 | 34,042 | 34,559 |
| Two sources, no single pairs of MozTW | 18.0 | 34,057 | 34,483 |
| Two sources, no phrase scores | 16.6 | 34,039 | 34,454 |
| Two sources, no phrases with the lowest score | 17.3 | 34,092 | 34,517 |

The new model uses three sources for word pairs and leaves out the phrases with the lowest score. In a second comparison with 72,060 characters, the last step saved 1.4 MB. It cost 55 characters for 二碼 and gained 1 for 注音.

## Phrase scores of lime-core 9c39109

The builder contains this patch, with two differences:

1. Phrases with the lowest score (-7.5) have only a reading, as in the present model. Other methods cannot find them. Set `rare` to `True` to change this. The file then has about 18.4 MB.
2. Names of persons in the phrase list get no score and no row for other methods.

The deduction of 0.5 came from the GSD development set. The new tuning texts gave no clear difference between 0, 0.5 and 1, so it stays.
`docs/PHRASE_SOURCES.md` asks for the origin of the counts in `phrase.occ`. The McBopomofo project gives MIT for the whole project. The origin of the counts is still not confirmed.

## Names of persons

The builder does this:

- It removes contact lines.
- It removes each name that occurs next to a title, in all news texts. It also removes a surname with two unknown single characters.
- It uses no news pair that starts with a surname, if MozTW does not have it.
- It removes phrases of McBopomofo that have three characters and look like a name. This also removes a few normal words from the other methods. 注音 still finds them.

`python scripts/evaluate_release_model.py --names` checks this with names from the contact lines and titles. The titles match some normal text too.

| Check | Names | As a word | As surname and given name |
|---|---:|---:|---:|
| Contact lines | 9 | 0 | 0 |
| Titles | 1,438 | 2 | 4 |

The two words are names of legislators, from McBopomofo. Of the four pairs, one is the name of a minister, from MozTW. The others are 張先生, 任總統 and 全國學. I found no private person. The check cannot prove that there is none: some names of public persons with rare surnames stay in the McBopomofo phrases. The readings still contain the names that the present model has.

## Google Trends and the 51 test words

No term and no score comes from Google Trends. This was only a check.

| List | Old | New |
|---|---:|---:|
| 51 test words | 42 | 49 |
| Taiwan 2025, 50 terms | 19 | 19 |
| Taiwan 2026, 66 terms | 20 | 21 |

- New test words: 人工智慧, 大數據, 快篩, 機器學習, 深度學習, 生成式 and 行動支付.
- 居家辦公 (2 times in the permitted texts) and 生成式人工智慧 (3 times) are too rare for the rule.
- Most missing terms of Trends are persons, works, places or short events.

General words that no permitted source has often enough, for a decision by the owner:

- 居家辦公, 生成式人工智慧, 停班停課
- 降雨警報, 洪水警報, 水庫水情
- 戒慎恐懼, 甲乙丙丁, 帽子戲法, 好運來, 對等關係
- 洗臉巾, 鯊魚夾, 紋身貼紙
- 國旅補助, 外送專法, 客家幣, 運動幣. These are names of programs and can become old.

The owner can write a small list of our own with these words. Do not copy it from Trends: first decide each word on its own.

## License

Proposal: CC BY 4.0 for our model. This is not legal advice.

| Source | What it needs |
|---|---|
| 國教院, CC BY 4.0 | Name, link to the license, and a statement of changes. No sign of approval by 國教院. |
| Open Government Data License, version 1 | Agency, year and name of the data, and the statement of the license. Without this, the permission ends. No share-alike. Its text says that it is compatible with CC BY 4.0. |
| McBopomofo, MIT | The copyright line and the full license text. The license file has them already. |
| MozTW and 數位發展部, CC0 | Nothing. The notice names them anyway. |

Commit `cd11bdf` changed `installer/Phrase-LICENSE.txt`, `README.md` and `docs/SMART_SELECTION.md` together with the new file.

The year 2026 in the notices is the year of the download.

## Wrong forms of characters

LIME found 14 simplified, Japanese or old forms, for example 没有 and 会社. `scripts/build_phrase_db.py` now has two rules. **They are not in `installer/lime.db` yet.** They go into the next build, together with the decision about the word list.

1. A list of 57 forms that Big5 does not have. The text, the word lists and the readings use the traditional form before the count. So the counts join.
2. Eight simplified characters that Big5 has: 于后制系干体征余. A word with one of them is left out, if the word with the traditional character is at least 10 times more frequent. So 關系 and 之后 go, and 皇后 and 制度 stay.

| Rows with a wrong form in the present file | Rule 1 | Rule 2 |
|---|---:|---:|
| Words | 66 | 25 |
| Word pairs | 42 | 0 |
| Character pairs | 22 | 0 |
| Readings | 3 | 4 |
| Total | 133 | 29 |

- After the rules, no such row is left. I checked this on the rows in memory. For 111 of the 133 rows, the traditional row is in the model.
- The next file has about 80 rows less.
- These forms stay, because people in Taiwan use them: 裏, 粧, 峯, 堃, 舘, 温, 酶, and words such as 老板, 拜托, 合伙 and 游民.
- About 100 other characters outside Big5 also stay. They are names, places and technical words.

## Before the release

1. Done: the fixed copies are safe.
2. Decide about the word list. Then build the model one more time, with the rules for wrong forms, and repeat the tests.
3. Do the upgrade of existing profiles (section 14 of `docs/LIME_CORE_LD_QP.md`). Without it, present users keep the old data.
4. Decide about the origin of `phrase.occ`. The list of our own words stays out.
