# Issue #288: test LearningMovesNoEntryOfASmartList fails

Public issue: https://github.com/jrywu/DIME/issues/288. DIME 2. Test change only.

## Cause and fix

Since the weak learning rule for one corrected character, a rare 二碼 character of one code does not become the default after 20 picks. The test no longer expects that for this case. All order checks stay: learning moves no table entry.

## Test

x64 Release in a test VM with this change: the test passed. Win32 and Debug run in the next nightly build.
