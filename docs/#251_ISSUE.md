# Issue #251 - The installer does not contain all license files, and a nightly build has no mark

- **Repository** [jrywu/DIME](https://github.com/jrywu/DIME/issues/251)
- **Area** Installer, packaging script, version text of DIME Settings
- **Found in** Test build of commit `ac132bd`, lime-core `53f9eac`
- **Severity** High for distribution. The packages miss license texts that they must have.
- **Status** Corrected in source. GitHub Actions makes the build. The result of the build and the checks in a VM are open.

## Reproduction

1. Build the packages of commit `ac132bd` with `installer/deploy-wix-installer.ps1`.
2. Read the `File` table of `DIME-64bit.msi` and `DIME-32bit.msi`, or install DIME.
3. Read the titles of the installer windows.

**Observed**

- The packages have no license of DIME, no license of lime-core, and no third-party notices of lime-core.
- The ZIP file has only `DIME-Universal.exe`.
- The titles show `v2.0.<count>`. Nothing says that the build is a test build.
- In one environment the script made the packages and then stopped with an error at `Get-FileHash`.

The last fault occurs in Windows PowerShell 5.1 when it starts with the module path of PowerShell 7. There, `Compress-Archive` exists and `Get-FileHash` does not.

## Cause

- The WiX files listed the license files one by one. No step added the license texts of DIME and of lime-core.
- The packaging script had one version label, `v2.0.<count>`, and no option for another one.
- `src/buildInfo.cmd` took the commit count only from Git. A source export has no Git data.
- The script used `Get-FileHash` for its checksums.

## Correction

### License files

The correction comes from commit `83b82eb7` of the branch `jrywu/dime-2.0-review-fixes`.

`83b82eb7` does not run as it is: `deploy-wix-installer.ps1` has a parse error, and `Test-DIMEInstaller.ps1` has statements in wrong places. Commit `71c4ad9` of the same branch corrects both. Only these hunks of `71c4ad9` are taken. Its private database folder is not part of this change.

- `scripts/New-DimeNotice.ps1` makes `Phrase-LICENSE.txt` from nine source files and names the lime-core commit.
- Each MSI file installs `Phrase-LICENSE.txt` and `OpenCC-LICENSE.txt`.
- The ZIP file has `DIME-Universal.exe` and the same two files.
- The page [版權說明](版權說明.md) lists the sources and licenses.

| Required text | Where the package has it |
|---|---|
| DIME | `Phrase-LICENSE.txt`, from `LICENSE.md` |
| lime-core | `Phrase-LICENSE.txt`, from `src/rust/LICENSE` |
| lime-core third-party notices | `Phrase-LICENSE.txt`, from `src/rust/THIRD_PARTY_NOTICES.md` |
| Microsoft sample | `Phrase-LICENSE.txt`, from `installer/Microsoft-SampleIME-LICENSE.txt` |
| Rust runtime | `Phrase-LICENSE.txt`, from `installer/Rust-Runtime-LICENSE.txt` |
| Phrase, Emoji, GPL | `Phrase-LICENSE.txt` |
| OpenCC | `OpenCC-LICENSE.txt`, and the lime-core notices |

Comparison of the notices with this checkout:

- `cargo tree` for `DIMESettings.exe` (feature `backup`, `i686-pc-windows-msvc`) gives 18 external crates. `Phrase-LICENSE.txt` and the lime-core notices name each one with the same version. The other names in `Cargo.lock` are for the build or for other systems.
- The Rust version of the notice, 1.100.1, is the version of the workflows and of the build.
- The tables of `installer/lime.db` with rows come from the sources that the notices name. The `basescore` of 行列 and 注音 is the order of the `.cin` file.
- The table `dayi` has 0 rows.

### Nightly build

`deploy-wix-installer.ps1 -Nightly` shows the label `(nightly build pre-release) 2.0.<count>.<date>` in these places.

| Place | Text |
|---|---|
| Windows Apps list | `DIME 輸入法 (nightly build pre-release) 2.0.<count>.<date>`, the product name |
| Titles of the installer windows | the same product name, without a second version |
| Caption of DIME Settings | `DIME 設定 (nightly build pre-release) 2.0.<count>.<date>` |

- The numeric fields (`ProductVersion`, `FileVersion`) do not change.
- The list of Windows Apps also shows its own version column. It comes from `ProductVersion` and stays numeric.
- A nightly build has its own `ProductCode` and `PackageCode`, from the full version. A normal build of the same commit is a different product, so each one upgrades the other. The `UpgradeCode` and the component GUIDs do not change.
- Without `-Nightly`, each text and each code is as before.
- A nightly build does not write into the README.

### Source export and checksums

- `-CommitCount <number>` gives the commit count. The script passes it to `src/buildInfo.cmd` as `DIME_COMMIT_COUNT`. An export without a count stops before the build. The script does not take the count of another repository.
- `-CoreRevision <commit>` names the lime-core commit. It also stops before the build if it is missing.
- The script calculates SHA-256 with .NET.

### Local paths in the packages

The Rust builds replace the folder of Cargo and the folder of the source with `--remap-path-prefix` (`src/RustStore.props`, `src/RustBackup.props`). The script stops if a built DLL or EXE contains the folder of the user or of the source. The installer test now also reads the finished packages: it looks in each program file of the two MSI files and in `DIME-Universal.exe` for a user folder or the crate folder of Cargo.

## Tests

`installer/wix/Test-DIMEInstaller.ps1 -StaticOnly` installs nothing and needs no administrator. It checks the license files by SHA-256, `lime.db`, the table `dayi`, local paths, the names and versions, and the ZIP file. With `-PackageDir <folder>` it checks finished packages, and `-Nightly` expects the nightly label.

### GitHub Actions makes the build

`.github/workflows/build_dime2.yml` builds DIME 2. A person starts it. See [issue #264](%23264_ISSUE.md).

| Start | Jobs | Writes to the repository |
|---|---|---|
| `build_installer.yml` (DIME 1.3): push to `master`, or manual run | The build and commit job | Yes |
| `build_dime2.yml`: manual run with `nightly` | `Package (nightly)`, `Install and remove`, `Commit the nightly package` | Only on `jrywu/dime-2.0`. See [issue #264](%23264_ISSUE.md) |
| `build_dime2.yml`: manual run without `nightly` | `Package (normal)`, `Install and remove` | No |
| `build_installer.yml`: pull request to `master` | The build, without the commit | No |

- The package and test jobs have only the permission `contents: read`. They use no secret and they sign nothing.
- A package job checks the full history and the lime-core commit, runs `scripts/test_build_version.ps1`, builds, and runs the static package checks.
- A GitHub `pwsh` step ends with `$LASTEXITCODE`. The first run, at `407fbd78`, failed because `scripts/test_build_version.ps1` passed but kept the code 1 of a `cmd.exe` call that fails on purpose. The script now ends with `exit 0`; a failure still gives 1.
- Its artifact `DIME-nightly` or `DIME-normal` stays for 14 days. It has the EXE, the ZIP file, both MSI files, `SHA256SUMS`, `manifest.json`, and `build.log`.
- The job `Install and remove` runs the full `Test-DIMEInstaller.ps1` on the runner. The test builds its own two versions with the normal form. It does not install the uploaded nightly files.
- A pull request to `jrywu/dime-2.0` starts no build.

### Checks on the development PC, without a build

| Check | Result |
|---|---|
| YAML of the workflow | It parses. |
| PowerShell parser on the changed scripts and on each `pwsh` step | 0 errors |
| `scripts/test_build_version.ps1`, with the cases for a given commit count and an export | PASS |
| `scripts/test_cangjie_codes.py` | 24 tests, OK |
| `scripts/test_build_filters.py` | 5 tests, OK, 2 skipped |
| `scripts/New-DimeNotice.ps1` | The file names the lime-core commit. It has the complete texts of `LICENSE.md`, lime-core, Emoji, GPL 3.0, Microsoft, and Rust. |
| New static checks on the old committed packages of `2.0.940` | Dayi, path, and MSI property checks work. The comparison of `lime.db` fails, because these packages have an older database. |
| Path check on test files | It finds a user folder, the crate folder, and the source folder in ASCII and in UTF-16. |

No package of this source was built.

## Open: result of the GitHub build

- The build of both forms, and the label in the MSI files and in DIME Settings.
- The license files in the new packages, and the ZIP check.
- The path check on new programs.
- The full installer test. No full run of it on a GitHub runner is known.

## Open checks in a VM

These checks need an installed DIME. Use the final nightly package.

1. Install the nightly on a computer without DIME. Check the name in the Windows Apps list.
2. Check the titles of each installer window. No title may be cut off: the product name is longer than before.
3. Open DIME Settings. Check the caption, also at 150 % and 200 %.
4. Check that `%ProgramFiles%\DIME` has `Phrase-LICENSE.txt` and `OpenCC-LICENSE.txt`, and no `Dayi.cin`.
5. Upgrade 1.3 to the nightly, a normal 2.0 build to the nightly, and the nightly to a normal build of the same commit. Also upgrade one nightly to a later one. After each step, the list has one DIME entry, and typing works.

## Other points, not changed

- The README still has the section 碼表來源與授權 with license text. It names `Emoji-LICENSE.txt` and `GPL-3.0.txt` as installed files. They are now sections of `Phrase-LICENSE.txt`. Commit `0d929c7` of `jrywu/dime-2.0-review-fixes` moves this text to 版權說明.
- [INSTALLED_FILES.md](INSTALLED_FILES.md) still lists `Emoji-LICENSE.txt` and `GPL-3.0.txt` as installed files. Commit `71c4ad9` of the same branch corrects the list.
- `scripts/check_burn_engine.ps1` uses `Get-FileHash`. Only the signed release workflow runs it, in the stage `Attach`.
- The old settings dialog in `DIME.dll` (`src/ShowConfig.cpp`) shows `v2.0.<count>.<date>` also in a nightly build. It is not DIME Settings.
