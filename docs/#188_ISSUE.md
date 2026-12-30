# #188 Tests delete the settings files of the signed-in user

## Reproduction

Use DIME with your own settings. Run one test of `ConfigTest`. The files `ArrayConfig.ini`, `DayiConfig.ini`, `PhoneConfig.ini` and `GenericConfig.ini` in `%APPDATA%\DIME` are gone.

## Change

`TEST_MODULE_INITIALIZE` creates a private profile under the temporary folder. It creates `AppData\Roaming`, `AppData\Local`, and `Documents`. It sets `USERPROFILE`, `APPDATA`, and `LOCALAPPDATA` before test methods run.

`TestProfile.h` supplies one path helper for the test build. The test project force-includes this header in every compiled test translation unit. This also covers product source files that the test project compiles. The helper maps roaming, local, and personal folders to the private profile. It reads the environment variables for each call, so it does not use a cached shell path.

The test module checks all four shell-folder helper results before tests start. It fails before a test method if a result does not match the private profile. Module cleanup removes only the profile created by that process. Child processes inherit the three environment variables.

A small native probe started a fresh process with a stand-in profile. Native `SHGetFolderPathW` returned the stand-in roaming and local folders. A harmless test first showed that the test host had cached its earlier shell path before module initialization. It failed with `SHGetFolderPathW did not return the temporary roaming folder; no test ran.` The test build now uses the shared helper for its shell-folder calls.

## Test audit

- `src/tests/ConfigTest.cpp:24-68` builds and deletes configuration paths. `126-157` setup and cleanup delete `ArrayConfig.ini`, `DayiConfig.ini`, `PhoneConfig.ini`, and `GenericConfig.ini`. `787-788` and `2146-2148` also resolve configuration paths.
- `src/tests/CLIIntegrationTest.cpp:21-44` builds and deletes configuration paths. `463-498` accesses `GENERIC-CUSTOM.txt`. `813-846` builds DIME paths and moves backup files. `1136-1145` and `1193-1199` access custom table paths. The shared helper covers each test that calls these functions.
- `src/tests/CMemoryFileIntegrationTest.cpp:298`, `506`, `598`, `729`, and `815` resolve source tables and cache files under the roaming DIME folder.
- No test source directly references `HKCU` or calls a registry function. The test project also compiles product files that call shell folder APIs. The forced include maps those calls in the test build.
- No test class has a static profile path initializer. The profile path calls occur in test methods or in code that runs after module initialization.

## Evidence

- The baseline test passed once. It deleted all four marked roaming configuration files from the stand-in profile. It left the marked local `lime.db` file unchanged.
- The corrected single test passed once. All five stand-in markers kept the same names, sizes, UTC timestamps, and SHA-256 hashes.
- The corrected windowless test run passed 534 of 534 tests. All five stand-in markers stayed identical.
- The test module removed its temporary profile after each run.

## Checks in a virtual machine

30 Dec 2026, with a private test build of master `af2526b` and ten open corrections, this one included.

- All 731 tests ran, with the tests that open a window. 730 passed.
- The one failure was `Issue160_PassedKeysClosePhraseListInBothCallbacks`. The correction of #142, which was in the same test build, causes it. It is not a fault of this change.
- The four marked settings files and `lime.db` were identical after the run.

| Tested file | SHA-256 |
| --- | --- |
| DIMETests.dll x64 | `2dd14bdb50119f74b9a1c651f1e6764fce3255affbc343817a1921d984d4b2d5` |

## Branch compatibility

This patch does not apply unchanged to `origin/jrywu/dime-2.0`. That branch imports `DimeCore.props` and conditional `RustStore.props` before its test configuration groups. It also adds test project entries and changes `src/tests/ConfigTest.cpp`, `src/tests/CLIIntegrationTest.cpp`, and `src/tests/CMemoryFileIntegrationTest.cpp`. The patch hunk cannot apply at the base project insertion point. Port the test-profile setup into the branch-specific project.