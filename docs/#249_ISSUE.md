# Issue #249 - The vertical candidate window is the default again

- **Repository:** jrywu/DIME
- **Area:** Candidate window layout default
- **Severity:** Medium (an upgrade changes the behavior that users have)
- **Release branches:** master (DIME 1.3) has this change. DIME 2.0 gets its own change later.
- **Status:** The correction is made. The check in a virtual machine is open.

## Problem Statement

### Reproduction

1. Install a development build that contains commit `dfdc07a` and does not contain this correction.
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

A development build with the horizontal default writes `HorizontalCandidate = 1` when it saves a settings file. Such a file stays horizontal. The user can turn off 橫向排列候選字. At the time of this change, no release tag contains `dfdc07a`.

## Regression Tests / Verification

| Test | What it checks |
|---|---|
| `HorizontalCandidate_DefaultAndPersistence` | Vertical default for each input method, a saved horizontal value, and the default reset. |
| `HorizontalCandidate_MissingKeyUsesVertical` | A file without the key, also after another input method with `HorizontalCandidate = 1`. Load does not write the key. |
| `HorizontalCandidate_SavedValueStays` | Saved `1` and `0` for each input method. |
| `Get_HorizontalCandidate_DefaultValue` | `--reset` and then `--get HorizontalCandidate` returns `0`. |

With the old default `TRUE`, the first, second, and fourth tests fail. `HorizontalCandidate_SavedValueStays` passes with both defaults, because a saved value does not depend on the default.

31 Dec 2026: x64 Release and Win32 Release build. All tests that open no window pass, 429 of 429 on each platform.

These test classes did not run, because they open windows or use TSF: `CandidateWindowIntegrationTest`, `LanguageBarIntegrationTest`, `NotificationWindowIntegrationTest`, `SettingsDialogIntegrationTest`, `CustomTableValidationIntegrationTest`, `CustomTableValidationUnitTest`, `TSFCoreLogicIntegrationTest`, `TSFIntegrationTest`, `TSFIntegrationTest_Simple`, `UIPresenterIntegrationTest`, and `RichEditViewportTest`.

## Files Expected To Change

| File | Purpose |
|---|---|
| `src/Config.cpp` | Set the default of `_horizontalCandidate` to `FALSE`. |
| `src/tests/ConfigTest.cpp` | Check the default, a missing key, and saved values. |
| `src/tests/CLIIntegrationTest.cpp` | Check the CLI default. |
| `docs/DIME_CLI.md` | Show the default `0`. |
| `README.md` | Show the vertical layout first. Describe the horizontal layout as an option. |

### README pictures that no longer match

- `docs/NewSettings_Appearance.png` shows 橫向排列候選字 on, with a horizontal preview. The default is now off, with a vertical preview.

`docs/CANDI_HORIZONTAL.png` and `docs/CANDI_HORIZONTAL_EXPANDED.png` show the horizontal option. They still match that option.

## Checks in a virtual machine

These checks are open.

| Scenario | Expected |
|---|---|
| New installation; type in 大易, 行列, 注音, and 自建 | The candidate window and the 聯想字 window are vertical. |
| Upgrade with a settings file without `HorizontalCandidate` | The windows are vertical. |
| Settings file with `HorizontalCandidate = 1` | The windows are horizontal. |
| 外觀設定 of a new installation | 橫向排列候選字 is off. The preview is vertical. |
| Turn the option on for one input method | The preview and that input method are horizontal. The other input methods do not change. |
| Press 還原預設值 | The option is off. |

Also run the test classes that did not run on the development PC.
