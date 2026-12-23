# Rare readings of phrases in 注音: result of the correction

**The keys of 拖地 now give 拖地.** 義務, 適用 and 實踐 are correct too. On the three texts, 注音 gets 0.47 to 0.50 points better. On three more texts, it gets 0.35 to 0.84 points better. 大易, 二碼模式 and 行列 do not change. The model and the data files do not change.

## The rule

- A phrase without a context gets the shares of the readings of its characters, as logarithms.
- A pair gets the shares of its second word.
- There is no deduction for reading rows, imported phrases, learned words, taught pairs, phrases that the user added, and characters that the user selected.
- A reading with a share below 1/3 is rare. For phrases and pairs, its logarithm counts two times.
- In 注音, a learned row without keys does not count for a rare reading, if the word has a supplied score. It counts if the list of readings has the word for these keys. The row with the keys always counts. The rule is the same for single characters.
- The core keeps taught pairs and other pairs apart, and compares them after the deduction.
- In 注音, the candidate list uses the best score of a phrase. An imported or learned phrase gets 0.75 in the list, as the words in the list of readings do. This does not change the text.

The code is in `src/SmartSelection.h` and in `src/selection.rs` of lime-core (branch `jrywu/phrase-readings`). Both cores give the same text and the same order of the list in all measurements.

## Words typed alone

"Wrong" means that the result is not a listed word for these keys.

| Words with a score of | Key sequences | Wrong before | Wrong after |
|---|---:|---:|---:|
| -5 or more | 7,048 | 46 | 17 |
| -6 or more | 33,777 | 501 | 175 |
| All | 133,847 | 6,583 | 3,866 |

重慶, 音樂, 銀行, 目的, 似的 and 他的 stay correct.

## Texts

Percent of the correct characters.

| Method | Text | Characters | Before | After | Better places | Worse places |
|---|---|---:|---:|---:|---:|---:|
| 注音 | MozTW | 37,161 | 94.806 | 95.304 | 234 | 49 |
| 注音 | News | 40,065 | 94.871 | 95.340 | 226 | 38 |
| 注音 | Tatoeba | 32,434 | 95.477 | 95.946 | 198 | 46 |
| 注音 | GSD, dev and test (new) | 32,101 | 91.215 | 92.053 | 350 | 81 |
| 注音 | Other news (new) | 60,039 | 94.682 | 95.203 | 383 | 70 |
| 注音 | Other Tatoeba sentences (new) | 60,008 | 95.961 | 96.310 | 296 | 86 |
| 大易 | MozTW / News / Tatoeba | the same | 99.747 / 99.865 / 99.760 | the same | 0 | 0 |
| 二碼模式 | MozTW / News / Tatoeba | the same | 95.643 / 96.234 / 96.871 | the same | 0 | 0 |
| 行列 | MozTW / News / Tatoeba | the same | 99.658 / 99.676 / 99.756 | the same | 0 | 0 |

No earlier choice of a rule used the three new texts. The model does not contain them.

The factor 2 for a rare reading was found with the first three texts. The new texts confirm it:

| Text | Factor 1 | Factor 2 | Better places | Worse places |
|---|---:|---:|---:|---:|
| MozTW | 95.264 | 95.304 | 29 | 14 |
| News | 95.283 | 95.340 | 38 | 15 |
| Tatoeba | 95.847 | 95.946 | 46 | 14 |
| GSD (new) | 91.925 | 92.053 | 54 | 13 |
| Other news (new) | 95.098 | 95.203 | 75 | 12 |
| Other Tatoeba sentences (new) | 96.262 | 96.310 | 48 | 19 |

The candidate lists of 大易, 二碼模式 and 行列 do not change either. 倉頡, 大易 and 行列 also give the same text, saved rows and lists after random selections. The C++ core does not have the 二碼模式, so only the Rust core was measured there.

## A user with a history

I typed, corrected and saved 700 lines of each text. Then I typed 700 other lines. "First version" is the correction before the review.

| Text | Before the history, now | After it: old version | After it: first version | After it: now |
|---|---:|---:|---:|---:|
| MozTW | 94.660 | 93.175 | 93.685 | 94.128 |
| News | 95.620 | 94.839 | 95.268 | 95.865 |
| Tatoeba | 96.065 | 94.429 | 94.617 | 95.196 |
| GSD (new) | 92.162 | 89.367 | 90.092 | 91.083 |

Three of the four texts still lose accuracy with a history. The old version loses more.

| Test with choices of the user | Old version | First version | Now |
|---|---:|---:|---:|
| 1,008 corrected words. The user selects the wrong phrase one time with its own keys. The old error comes back | | 1,005 | 73 |
| The same test: the selected phrase is right with its own keys | | 1,008 | 1,008 |
| 800 listed words with a rare reading, learned only by another input method: right | 767 | 771 | 771 |
| 1,500 taught pairs that end with a rare reading: right | 1,376 | 1,325 | 1,337 |
| 600 imported phrases with random characters: first in the list | 450 | 334 | 461 |
| 900 imported phrases that are not the first listed word: first in the list | 209 | 141 | 228 |
| 600 random phrases learned only without keys: first in the list | 593 | 558 | 593 |
| 1,500 lines, corrected, saved and typed again: right | 1,481 | 1,478 | 1,480 |

No imported or learned phrase has a lower place in the list than in the old version. In 69 of the 73 cases, all characters have a share of 1/3 or more. In the other 4 cases, the phrase has no supplied score.

The rule from the review did not check the list of readings. With that rule, 25 of the 800 listed words were lost, for example 枇杷 → 琵琶. Now none is lost.

## Order of the candidate list

Only the order changes. Each list has the same phrases as before.

The first version of the correction had a fault here. The list did not use the reading rows, so the text was 實踐 but the list still started with 時間. In 835 lists, the listed word went down. The list now uses the best score of a phrase.

| Words typed alone, lists for 133,847 key sequences | Before | After |
|---|---:|---:|
| The listed word is first | 126,768 | 132,812 |
| The first phrase is not the text | 6,458 | 3,022 |
| The list has another order | | 17,555 |
| The listed word goes up / down | | 6,294 / 0 |

In the texts, I looked at the list for the last character of each run. The correct phrase goes up 359 times and down 29 times.

## What got worse

- **看得 gives 看的.** The base scores of 看的 (-5.03) and 看得 (-5.15) are almost the same. Before, the pair 看 and 得 decided. 得 is second in the list of ㄉㄜ˙, so its share is only 0.18. The user can select 看得 one time, and DIME then remembers it.
- I tested one more rule for 看得: no deduction for a pair if the reading table has the two words together. It corrects 看得, but the three texts lose 0.027, 0.008 and 0.043 points against the correction. I did not use it.
- **第一張 gives 第一章, 一頁 gives 一夜, and 不停地 gives 不停的.** Both words of each case are listed for the keys, so the test above counts them as correct. 張 has a share of 0.94 and 頁 has 0.91. This small deduction for the pairs is enough to change the order. For 地, ㄉㄜ˙ is a rare reading. The user can select the word one time.
- **Four saved corrections of 1,500 lines are lost when the user types the line again:** 父母未生我之前, 十七年前在台灣造成恐慌, 包菜和生菜的區別是什麼 and 各州議會也持續通過決議. The new rules do not solve these cases. In 父母未生我之前, the usual reading of 我 has a share of 0.67, so the pair 生 and 我 has a small deduction. This is enough to change the order. Three other lines are now right.
- One of 900 imported phrases loses its place in the text: 只為 (`53 jo6`) gives 指為. The list still starts with 只為.
- **Seven listed words are new wrong:** 笑得 → 笑的, 深深地 → 深深的, 勸他 → 勸她, 各種事 → 各種是, 二分 → 二酚, 淋得 → 林德, 萬事俱備 → 萬事具備. All have a score below -6.
- **`SmartPhoneticPassage` gives 92 of 95 characters. Before, it was 93.** 記得攜帶 gives 記得鞋帶. The limit of the test is 91.
- In the first three texts, 133 places are worse and 658 are better. In the new texts, 237 are worse and 1,029 are better. Examples: 他 → 它 (17), 台 → 臺 (8), 來的 → 來得 (6), 要的 → 要地 (5), 上傳 → 上船.
- 人參 gives 人身, and 熱血 gives 熱解, before and after.

## Time for each key

3,723 keys of the news text, three alternating runs of each program. The PC had much other work, so the runs differ.

| Core | Mean, old version | Mean, first version | Mean, now |
|---|---|---|---|
| C++ | 0.82 to 0.96 ms | 0.90 to 0.96 ms | 0.81 to 0.90 ms |
| Rust | 0.67 to 0.83 ms | 0.71 to 0.76 ms | 0.72 to 0.83 ms |

The differences between the versions are not larger than the differences between the runs.

## Tests

| Test | Result |
|---|---|
| lime-core, default features | 106 of 106, on x64 and on x86 |
| lime-core, all features | 226 of 226, on x64 and on x86 |
| Comparison of the cores, `scripts/test_rust_model.ps1` | 2,801 equal lines, on x64 and on x86 |
| DIME with the C++ core, in the VM | 826 of 826, on x64 and on Win32 |
| DIME with the Rust core, in the VM | 867 of 867, on x64 and on Win32 |
| Registered DLLs, both cores | 79 of 79, on x64 and on Win32 |

The table gives the last runs. Under a high load of the PC, some tests failed one time and passed when they were repeated without a change: four upgrade tests and `SelectionKeepsTheInsertionPoint` (Rust core, Win32), and `stops_at_random_times_and_two_processes` (lime-core, x86). They do not use the changed rules. Alone, `SelectionKeepsTheInsertionPoint` passed 10 of 10 runs.

New tests: `SmartPhoneticRareReadings` in DIME, nine groups of choices of the user in the comparison of the cores, and six tests in lime-core. They check the four words, the five words with a second reading, a taught pair, a hidden taught pair, a selection with the usual keys, a listed word with a rare reading, the place of an imported or learned phrase in the list, an added phrase and a selected character.

One old test had to change. `AddedPhraseCountsOneUseWhenTheTextIsSent` expected the first score of a phrase in the list. In 注音, the list now has the best score, so a phrase that the user sent one time has -0.6 there, not -4.51. The other input methods keep -4.51. A phrase that only another input method learned now has -3.76 in the 注音 list, because of the added 0.75.

## Repeat

Compile `src/tests/RustParity/readings_client.cpp` as in `scripts/test_rust_model.ps1`, one time from the tree before the correction and one time from this tree. Then use `python scripts/measure_rare_readings.py`. The comment at the start of the script gives the options.
