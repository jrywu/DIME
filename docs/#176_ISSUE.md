# #176 emoji candidates stay when Windows uses another font

## Reproduction

Search for an emoji on a computer where Windows replaces the emoji font with another font.

## Cause

DIME asked the font if it can draw each emoji, and removed the others.

## Correction

DIME does not ask the font. All matching emoji stay in the list.

## Tests

The complete DIME 2.0 branch with this change passed 537 tests without windows.

`EmojiWithoutAGlyphStayInTheList` and `EmojiSearchAndFont` in `src/tests/DayiTwoCodeTest.cpp` cover this change.

## Result

Merged into `jrywu/dime-2.0` as fa53cb69 ([#209](https://github.com/jrywu/DIME/pull/209)). All 13 GitHub test jobs passed on b3c14f21.

## Open checks

1. Search for an emoji that the font cannot draw, in an application. It is in the list, and the application receives it.
