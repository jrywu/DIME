# 聯想字: the next words

After a commit, DIME lists the texts that can follow. The user can pick one with Shift and a digit, or with the mouse. The arrow keys work only after a click on the arrow of the list has expanded it. 聯想預選 uses the same list to highlight a candidate. lime-core has the content, the order and the rules of the learning. DIME has no own list and no own learning code.

## Where the parts are

| Part | Place |
|---|---|
| Order | `src/rust/src/next/weighed.rs` |
| Learning | `src/rust/src/uses.rs` |
| Interface | `lime_model_next` and `lime_model_next_picked` in `src/rust/include/model.h` |
| State of one input field | `Smart::NextWords` in `src/NextWords.h` |
| List and commits, also of an emoji | `CDIME::_HandleCandidateWorker` and `CDIME::_HandlePhraseFinalize` in `src/CandidateHandler.cpp` |
| 聯想預選 | `CDIME::_Preselect` in `src/KeyHandler.cpp` |

## Which mode uses what

| 重碼選字方式 | 提示聯想字詞 | List | Highlight | Learning |
|---|---|---|---|---|
| 手動選字 | on | yes | first candidate | yes |
| 手動選字 | off | no | first candidate | no |
| 聯想預選 | on | yes | best candidate of the first page | yes |
| 聯想預選 | off | no | best candidate of the first page | yes |
| 智慧選字, 大易二碼模式 | hidden | no | their own rules | their own rules |

The candidates of an input method always keep the order of the table. 聯想預選 only moves the highlight.

## Order of the list

DIME gives up to eight characters before the insertion point. Each text gets one value from the language model. The uses then move this value, from the shortest end of the text to the longest:

`value = (uses - 0.75 + rest x value) / (all uses after this end + 50)`, with `rest = 50 + 0.75 x number of used texts`

- The model decides while there are few uses. One accident has little weight.
- A text moves up step by step.
- The score is the only rule. The program has no list of words that it hides. A pair that the supplied model does not have is learned and shown as each other pair.
- Only a pair or a phrase that the user deleted in LIME stays away.

The list has all texts that can follow, and each row of the own list. DIME calls `lime_model_next` with the limit 0, so one answer has all texts. For example, 5,023 texts can follow 的. A text that the user deleted in LIME stays away.

聯想預選 compares the candidates of the first page with all these texts.

A line break in a text shows as ⏎ in the list (`CandidateDisplayText` in `src/BaseStructure.h`). DIME commits the text as it is. The window measures only the first 1,024 characters of a text, because the list has no place for more. The commit always has the complete text.

## Learning

| Action | Row in `ngram` |
|---|---|
| The user types 好 after 我們 | context `@>們` and context `@>我們`, word 好, one use each |
| The user types OK from an own table after 天氣, or picks an emoji after it | context `@>氣` and context `@>天氣`, word OK or the emoji, one use each |
| The user types 店 after OK, 3C or an emoji | context `@>OK`, `@>3C` or `@>` and the emoji, word 店, one use |
| The user picks a word that follows, for example 大學 after 台灣 | context 台灣, word 大學, one use |
| The user picks the rest of a word, for example 民國 after 中華 | no context, word 中華民國, one use |
| The user picks the first text of the list | nothing, because it is already the best |

- 智慧選字 takes a used pair as a strong correction, and typed text is no correction. So typed pairs have their own context `@>`, and 智慧選字 does not read it.
- Each text that DIME sends from a list counts, for example OK, 3C, 1234 or an emoji. The list then shows it. DIME gives these texts to lime-core with `kind` 0.
- A text of punctuation and spaces only does not count. It starts and ends no pair. A sign such as %, ° or ※ is no punctuation, so it counts.
- A text can have each length, each sign at its start, and line breaks. lime-core writes `@>` before a text that starts with a reserved sign, for example `@>@home` (`docs/DESIGN_NEXT_WORD_ANY_TEXT.md` in lime-core).
- The file cannot keep some texts: a text with a NUL, with half of a surrogate pair, or with U+FFFE or U+FFFF, and a text that starts with U+FEFF. DIME sends such a text to the application and does not give it to lime-core (`Remember` in `src/NextWords.cpp`).
- A text that the user typed letter by letter, for example in the English mode, does not count. DIME does not send it, so DIME cannot see if it is a name or a password.
- After a text without a Chinese character at its end, the first text of the pair is the complete last commit. DIME gives its number of characters (`NextWords::Context::last`). If DIME did not send the text directly before the insertion point, this number is 0 and the pair does not count.
- DIME learns nothing and reads no text before the insertion point if the application answers the question about the input scope with an error. The user can still type. An application without input scopes is a usual field. Windows gives `E_FAIL` for such an application (`ITfReadOnlyProperty::GetValue`), and it gives the same answer if the text store of the application reports an error. DIME cannot see the difference, so both are usual fields.
- With 繁簡轉換, DIME learns and searches with the text in 繁體, and the application gets 简体.
- The write is in the background, as for 智慧選字.
- DIME writes nothing in a password field, in a private window of a browser, in secure mode and in an app container.
- An application that does not give the text before the insertion point has fewer typed pairs. Then DIME uses its last commits, if the insertion point did not move (only with 聯想預選). A pick always counts.

The rows are in `%APPDATA%\DIME\Private\lime.db`. A backup contains them. LIME reads the same rows.

## The own list of the user

`%APPDATA%\DIME\Phrase.cin` stays where it is. DIME gives its rows to lime-core in each call, so nothing is converted or stored.

- A row that the model knows keeps the better one of two values: the value of the model and the value of the fifth text of the model.
- A row that the model does not know gets the value of the fifth text of the model.
- Rows with the same value have the order of the file. They come before the text of the model with this value.
- The uses move an own row as each other text.

## Without a database

If DIME cannot read lime.db, it shows `Phrase.cin`, or the list of Windows, as version 1.3. It learns nothing then. A build with the old C++ engine always does this.

## Measurements

`scripts/simulate_next_word_learning.py` simulates a user. It uses public speeches, and each speaker is one user. The numbers are the places in percent where the next text is the first, in the first five and in the first ten. 2,000 characters are one day. The settings come from other texts than these.

| User | Time | Without learning | Weighed order |
|---|---|---|---|
| 1 | 1 month | 26.3 / 44.5 / 52.7 | 32.5 / 54.3 / 61.3 |
| 1 | 3 months | 26.8 / 45.9 / 52.8 | 35.2 / 56.7 / 64.5 |
| 1 | 6 months | 26.6 / 44.1 / 51.6 | 36.7 / 57.3 / 65.8 |
| 2 | 1 month | 23.5 / 42.3 / 51.9 | 29.3 / 51.2 / 58.6 |
| 2 | 3 months | 23.7 / 38.4 / 48.3 | 31.5 / 50.2 / 59.7 |
| 2 | 6 months | 24.9 / 41.8 / 50.0 | 32.5 / 51.4 / 60.0 |
| 3 | 1 month | 22.5 / 41.9 / 49.7 | 29.5 / 49.7 / 57.1 |
| 3 | 3 months | 22.3 / 41.6 / 51.0 | 28.1 / 48.4 / 57.9 |
| 3 | 6 months | 24.0 / 41.7 / 49.3 | 31.0 / 52.3 / 60.7 |
| 4 | 1 month | 25.1 / 43.8 / 52.3 | 32.3 / 53.5 / 61.5 |
| 4 | 3 months | 24.9 / 43.1 / 52.3 | 32.1 / 54.4 / 64.3 |
| 4 | 6 months | 26.6 / 45.8 / 53.3 | 37.7 / 58.9 / 68.0 |

- Texts of other people on other subjects do not get worse: 22.4 / 44.6 / 53.6 without learning, 24.0 / 45.5 / 55.1 with it.
- One typing accident is the first text in at most 1.0 % of the cases, and in the first ten in at most 6.2 %. After one correct use it is the first text in at most 0.2 %.
- An own list with 4,748 rows: of the rows that the user wants and that the model does not know, 40 % are in the first ten after one month. Without this rule it is 24 %. The other texts lose at most 0.3 points.
- The file grows by about 1 MB in one month, 2.1 to 2.6 MB in three months and 3.6 to 4.5 MB in six months. The supplied file has 40.3 MB.
