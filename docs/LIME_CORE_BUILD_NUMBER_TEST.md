# lime-core version 0.9.&lt;commit number&gt;: build changes and tests

The rules are in `src/rust/docs/BUILD_NUMBER.md`.

## Changes

- `src/LimeBuildHeader.targets` writes `src/rust/include/lime_build.h`. It prints the version and the commit. It runs in each build.
- The program of each run has its own folder in `%TEMP%`. Parallel builds do not use the same program file.
- `src/RustStore.props` runs this target before the rustc compile and the C++ compile. `lime_build.h` is an input of the compile.
- `src/RustBackup.props` runs this target, and then starts Cargo in each build. Cargo finds the changes itself.
- `scripts/Write-LimeBuildHeader.ps1` and `scripts/lime_build_header.py` write the header for the scripts that use rustc. A copy of an earlier lime-core without `.git` gets its commit number from the submodule.
- `.github/workflows/DIME_tests.yml` fetches the full history in the jobs that check out the submodule. `build_dime2.yml` and `new_release.yml` did that already. `build_installer.yml` has no change.

A source copy without `.git` needs the environment variable `LIME_CORE_BUILD`.

## Start-up check

`src/LimeCore.h` compares `lime_core_version()` with `LIME_CORE_VERSION` one time, before the first call of the library. If the numbers differ, DIME writes one debug log line with both numbers. The line shows only in a build with `DEBUG_PRINT`.

lime-core is a static library, so DIME has no load step. Each first use asks the check. With different numbers:

| Function | Result |
| --- | --- |
| User database (`RustModel.h`) and its upgrade | Not opened, not upgraded |
| Emoji | No emoji |
| Simplified Chinese | DIME uses `TCSC.cin` |
| 智慧選字 | Off. The saved setting does not change. |
| 大易二碼 | Off |
| Backup and restore in DIMESettings | Reports a failure |

## Tests and results

lime-core commit: 8c9313d6. Version: 0.9.560.

| Test | Result |
| --- | --- |
| Release x64 build of `DIME.dll` | Passed. The log shows the version and the commit. |
| Release Win32 build of `DIMESettings` | Passed. The log shows the version and the commit. |
| Release Win32, ARM64, and ARM64EC builds of `DIME.dll` | Passed |
| Test project with the two `.props` files: no header | Passed. The header was written. |
| Same project: second build without a change | Passed. The number stayed the same, and the libraries were not built again. |
| Same project: header deleted | Passed. The header was written again. |
| Same project: new empty commit in a temporary clone | Passed. The header and the library changed from 900560 to 900561. |
| `cargo test version::` | Passed (1 test) |
| Release x64 build of `DIME.dll` and `DIMETests.dll`, and Release Win32 build of `DIMESettings`, with the start-up check | Passed |
| Console program linked to the built x64 library: equal numbers | Passed. The library is usable. |
| Same program with a forced header number of 1 | Passed. One log line has both numbers, and 智慧選字 is off. |
| Both script helpers | Passed. Without Git and without a number, the helper stops with the reason. |

The new test `LimeCoreVersionTest` in `src/tests/StringTest.cpp` compares the two numbers. It was built but did not run: `DIMETests` opens windows. The full test suite and the window tests did not run. The build with `DimeRustSession=false` did not run. The Win32, ARM64, and ARM64EC builds of `DIME.dll` did not run again after the start-up check. The GitHub workflows did not run. The changed comparison scripts did not run as a whole.
