# #172 an interrupted rename keeps the committed data

## Reproduction

Stop the program during the rename of `Phrase.db`, after the log file has its new name. Then start DIME again.

## Cause

The log file has committed data that is not in the main file yet. After the stop, the two files had different names, and the next start could delete the log file.

## Correction

The log files move together with the database. After a stopped rename, DIME restores the matching names. It deletes a log file only if it is empty.

## Tests

The complete DIME 2.0 branch with this change passed 537 tests without windows. This change was not built alone.

`src/tests/LimeDbRenameTest.cpp` covers the interrupted steps.

## Open checks

1. Build this branch alone, and run its tests.
2. Upgrade a profile that has an old `Phrase.db`. The learned words are still there.
