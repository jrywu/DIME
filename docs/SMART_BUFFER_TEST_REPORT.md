# Test report: how long must the buffer of 智慧選字 be?

| Item | Value |
|---|---|
| Date of the test and of the decision | 2026-12-24 |
| Product | DIME 2.0, before its release |
| Tested code | First test: DIME commit `bf51e9b`, lime-core commit `d1a5536`. Simulation after the change: DIME commit `7213d66`, lime-core commit `81f733f`. Real session and DIMETests after the change: DIME commit `65edc83`, lime-core commit `81f733f` |
| Input methods | 大易, 大易 二碼, 倉頡, 行列 30, 注音 |
| Test text | 1,694 sentences with 40,206 Chinese characters |
| State | The test, the decision and the change of DIME are complete. The results after the change are in [section 5.4](#54-applications-that-refuse-the-shift). |

## 1. The question

In 智慧選字, the user types the codes of a sentence and does not select each character. DIME selects the characters. The newest characters stay in the open composition. This report calls them the **buffer**. After each new character, DIME calculates the buffer again. So a later character can correct an earlier character that is still in the buffer.

The buffer has a maximum length. When the buffer is full, DIME sends the first phrase of the buffer to the application. Later characters cannot change this text.

The setting 智慧選字保留長度 has the choices 8, 16, 32 and 64 characters. The old default was 32 for all input methods. This test answers two questions:

1. Is the old default of 32 necessary?
2. What does a longer buffer gain?

### Words in this report

- **Length**: the largest number of characters that DIME keeps in the buffer.
- **Errors**: wrong characters for each 1,000 typed characters.
- **Interval**: the 95% interval of a value. [Section 4.5](#45-the-rules-for-the-result) tells how it was calculated.
- **Sufficient length**: a length that gives the same result as 64, the longest choice, within the uncertainty.
- **Shift**: DIME moves the start of the composition and sends only the first phrase. The application must allow this.
- **Refused shift**: the application does not let DIME move the start of the composition.
- **Probable**: an inference that this test does not prove.

## 2. The short answer

**No, a default of 32 is not necessary.** A length of 4 is sufficient for 大易, 二碼, 倉頡 and 行列 30. A length of 14 is sufficient for 注音. A longer buffer gives no better text.

| Method | Shortest sufficient length | Correct characters at this length | New default | Correct characters at the new default | Correct characters at 32 | Correct characters at 64 |
|---|---:|---:|---:|---:|---:|---:|
| 大易 | 4 | 99.77% | **8** | 99.77% | 99.77% | 99.77% |
| 大易 二碼 | 4 | 95.63% | **8** | 95.65% | 95.65% | 95.65% |
| 倉頡 | 2 | 99.98% | **8** | 99.99% | 99.99% | 99.99% |
| 行列 30 | 4 | 99.74% | **8** | 99.74% | 99.74% | 99.74% |
| 注音 | 14 | 95.06% | **16** | 95.05% | 95.07% | 95.07% |

- For 大易, 二碼, 倉頡 and 行列 30, a length of 8 makes the same number of errors as a length of 64.
- For 注音, a length of 16 makes 0.22 more errors than a length of 64. The interval is -0.05 to +0.50, so this difference can be zero.

**Condition:** these lengths are correct only if the application allows the shift. With the old rule of DIME, a refused shift released the complete buffer. A short length then made many more errors, for example 15.54 more errors in 二碼 at a length of 8. The decision in section 3 removes this problem.

## 3. The decision

The owner of DIME made this decision on 2026-12-24 for DIME 2.0:

1. The default length is **8** for 大易 (二碼 included), 倉頡 and 行列.
2. The default length is **16** for 注音.
3. If the application refuses the shift, or if 繁簡 conversion is on, the buffer continues to **64** characters. At 64, DIME releases the complete buffer, as before. The same rule applies while the insertion point is in the first phrase.
4. The choices in the settings stay 8, 16, 32 and 64. A length that the user saved in the settings stays.

**Earlier test versions of DIME 2.0:** DIME writes all settings to its settings file when it first starts. So the file of an earlier version contains the length 32, also if the user never selected a length. DIME cannot see this difference, so it keeps 32 in such a file. The user can select another length in the settings. The button 還原預設值 also gives the new default, but it resets all other settings too.

The reasons:

- **8 and not 4 for the four methods:** 8 makes the same number of errors as 64 in these methods. The user can correct a character by hand only while it is in the buffer. A length of 8 leaves more characters open for this correction than a length of 4.
- **16 for 注音:** 16 is the available choice nearest to 14, the shortest sufficient length.
- **64 for a refused shift:** a complete release at a short length removes the later characters that can correct the last characters. A release at 64 occurs only rarely. In the test text, 0.2% of the characters are in compositions of more than 64 characters.

This test did not measure 行列 40 and 自建. They get the default 8 for these reasons:

- 行列 40 is a table choice inside 行列. DIME has only one length setting for 行列.
- 自建 uses the same calculation as 大易, 倉頡 and 行列. Its result depends on the table of the user. 二碼 is the most difficult case in this group: 99.8% of its typed characters have more than one candidate, and 8 is sufficient there. Probable: 8 is also sufficient for most 自建 tables.

## 4. How the test was made

### 4.1 Text

The main test has 1,694 sentences with 40,206 characters. Each kind of text has approximately 10,000 characters: 168 news sentences, 283 technical sentences, 305 sentences from stories and 938 sentences of talk. The average composition between two marks has 7 to 10 characters.

| Kind | Source | License |
|---|---|---|
| News | Open data of [行政院](https://www.ey.gov.tw/NewOpenData/XML/154), [外交部](https://www.mofa.gov.tw/OpenData.aspx?SN=EE2F7076AA496A86) and 大陸委員會. No model used these three sources. | Open Government Data License, version 1.0 |
| Technical | 11 articles of zh.wikipedia.org in the Taiwan variant: 半導體 95560336, 編譯器 92827968, 作業系統 95858525, 資料庫 89026363, 計算機網路 94782010, 積體電路 96187406, 雷射 96062922, 變壓器 95636881, 內燃機 95376124, 電池 95218661, 光纖通訊 96062919. The number is the revision. | CC BY-SA 4.0 |
| Stories | The narration of five stories in 《長路》, 法務部矯正署 ([data.gov.tw 14717](https://data.gov.tw/dataset/14717)). The final model does not use them. | Open Government Data License, version 1.0 |
| Talk | Half: the dialogue of these stories. Half: the test tenth of [Tatoeba](https://tatoeba.org), which the model did not use. | The same, and CC BY 2.0 FR |

The text is not in the repository.

### 4.2 Tables and language model

- **Tables:** the Dayi table of Windows, `installer/Array*.cin`, `installer/bpmf-ext.cin`, and the table `cj` in `installer/lime.db`. The Dayi table of Windows is not in the repository. The DIME engine wrote the candidate list of each code.
- **Language model:** a `lime.db` with SHA-256 `36a4ebf5…`. Its table `ngram` has the same 603,371 rows as `installer/lime.db` of the tested commit.

### 4.3 The simulated user

- The user types each code and never selects a candidate. 注音 includes the tones.
- For a character with more than one code, the main test uses the code where the character has the best place in the list.
- The user record is empty, so DIME has learned nothing.
- In 注音, a mark stays in the buffer. In the other methods, a mark ends the composition. This is the behavior of DIME.

### 4.4 The simulation

`scripts/smart_buffer_simulation.cpp` calculates the text for the lengths 1, 2, 3, 4, 5, 6, 7, 8, 10, 12, 14, 16, 20, 24, 32, 64 and for a buffer without a limit. It uses the Rust core of DIME and the length rule of `CDIME::_HandleCandidateFinalize`, `CDIME::_ShiftSmart` and `CDIME::_MakeTwoKeyRoom`. The option `old` selects the rule before the decision of section 3. It has no window. The setting of DIME has only four lengths; the simulation can use any length.

### 4.5 The rules for the result

- The test compares each length with 64 on the same sentences.
- The interval comes from 4,000 random draws of whole sentences.
- A length is sufficient if the interval of its difference from 64 includes zero, for this length and for all longer lengths. This rule was fixed before the full test.
- Nothing was tuned on the test text.

### 4.6 Check against the real session

A client sent real key events to `CDIME`, the DIME session, in a virtual machine. The check compared the text of the document after each character, for the lengths 1, 2, 4, 8, 14, 16, 32 and 64. The application in this check allowed the shift.

| Method | Sentences | Characters | Compared texts | Different |
|---|---:|---:|---:|---:|
| 大易 | 12 | 556 | 8,896 | 0 |
| 大易 二碼 | 12 | 556 | 8,896 | 0 |
| 倉頡 | 12 | 556 | 8,896 | 0 |
| 行列 30 | 12 | 556 | 8,896 | 0 |
| 注音 | 13 | 552 | 8,832 | 0 |

- The simulation and the real session gave the same text at all places.
- The check was repeated after the change, with the same numbers and no different text.
- A second check after the change used an application that refuses the shift. It compared 1,668 texts for each method (注音: 1,656) at the lengths 8, 16 and 64. No text was different.
- The user record is empty in this check. In 二碼, Enter teaches DIME the text. In a first check, DIME learned 「章」 for `ks` in one part of a sentence and used it in the next part. This changed one preview character. The final text was the same. The client now removes the learned rows after each part.
- An early form of the client ran on a PC with a high load. It stopped two times because DIME did not take a key. This did not occur in the virtual machine. The cause is not known.

## 5. Results

### 5.1 The choices 8, 16, 32 and 64

The table shows the difference from 64 in errors, if the application allows the shift.

| Method | 8 | 16 | 32 | Interval for 8 | Interval for 16 | Interval for 32 |
|---|---:|---:|---:|---:|---:|---:|
| 大易 | +0.00 | +0.00 | +0.00 | +0.00 to +0.00 | +0.00 to +0.00 | +0.00 to +0.00 |
| 大易 二碼 | +0.00 | +0.00 | +0.00 | +0.00 to +0.00 | +0.00 to +0.00 | +0.00 to +0.00 |
| 倉頡 | +0.00 | +0.00 | +0.00 | +0.00 to +0.00 | +0.00 to +0.00 | +0.00 to +0.00 |
| 行列 30 | +0.00 | +0.00 | +0.00 | +0.00 to +0.00 | +0.00 to +0.00 | +0.00 to +0.00 |
| 注音 | +1.14 | +0.22 | -0.02 | +0.60 to +1.73 | -0.05 to +0.50 | -0.08 to +0.00 |

- For 大易, 倉頡 and 行列 30, all four choices give exactly the same text in this test. For 二碼, one sentence of 1,694 is different at 8, and the number of errors is equal.
- For 注音, 8 is a little worse. 16, 32 and 64 are equal within the uncertainty.

### 5.2 The shortest sufficient length

The table also shows the next shorter length and its cost against 64.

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

[Appendix A](#appendix-a-results-for-each-length) has the results for all lengths. An unlimited buffer gives the same number of errors as 64 for all methods in the main test.

The table below shows the uncertainty at the shortest sufficient length. The right end of the interval is the largest loss that the data allow.

| Method | Shortest sufficient length | Difference from 64 | 95% interval | Sentences with another text (of 1,694) |
|---|---:|---:|---:|---:|
| 大易 | 4 | +0.00 | +0.00 to +0.00 | 0 |
| 大易 二碼 | 4 | +0.30 | -0.13 to +0.75 | 29 |
| 倉頡 | 2 | +0.07 | +0.00 to +0.17 | 3 |
| 行列 30 | 4 | +0.00 | -0.07 to +0.07 | 2 |
| 注音 | 14 | +0.15 | -0.17 to +0.47 | 42 |

An interval of +0.00 to +0.00 means that no sentence was different. It does not prove that the difference is zero in all text. If 0 of 1,694 sentences are different, then with 95% confidence fewer than 0.2% of such sentences are different. That is approximately 0.1 errors.

### 5.3 Why a short buffer is sufficient

**A later character corrects only the nearest characters.** The longest correction in the test needs a length of 7. It is in 注音. For all methods, a length of 4 catches 99% of the good corrections. Almost all changes reach only one or two characters back. [Appendix C](#appendix-c-how-far-back-a-later-character-changes-the-text) has the numbers.

**注音 still gains a little from more than 8 characters.** The reason is the shift itself. After a shift, DIME starts a new calculation for the characters that stay in the buffer. The new calculation knows the released text only as plain text. Sometimes it then changes a character that was already settled. A longer buffer has fewer shifts, so this occurs less often. The table compares the first different character in each sentence with an unlimited buffer:

| Length in 注音 | Different sentences | Caused by the new calculation | Released too early, or unclear |
|---:|---:|---:|---:|
| 8 | 113 | 112 | 1 |
| 10 | 89 | 89 | 0 |
| 16 | 31 | 31 | 0 |

At a length of 10, 67 characters are correct only with 64, and 27 characters are correct only with 10. Probable: if DIME keeps the calculation after a shift, 8 characters are sufficient for 注音.

### 5.4 Applications that refuse the shift

The same rule applies when 繁簡 conversion is on.

**Before the change**, DIME released the complete buffer at the chosen length (`CDIME::_ShiftSmart` in `src/CandidateHandler.cpp`). The last characters then had no later character that could correct them. The table shows the difference from 64 in errors, if the application always refuses:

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

- With the old rule, the old default of 32 cost 注音 approximately 3 errors.
- With the old rule, the new defaults would cost 二碼 15.54 errors (length 8) and 注音 10.72 errors (length 16).

**After the change**, the buffer continues to 64 characters. The simulation was repeated with the new rule, on the same text and the same model data. The table shows the errors at the new default:

| Method | Default | Allowed shift | Refused shift, before | Refused shift, after | Long text: refused, before | Long text: refused, after |
|---|---:|---:|---:|---:|---:|---:|
| 大易 | 8 | 2.26 | 2.79 | **2.26** | 3.21 | **2.14** |
| 大易 二碼 | 8 | 43.45 | 59.02 | **43.48** | 59.02 | **38.99** |
| 倉頡 | 8 | 0.15 | 0.42 | **0.15** | 0.58 | **0.25** |
| 行列 30 | 8 | 2.61 | 3.48 | **2.61** | 3.54 | **2.56** |
| 注音 | 16 | 49.52 | 60.86 | **50.14** | 59.51 | **49.13** |

- After the change, a refused shift gives the same text as the choice 64, for all lengths and in all 1,694 sentences. The extra errors of a short length are gone.
- A release at 64 is also not perfect. In 注音, a refused shift has 0.85 more errors than a buffer without a limit. Only few compositions are longer than 64 characters.
- **An allowed shift gives the same results as before.** For the lengths 6 to 64 and for a buffer without a limit, each sentence has exactly the same text as in the first test.
- For the lengths 1 to 5, the results are now better. There, one phrase often fills the complete buffer. The old rule released this phrase. The new rule waits for the next character. DIME does not offer these lengths. The other tables of this report show the results of the first test.

### 5.5 Time for each key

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

- A shorter buffer is faster only in the worst cases. In 注音, the 99th percentile is approximately 7 ms with 8 characters, 16 ms with 16, 27 ms with 32, and 50 ms with 64.
- The cause is the shift: after each shift, DIME calculates all characters in the buffer again.
- For 大易, 倉頡 and 行列 30, all lengths are fast.
- Other programs used the PC at the same time. Each value is the shorter time of two rounds. Differences of approximately 1 ms are not reliable.

### 5.6 Other checks

- **Kinds of text:** the result is the same for news, technical text, stories and talk. No kind needs a longer buffer in 大易, 倉頡 or 行列 30. See [Appendix D](#appendix-d-kinds-of-text).
- **Text without marks, and other codes:** 注音 needs 20 characters in long text without marks. The other methods need no more than 4 characters. See [Appendix E](#appendix-e-side-checks).
- **The gain of smart selection:** without smart selection, 二碼 has 19.20% correct characters and 注音 has 66.44%. See [Appendix B](#appendix-b-without-smart-selection).

### 5.7 Limits of the test

- The number of applications that refuse the shift is not known.
- A real user corrects errors, and DIME learns from this. The test has no corrections. So it cannot measure how many characters a user wants to keep open for a correction by hand.
- 自建 tables, 行列 40, and 注音 without tones are not in the test.
- The keys for 注音 are estimated from the words of McBopomofo. A few readings can be wrong. This has the same effect on all lengths.
- The word frequencies of 國教院 in the model come from a larger collection of texts. This collection can contain some of the news. The test cannot exclude it.
- The side checks have only 12,132 characters. They find small differences less often than the main test.

## 6. How to repeat the test

`scripts/measure_smart_buffer.py` does all steps. `--help` shows its options. All files go to `build/smart-buffer`, which is not in git.

You need:

- Windows with Visual Studio (C++ tools for x64), Rust, and Python with `numpy`.
- The submodule `src/rust`.
- A virtual machine with Windows in VMPal, with its window open. The step `--texts` and the step `--check` use it.

**The client `scripts/smart_buffer_client.cpp` opens windows of DIME. It runs only in a virtual machine**, and it stops on other computers. The simulation has no window and can run on any PC.

1. Compile the simulation and the client, and copy the client to the virtual machine:

   ```powershell
   python -X utf8 scripts/measure_smart_buffer.py --build --vm NAME
   ```

2. Make the texts and the keys. `SOURCES` is a folder with two parts. `model-tests` has the downloads of `scripts/evaluate_model_sources.py`. `model-sources-not-used` has the text of the two PDF files of 《長路》 as `novels_1.txt` and `novels_2.txt`.

   ```powershell
   python -X utf8 scripts/measure_smart_buffer.py --texts SOURCES --vm NAME
   ```

   The public web pages can change. Then the sentences are not exactly the same as in this report. The table in section 4.1 has the revisions of the articles.

3. Calculate all lengths, for shifts that the application allows and refuses. `--run` uses the new rule of section 3, and `--run-old` uses the rule before the change:

   ```powershell
   python -X utf8 scripts/measure_smart_buffer.py --run --run-old
   ```

4. Compare the simulation with the real session, and measure the time of the keys. `--check-refused` does the same for an application that refuses the shift:

   ```powershell
   python -X utf8 scripts/measure_smart_buffer.py --check --vm NAME --characters 60 --rounds 2
   python -X utf8 scripts/measure_smart_buffer.py --check-refused --vm NAME --characters 60 --rounds 1
   ```

5. Calculate the tables of this report:

   ```powershell
   python -X utf8 scripts/measure_smart_buffer.py --report
   ```

   The rows for the lengths 1 to 5 in Appendix A and the shortest lengths in section 5.2 come from the first test. The new rule and the new lime-core give other values at these short lengths. The values for the lengths 6 to 64 are the same.

`--model` selects another `lime.db` with the table `ngram`. Without it, the script uses `installer/lime.db`.

## Appendix A: Results for each length

"Other sentences" is the number of sentences with a text that is different from the text at 64. The application allows the shift. The tables have the results of the first test. After the change, the text is the same at all lengths from 6 to 64. The lengths 1 to 5 give fewer errors after the change. DIME has no such setting.

### A.1 大易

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

### A.2 大易 二碼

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

### A.3 倉頡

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

### A.4 行列 30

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

### A.5 注音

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

## Appendix B: Without smart selection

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

## Appendix C: How far back a later character changes the text

These numbers come from an unlimited buffer. A **good** change makes a character correct. A **bad** change makes a correct character wrong. A **neutral** change replaces one wrong character with another. Distance 1 is the character directly before the typed character.

| Method | Good | Bad | Neutral | Good at distance 1 | 2 | 3 | 4 or more | Length for 95% | 99% | All |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 大易 | 363 | 33 | 1 | 338 | 19 | 5 | 1 | 3 | 4 | 5 |
| 大易 二碼 | 5305 | 688 | 317 | 4657 | 512 | 122 | 14 | 3 | 4 | 6 |
| 倉頡 | 66 | 6 | 0 | 63 | 3 | 0 | 0 | 2 | 3 | 3 |
| 行列 30 | 440 | 46 | 4 | 406 | 26 | 8 | 0 | 3 | 4 | 4 |
| 注音 | 6389 | 950 | 497 | 5553 | 593 | 197 | 46 | 3 | 4 | 7 |

## Appendix D: Kinds of text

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

## Appendix E: Side checks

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
