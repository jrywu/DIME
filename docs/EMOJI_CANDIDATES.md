# Emoji in the candidate list

The Rust build (`DimeRustSession=true`, macro `DIME_EMOJI`) can show emoji after the words of the candidate list. `lime.db` has the data, and lime-core has the search (`include/lime_emoji.h`). The C++ build has no emoji.

[EMOJI_HAN_PLAN.md](EMOJI_HAN_PLAN.md) has the open questions for the owner. This document describes the present code.

## Setting

- The switch is 「候選字包含表情符號」 in the group 「輸入設定」 of each input method. The key in the config file is `EmojiCandidate`. The default is 0.
- `CConfig::ShowsEmoji()` gives the result for the present input method. It is false in the C++ build. The character set has no effect.
- The settings page hides the switch in the C++ build.

## Which emoji

| Point | Rule |
|---|---|
| Word of the search | The first candidate. In 智慧選字, the word at the insertion point that the text shows. In 二碼模式, the word of the last code. |
| Text of the search | Always the 繁體 text, also if DIME sends 簡體 text |
| Order | First the emoji of the whole word, then those of its first character. Each group has the supplied order. A use does not move an emoji. |
| Number | At most 8 |
| Place | After all words. The selection keys of the words do not change. |
| Rules of the keys | They use the number of words (`_GetWordCount`). With 「以空白鍵換頁」, Space changes the page only if the words need more than one page. |
| Live list (打字時同步組字) | Only if the first candidate has exactly the typed code |
| No emoji | A list of symbols, a code with a wildcard, an association list, a password field, and the mode for games (an application without a text store) |
| One candidate | DIME sends it directly, as before. There is no list, so there are no emoji. |

`Emoji::CanDraw` removes only an emoji with a missing glyph, because it would be an empty box. An older Windows has fewer emoji.

Windows draws the flag of a country as two letters, and it draws the parts of a sequence that the font does not join next to each other. The list shows these emoji, because the application can draw them as one picture.

## Pick

- **手動選字, 聯想預選:** DIME sends the emoji and ends the composition, with the same steps as for a word. The emoji counts for 聯想字: after the text before it, and before the next word. The list of the next words follows if the user has taught a text after this emoji. See [NEXT_WORDS.md](NEXT_WORDS.md).
- **智慧選字, 二碼模式:** the emoji replaces the word in the text. It is one unit: one press of Backspace deletes it, and one press of an arrow key moves over it. It ends the context, as punctuation does. DIME learns no word that contains it.
- **二碼模式 with 即時選字:** the selection keys are also the mark keys. They select only words, and the next key gives its mark. The numeric keypad and the mouse select an emoji. The label of an emoji is the digit of the keypad. In the list that Down opens, the selection keys select all items.

## Use count

DIME counts a use when the application gets the emoji. lime-core stores it in the table `emoji_user` of `lime.db`. The table has the emoji, the number of uses, and the time. It has no word and no context. The pairs of 聯想字 are in the table `ngram`. DIME does not read these rows. LIME sorts by them after the restore of a backup of DIME.

DIME counts no use in these cases:

- The field is a password field or a private window, or DIME cannot read its input scopes. The rule is the same as for the learning of words.
- The process runs in an app container. It cannot write `lime.db`.
- The application ends the composition itself. DIME also learns no word then.

## Data

- The table `emoji_data` of the installed `lime.db` has 1,914 emoji of Unicode 17.0 with their names and tags. `emoji_fts` has the search index of SQLite for the same rows. lime-core does not use this index, but `PRAGMA integrity_check` compares it with the rows. LIME 6 searches with it.
- `scripts/add_input_tables.py` writes the rows from `src/rust/txt/emoji_rows.txt`. Its option `--check` compares them.
- `lime_model_emoji_open` makes the search words from the rows. A test of lime-core compares the result with `emoji.bin`, the data file for a program without `lime.db`. All rows, words, and places are the same.
- DIME reads only the installed file. Its rows always belong to the installed version. The personal `lime.db` of an earlier version has no rows, and DIME does not add them.
- The two tables make `lime.db` 0.55 MB larger. `DIME.dll` does not contain the data.
- DIME closes the file after the read. If the file cannot open, the list has no emoji, and DIME tries again after 60 seconds.

## Threads

- `Emoji::Prepare` starts at the beginning of a composition when the setting is on. A thread of the thread pool opens the data and checks all emoji with the font. The font check takes most of the time. It took 3 ms to 200 ms on the development PC.
- Until this work is complete, `Emoji::Find` returns no emoji. The keys do not wait.
- One session serves the whole process. It keeps its data in memory (281 KB), and only in a process that uses the setting.
- After the first list, a search takes about 0.003 ms (median in the test VM, maximum 0.04 ms).

## Drawing

- `Emoji::Font` selects `Segoe UI Emoji` in the size of the candidate font. The font of the user can lack an emoji. The check and the picture use the same font.
- The emoji have the baseline and the color of the words, also in the selected item and in the dark theme.
- The vertical window becomes wider if an emoji needs more space. The horizontal window measures each item with its own font.
- DIME draws the emoji in one color. Color needs Direct2D and is later work.

## Tests

`DayiTwoCodeTest.cpp` has the tests with the name `Emoji…`. They run in the VM only. `EmojiPictures` paints the vertical and the horizontal window in both themes and in two font sizes. It saves the pictures if `DIME_TEST_PICTURE_DIR` has a folder.

## Notice

The data comes from Unicode and emojibase. DIME installs [Emoji-LICENSE.txt](../installer/Emoji-LICENSE.txt) with the notice and both license texts.
