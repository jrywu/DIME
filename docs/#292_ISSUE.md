# Issue #292: test SmartSelectionDatabase fails

Public issue: https://github.com/jrywu/DIME/issues/292. DIME 2. Test change only.

## Cause and fix

lime-core now opens the database with busy_timeout 0 and counts the wait itself. The test expects 0.

## Test

x64 Release in a test VM with this change: the test passed. Win32 and Debug run in the next nightly build.
