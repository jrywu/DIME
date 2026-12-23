# Language model without UD Chinese-GSD: release candidate

## Result

The new model is ready for a release. It has no data from UD Chinese-GSD and no share-alike data.

- File: `build/lime.db` in this worktree. Git ignores this file. `installer/lime.db` did not change.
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

The measurement uses a Python copy of the conversion rules. It gives the documented numbers of the old model exactly. The C++ tests did not run with the new file. Run them when the file goes into `installer/`.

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

`txt/language-model-release-notices.patch` contains the new text for `installer/Phrase-LICENSE.txt`, `README.md` and `docs/SMART_SELECTION.md`. I did not apply it, because `installer/lime.db` still contains GSD and needs the old notice. Apply it in the same commit that replaces the file:

`git apply txt/language-model-release-notices.patch`

The year 2026 in the notices is the year of the download.

## Before the release

1. Save the fixed copies outside this worktree.
2. Copy `build/lime.db` to `installer/lime.db`, apply the patch, and run the C++ tests.
3. Do the upgrade of existing profiles (section 14 of `docs/LIME_CORE_LD_QP.md`). Without it, present users keep the old data.
4. Decide about the list of our own words and the origin of `phrase.occ`.
