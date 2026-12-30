# #176 emoji candidates stay when Windows uses another font

## Reproduction

Search for an emoji on a computer where Windows replaces the emoji font with another font.

## Cause

DIME asked the font if it can draw each emoji, and removed the others.

## Correction

DIME does not ask the font. All matching emoji stay in the list.

## Tests

The complete DIME 2.0 branch with this change passed 537 tests without windows. This change was not built alone.

`EmojiWithoutAGlyphStayInTheList` and `EmojiSearchAndFont` in `src/tests/DayiTwoCodeTest.cpp` cover this change.

## Open checks

1. Build this branch alone, and run its tests.
2. Search for an emoji that the font cannot draw. It is in the list, and the application receives it.
