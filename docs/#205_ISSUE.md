# #205 a release stops without a signature

## Reproduction

Start the release workflow without the variables for code signing.

## Cause

The workflow had a path for unsigned files.

## Correction

The path for unsigned files is removed. `scripts/check_release_settings.sh` makes the check before the build. The two test modes for signing still work.

## Tests

The complete DIME 2.0 branch with this change passed 537 tests without windows. This change was not built alone.

`scripts/test_release_settings.py` checks the script with missing and complete settings.

## Open checks

1. Run the workflow one time in a test mode after code signing is set up.
