# #218 The installer cannot be built from 1 January 2027 on

## Reproduction

Build the installer on 2027-01-01 or later. The build of the bundle stops, because a part of the version is too large.

## Cause

`src/buildInfo.cmd` made the last part of the version from the last digit of the year, the month and the day. On 2027-01-01 the value is 70101. The maximum is 65535.

## Correction

The last part is now the year and the day of the year, for example 27001 for 2027-01-01. This format is good until the end of 2065. A date that is not valid stops the build.

The new number can be smaller than the one of an earlier build, for example 26365 after 61221. The third part is the number of commits and becomes larger, so an upgrade still sees a later version.

## Tests

`scripts/test_build_version.ps1` passed with dates from 2026 to 2065, with three dates that must stop the build, and with the released version 1.3.644.60508.

## Checks in a virtual machine

31 Dec 2026, Windows 11 x64, with a private test build of master `af2526b` and twenty corrections, this one included.

- The complete installer builds with the date 2027-01-01 as version 1.3.755.27001.
- An upgrade from an earlier 1.3 test build and from 1.3.644 returns 0 without a restart.

| Tested file | SHA-256 |
| --- | --- |
| DIME-64bit.msi | `7dd4ba02791b93739e1e7393f4d13840c9587aa4b39c2bf065d0cc1fa7d5c2ad` |
| DIME-Universal.exe, bundle | `5047512cd1d12d329549ee0eea19b17a1a2f69557e7bceb0964b6491a9bd8b0a` |
