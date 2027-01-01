# Issue #293: test SmartPhoneticRareReadings fails

Public issue: https://github.com/jrywu/DIME/issues/293. DIME 2. Test change only.

## Cause and fix

In 注音, one corrected character teaches the phrase with its neighbor, not the character alone. The test expects that.

## Test

x64 Release in a test VM with this change: the test passed. Win32 and Debug run in the next nightly build.
