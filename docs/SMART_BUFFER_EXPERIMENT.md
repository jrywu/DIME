# How long must the buffer of 智慧選字 be?

Base: commit `bf51e9b`. lime-core submodule: commit `d1a5536`. The product did not change.

Words in this report:

- **Length**: the largest number of characters that DIME keeps in the open composition (`CConfig::SmartBufferLimit`).
- **Errors**: wrong characters for each 1,000 typed characters.
- **Interval**: the 95% interval. It comes from 4,000 random draws of whole sentences.
- **Probable**: an inference that this test does not prove.

## Answer

A long buffer does not help 大易 and 倉頡. No input method needs 32 characters, if the application lets DIME move the start of the composition.

The reference is 64, the longest choice in the settings. The table shows the shortest length that gives the same result as 64 within the uncertainty.

| Method | Shortest length | Errors at this length | Errors at 64 | One step shorter | Its cost against 64 | 95% interval |
|---|---:|---:|---:|---:|---:|---:|
| 大易 | **4** | 2.26 | 2.26 | 3 | +0.27 | +0.10 to +0.45 |
| 大易 二碼 | **4** | 43.75 | 43.45 | 3 | +4.73 | +3.64 to +5.79 |
| 倉頡 | **2** | 0.22 | 0.15 | 1 | +1.49 | +1.07 to +1.94 |
| 行列 30 | **4** | 2.61 | 2.61 | 3 | +0.50 | +0.22 to +0.82 |
| 注音 | **14** | 49.45 | 49.30 | 12 | +0.45 | +0.07 to +0.84 |

- **大易 and 行列 30: 4 characters.** Three characters are not sufficient.
- **倉頡: 2 characters.** Smart selection has almost no work here: the first candidate is already correct for 99.79% of the characters.
- **大易 二碼: 4 characters.** 二碼 uses the same setting as 大易. A length of 3 costs much more in 二碼 than in 大易.
- **注音: 14 characters.** The gain above 4 characters is small: 4 characters cost +3.23 errors, and 8 characters cost +1.14 errors. In long text without marks, 注音 needs 20 characters.

**Condition:** these lengths are correct only if the application lets DIME move the start of the composition. If the application refuses, short lengths cost much more. See [Applications that refuse the shift](#applications-that-refuse-the-shift). I did not measure how many applications refuse.

### The choices 8, 16, 32 and 64

The table shows the difference from 64 in errors.

| Method | 8 | 16 | 32 | Interval for 8 | Interval for 16 | Interval for 32 |
|---|---:|---:|---:|---:|---:|---:|
| 大易 | +0.00 | +0.00 | +0.00 | +0.00 to +0.00 | +0.00 to +0.00 | +0.00 to +0.00 |
| 大易 二碼 | +0.00 | +0.00 | +0.00 | +0.00 to +0.00 | +0.00 to +0.00 | +0.00 to +0.00 |
| 倉頡 | +0.00 | +0.00 | +0.00 | +0.00 to +0.00 | +0.00 to +0.00 | +0.00 to +0.00 |
| 行列 30 | +0.00 | +0.00 | +0.00 | +0.00 to +0.00 | +0.00 to +0.00 | +0.00 to +0.00 |
| 注音 | +1.14 | +0.22 | -0.02 | +0.60 to +1.73 | -0.05 to +0.50 | -0.08 to +0.00 |

- For 大易, 倉頡 and 行列 30, all four choices give exactly the same text in this test. For 二碼, one sentence of 1,694 is different at 8, and the number of errors is equal. For these methods, the setting has no use as a quality setting.
- For 注音, 8 is a little worse. 16, 32 and 64 are equal within the uncertainty.
- The values **4, 8, 16 and 32** fit the results better than 8, 16, 32 and 64.

### Recommendation

1. Default for 大易, 行列 30 and 倉頡: **4**. 倉頡 needs only 2, but 4 gives no more errors and needs no extra choice.
2. Default for 注音: **16**. It is the choice nearest to 14.
3. First find out which applications refuse the shift. If important applications refuse, change DIME before you change the defaults. For example, DIME can continue to 64 characters in such an application and release the text then. In such an application, the new defaults cost much with the present code: a length of 4 costs 二碼 approximately 37 errors, and a length of 16 costs 注音 approximately 11 errors. The present default of 32 costs 注音 approximately 3 errors there.

A short buffer has one more effect that this test does not measure: the user can correct only characters that are still in the buffer. With 4 characters, the user must see an error at once.

## Results by length

"Other sentences" is the number of sentences with a text that is different from the text at 64.

### 大易

| Length | Correct characters | Errors | 95% interval | Difference from 64 | 95% interval | Other sentences |
|---|---:|---:|---:|---:|---:|---:|
| 1 | 98.95% | 10.52 | 9.47 to 11.59 | +8.26 | +7.29 to +9.21 | 271 |
| 2 | 99.73% | 2.74 | 2.20 to 3.31 | +0.47 | +0.20 to +0.77 | 27 |
| 3 | 99.75% | 2.54 | 2.03 to 3.07 | +0.27 | +0.10 to +0.45 | 13 |
| 4 | 99.77% | 2.26 | 1.79 to 2.78 | +0.00 | +0.00 to +0.00 | 0 |
| 5 | 99.77% | 2.26 | 1.79 to 2.78 | +0.00 | +0.00 to +0.00 | 0 |
| 6 | 99.77% | 2.26 | 1.79 to 2.78 | +0.00 | +0.00 to +0.00 | 0 |
| 7 | 99.77% | 2.26 | 1.79 to 2.78 | +0.00 | +0.00 to +0.00 | 0 |
| 8 | 99.77% | 2.26 | 1.79 to 2.78 | +0.00 | +0.00 to +0.00 | 0 |
| 10 | 99.77% | 2.26 | 1.79 to 2.78 | +0.00 | +0.00 to +0.00 | 0 |
| 12 | 99.77% | 2.26 | 1.79 to 2.78 | +0.00 | +0.00 to +0.00 | 0 |
| 14 | 99.77% | 2.26 | 1.79 to 2.78 | +0.00 | +0.00 to +0.00 | 0 |
| 16 | 99.77% | 2.26 | 1.79 to 2.78 | +0.00 | +0.00 to +0.00 | 0 |
| 20 | 99.77% | 2.26 | 1.79 to 2.78 | +0.00 | +0.00 to +0.00 | 0 |
| 24 | 99.77% | 2.26 | 1.79 to 2.78 | +0.00 | +0.00 to +0.00 | 0 |
| 32 | 99.77% | 2.26 | 1.79 to 2.78 | +0.00 | +0.00 to +0.00 | 0 |
| 64 | 99.77% | 2.26 | 1.79 to 2.78 |  |  |  |

### 大易 二碼

| Length | Correct characters | Errors | 95% interval | Difference from 64 | 95% interval | Other sentences |
|---|---:|---:|---:|---:|---:|---:|
| 1 | 79.74% | 202.56 | 196.75 to 208.53 | +159.11 | +153.67 to +164.56 | 1231 |
| 2 | 93.52% | 64.84 | 60.68 to 69.08 | +21.39 | +18.84 to +23.95 | 476 |
| 3 | 95.18% | 48.18 | 44.89 to 51.63 | +4.73 | +3.64 to +5.79 | 159 |
| 4 | 95.63% | 43.75 | 40.47 to 47.13 | +0.30 | -0.13 to +0.75 | 29 |
| 5 | 95.66% | 43.38 | 40.12 to 46.75 | -0.07 | -0.26 to +0.08 | 8 |
| 6 | 95.65% | 43.45 | 40.17 to 46.83 | +0.00 | +0.00 to +0.00 | 1 |
| 7 | 95.65% | 43.45 | 40.17 to 46.83 | +0.00 | +0.00 to +0.00 | 1 |
| 8 | 95.65% | 43.45 | 40.17 to 46.83 | +0.00 | +0.00 to +0.00 | 1 |
| 10 | 95.65% | 43.45 | 40.17 to 46.83 | +0.00 | +0.00 to +0.00 | 1 |
| 12 | 95.65% | 43.45 | 40.17 to 46.83 | +0.00 | +0.00 to +0.00 | 1 |
| 14 | 95.65% | 43.45 | 40.17 to 46.83 | +0.00 | +0.00 to +0.00 | 0 |
| 16 | 95.65% | 43.45 | 40.17 to 46.83 | +0.00 | +0.00 to +0.00 | 0 |
| 20 | 95.65% | 43.45 | 40.17 to 46.83 | +0.00 | +0.00 to +0.00 | 0 |
| 24 | 95.65% | 43.45 | 40.17 to 46.83 | +0.00 | +0.00 to +0.00 | 0 |
| 32 | 95.65% | 43.45 | 40.17 to 46.83 | +0.00 | +0.00 to +0.00 | 0 |
| 64 | 95.65% | 43.45 | 40.17 to 46.83 |  |  |  |

### 倉頡

| Length | Correct characters | Errors | 95% interval | Difference from 64 | 95% interval | Other sentences |
|---|---:|---:|---:|---:|---:|---:|
| 1 | 99.84% | 1.64 | 1.23 to 2.08 | +1.49 | +1.07 to +1.94 | 58 |
| 2 | 99.98% | 0.22 | 0.08 to 0.41 | +0.07 | +0.00 to +0.17 | 3 |
| 3 | 99.99% | 0.15 | 0.03 to 0.31 | +0.00 | +0.00 to +0.00 | 0 |
| 4 | 99.99% | 0.15 | 0.03 to 0.31 | +0.00 | +0.00 to +0.00 | 0 |
| 5 | 99.99% | 0.15 | 0.03 to 0.31 | +0.00 | +0.00 to +0.00 | 0 |
| 6 | 99.99% | 0.15 | 0.03 to 0.31 | +0.00 | +0.00 to +0.00 | 0 |
| 7 | 99.99% | 0.15 | 0.03 to 0.31 | +0.00 | +0.00 to +0.00 | 0 |
| 8 | 99.99% | 0.15 | 0.03 to 0.31 | +0.00 | +0.00 to +0.00 | 0 |
| 10 | 99.99% | 0.15 | 0.03 to 0.31 | +0.00 | +0.00 to +0.00 | 0 |
| 12 | 99.99% | 0.15 | 0.03 to 0.31 | +0.00 | +0.00 to +0.00 | 0 |
| 14 | 99.99% | 0.15 | 0.03 to 0.31 | +0.00 | +0.00 to +0.00 | 0 |
| 16 | 99.99% | 0.15 | 0.03 to 0.31 | +0.00 | +0.00 to +0.00 | 0 |
| 20 | 99.99% | 0.15 | 0.03 to 0.31 | +0.00 | +0.00 to +0.00 | 0 |
| 24 | 99.99% | 0.15 | 0.03 to 0.31 | +0.00 | +0.00 to +0.00 | 0 |
| 32 | 99.99% | 0.15 | 0.03 to 0.31 | +0.00 | +0.00 to +0.00 | 0 |
| 64 | 99.99% | 0.15 | 0.03 to 0.31 |  |  |  |

### 行列 30

| Length | Correct characters | Errors | 95% interval | Difference from 64 | 95% interval | Other sentences |
|---|---:|---:|---:|---:|---:|---:|
| 1 | 98.74% | 12.56 | 11.30 to 13.84 | +9.95 | +8.78 to +11.13 | 301 |
| 2 | 99.68% | 3.21 | 2.61 to 3.85 | +0.60 | +0.29 to +0.92 | 34 |
| 3 | 99.69% | 3.11 | 2.49 to 3.75 | +0.50 | +0.22 to +0.82 | 16 |
| 4 | 99.74% | 2.61 | 2.08 to 3.17 | +0.00 | -0.07 to +0.07 | 2 |
| 5 | 99.74% | 2.61 | 2.07 to 3.16 | +0.00 | -0.07 to +0.07 | 2 |
| 6 | 99.74% | 2.61 | 2.07 to 3.16 | +0.00 | +0.00 to +0.00 | 0 |
| 7 | 99.74% | 2.61 | 2.07 to 3.16 | +0.00 | +0.00 to +0.00 | 0 |
| 8 | 99.74% | 2.61 | 2.07 to 3.16 | +0.00 | +0.00 to +0.00 | 0 |
| 10 | 99.74% | 2.61 | 2.07 to 3.16 | +0.00 | +0.00 to +0.00 | 0 |
| 12 | 99.74% | 2.61 | 2.07 to 3.16 | +0.00 | +0.00 to +0.00 | 0 |
| 14 | 99.74% | 2.61 | 2.07 to 3.16 | +0.00 | +0.00 to +0.00 | 0 |
| 16 | 99.74% | 2.61 | 2.07 to 3.16 | +0.00 | +0.00 to +0.00 | 0 |
| 20 | 99.74% | 2.61 | 2.07 to 3.16 | +0.00 | +0.00 to +0.00 | 0 |
| 24 | 99.74% | 2.61 | 2.07 to 3.16 | +0.00 | +0.00 to +0.00 | 0 |
| 32 | 99.74% | 2.61 | 2.07 to 3.16 | +0.00 | +0.00 to +0.00 | 0 |
| 64 | 99.74% | 2.61 | 2.07 to 3.16 |  |  |  |

### 注音

| Length | Correct characters | Errors | 95% interval | Difference from 64 | 95% interval | Other sentences |
|---|---:|---:|---:|---:|---:|---:|
| 1 | 76.99% | 230.11 | 223.82 to 236.55 | +180.82 | +174.96 to +186.64 | 1303 |
| 2 | 91.41% | 85.93 | 81.62 to 90.20 | +36.64 | +33.49 to +39.85 | 731 |
| 3 | 94.01% | 59.94 | 56.41 to 63.43 | +10.65 | +8.94 to +12.38 | 398 |
| 4 | 94.75% | 52.53 | 49.33 to 55.82 | +3.23 | +2.18 to +4.31 | 234 |
| 5 | 94.91% | 50.94 | 47.76 to 54.09 | +1.64 | +0.87 to +2.42 | 176 |
| 6 | 94.93% | 50.69 | 47.53 to 53.88 | +1.39 | +0.74 to +2.07 | 148 |
| 7 | 94.95% | 50.51 | 47.39 to 53.72 | +1.22 | +0.62 to +1.85 | 128 |
| 8 | 94.96% | 50.44 | 47.35 to 53.62 | +1.14 | +0.60 to +1.73 | 113 |
| 10 | 94.97% | 50.29 | 47.20 to 53.52 | +0.99 | +0.51 to +1.51 | 89 |
| 12 | 95.03% | 49.74 | 46.68 to 52.87 | +0.45 | +0.07 to +0.84 | 61 |
| 14 | 95.06% | 49.45 | 46.38 to 52.57 | +0.15 | -0.17 to +0.47 | 42 |
| 16 | 95.05% | 49.52 | 46.45 to 52.64 | +0.22 | -0.05 to +0.50 | 31 |
| 20 | 95.07% | 49.27 | 46.21 to 52.39 | -0.02 | -0.23 to +0.18 | 14 |
| 24 | 95.08% | 49.25 | 46.16 to 52.38 | -0.05 | -0.15 to +0.05 | 5 |
| 32 | 95.07% | 49.27 | 46.18 to 52.41 | -0.02 | -0.08 to +0.00 | 2 |
| 64 | 95.07% | 49.30 | 46.21 to 52.43 |  |  |  |

An unlimited buffer gives the same number of errors as 64 for all methods in the main test.

An interval of +0.00 to +0.00 means that no sentence was different. It does not prove that the difference is zero in all text. If 0 of 1,694 sentences are different, then with 95% confidence fewer than 0.2% of such sentences are different. That is approximately 0.1 errors.

## The uncertainty at the recommended length

| Method | Shortest length | Difference from 64 | 95% interval | Sentences with another text (of 1,694) |
|---|---:|---:|---:|---:|
| 大易 | 4 | +0.00 | +0.00 to +0.00 | 0 |
| 大易 二碼 | 4 | +0.30 | -0.13 to +0.75 | 29 |
| 倉頡 | 2 | +0.07 | +0.00 to +0.17 | 3 |
| 行列 30 | 4 | +0.00 | -0.07 to +0.07 | 2 |
| 注音 | 14 | +0.15 | -0.17 to +0.47 | 42 |

The right end of the interval is the largest loss that the data allow.

## Without smart selection

This table uses the first candidate of the table for each character.

| Method | Correct with the first candidate | Errors | 95% interval | Correct with a buffer of 64 | Errors | Characters with more than one candidate | Only Big5 candidates |
|---|---:|---:|---:|---:|---:|---:|---:|
| 大易 | 98.12% | 18.75 | 17.24 to 20.32 | 99.77% | 2.26 | 37.7% | 24.6% |
| 大易 二碼 | 19.20% | 807.96 | 803.76 to 812.24 | 95.65% | 43.45 | 99.8% | 98.1% |
| 倉頡 | 99.79% | 2.09 | 1.63 to 2.57 | 99.99% | 0.15 | 57.5% | 10.6% |
| 行列 30 | 97.46% | 25.39 | 23.80 to 27.10 | 99.74% | 2.61 | 22.9% | 22.9% |
| 注音 | 66.44% | 335.60 | 329.80 to 341.45 | 95.07% | 49.30 | 96.3% | 96.3% |

- 倉頡 has many codes with more than one candidate, but the other candidates are mostly rare characters outside Big5. Only 10.6% of the typed characters have a second Big5 candidate.
- Smart selection also helps with a length of 1, because DIME reads up to 8 characters before the composition. Only for 倉頡, this gain is within the uncertainty.

## How far back a later character changes the text

These numbers come from an unlimited buffer. A **good** change makes a character correct. A **bad** change makes a correct character wrong. A **neutral** change replaces one wrong character with another. Distance 1 is the character directly before the typed character.

| Method | Good | Bad | Neutral | Good at distance 1 | 2 | 3 | 4 or more | Length for 95% | 99% | All |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 大易 | 363 | 33 | 1 | 338 | 19 | 5 | 1 | 3 | 4 | 5 |
| 大易 二碼 | 5305 | 688 | 317 | 4657 | 512 | 122 | 14 | 3 | 4 | 6 |
| 倉頡 | 66 | 6 | 0 | 63 | 3 | 0 | 0 | 2 | 3 | 3 |
| 行列 30 | 440 | 46 | 4 | 406 | 26 | 8 | 0 | 3 | 4 | 4 |
| 注音 | 6389 | 950 | 497 | 5553 | 593 | 197 | 46 | 3 | 4 | 7 |

- Almost all changes reach only one or two characters back.
- For all methods, a length of 4 catches 99% of the good changes.
- The longest good change needs a length of 7. It is in 注音.

## Why 注音 still gains from more than 8 characters

The changes above show that 注音 does not need more than 7 characters to correct a character. But the text still improves a little up to 14 characters. The reason is the shift itself.

After a shift, DIME starts a new calculation for the characters that stay in the buffer. The new calculation knows the released text only as plain text. Sometimes it then changes a character that was already settled. A longer buffer has fewer shifts, so this occurs less often.

I compared the first different character in each sentence with an unlimited buffer:

| Length in 注音 | Different sentences | Caused by the new calculation | Released too early, or unclear |
|---:|---:|---:|---:|
| 8 | 113 | 112 | 1 |
| 10 | 89 | 89 | 0 |
| 16 | 31 | 31 | 0 |

At a length of 10, 67 characters are correct only with 64, and 27 characters are correct only with 10.

Probable: if DIME keeps the calculation after a shift, 8 characters are sufficient for 注音.

## Applications that refuse the shift

`CDIME::_ShiftSmart` returns `S_FALSE` if the application does not let DIME move the start of the composition. DIME then releases the whole buffer (`src/CandidateHandler.cpp:291`). The same occurs when 繁簡 conversion is on. The last characters then have no later character that can correct them.

The table shows the difference from 64 in errors, if the application always refuses:

| Method | 2 | 4 | 8 | 10 | 16 | 20 | 32 |
|---|---:|---:|---:|---:|---:|---:|---:|
| 大易 | +3.28 | +1.54 | +0.52 | +0.52 | +0.07 | +0.12 | +0.00 |
| 大易 二碼 | +74.02 | +37.23 | +15.54 | +8.73 | +3.68 | +1.54 | +0.15 |
| 倉頡 | +0.70 | +0.40 | +0.27 | +0.07 | +0.05 | +0.02 | +0.00 |
| 行列 30 | +4.33 | +1.96 | +0.87 | +0.47 | +0.20 | +0.07 | +0.02 |
| 注音 | +106.78 | +55.54 | +26.61 | +18.28 | +10.72 | +6.99 | +2.96 |

The same for long text without marks:

| Method | 2 | 4 | 8 | 10 | 16 | 20 | 32 |
|---|---:|---:|---:|---:|---:|---:|---:|
| 大易 | +4.04 | +2.14 | +1.07 | +0.58 | +0.58 | +0.25 | +0.16 |
| 大易 二碼 | +85.31 | +44.76 | +20.03 | +16.73 | +8.00 | +6.02 | +1.90 |
| 倉頡 | +0.91 | +0.49 | +0.33 | +0.25 | +0.08 | +0.08 | +0.00 |
| 行列 30 | +5.03 | +2.39 | +0.99 | +0.82 | +0.33 | +0.25 | +0.08 |
| 注音 | +110.45 | +56.79 | +23.82 | +20.11 | +10.39 | +8.08 | +2.47 |

- Here, a longer length is usually better. The present default of 32 costs 注音 approximately 3 errors.
- A length of 4 costs 二碼 approximately 37 errors.
- 64 is also not perfect here, but only few compositions are longer than 64 characters.

## Kinds of text

Errors for each kind:

| Method | Length | News | Technical | Stories | Talk |
|---|---|---:|---:|---:|---:|
| 大易 | 3 | 1.48 | 2.39 | 4.30 | 2.00 |
| 大易 | 4 | 1.08 | 1.99 | 4.20 | 1.80 |
| 大易 | 64 | 1.08 | 1.99 | 4.20 | 1.80 |
| 大易 二碼 | 3 | 41.12 | 56.51 | 58.24 | 36.92 |
| 大易 二碼 | 4 | 34.42 | 52.62 | 53.34 | 34.73 |
| 大易 二碼 | 64 | 33.63 | 52.62 | 53.04 | 34.63 |
| 倉頡 | 1 | 3.35 | 0.90 | 1.00 | 1.30 |
| 倉頡 | 2 | 0.00 | 0.40 | 0.20 | 0.30 |
| 倉頡 | 64 | 0.00 | 0.30 | 0.20 | 0.10 |
| 行列 30 | 3 | 1.87 | 3.99 | 4.30 | 2.30 |
| 行列 30 | 4 | 1.38 | 3.39 | 3.70 | 2.00 |
| 行列 30 | 64 | 1.38 | 3.29 | 3.80 | 2.00 |
| 注音 | 12 | 44.87 | 54.02 | 59.63 | 40.51 |
| 注音 | 14 | 44.38 | 53.82 | 59.04 | 40.61 |
| 注音 | 64 | 44.18 | 53.72 | 58.54 | 40.81 |

The result is the same for all kinds. No kind needs a longer buffer in 大易, 倉頡 or 行列 30.

## Side checks

The side checks use 480 of the sentences (12,132 characters).

- **Text without marks:** the marks are removed, so each sentence is one long composition. 60% of the characters are in compositions of more than 32 characters.
- **First code:** the user types the first code in the table. The main test uses the code where the character has the best place.

| Method | Shortest length: main test | Text without marks | Its cost one step shorter | First code of the table |
|---|---:|---:|---:|---:|
| 大易 | 4 | 2 | +7.67 (+5.92 to +9.45) | 3 |
| 大易 二碼 | 4 | 4 | +5.93 (+4.01 to +8.05) | 4 |
| 倉頡 | 2 | 2 | +1.65 (+0.69 to +2.76) | 2 |
| 行列 30 | 4 | 3 | +1.07 (+0.43 to +1.73) | 3 |
| 注音 | 14 | 20 | +1.57 (+0.42 to +2.74) | one code only |

The side checks have fewer characters, so they find small differences less often. This is why some of their lengths are shorter than in the main test.

## Time for each key

The real DIME session measured these times in a virtual machine, with real key events. Each value is the CPU time in milliseconds of the last key of a character. This key starts the calculation. The other keys need less time. The text is three long sentences without marks (80 to 110 characters), so the buffer is full most of the time.

The average:

| Method | 1 | 2 | 4 | 8 | 14 | 16 | 32 | 64 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| 大易 | 1.9 | 1.6 | 1.1 | 1.1 | 1.6 | 1.6 | 1.4 | 2.0 |
| 大易 二碼 | 5.6 | 4.3 | 3.7 | 4.4 | 4.8 | 4.7 | 8.4 | 8.2 |
| 倉頡 | 5.3 | 4.3 | 3.7 | 3.9 | 4.6 | 4.5 | 4.7 | 5.8 |
| 行列 30 | 3.4 | 3.2 | 2.5 | 2.6 | 2.6 | 2.6 | 2.9 | 3.3 |
| 注音 | 4.7 | 4.3 | 3.9 | 4.0 | 5.5 | 5.7 | 10.3 | 10.6 |

The 99th percentile (one key in 100 needs more time):

| Method | 1 | 2 | 4 | 8 | 14 | 16 | 32 | 64 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| 大易 | 3 | 3 | 2 | 2 | 3 | 3 | 4 | 9 |
| 大易 二碼 | 8 | 8 | 6 | 9 | 12 | 12 | 24 | 35 |
| 倉頡 | 9 | 7 | 5 | 6 | 8 | 8 | 10 | 19 |
| 行列 30 | 5 | 5 | 4 | 4 | 4 | 4 | 6 | 9 |
| 注音 | 7 | 7 | 7 | 7 | 15 | 16 | 27 | 50 |

- A shorter buffer is faster only in the worst cases. In 注音, the 99th percentile is approximately 7 ms with 8 characters, 15 ms with 14, 27 ms with 32, and 50 ms with 64.
- The cause is the shift: after each shift, DIME calculates all characters in the buffer again.
- For 大易, 倉頡 and 行列 30, all lengths are fast.
- Other programs used the PC at the same time. Each value is the shorter time of two rounds. Differences of approximately 1 ms are not reliable.

## Check against the real session

The simulation uses the Rust core and the shift rule of DIME. It has no window. To check it, a client sent real key events to `CDIME` in a virtual machine. The check compared the text of the document after each character, for the lengths 1, 2, 4, 8, 14, 16, 32 and 64.

| Method | Sentences | Characters | Compared texts | Different |
|---|---:|---:|---:|---:|
| 大易 | 12 | 556 | 8,896 | 0 |
| 大易 二碼 | 12 | 556 | 8,896 | 0 |
| 倉頡 | 12 | 556 | 8,896 | 0 |
| 行列 30 | 12 | 556 | 8,896 | 0 |
| 注音 | 13 | 552 | 8,832 | 0 |

- The simulation and the real session gave the same text at all places.
- The user record is empty in this check. In 二碼, Enter teaches DIME the text. In a first check, DIME learned 「章」 for `ks` in one part of a sentence and used it in the next part. This changed one preview character. The final text was the same. The client now removes the learned rows after each part.
- An early form of the client ran on a PC with a high load. It stopped two times because DIME did not take a key. This did not occur in the virtual machine. The cause is not known.

## Method

- Code: the Rust core and the C++ code of this branch. The simulation follows `CDIME::_HandleCandidateFinalize`, `CDIME::_ShiftSmart` and `CDIME::_MakeTwoKeyRoom`.
- Model: the `lime.db` with SHA-256 `36a4ebf5…`. Its table `ngram` has the same 603,371 rows as `installer/lime.db` of this branch.
- Tables: the Dayi table of Windows, `installer/Array*.cin`, `installer/bpmf-ext.cin`, and the table `cj` in `installer/lime.db`. The DIME engine wrote the candidate lists.
- The simulated user types each code and never selects a candidate. 注音 includes the tones. The user record is empty.
- In 注音, a mark stays in the buffer. In the other methods, a mark ends the composition. This is the behavior of DIME.
- The rule for "the same result" was fixed before the full test. The interval of the difference from 64 must include zero, for this length and for all longer lengths.
- Nothing was tuned on the test text.

### Text

The main test has 1,694 sentences with 40,206 characters. Each kind has approximately 10,000 characters: 168 news sentences, 283 technical sentences, 305 sentences from stories and 938 sentences of talk. The average composition between two marks has 7 to 10 characters.

| Kind | Source | License |
|---|---|---|
| News | Open data of [行政院](https://www.ey.gov.tw/NewOpenData/XML/154), [外交部](https://www.mofa.gov.tw/OpenData.aspx?SN=EE2F7076AA496A86) and 大陸委員會. No model used these three sources. | Open Government Data License, version 1.0 |
| Technical | 11 articles of zh.wikipedia.org in the Taiwan variant: 半導體 95560336, 編譯器 92827968, 作業系統 95858525, 資料庫 89026363, 計算機網路 94782010, 積體電路 96187406, 雷射 96062922, 變壓器 95636881, 內燃機 95376124, 電池 95218661, 光纖通訊 96062919. The number is the revision. | CC BY-SA 4.0 |
| Stories | The narration of five stories in 《長路》, 法務部矯正署 ([data.gov.tw 14717](https://data.gov.tw/dataset/14717)). The final model does not use them. | Open Government Data License, version 1.0 |
| Talk | Half: the dialogue of these stories. Half: the test tenth of [Tatoeba](https://tatoeba.org), which the model did not use. | The same, and CC BY 2.0 FR |

The text is not in the repository.

### Limits

- The keys for 注音 are estimated from the words of McBopomofo. A few readings can be wrong. This has the same effect on all lengths.
- The word frequencies of 國教院 in the model come from a larger collection of texts. I cannot exclude that this collection contains some of the news.
- A real user corrects errors, and DIME learns from this. The test has no corrections.
- 自建 tables, 行列 40, and 注音 without tones are not in the test.
- The number of applications that refuse the shift is not known.

## Repeat the test

`scripts/measure_smart_buffer.py` shows its commands with `--help`. The simulation has no window and can run on any PC. **The client `scripts/smart_buffer_client.cpp` opens windows of DIME. It runs only in a virtual machine**, and it stops on other computers.
