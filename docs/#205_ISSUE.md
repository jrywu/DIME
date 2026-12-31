# #205 a release stops without a signature

## Reproduction

Start the release workflow without the variables for code signing.

## Cause

The workflow had a path for unsigned files.

## Correction

The path for unsigned files is removed. `scripts/check_release_settings.sh` makes the check before the build. The two test modes for signing still work.

## Tests

The complete DIME 2.0 branch with this change passed 537 tests without windows.

`scripts/test_release_settings.py` checks the script with missing and complete settings.

## Result

Merged into `jrywu/dime-2.0` as 12174e3f ([#210](https://github.com/jrywu/DIME/pull/210)). `scripts/test_release_settings.py` passed, 4 tests.

## Open checks

1. Run the workflow one time in a test mode after code signing is set up.
