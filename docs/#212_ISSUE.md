# Issue 212: digit keys in an unfinished 注音 syllable

- Issue: https://github.com/jrywu/DIME/issues/212
- Target: DIME 1.3 (`master`)

## Steps

1. Select 注音 with the standard layout and 手動選字. Switch 打字時同步組字 on.
2. Press `1`. ㄅ appears, and the live list opens.
3. Press `8`.

DIME sent the eighth character of the list. It must type ㄚ.

## Correction

`IsPhoneticDigitOfUnfinishedSyllable` checks the input method, the keyboard layout and the tone. While the syllable has no tone, a digit key that is a 注音 key can type its symbol.

- The arrow keys, Space and Enter choose from the live list as before.
- After a tone, and in an expanded candidate grid, the digit keys choose a character as before.
- After you move in the live list, the digit keys select candidates until the composition changes.
- In the 倚天 layout, `5` and `6` are no 注音 keys and choose a character.
- The number pad, Shift with a digit, and the other input methods do not change.

## Tests

- `Issue212_PhoneticDigitRoutingUsesActiveLayoutAndSyllableState` fails without the correction and passes with it. All 20 selected tests pass.
- For the first tone, press `s`, `u`, Space, then `2`. DIME must select the second candidate on the new page.
- DIME Release builds for x64 and Win32.
- Checked in a virtual machine on 31 December 2026 with the public DIME 1.3.841 and the two corrected `DIME.dll` files: both keyboard layouts, all tones, 手動選字, 聯想預選, a 32-bit program, and one word each in 大易, 行列 and 自建. All passed.
