# Language model without UD Chinese-GSD: release candidate

## Result

The new model is ready for a release. It has no data from UD Chinese-GSD and no share-alike data.

- File: `installer/lime.db`, commit `cd11bdf`. `build/lime.db` has the same bytes.
- Size: 17,035,264 bytes. The present model has 16,232,448 bytes.
- SHA-256: `1005ec3e4739804c834594b9b6e389200d62717316af6cbbda12ecdd24eba3de`
- Versions: `user_version` 3 and `model` 3, as before. `ngram_data` is 1.
- Contents: 188,401 words, 80,195 word pairs, 147,275 readings and 115,575 extra character pairs.
- On neutral text there is no loss outside the range of chance for the four input methods. On news it is better.
- Two builds gave the same bytes. The network was blocked during these builds. One build takes about 55 seconds.

Build it again with `python scripts/build_phrase_db.py`.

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

All tests ran in the VM DIME-backup-test. The Release files came from this PC, because the VM has no compiler.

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

**Fixed copies.** They are in `build/model-sources` (about 55 MB). Nothing was uploaded. The agencies replace their files, so a later download can be different. **If you delete this worktree, you delete the only copy.**
Proposal: put the 20 files in one ZIP file, as a release file of lime-core with the tag `model-sources-1`. The licenses permit this with the notices. The news files contain names of persons, which the agencies published. If this is a concern, use a private store.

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

`txt/language-model-release-notices.patch` contains the new text for `installer/Phrase-LICENSE.txt`, `README.md` and `docs/SMART_SELECTION.md`. Commit `cd11bdf` applied it together with the new file.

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

1. Save the fixed copies outside this worktree.
2. Decide about the word list. Then build the model one more time, with the rules for wrong forms, and repeat the tests.
3. Do the upgrade of existing profiles (section 14 of `docs/LIME_CORE_LD_QP.md`). Without it, present users keep the old data.
4. Decide about the list of our own words and the origin of `phrase.occ`.
