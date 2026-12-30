# #184 Repeated settings permission updates leak an ACL allocation

## Cause

When DIME reads its settings for the first time in a program, it can update the access rights of the settings folder. `CConfig::LoadConfig` creates one access control list for "Everyone" and then a second one for "ALL APPLICATION PACKAGES". The second call replaced the pointer to the first list, so the memory of the first list was not released until the program ended.

## Correction

`LoadConfig` keeps the pointer to the first list, creates the second list from it, and then releases the first list. The access rights do not change.

## Tests

No automated test counts these allocations.

## Open checks

- The settings folder has the same access rights before and after this change.
- Count the allocated and released lists in a virtual machine.
