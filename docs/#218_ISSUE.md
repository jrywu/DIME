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
