# Issue #291: test LateLearningIsKeptDuringALongWrite fails

Public issue: https://github.com/jrywu/DIME/issues/291. DIME 2. Test change only.

## Cause and fix

The C++ core does not use generations and returns 0. The test queued the words with generation 4, so they were dropped as outdated. It now uses 0 for the C++ core.

## Test

x64 Release in a test VM with this change: the test passed. Win32 and Debug run in the next nightly build.
