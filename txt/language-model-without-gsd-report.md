# Language model of DIME without UD Chinese-GSD

Date: 2026-12-23. This is a measurement. The shipped model, the installer and the documents did not change.

## Recommendation

LIME can use a model without GSD. Without a replacement (model B), 注音 loses 0.0 to 0.4 points of character accuracy on neutral text, and 大易 and 行列 lose less. We recommend model D for LIME: it adds free government news, needs only attribution, and on neutral text it has no loss against the shipped model outside the range of chance. Before a release, make D smaller and add the common words that are missing, for example 為了 and 也是.

## 1. Models

| Model | Sources | Size of the file |
|---|---|---:|
| A | 國教院, MozTW, GSD | 16.2 MB |
| B | 國教院, MozTW | 13.9 MB |
| C | B and the news of 數位發展部 (CC0) | 16.8 MB |
| D | C and a part of the news of 新北市政府 | 33.6 MB |

- Model A is byte for byte the same as `installer/lime.db`. The SHA-256 is `b943f67c…`.
- All models use the steps of `scripts/build_phrase_db.py`. Only the source texts are different.
- All models have the same 147,275 readings. In B, 506 readings have a different score, because GSD supplied the score of these words.

### Other places where GSD enters

- **Two weights.** The reading bonus (0.75) and the discount of the extra character pairs (1) were selected on the GSD development set. The bonus is in `src/SmartSelection.h` and in `src/rust/src/selection.rs`. The discount is in `scripts/build_phrase_db.py`.
- **The weights are also good without GSD.** We tested 12 combinations with B on the held-out MozTW text. The present weights gave 18,920 correct characters of 20,011. The best combination gave 18,940. The difference is 0.1 points. No change is necessary.
- **Published test results.** `docs/SMART_SELECTION.md` contains results of the GSD development and test sets.
- **License text.** `installer/Phrase-LICENSE.txt`, `README.md` and `docs/SMART_SELECTION.md` name GSD.
- **Packages.** The MSI and ZIP files contain the present model.
- **User profiles.** Each user has a copy of the model. The upgrade code of the C++ and Rust cores does not replace the pairs of a version 3 copy. A new model needs a new upgrade step.

We did not find other GSD data in the scoring code. The other constants have no recorded source.

## 2. Contribution of GSD

| Item | MozTW | GSD |
|---|---:|---:|
| Chinese characters | 185,229 | 129,333 |
| Words, all | 111,553 | 81,057 |
| Words, different | 17,360 | 15,952 |
| Word pairs, all | 83,796 | 65,867 |
| Word pairs, different | 59,975 | 50,665 |

| Rows in the model | A | B | Only in A | Different score in B |
|---|---:|---:|---:|---:|
| Words | 167,060 | 163,731 | 3,329 | 33 |
| Word pairs | 106,796 | 59,975 | 46,821 | 42,701 |
| Extra character pairs | 88,121 | 51,446 | 37,846 | 49,312 |

- GSD gives 44% of the different word pairs. But 42,383 of its 46,821 own pairs occur only one time. Only 1,435 occur three times or more.
- B has 1,171 extra character pairs that A does not have. In A, they are word pairs.
- Many frequent pairs of GSD have the style of an encyclopedia: 小 + 行星, 該 + 市鎮, 人口 + 普查.
- Some words that only GSD has are very common: 也是, 為了, 都是, 很大, 每個, 各種. 國教院 does not list them as words.

## 3. Accuracy of A and B

| Text | Characters | Sentences |
|---|---:|---:|
| MozTW, held out | 20,011 | 2,850 |
| News, 4 agencies | 20,025 | 362 |
| Tatoeba | 20,007 | 1,937 |
| GSD test | 15,588 | 506 |
| GSD development | 16,513 | 500 |

- **MozTW, held out.** A line is in the test if the SHA-256 of its Chinese characters is divisible by 5. For this test, all models were built again without these lines.
- **News.** 中央研究院, 外交部, 行政院 and 陸委會. No model uses these agencies. License: Open Government Data License 1.0.
- **Tatoeba.** Everyday sentences in Traditional Chinese, CC BY 2.0 FR. The writers are not certainly from Taiwan.
- **GSD.** The style is the same as in the GSD training set. This favors A.

The values are percentages. The change is B minus A in points, with the 95% range of chance. A sentence is correct only if all its characters are correct.

| Input method | Text | Characters A | Characters B | Change | Sentences A | Sentences B | Change |
|---|---|---:|---:|---:|---:|---:|---:|
| 注音 | MozTW, held out | 94.52 | 94.55 | +0.03 ± 0.13 | 74.21 | 74.21 | +0.00 ± 0.54 |
| 注音 | News, 4 agencies | 94.39 | 94.08 | -0.31 ± 0.15 | 15.19 | 14.09 | -1.10 ± 1.28 |
| 注音 | Tatoeba | 94.38 | 94.03 | -0.35 ± 0.15 | 60.76 | 58.70 | -2.07 ± 1.00 |
| 注音 | GSD test | 91.47 | 90.14 | -1.33 ± 0.35 | 22.73 | 17.59 | -5.14 ± 2.21 |
| 注音 | GSD development | 92.20 | 91.06 | -1.14 ± 0.27 | 25.00 | 18.20 | -6.80 ± 2.41 |
| 大易, full code | MozTW, held out | 99.74 | 99.72 | -0.02 ± 0.03 | 98.32 | 98.11 | -0.21 ± 0.19 |
| 大易, full code | News, 4 agencies | 99.79 | 99.75 | -0.04 ± 0.03 | 88.95 | 86.46 | -2.49 ± 1.48 |
| 大易, full code | Tatoeba | 99.69 | 99.64 | -0.04 ± 0.04 | 96.90 | 96.54 | -0.36 ± 0.33 |
| 大易, full code | GSD test | 99.62 | 99.53 | -0.09 ± 0.05 | 90.51 | 88.34 | -2.17 ± 1.38 |
| 大易, full code | GSD development | 99.53 | 99.42 | -0.11 ± 0.06 | 87.20 | 85.20 | -2.00 ± 1.46 |
| 大易, 二碼 | MozTW, held out | 95.35 | 95.37 | +0.02 ± 0.12 | 76.49 | 76.39 | -0.11 ± 0.62 |
| 大易, 二碼 | News, 4 agencies | 95.91 | 95.77 | -0.14 ± 0.13 | 29.28 | 29.01 | -0.28 ± 1.62 |
| 大易, 二碼 | Tatoeba | 96.03 | 95.81 | -0.21 ± 0.11 | 72.74 | 71.19 | -1.55 ± 0.78 |
| 大易, 二碼 | GSD test | 93.28 | 92.08 | -1.19 ± 0.28 | 32.81 | 28.26 | -4.55 ± 2.19 |
| 大易, 二碼 | GSD development | 92.79 | 91.74 | -1.05 ± 0.26 | 29.60 | 25.20 | -4.40 ± 2.11 |
| 行列 30 | MozTW, held out | 99.60 | 99.56 | -0.03 ± 0.04 | 97.33 | 97.16 | -0.18 ± 0.25 |
| 行列 30 | News, 4 agencies | 99.41 | 99.27 | -0.13 ± 0.05 | 77.35 | 71.82 | -5.52 ± 2.51 |
| 行列 30 | Tatoeba | 99.65 | 99.60 | -0.05 ± 0.05 | 96.70 | 96.13 | -0.57 ± 0.42 |
| 行列 30 | GSD test | 99.51 | 99.36 | -0.15 ± 0.08 | 88.14 | 85.57 | -2.57 ± 1.48 |
| 行列 30 | GSD development | 99.24 | 99.15 | -0.09 ± 0.07 | 82.00 | 80.40 | -1.60 ± 1.66 |

- 注音: on MozTW, A and B are equal. On the news and Tatoeba, B is worse by 0.31 and 0.35 points. Both values are outside the range of chance, but small. That is about 1 more wrong character in 300.
- The loss on the GSD test is about four times larger. This shows that the test favors A.
- 大易 and 行列 with full codes: B loses 0.15 points of character accuracy or less.
- Whole sentences show the loss more clearly. On neutral text, B loses 0.0 to 2.1 points for 注音, 0.2 to 2.5 for 大易, 0.1 to 1.5 for 二碼 and 0.2 to 5.5 for 行列. The largest value is for the news, which has long sentences and only 362 of them.
- 大易 二碼: B is equal on MozTW and loses 0.14 and 0.21 points on the other neutral texts.

### The documented test

Our program gives the documented results for A: 4,752 of 5,700 characters (development) and 4,412 of 5,343 (test). B gives 4,694 and 4,372. The loss is 58 ± 24 and 40 ± 25 characters.

The weather text in `docs/SMART_SELECTION.md` has 95 characters. A and B give 91 correct characters. C and D give 93. The regression test needs 91.

## 4. Examples for 注音

These are the first 20 examples in the order of their hash, from the three neutral texts. Nobody selected them by hand. 126 phrases became worse and 73 became better. In 26 and 12 of these, only 他, 她 or 它 changed. The keys cannot show which of the three is correct.

### Worse without GSD

| Correct text | Wrong result | Text |
|---|---|---|
| 把這條線分成二十個等分 | 把這條縣分成二十個等分 | Tatoeba |
| 數發部已與 | 數發部以與 | News, 4 agencies |
| 最近他對我說話的口氣怪怪的 | 最近它對我說話的口氣怪怪的 | Tatoeba |
| 川普總統並於美東時間 | 川普總統並予美東時間 | News, 4 agencies |
| 他喝了一杯純威士忌酒 | 它喝了一杯純威士忌酒 | Tatoeba |
| 檨仔林埤濕地公園 | 檨仔林皮濕地公園 | MozTW, held out |
| 線西交流道 | 縣西交流道 | MozTW, held out |
| 挑戰我們的意志 | 挑戰我們的意識 | MozTW, held out |
| 他已經決定了新的政策 | 它已經決定了新的政策 | Tatoeba |
| 以供多方共同遵循 | 以公多方共同遵循 | News, 4 agencies |
| 並於今日清晨 | 並予今日清晨 | News, 4 agencies |
| 他說的話讓我記憶深刻 | 她說的話讓我記憶深刻 | MozTW, held out |
| 我知道湯姆是單身 | 我知道湯姆市單身 | Tatoeba |
| 腎臟功能對身體至關重要 | 腎臟功能對身體至觀眾要 | MozTW, held out |
| 他以當地的國道為名 | 他以當地的國道位名 | MozTW, held out |
| 他為我的成功恭賀我 | 她為我的成功恭賀我 | Tatoeba |
| 他的妻子為他開門了 | 他的妻子位他開門了 | Tatoeba |
| 美村南平路口 | 美村南屏路口 | MozTW, held out |
| 彈幕測試中 | 但目測始終 | MozTW, held out |
| 我們為廚房挑選了光滑的磁磚 | 我們位廚房挑選了光滑的磁磚 | Tatoeba |

### Better without GSD

| Correct text | Wrong result | Text |
|---|---|---|
| 問題不是政治不純潔 | 問題不是政治部純潔 | Tatoeba |
| 中豐公路 | 中風公路 | MozTW, held out |
| 唱國歌的時候要脫帽子 | 唱國歌的時候要他帽子 | MozTW, held out |
| 帶來新視野跟新氣象 | 帶來心事也跟新氣象 | MozTW, held out |
| 做生意都要先有一筆錢 | 做生意都要先有一比前 | MozTW, held out |
| 清湖公園 | 氫和公園 | MozTW, held out |
| 簡直像在安慰自己 | 簡直像再安慰自己 | MozTW, held out |
| 中華自治街口 | 中華自製街口 | MozTW, held out |
| 讓同學實地接觸群眾募資 | 讓同學時的接觸群眾募資 | MozTW, held out |
| 他根本不想做 | 它根本不想做 | Tatoeba |
| 怕女兒上傳了什麼東西 | 怕女兒上船了什麼東西 | MozTW, held out |
| 我的目的是幫助他審視這段人生 | 我的目的是幫助她審視這段人生 | Tatoeba |
| 這棵樹很高 | 這顆樹很高 | Tatoeba |
| 年底川普總統第一任期內啟動 | 年底川普總統第一任其內啟動 | News, 4 agencies |
| 有關地主提到的部分 | 有關的主題到底部分 | MozTW, held out |
| 當時她在看書嗎 | 當時他在看書嗎 | Tatoeba |
| 比較先著地 | 比較先著的 | MozTW, held out |
| 營所稅是營利事業 | 營所說是營利事業 | MozTW, held out |
| 單純只是想用英國研究 | 單純只是享用英國研究 | MozTW, held out |
| 我一沒錢 | 我一枚前 | Tatoeba |

## 5. Associated phrases

We used the 2,000 most frequent characters of 國教院. The model can supply two lists. Each list has a maximum of 10 items.

| List | Model | Items of A that are replaced or missing | Characters with a different set | Different first item |
|---|---|---:|---:|---:|
| Words that start with the character | B, C and D | 421 of 18,770 (2.2%) | 274 (13.7%) | 9 |
| Next word after the character | B | 3,418 of 8,911 (38.4%) | 1,048 (52.4%) | 583 |
| Next word after the character | C | 3,791 of 8,911 (42.5%) | 1,306 (65.3%) | 851 |
| Next word after the character | D | 5,923 of 8,911 (66.5%) | 1,871 (93.6%) | 1,601 |

- The first list changes little, but it loses useful words. 為 loses 為了. 也 loses 也是 and 也有. 很 loses 8 items, for example 很大, 很高 and 很快. C and D do not repair this, because all three use the word list of 國教院 to divide the text.
- The second list changes much. In A, it has 4.5 items on average. B has 3.4, C has 4.2 and D has 7.6.
- A changed list is not always a worse list. We did not measure which list users prefer.
- D prefers words of its source. After 在, it suggests 新北市 and 板橋. A second city or a limit for each source can decrease this effect.

## 6. Replacements

| Source | Used in | License | Characters |
|---|---|---|---:|
| [數位發展部新聞發布](https://data.gov.tw/dataset/163760) | C, D | [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) | 288,727 |
| [新北市政府新聞稿](https://data.gov.tw/dataset/139722) | D | [Open Government Data License 1.0](https://data.gov.tw/license) | about 2,000,000 of 25,650,782 |

The Open Government Data License permits all purposes and changed versions. It needs attribution. It has no share-alike rule. Clause 4.2 says that use under the terms of CC BY 4.0 satisfies this license.

The values are the change from A in points, with the 95% range of chance.

| Input method | Text | C, characters | D, characters | C, sentences | D, sentences |
|---|---|---:|---:|---:|---:|
| 注音 | MozTW, held out | -0.01 ± 0.16 | +0.15 ± 0.22 | -0.18 ± 0.66 | +0.42 ± 0.93 |
| 注音 | News, 4 agencies | +0.42 ± 0.19 | +1.05 ± 0.30 | +3.04 ± 2.56 | +8.01 ± 3.37 |
| 注音 | Tatoeba | -0.41 ± 0.17 | -0.02 ± 0.22 | -1.91 ± 1.02 | +0.26 ± 1.37 |
| 注音 | GSD test | -1.35 ± 0.38 | -0.98 ± 0.37 | -6.13 ± 2.42 | -3.36 ± 2.80 |
| 大易, full code | MozTW, held out | -0.03 ± 0.03 | +0.02 ± 0.05 | -0.25 ± 0.23 | +0.11 ± 0.33 |
| 大易, full code | News, 4 agencies | +0.03 ± 0.04 | +0.07 ± 0.05 | +1.66 ± 2.13 | +3.87 ± 2.86 |
| 大易, full code | Tatoeba | -0.05 ± 0.04 | -0.03 ± 0.05 | -0.41 ± 0.32 | -0.26 ± 0.46 |
| 大易, full code | GSD test | -0.08 ± 0.05 | -0.05 ± 0.07 | -2.17 ± 1.27 | -1.58 ± 1.81 |
| 大易, 二碼 | MozTW, held out | -0.01 ± 0.15 | +0.16 ± 0.22 | -0.21 ± 0.72 | +0.49 ± 1.02 |
| 大易, 二碼 | News, 4 agencies | +0.29 ± 0.22 | +0.88 ± 0.31 | +1.10 ± 3.50 | +3.59 ± 4.21 |
| 大易, 二碼 | Tatoeba | -0.28 ± 0.14 | -0.13 ± 0.20 | -1.86 ± 0.91 | -1.29 ± 1.29 |
| 大易, 二碼 | GSD test | -1.01 ± 0.30 | -0.76 ± 0.34 | -3.75 ± 2.33 | -4.35 ± 2.82 |
| 行列 30 | MozTW, held out | -0.01 ± 0.04 | +0.03 ± 0.07 | -0.04 ± 0.27 | +0.25 ± 0.45 |
| 行列 30 | News, 4 agencies | +0.24 ± 0.11 | +0.30 ± 0.13 | +8.84 ± 3.97 | +10.22 ± 4.74 |
| 行列 30 | Tatoeba | -0.05 ± 0.05 | -0.01 ± 0.05 | -0.52 ± 0.45 | -0.21 ± 0.45 |
| 行列 30 | GSD test | -0.10 ± 0.08 | -0.04 ± 0.10 | -1.78 ± 1.38 | -0.99 ± 2.01 |

- C helps with news. It does not help with Tatoeba or MozTW. Its text has only one subject.
- D is equal to A on MozTW and Tatoeba, and better on news. The news test favors C and D, because its style is similar to their source. Tatoeba and MozTW are the fair tests.
- One result of D is at the limit of chance: 二碼 on Tatoeba loses 1.29 ± 1.29 points of sentence accuracy.
- We did not select the amount of text for D by its results. We used one amount only.
- The Common Voice text for zh-TW is CC0, but it is not useful. Only 787 of its 15,581 collected sentences are not in MozTW.

## 7. Limits and open points

- This is a simulation of the scoring rules in Python. It does not include learning, user phrases or corrections.
- For 注音, the reading of each character comes from the longest word in the McBopomofo list. Some readings can be wrong.
- Only characters of Big5 are in the test. A sentence with a different character is not in the test. For 大易 and 行列, each character uses its first code in the table.
- D has more than two times the size of A. Pairs that occur one time are the first candidates for removal. We did not test this.
- The agencies change their files. For a release, save a fixed copy of the source. The measured copies have these SHA-256 values: 數位發展部 `4432241a05f71f97`, 新北市政府 `f35a838323606a03`, 中央研究院 `9fde0c74e3c7fc0f`, 外交部 `433508d3a0778e7a`, 行政院 `c5b701fbb208b563`, 陸委會 `fb1fd1c2a46c336d`, Tatoeba `7e80ae8132ad6891` (first 16 characters).
- News can contain names of persons. Examine the pairs of D before a release.
- B, C and D still need the attribution of 國教院 (CC BY 4.0) and the MIT notice of McBopomofo. D also needs the attribution of 新北市政府.
- CC BY 4.0 also does not permit technical measures that limit the rights of the receiver. Ask a lawyer if this has an effect on the App Store. This report is not legal advice.

## 8. How to repeat

```
python scripts/build_model_source_variants.py
python scripts/evaluate_model_sources.py --check
python scripts/evaluate_model_sources.py
python scripts/evaluate_model_sources.py --tune
python scripts/report_model_source_differences.py
python scripts/report_model_source_differences.py --examples
```

The models and the downloaded files go to `%TEMP%/language-model-comparison`. You can delete this folder after the test. All results of section 3 and section 6 are in `txt/language-model-without-gsd-results.json`.
