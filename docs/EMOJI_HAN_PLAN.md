# Plan: emoji and 繁簡 through lime-core

## DIME 2.0

On 2026-12-25, the owner decided that DIME 2.0 includes this work and the order of the model for `*` and `?`. The branch is `jrywu/emoji-han-2.0`. The sections after this one describe the earlier work on `jrywu/dime-emoji`. These points are different in 2.0:

| Point | In 2.0 |
|---|---|
| lime-core | The branch `jrywu/emoji-han-for-dime-2.0`: the core of DIME 2.0 with only the parts for 繁簡, the emoji, and the scores of the characters. The learning does not change. |
| Fallback | `lime.db` and lime-core always come first. `TCFreq.cin` and `TCSC.cin` stay in the installer. DIME reads them only if it cannot use `lime.db` or lime-core. |
| `TCFreq.cin` | `scripts/build_tcfreq_table.py` makes it from the language model. It has the same scores as the function of lime-core, so the order is the same. |
| `TCSC.cin` | `scripts/build_tcsc_table.py` makes it from the table of lime-core. The result for each character is the same. |
| Own `TCFreq.cin` of a user | It stays in use, and it comes before the scores of `lime.db`. |
| Own `TCSC.cin` of a user | DIME reads it only in the fallback. |
| Questions 2 to 5 | The proposals below are in use. |

## State of the earlier work

State on 2026-12-25: steps 1, 2, and 3 are written. The emoji are in `lime.db`. All DIMETests pass in the VM: x64 and Win32 with lime-core, and the x64 C++ reference. The pictures of the two windows are correct at 100%. Next step: the installer build, then real keys, the settings page, and high DPI in the VM. [EMOJI_CANDIDATES.md](EMOJI_CANDIDATES.md) describes the emoji code. The open questions at the end still need the owner.

Branch: `jrywu/dime-emoji`, from `jrywu/dime-2.0` (`5f0fd08`). Nothing is pushed.

[TCSC_EMOJI_DIME_NEEDS.md](TCSC_EMOJI_DIME_NEEDS.md) has the state of DIME before this work. The rules of lime-core are in `docs/DESIGN_EMOJI.md`, `docs/DESIGN_HAN.md`, and `docs/DESIGN_FILTERS.md` of its branch `main`.

"Rust build" means a build with `DimeRustSession=true`. The installer contains this build. It is the default build of the project since DIME 2.0. "C++ build" means a build with `DimeRustSession=false`. It selects the old C++ engine for comparison tests and has no lime-core.

## Step 1: lime-core 0.6.1

| Work | Reason |
|---|---|
| Move `src/rust` from `81f733f` to the tag `v0.6.1` (`f51fc67`) | |
| `scripts/test_common_database.py` gives the number 3 to `build_related_base.py --into` | Each supplied table of pairs has a number since 0.4.0. The numbers 1 and 2 are in use. |
| The C++ core does not offer a phrase with the mark -2, and it does not read a row with an unknown mark | lime-core has this rule for whole words since 0.6.0. Without the change, the two cores give different candidates for the same database. |
| No change for a full buffer | `3728bbb` already follows the rule. lime-core now refuses the same cases, so the two checks agree. A test covers this. |
| The license text names the program too | Each build of lime-core contains the OpenCC table, and not only the file `TCSC.cin`. |

## Step 2: 繁簡 through lime-core

- **Rust build:** `GetSCFromTC` calls `lime_han_convert_utf16`. It reads no file. After an error, DIME sends the original text. The callers do not change.
- **C++ build:** it reads `TCSC.cin` as before, but it looks up complete characters. The file gets the 66 rows above U+FFFF. So both builds give the same text for each character.
- **Length:** a character above U+FFFF can become one of one unit. The callers use the length of the result.
- **Installer:** it no longer installs `TCSC.cin`. `OpenCC-LICENSE.txt` stays.
- **Own `TCSC.cin` of a user:** the Rust build does not read it. DIME does not change or delete the file. The backup still contains it. See question 1.

## Step 3: emoji

### Rules

| Point | Rule |
|---|---|
| Setting | `EmojiCandidate`, one switch for each input method, off at first. Each input method has its own config file and its own page, so this fits the present settings. The switch is in the group with the other options of the candidate list. |
| Text of the search | The first candidate. In 智慧選字, the word at the insertion point that the text shows. Always the 繁體 text. |
| Order | lime-core gives it: the emoji of the whole word, then those of the first character, and in each group the last used one first |
| Number | At most 8, as in LIME |
| Place | After all words. The selection keys of the words do not change. |
| No emoji | Letter flags, keycaps, and each emoji that the emoji font of this Windows does not have. Also no emoji with a Big5 filter, for a code with a wildcard, for symbols, and in the C++ build. |
| One candidate | DIME sends a single word directly, as before. The emoji do not count here. |
| Pick | DIME sends the emoji. It learns no word from it, and no association list follows. In 智慧選字, the emoji replaces the word in the text. It ends the context. |
| Use | Counted when the application gets the emoji. Not counted in a password field, in a private window, in an app container, or if DIME cannot read the field. |
| Drawing | One color. DIME draws an emoji with the font Segoe UI Emoji in the size of the candidate font. So the check of the font and the picture agree for each font of the user. |

### Parts

1. **lime-core:** `lime_model_emoji_use`, `lime_model_emoji_recent`, and `lime_model_emoji_open` in `model.h`. The branch `jrywu/emoji-in-lime-db` has them. It starts from `jrywu/one-engine-next`, so it has the version after 0.7.0.
2. **Data:** the table `emoji_data` of `lime.db`. `scripts/add_input_tables.py` writes its rows. The owner has the rule: one engine, one `lime.db`.
3. **Session:** one for each process. A thread of the thread pool opens it at the first code after the setting is on. Until it is ready, the list has no emoji. The keys never wait.
4. **Candidate list:** a mark on each emoji. The windows measure and draw an emoji with its own font. A long text is never cut inside a character.
5. **Setting:** config file, settings page, command line.

### Tests

- Without a window, on the PC: the tests of lime-core.
- In the VM `DIME-limedb-test` only: DIMETests for both builds, the pictures of the two windows (light, dark, 100% and 200%), the settings page, and real keys.

## Open questions for the owner

DIME uses the proposals. The owner answers the questions before the release of this version.

| No. | Question | Proposal |
|---:|---|---|
| 1 | What occurs with an own `TCSC.cin` of a user? DIME 2.0 reads a copy that is newer than the installed file. | DIME ignores it and keeps the file. Then all users get the same maintained table. The other way: DIME reads the own file first and asks lime-core for the other characters. |
| 2 | The place of the emoji. A 注音 syllable can have more than 50 characters, so the emoji are then on the last page. | After all words. The other way: the last place of the first page, but then one word moves to the next page. |
| 3 | Does the association list (聯想字詞) also show emoji? | No. It appears after each character, and DIME picks from it with Shift. |
| 4 | Is the switch for each input method, or one for all? | For each input method, as all other options |
| 5 | Is a new version of lime-core with the three functions acceptable? | Yes, they add functions and change nothing |
