# Issue #161: Full-code auto-commit for custom input methods

## Reproduction

1. Load a custom CIN input method with a known maximum code length.
2. Enable full-code auto-commit.
3. Enter a complete code.
4. Confirm that the input method commits the matching candidate.

## Cause

The settings and candidate flow did not support auto-commit at the maximum code length defined by a custom table.

## Correction

The change adds a setting for generic custom input methods. It reads the maximum code length from the table and uses that value for auto-commit.

## Tests

The x64 Release test assembly built. Ten tests with the `Issue161` name prefix passed. The Win32 Release Settings project built.

## Open checks

A clear virtual machine check remains open for the Settings control and full-code behavior with a custom table.
