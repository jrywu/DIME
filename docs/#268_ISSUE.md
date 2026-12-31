# Issue #268: the Debug tests of DIME 1.3 do not end

## Problem

The GitHub jobs `test (x64, Debug)` and `test (Win32, Debug)` did not end.
A person canceled them after about 1 hour 30 minutes.
The Release jobs passed.

In the logs of runs 52994366177 and 52994379822, the last result of a Debug job is `Issue171_StartupLoad_KeepsFileThatLacksValues`.
No output follows it until the cancel, about 83 minutes later.

## Cause

`CFile::SetupReadBuffer` in `src/File.cpp` wrote 1 byte past the end of a heap buffer when the file size was odd.

- The buffer held `(size - 2) / 2` characters. The division drops the last byte.
- `ReadFile` read `size - 2` bytes into that buffer.

The next test, `Issue171_StartupLoad_KeepsFileThatCannotBeRead`, writes a settings file of 23 bytes.
The buffer held 20 bytes and `ReadFile` wrote 21 bytes.

The Debug CRT puts guard bytes after each heap block.
`delete[]` checks them and reports `HEAP CORRUPTION DETECTED: after Normal block`.
By default, this report opens a message window that waits for a click.
Nobody can click on the GitHub runner.
The Release CRT has no guard bytes, so the Release tests passed.

The heap report is proven by a local Debug x64 run.
The message window as the wait point is an inference from the CRT default and the job logs. The window was not opened on purpose.

The Debug tests ended on `master` at `6beafa64` because no test before #171 read a file of odd size in this way.
This is an inference. The older tests were not checked one by one.

## Effect on users of the Release build

The fault is in product code.
It occurs when DIME reads a settings file or a table file that has an odd size.
Such a file is not UTF-16LE. An example is a `config.ini` that an editor saved as UTF-8 or ANSI.
The files that DIME writes are UTF-16LE and have an even size.

DIME then writes 1 byte past a buffer, in the process that loaded DIME or in `DIMESettings`.
In most cases the byte falls in unused space of the heap block, and nothing happens.
For some file sizes it can damage the heap, and the process can stop later.
This is an inference. No such stop was observed or reported for this issue.

## Change

### `src/File.cpp`

The buffer gets 1 more character when the file size is odd.
`ReadFile` and `IsTextUnicode` get the same bytes as before.
Windows rejects each odd length as Unicode text, so DIME accepts and rejects the same files as before.

### `src/tests/TestProfile.cpp`

This change applies to the Debug test build only.
The module initializer sends the reports of the Debug CRT to the test.

| Failed check | Result |
|---|---|
| Heap check, `_ASSERT`, `_ASSERTE` and other `_CrtDbgReport` errors | The test fails with the message. |
| The same checks inside a destructor or on another thread | The message goes to stderr and the test process ends. |
| `assert()` and `abort()` | The message goes to stderr and the test process ends. |

No case opens a message window of the CRT.
The module cleanup removes the report hooks.

Only the heap check was exercised. The other rows follow from the code.

After a failed check, the test skips the rest of its code.
Later tests can then fail too.
In the run before the correction, `Issue171_FirstStart_MakesTheFile` failed although it writes no file of odd size.
The likely reason is that an earlier test left its settings file open.

## Tests

Only the `Issue171` tests of `src/tests/ConfigTest.cpp` ran. No test was added, skipped or changed.
The test process had a time limit of 2 minutes.

| Source | Build | Result |
|---|---|---|
| Test hook only, `File.cpp` not corrected | Debug x64 | 1 passed, 4 failed with `HEAP CORRUPTION DETECTED`, no wait |
| Final | Debug x64 | 5 passed |
| Final | Debug Win32 | 5 passed |

The tests are:

- `Issue171_StartupLoad_KeepsFileThatLacksValues`
- `Issue171_StartupLoad_KeepsFileThatCannotBeRead`
- `Issue171_SettingsStart_WritesNothing`
- `Issue171_SaveAfterFailedRead_KeepsTheFile`
- `Issue171_FirstStart_MakesTheFile`

Not proven:

- The complete Debug test suite ends. Tests after `Issue171` did not run in Debug.
- `DIME.dll` and `DIMESettings` compile with the change. Only the `DIMETests` project was built.

Still needed: one GitHub test run with the two Debug jobs.
A failed Debug check in another test now shows as a test failure, or ends the test process, with its message.

## Release branches

- `master` (DIME 1.3): this change.
- `jrywu/dime-2.0` (read at `9b5d177`, not changed):
  - `src/File.cpp` has the same fault in `CFile::SetupReadBuffer`. It needs the same correction.
  - The branch has no `src/tests/TestProfile.cpp` and no test module initializer. It needs one place that installs the same report hooks.
  - The branch has no `Issue171` tests. A test there must read a file of odd size in a Debug build to check the correction.
