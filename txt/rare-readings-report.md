# Rare readings of phrases in 注音: result of the correction

**The keys of 拖地 now give 拖地.** 義務, 適用 and 實踐 are correct too. On all three texts, 注音 gets 0.37 to 0.46 points better. 大易, 二碼模式 and 行列 do not change. The model and the data files do not change.

## The rule

- A phrase without a context gets the shares of the readings of its characters, as logarithms.
- A pair gets the shares of its second word.
- There is no deduction for reading rows, imported phrases, learned words, taught pairs, phrases that the user added, and characters that the user selected.
- In 注音, the candidate list uses the best score of a phrase.

The code is in `src/SmartSelection.h` and in `src/selection.rs` of lime-core (branch `jrywu/phrase-readings`). Both cores give the same text and the same order of the list in all measurements.

## Words typed alone

"Wrong" means that the result is not a listed word for these keys.

| Words with a score of | Key sequences | Wrong before | Wrong after |
|---|---:|---:|---:|
| -5 or more | 7,048 | 46 | 18 |
| -6 or more | 33,777 | 501 | 203 |
| All | 133,847 | 6,583 | 4,312 |

重慶, 音樂, 銀行, 目的, 似的 and 他的 stay correct.

## Texts

Percent of the correct characters.

| Method | Text | Characters | Before | After | Better places | Worse places |
|---|---|---:|---:|---:|---:|---:|
| 注音 | MozTW | 37,161 | 94.806 | 95.264 | 207 | 37 |
| 注音 | News | 40,065 | 94.871 | 95.283 | 190 | 25 |
| 注音 | Tatoeba | 32,434 | 95.477 | 95.847 | 156 | 36 |
| 大易 | MozTW / News / Tatoeba | the same | 99.747 / 99.865 / 99.760 | the same | 0 | 0 |
| 二碼模式 | MozTW / News / Tatoeba | the same | 95.643 / 96.234 / 96.871 | the same | 0 | 0 |
| 行列 | MozTW / News / Tatoeba | the same | 99.658 / 99.676 / 99.756 | the same | 0 | 0 |

The candidate lists of 大易, 二碼模式 and 行列 do not change either. The C++ core does not have the 二碼模式, so only the Rust core was measured there.

## Order of the candidate list

Only the order changes. Each list has the same phrases as before.

The first version of the correction had a fault here. The list did not use the reading rows, so the text was 實踐 but the list still started with 時間. In 835 lists, the listed word went down. The list now uses the best score of a phrase.

| Words typed alone, lists for 133,847 key sequences | Before | After |
|---|---:|---:|
| The listed word is first | 126,768 | 132,343 |
| The first phrase is not the text | 6,458 | 3,023 |
| The list has another order | | 16,469 |
| The listed word goes up / down | | 5,946 / 0 |

In the texts, I looked at the list for the last character of each run. The correct phrase goes up 343 times and down 29 times.

## What got worse

- **看得 gives 看的.** The base scores of 看的 (-5.03) and 看得 (-5.15) are almost the same. Before, the pair 看 and 得 decided. 得 is second in the list of ㄉㄜ˙, so its share is only 0.18. The user can select 看得 one time, and DIME then remembers it.
- I tested one more rule for 看得: no deduction for a pair if the reading table has the two words together. It corrects 看得, but the three texts lose 0.027, 0.008 and 0.043 points against the correction. I did not use it.
- **Seven listed words are new wrong:** 笑得 → 笑的, 深深地 → 深深的, 勸他 → 勸她, 各種事 → 各種是, 二分 → 二酚, 淋得 → 林德, 萬事俱備 → 萬事具備. All have a score below -6.
- **`SmartPhoneticPassage` gives 92 of 95 characters. Before, it was 93.** 記得攜帶 gives 記得鞋帶. The limit of the test is 91.
- In the texts, 98 places are worse and 553 are better. Examples: 來的 → 來得 (3), 台美 → 臺美 (3), 上傳 → 上船, 死棋 → 死期, 翁之意 → 翁汁液.
- 人參 gives 人身, and 熱血 gives 熱解, before and after.

## Time for each key

Full table, 3,275 keys, six alternating runs of each program. The PC had other work, so the runs differ much.

| Core | Lowest mean before | Lowest mean after | Median of a run before | Median of a run after |
|---|---:|---:|---|---|
| C++ | 1.25 ms | 1.30 ms | 0.96 to 1.93 ms | 1.00 to 1.37 ms |
| Rust | 0.96 ms | 1.01 ms | 0.77 to 1.11 ms | 0.81 to 1.32 ms |

The best runs are 0.05 ms slower for each key. This is less than the difference between the runs.

## Tests

| Test | Result |
|---|---|
| lime-core, default features | 103 of 103, on x64 and on x86 |
| lime-core, all features | 223 of 223, on x64 and on x86 |
| Comparison of the cores, `scripts/test_rust_model.ps1` | 1,876 equal lines, on x64 and on x86 |
| DIME with the C++ core, in the VM | 826 of 826, on x64 and on Win32 |
| DIME with the Rust core, in the VM | 867 of 867, on x64 and on Win32 |
| Registered DLLs, both cores | 79 of 79, on x64 and on Win32 |

New tests: `SmartPhoneticRareReadings` in DIME, four groups of choices of the user in the comparison of the cores, and three tests in lime-core. They check the four words, the five words with a second reading, a taught pair, a learned phrase, an imported phrase, an added phrase and a selected character.

One old test had to change. `AddedPhraseCountsOneUseWhenTheTextIsSent` expected the first score of a phrase in the list. In 注音, the list now has the best score, so a phrase that the user sent one time has -0.6 there, not -4.51. The other input methods keep -4.51.

## Repeat

Compile `src/tests/RustParity/readings_client.cpp` as in `scripts/test_rust_model.ps1`, one time from the tree before the correction and one time from this tree. Then use `python scripts/measure_rare_readings.py`. The comment at the start of the script gives the options.
