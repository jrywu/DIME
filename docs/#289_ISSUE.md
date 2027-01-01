# Issue #289: test ArrayTablesKeepTheirOwnSelections fails

Public issue: https://github.com/jrywu/DIME/issues/289. DIME 2. Test change only.

## Cause and fix

lime-core now writes the key of one corrected character with the table prefix twice. The test expects the new key.

## Test

x64 Release in a test VM with this change: the test passed. Win32 and Debug run in the next nightly build.
