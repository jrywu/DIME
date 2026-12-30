# #141 Candidate window position when the text position cannot be read

## Reproduction

The report is about Oracle SQL Developer. It describes a crash with DIME 1.3.644 and, later, a candidate window that does not appear or appears in the bottom-right corner.

For this correction:

1. Type in an application that does not return the position of the text when the candidate list opens.

The candidate window stays where DIME created it, away from the cursor.

## Cause

`_StartCandidateList` moved the window only when the text position could be read.

## Correction

When the position cannot be read, DIME now moves the window to the last position that it saved.

When DIME has no saved position, it uses an empty position. Where the window then appears is not determined.

## What this does not correct

This change does not explain the reported crash. It only selects a window position. The reporter wrote that a newer development version, without this change, did not crash.

It is not confirmed that this change corrects the candidate window in Oracle SQL Developer 4.2.

## Tests

x64 Release. `Issue141_StartCandidateUsesSavedExtentWhenCurrentExtentFails` opens no window. It failed without the correction and passed with it. The Win32 Release Settings project built.

## Open checks

On a virtual machine:

1. In Oracle SQL Developer 4.2, type and confirm that the candidate window appears near the cursor.
2. Repeat directly after the application starts, when no position is saved.
3. Confirm the position in Notepad and in an office application.
