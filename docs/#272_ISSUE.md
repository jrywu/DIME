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

The GitHub build 53051407465 built the complete installer from this change: Win32, x64, ARM64EC, ARM64 and `DIMESettings`.

Not proven:

- The behavior in an installed DIME.
- The zero in the buffer for the case with no memory for the smaller phonetic copy.

## DIME 2.0

The correction is the same as for DIME 1.3.
DIME 2.0 has one more function in `src/File.cpp` that makes the buffer.

| Place that makes `_pReadBuffer` | Change |
|---|---|
| `CTableTextFile::SetupReadBuffer`, copy without the `[Text]` section | One more `WCHAR`, set to zero. |
| `CTableTextFile::SetupReadBuffer`, buffer not replaced | None. The buffer from `CFile::SetupReadBuffer` ends with zero. |

The table in "Change" also applies to DIME 2.0. The next part gives the rows for `PhoneticPunctuation` in DIME 2.0.

### Buffers outside `src/File.cpp`

DIME 2.0 makes more buffers in other files.

| Place that makes `_pReadBuffer` | File | Change |
|---|---|---|
| `CFallbackFile::SetupReadBuffer`, UTF-8 text | `src/SetupCompositionProcesseorEngine.cpp` | One more `WCHAR`, set to zero. |
| `SuppliedFile` constructor | `src/TableDictionaryEngine.cpp` | One more `WCHAR`, set to zero. |
| `PhoneticPunctuation::read`, text from the database | `src/PhoneticPunctuation.h` | One more `WCHAR`, set to zero. |
| `PhoneticPunctuation`, UTF-8 file | `src/PhoneticPunctuation.h` | None. The buffer already ends with zero. |

The reported size does not change.

### Tests

`FileIO_FilteredBuffers_HaveZeroAfterText` also covers `CTableTextFile` with the mappings removed.
It covers a shorter copy and a text that has only the `[Text]` section.

Only the class `FileIOTest` ran. Its tests write only to the temporary folder.

No test reads the buffers outside `src/File.cpp`.
`CFallbackFile` is a class inside `src/SetupCompositionProcesseorEngine.cpp`, so a test cannot make it.
The functions that use it read `%APPDATA%\DIME` of the signed-in user.
A test would have to write there, and that can damage the files of the user.

| Source | Build | Result |
|---|---|---|
| `File.cpp` not corrected | Debug x64 | 14 passed, 2 failed (both zero tests) |
| Final | Debug x64 | 16 passed |
| Final | Release x64 | 16 passed |

The `CTableTextFile` checks are after the first failed assertion in the run without the correction.
That run does not show that they fail.

Not proven:

- `DIME.dll` and `DIMESettings` of DIME 2.0 compile with the change. Only `DIMETests` was built.
- The zero in the three buffers outside `src/File.cpp`.
- Win32, ARM64 and ARM64EC builds of DIME 2.0.
- The behavior in an installed DIME 2.0.
- The zero in the buffer for the cases with no memory for a smaller copy.

VM check that is still necessary:

1. Install a DIME 2.0 build in a test VM.
2. Put a number at the end of a settings file, with no line end. Check that DIME and the settings program read the correct value.
3. Type with a phonetic table, a Big5 table and a Windows TTS table. Check that the candidates and their order do not change.

## Release branches

- `master` (DIME 1.3): merged as 9ef0c20.
- `jrywu/dime-2.0`: this change and the part "DIME 2.0".
