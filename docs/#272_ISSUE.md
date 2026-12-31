# Issue #272: a number at the end of a file is read past the end of the buffer

## Problem

DIME reads a settings file or a table file into a buffer that had no terminator.
It gives pointers into this buffer to `_wtoi`, `wcstol` and `wcstoul`.
A number can be the last text of the file, with no line end after it.
These functions then read past the end of the buffer.

The value can be wrong when the next memory holds a digit.
A read outside of valid memory can stop the program.
No such wrong value or stop was observed.

## Cause

`CFile::SetupReadBuffer` in `src/File.cpp` allocated only the characters of the text.
The other functions that make this buffer did the same.

## Change

Each read buffer now has one more `WCHAR` with the value zero after its text.
The reported file size does not include the zero.
DIME accepts and rejects the same files as before.
The format and the size of the cache file do not change.

| Place that makes `_pReadBuffer` | Change |
|---|---|
| `CFile::SetupReadBuffer` | One more `WCHAR`, set to zero. The extra `WCHAR` for an odd file size stays. A reload uses this function. |
| `CPhoneticFile::SetupReadBuffer`, smaller copy | One more `WCHAR`. The copy includes the zero. |
| `CPhoneticFile::SetupReadBuffer`, no memory for the copy | The zero follows the filtered text in the first buffer. |
| `CMemoryFile::SetupReadBuffer` | One more `WCHAR`, set to zero. |
| `CMemoryFile::TryLoadCache` | One more `WCHAR`, set to zero. |
| `PhoneticPunctuation` in `src/PhoneticPunctuation.h` | None. The buffer already ends with zero. |

`CMemoryFile::WriteCacheToDisk` writes `_fileSize` bytes, so the cache file holds no zero.

## Tests

`src/tests/FileIOTest.cpp` was not in `DIMETests.vcxproj`, so its tests did not run.
It is now in the project and in the filters file.
The older tests take the length of the text from the file size, as in DIME 2.0.
The test for a file of odd size comes from DIME 2.0.

New tests:

- `FileIO_ReadBuffer_HasZeroAfterText`
- `FileIO_FilteredBuffers_HaveZeroAfterText`: phonetic table, Big5 table, cache file
- `FileIO_NumberAtEndOfFile_HasCorrectValue`

Only the class `FileIOTest` ran. The test program uses a temporary user profile.

| Source | Build | Result |
|---|---|---|
| `File.cpp` not corrected | Debug x64 | 14 passed, 2 failed (both zero tests) |
| Final | Debug x64 | 16 passed |
| Final | Release x64 | 16 passed |

`FileIO_NumberAtEndOfFile_HasCorrectValue` also passes without the correction.
The value of the memory after the buffer decides the result, and a test cannot set that memory.
The two zero tests show the fault.

Not proven:

- `DIME.dll` and `DIMESettings` compile with the change. Only `DIMETests` was built.
- The behavior in an installed DIME.
- Win32, ARM64 and ARM64EC builds.
- The zero in the buffer for the case with no memory for the smaller phonetic copy.

## Release branches

- `master` (DIME 1.3): this change.
- `jrywu/dime-2.0`: the same correction follows later.
