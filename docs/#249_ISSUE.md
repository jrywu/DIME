# Issue #249 - The vertical candidate window is the default again

- **Repository:** jrywu/DIME
- **Area:** Candidate window layout default
- **Severity:** Medium (an upgrade changes the behavior that users have)
- **Release branches:** master (DIME 1.3) only. DIME 2.0 keeps the horizontal layout as its default.
- **Status:** The correction is made. The check in a virtual machine passed on 31 Dec 2026.

## Problem Statement

### Reproduction

1. Install a build that contains commit `dfdc07a` and does not contain this correction, for example the public 1.3.841 installer.
2. Type with a DIME input method.
3. The candidate window and the 聯想字 window use the horizontal layout.

An upgrade from a version without the `HorizontalCandidate` key also makes these windows horizontal.

### Expected behavior

- A new installation uses the vertical layout.
- A settings file without `HorizontalCandidate` gives the vertical layout.
- A saved `HorizontalCandidate = 1` or `0` stays as saved.
- The option 橫向排列候選字 stays in 外觀設定. It works for each input method.

## RC Analysis

Commit `dfdc07a` added the horizontal candidate window. It set `CConfig::_horizontalCandidate` to `TRUE` in the static initializer and in `SetIMEModeDefaults`.

`LoadConfig` calls `ResetAllDefaults`, and `ResetAllDefaults` calls `SetIMEModeDefaults`. A settings file without the key therefore received the horizontal layout.

The CLI document and the README also described horizontal as the default.

## Proposed Solution

The static initializer and `SetIMEModeDefaults` set `_horizontalCandidate` to `FALSE`.

The load path does not change:

- `LoadConfig` resets the defaults before it reads a file. A missing key stays vertical for each input method.
- The parser applies a saved `1` or `0`.
- Load does not rewrite the file and does not migrate the value.

A build with the horizontal default writes `HorizontalCandidate = 1` when it saves a settings file or creates a new one. Such a file stays horizontal. The user can turn off 橫向排列候選字 or press 還原預設值.

The public installer `installer/DIME-Universal.zip` of 1.3.841 (commit `3600be4`) has the horizontal default. A user of that installer can therefore have a saved `1`. No GitHub release tag contains `dfdc07a`.

## Regression Tests / Verification

| Test | What it checks |
|---|---|
| `HorizontalCandidate_DefaultAndPersistence` | Vertical default for each input method, a saved horizontal value, and the default reset. |
| `HorizontalCandidate_MissingKeyUsesVertical` | A file without the key, also after another input method with `HorizontalCandidate = 1`. Load does not write the key. |
| `HorizontalCandidate_SavedValueStays` | Saved `1` and `0` for each input method. |
| `Get_HorizontalCandidate_DefaultValue` | `--reset` and then `--get HorizontalCandidate` returns `0`. |

With the old default `TRUE`, the first, second, and fourth tests fail. `HorizontalCandidate_SavedValueStays` passes with both defaults, because a saved value does not depend on the default.

31 Dec 2026: x64 Release and Win32 Release build. All tests that open no window pass, 429 of 429 on each platform.

31 Dec 2026, in a virtual machine: the test classes that open windows or use TSF pass, 327 of 327 on x64 and on Win32. These classes are `CandidateWindowIntegrationTest`, `LanguageBarIntegrationTest`, `NotificationWindowIntegrationTest`, `SettingsDialogIntegrationTest`, `CustomTableValidationIntegrationTest`, `CustomTableValidationUnitTest`, `TSFCoreLogicIntegrationTest`, `TSFIntegrationTest`, `TSFIntegrationTest_Simple`, `UIPresenterIntegrationTest`, and `RichEditViewportTest`.

## Files Expected To Change

| File | Purpose |
|---|---|
| `src/Config.cpp` | Set the default of `_horizontalCandidate` to `FALSE`. |
| `src/tests/ConfigTest.cpp` | Check the default, a missing key, and saved values. |
| `src/tests/CLIIntegrationTest.cpp` | Check the CLI default. |
| `docs/DIME_CLI.md` | Show the default `0`. |
| `README.md` | Show the vertical layout first. Describe the horizontal layout as an option. |

### README pictures

`docs/NewSettings_Appearance.png` is a new picture of the 行列 page with the default: the option is off and the preview is vertical. `docs/CANDI_HORIZONTAL.png` and `docs/CANDI_HORIZONTAL_EXPANDED.png` show the horizontal option. They still match that option.

## Checks in a virtual machine

31 Dec 2026, Windows 11 x64, build of commit `022b689`.

The test used the public 1.3.644 installer, then the public 1.3.841 installer. Then the two `DIME.dll` files and `DIMESettings.exe` were replaced with the files of this build. No installer of this build was tested.

| Scenario | Result |
|---|---|
| No settings files, after a restart; type in 大易, 行列, 注音, and 自建 | Passed. The candidate window and the 聯想字 window are vertical. The new files contain `HorizontalCandidate = 0`. |
| Settings files written by 1.3.644, without `HorizontalCandidate` | Passed. The windows are vertical. The four files are byte-identical after typing. With 1.3.841 and the same files, the windows are horizontal. |
| Saved `HorizontalCandidate = 1` and `0` | Passed. `1` is horizontal and `0` is vertical, also after `DIMESettings.exe` opened and closed. |
| 外觀設定 with no settings files | Passed. 橫向排列候選字 is off for 行列, and the preview is vertical. |
| Turn the option on for 行列 | Passed. The 行列 preview and windows are horizontal. 大易, 注音, and 自建 stay off and vertical. |
| Press 還原預設值 | Passed. The option is off and the preview is vertical. |

For the 1.3.644 files, the test changed `DoBeep` to `0` in all four files and the 大易 `FontSize` to `14` with a text edit. 自建 used a copy of `Array.cin` as its table.

After a file replacement without a restart, a running program keeps the old `DIME.dll`. Restart Windows before a check of a new installation.

| Tested file | SHA-256 (same on the build PC and in the virtual machine) |
|---|---|
| `DIME.dll` x64 | `bfc420e31af6a2f06aa04208608019eb284a45f83074f19f1cfba4e3d24fde40` |
| `DIME.dll` x86 | `ce38b009d5f27de27c6f92c19c2f7355b4e57e31aa57499c53ac146396359b0f` |
| `DIMESettings.exe` | `e43d2635bd10ea4b5660e2b514c0d3a6c047fb890c2b6850d62a4bd2a8d875e0` |

A 64-bit Notepad loaded the x64 file. A 32-bit program loaded the x86 file.
