# #167 Custom dictionary import can drop an accepted row with leading whitespace

## Reproduction

Add the row `␠␠a<Tab>中` (two spaces before the code) to 自建詞庫 in the settings and save. The settings accept the row. Type `a`. DIME does not find 中.

## Cause

The check of the rows ignores spaces before the code. The conversion to the CIN file did not remove them, so the table had another code than the one that was checked.

## Correction

Custom-table parsing trims accepted key whitespace before it writes the CIN row.

## Tests

The x64 Release DIMETests build passed. ParseCIN_CustomTableMode_TrimsAcceptedLeadingWhitespace passed.

## Open checks

- The new test without the correction.
- Import and typing in a virtual machine.
