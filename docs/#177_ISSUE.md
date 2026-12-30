# #177 Wildcard search keeps the order of the table

## Reproduction

1. Select 大易, 行列, 注音 or 自建.
2. Type a code that contains a wildcard. An example is `a*`. 注音 accepts only `?`.
3. Press Space.
4. Look at the candidate list.

DIME sorted the candidates by the character frequency in `TCFreq.cin`. A character from a later table row could move to the first position. The selection key of a character then differed from its place in the table.

## Cause

The wildcard path in `CCompositionProcessorEngine::GetCandidateList` gave the frequency table to the search. It then sorted the result by frequency.

## Correction

The wildcard path does not load or apply the frequency table. The candidates keep the order of the search result, which is the order of the table. Searches without a wildcard do not use the changed lines.

## Tests

x64 Release test build. Test `Issue177_WildcardSearch_KeepsTableOrder` loads a table with four rows and a frequency table with equal and different values. It calls `GetCandidateList` with `a*` and compares the order with the table.

| State | Result |
| --- | --- |
| Without the correction | Failed: the order differed from the table |
| With the correction | Passed |

## Checks in a virtual machine

30 Dec 2026, with a private test build of master `af2526b` and ten open corrections, this one included.

- On master, a 大易 search with `*` did not have the order of the table.
- With this change, a wildcard search in 大易, 行列, 注音 and 自建 has the order of the table.

| Tested file | SHA-256 |
| --- | --- |
| DIME.dll x64 | `87430b67e510b1f31f7ad6d9566b82d7857241fe27c6a9d2c3a8717a6c0f90ea` |
