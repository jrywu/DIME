# Issue 212: digit keys in an unfinished 注音 syllable

- Issue: https://github.com/jrywu/DIME/issues/212
- Target: DIME 1.3 (`master`)

## Steps

1. Select 注音 with the standard layout and 手動選字. Switch 打字時同步組字 on.
2. Press `1`. ㄅ appears, and the live list opens.
3. Press `8`.

DIME sent the eighth character of the list. It must type ㄚ.

## Correction

`IsPhoneticDigitOfUnfinishedSyllable` checks the input method, the keyboard layout and the tone. While the syllable has no tone, a digit key that is a 注音 key types its symbol.

- The arrow keys, Space and Enter choose from the live list as before.
- After a tone, and in an expanded candidate grid, the digit keys choose a character as before.
- In the 倚天 layout, `5` and `6` are no 注音 keys and choose a character.
- The number pad, Shift with a digit, and the other input methods do not change.

## Tests

- `Issue212_PhoneticDigitRoutingUsesActiveLayoutAndSyllableState` fails without the correction and passes with it. All 15 selected tests pass.
- DIME Release builds for x64 and Win32.
- The check in a virtual machine is open.
