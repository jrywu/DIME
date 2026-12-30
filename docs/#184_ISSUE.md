# #184 Repeated settings permission updates leak an ACL allocation

## Cause

When DIME reads its settings for the first time in a program, it can update the access rights of the settings folder. `CConfig::LoadConfig` creates one access control list for "Everyone" and then a second one for "ALL APPLICATION PACKAGES". The second call replaced the pointer to the first list, so the memory of the first list was not released until the program ended.

## Correction

`LoadConfig` keeps the pointer to the first list, creates the second list from it, and then releases the first list. The access rights do not change.

## Tests

No automated test counts these allocations.

## Checks in a virtual machine

30 Dec 2026, with a private test build of master `af2526b` and ten open corrections, this one included.

- On master, one of the two access control lists was not released.
- With this change, both lists are released, and the access rights of the settings folder are the same as on master.

| Tested file | SHA-256 |
| --- | --- |
| DIME.dll x64 | `87430b67e510b1f31f7ad6d9566b82d7857241fe27c6a9d2c3a8717a6c0f90ea` |
