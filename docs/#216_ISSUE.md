# Supply a common association table

DIME looks first for the user's Phrase.cin, then for the installed Phrase.cin. If the installed table is missing or unusable, DIME can use the Windows phrase table. When the source changes, DIME opens the selected new source and releases its old phrase table. Both MSI packages and NSIS include the common table and its license.

SetupDictionaryFile can run when DIME sets up a language profile, prepares reverse conversion, reloads settings, changes focus, or starts composition. A key can also trigger a settings reload. With a user table present, DIME does not read the installed table to validate it. Otherwise, the first check reads the installed file once per thread. Further checks read file attributes and repeat validation only if the path, size, creation time, or last write time changes.

## Build filters

These checks apply when the generator builds the file. DIME applies no such filter to user text or to a user-provided phrase table.

| What the generator leaves out | Count | Reason |
|---|---:|---|
| Rows with a prior context | 415,069 rows for 148,396 distinct words | A context-specific score depends on earlier text. The common table needs one base score per word to rank the suffixes for each initial character. |
| Words with one character | 6,026 words | After the initial character there is no suffix. A row without a suffix cannot supply an association. |
| Words whose initial character cannot be a key | 0 words | The generator uses a single UTF-16 code unit as the key. A supplementary initial needs two units. Spaces, percent signs, and number signs can be mistaken for a field or control line. |
| Rows the generator cannot write | 0 rows | Empty or malformed words, control characters such as tabs and line breaks, and invalid scores cannot give a valid data row or a stable rank. |
| Words with a base score below −5.5 | 164,852 words | The score cutoff removes low-ranked associations. The calibration limits wrong selections while it keeps more correct selections in each tested input method. |
| Duplicate words | 0 rows | If a word occurs more than once, the generator keeps its best score. Repeated rows would take candidate positions from other words. |

The result has 17,934 rows and takes 186,550 bytes. The license and attribution information are on the copyright page and in the license file supplied with the table.

## Association benchmark

The benchmark used 8,619 Han characters from 12 public Executive Yuan policy articles. It split whole articles into six for calibration and six for the final check. The Executive Yuan policy series is outside the model's source manifest. The split contains 4,399 Han characters for calibration and 4,220 for the final check. Adjacent Han characters in the same text span give 3,814 and 3,630 transitions, respectively.

The calibration compared no cutoff with −4.5, −5, −5.5, −6, −6.5, and −7. A cutoff had to match or exceed the Windows correct count for each input method, with no increase in the total wrong count across the three methods. The highest net correct count among those cutoffs selected −5.5. With no cutoff, the total wrong count rose from 117 to 425, so the simpler rule did not qualify. On the calibration set, the selected cutoff increased wrong DaYi matches from 1 to 4 and decreased total wrong matches from 117 to 81. The final check used the frozen cutoff.

For each next character, the simulation chooses the code with the fewest distinct candidates and breaks ties by code length and code order. It tests the first ten candidates for the first exact single-character suffix match. When it finds no match, it counts no highlight. The separate top-ten measure checks whether one of the first ten ranked association entries starts with the next character. These results describe a table simulation. It does not run TSF or the candidate window.

| Input method and list | Correct | Wrong | No highlight | Next character in the first ten |
|---|---:|---:|---:|---:|
| DaYi, Windows | 1,677 | 5 | 1,948 | 1,512 |
| DaYi, supplied | 1,778 | 3 | 1,849 | 1,628 |
| Array, Windows | 1,677 | 5 | 1,948 | 1,512 |
| Array, supplied | 1,779 | 5 | 1,846 | 1,628 |
| Zhuyin, Windows | 1,528 | 115 | 1,987 | 1,512 |
| Zhuyin, supplied | 1,635 | 71 | 1,924 | 1,628 |

Each row uses the same 3,630 transitions. Windows DaYi and Array have the same relevant association results for these measures. Zhuyin uses the Windows DaYi associations for the comparison.

### Calibration articles

- [Sports facilities](https://www.ey.gov.tw/Page/5A8A0CB5B41DA11E/50a546a5-8e30-4f22-b7bf-b97dd4dbd325)
- [Agricultural equipment](https://www.ey.gov.tw/Page/5A8A0CB5B41DA11E/5e0d6f49-033f-4269-98a2-e4453251d952)
- [Dementia care](https://www.ey.gov.tw/Page/5A8A0CB5B41DA11E/77d6d8cc-e9af-4cd4-8567-6f74402a274c)
- [Cultural content](https://www.ey.gov.tw/Page/5A8A0CB5B41DA11E/56e8574f-1bb1-4fd5-99a5-b962e498a291)
- [Rail and bus passes](https://www.ey.gov.tw/Page/5A8A0CB5B41DA11E/4833d078-65bb-4ed5-914a-ed524818817a)
- [Housing renovation](https://www.ey.gov.tw/Page/5A8A0CB5B41DA11E/2fcc4669-ac6d-43af-bbe5-d1359c21c4c8)

### Final check articles

- [Ocean radar](https://www.ey.gov.tw/Page/5A8A0CB5B41DA11E/e390c750-6a50-49bf-9b77-1d3818b71fcc)
- [Youth caregivers](https://www.ey.gov.tw/Page/5A8A0CB5B41DA11E/508672a2-a10f-490d-a0ae-d9fdfd3e740a)
- [School education](https://www.ey.gov.tw/Page/5A8A0CB5B41DA11E/ae453210-3923-4d44-8fea-8d340af1ffe1)
- [Commercial districts](https://www.ey.gov.tw/Page/5A8A0CB5B41DA11E/2ce3b272-4142-42cd-be9d-54af2e995e22)
- [Arts history](https://www.ey.gov.tw/Page/5A8A0CB5B41DA11E/9ebf71ea-7537-44a5-9f27-631613e12a48)
- [Rooftop solar power](https://www.ey.gov.tw/Page/5A8A0CB5B41DA11E/00d92110-3049-44ee-9382-6988a4b2436d)

## Check in a virtual machine

31 Dec 2026, Windows 11 x64, with a private test build of master and all fifteen open DIME 1.3 changes, this one included.

- The lists of 大易, 行列 and 注音 show the supplied phrases. After 台 come 灣, 北 and 中.
- An own `Phrase.cin` comes first and keeps its SHA-256. With a damaged supplied file, the list of Windows shows.
- 20 switches between the input methods with the list open: no crash.
- 聯想預選 works in 大易, 行列, 注音 and 自建.
- An upgrade from 1.3.730 returns 0 without a restart. `Phrase.db` in the program folder is gone, and the personal files are unchanged. Removal leaves no supplied file.
- The complete test assembly passed, 747 of 747.

Not checked, or a known limit:

- The order of some lists is new. The first word after 大 is now 家. It was 陸 in the list of Windows.
- ARM64 and 32-bit Windows.

| Tested file | SHA-256 |
| --- | --- |
| DIME-Universal.exe, bundle | `5c59f715cbd2177607ef785a914df0c57b35ca64e53c5a7050387a88338fe5ff` |
| DIME-64bit.msi | `a0171e664bc12c81bbb38cceee01994a1b34f7b6ab2f75b64f0ca6cd9c8a94f8` |
