# Code signing with SignPath Foundation

SignPath Foundation accepted DIME on 2026-12-25. This document has the plan, the steps for the owner, the texts, and the check of the terms. The information about SignPath is from its [documentation](https://docs.signpath.io) and its [terms](https://signpath.org/terms.html), read on 2026-12-25.

## State

| Part | State |
|---|---|
| Artifact configurations, workflow, check script | Ready. The [test run](https://github.com/jrywu/DIME/actions/runs/51696797642) with the test certificate was successful on 2026-12-25. |
| The order of the signatures | Tested on a PC with a temporary certificate |
| Account, token, variables | The owner made them on 2026-12-25. See [Steps for the owner](#steps-for-the-owner). |
| Texts for the README and the release page | They are in the branch of DIME 2.0. See [Texts](#texts). |
| Release | DIME 2.0 waits for the release signature. |
| Terms | Some are open. See [Terms](#terms). |

## Which files get a signature

One release needs **4 signing requests** for 10 files. The order is important, because a signature must be in a file before the next file contains it.

| Request | Files | Configuration |
|---:|---|---|
| 1 | `amd64/DIME.dll`, `arm64/DIME.dll`, `x86/DIME.dll`, `DIMESettings.exe`, `DIMEInstallerCA_x64.dll`, `DIMEInstallerCA_x86.dll` | [binaries.xml](../installer/signpath/binaries.xml) |
| 2 | `DIME-64bit.msi`, `DIME-32bit.msi` | [msi.xml](../installer/signpath/msi.xml) |
| 3 | The Burn engine of `DIME-Universal.exe` | [bundle.xml](../installer/signpath/bundle.xml) |
| 4 | `DIME-Universal.exe` | [bundle.xml](../installer/signpath/bundle.xml) |

- **SignPath has no support for a WiX Burn bundle.** Its [list of file formats](https://docs.signpath.io/artifact-configuration/reference) does not have it. For SignPath, the bundle is a usual EXE file. So the workflow uses the [way of WiX](https://docs.firegiant.com/wix/tools/signing/): detach the engine, sign it, attach it again, and sign the bundle.
- **Requests 3 and 4 cannot be one request.** The bundle contains the signed engine.
- **Requests 1 and 2 cannot be one request.** SignPath can sign files in an MSI file, but the custom action DLL is not one of these files. It is in the table `Binary`. It must have its signature before the build of the MSI.
- **SignPath makes the program name of each signature.** The name is the file name in the request and the repository, such as "DIME-Universal.exe by github.com/jrywu/DIME.git". Windows shows it in the UAC window if it trusts the certificate. Our subscription does not permit the attributes `description` and `description-url` of `authenticode-sign`.
- **The engine in request 3 has the file name `DIME-Universal.exe`.** The UAC window shows the signature of the engine. The engine is in the folder `installer/burn-engine`, so it cannot replace the bundle. After the signature, [check_burn_engine.ps1](../scripts/check_burn_engine.ps1) compares its size and its content with the file before the signature. It also makes the engine again from the bundle, as Burn does when it starts, and compares it.
- `DIME-Universal.zip` gets no signature. It contains the signed `DIME-Universal.exe`.
- Files of WiX in the installer stay as WiX made them.

Each request with the policy `release-signing` needs its own approval. So the owner approves 4 times.

## File metadata

SignPath demands that all signed files have the project name as the product name, and the same product version. The configurations check these values:

| Type | Rule |
|---|---|
| DLL and EXE | Product name `DIME`, company `Jeremy Wu`, product version and file version equal to the version of the build |
| MSI | Subject `DIME`, author `Jeremy Wu`. SignPath has no version rule for an MSI file. Our script checks this version. |

These files were different. This branch corrects them:

| File | Before | Now |
|---|---|---|
| `DIMEInstallerCA_x64.dll`, `DIMEInstallerCA_x86.dll` | No version information | The same information as `DIME.dll`, in `DIMEInstallerCA.rc` |
| `DIME-Universal.exe` and its engine | Product name `DIME 輸入法 <version>` | `DIME` |
| `DIME-64bit.msi` | Subject `DIME 輸入法安裝程式 (x64/ARM64)` | `DIME` |
| `DIME-32bit.msi` | Subject `DIME 輸入法安裝程式 (x86)` | `DIME` |

The three `DIME.dll` files and `DIMESettings.exe` were correct.

These differences stay, because SignPath does not check them:

- `DIMESettings.exe` has the original file name `DIME.dll` and the description of the DLL. Both programs use the same `DIME.rc`.
- Windows shows the name `DIME 輸入法`, or `DIME 輸入法 (x86)`, in the list of installed apps. This name is a property in the MSI file.

`scripts/check_signing_files.ps1` checks the values before each request and the signatures after it.

## Workflow

`new_release.yml` has a new selection **mode**:

| Mode | What it does |
|---|---|
| `release` | Build, sign with `release-signing`, and make the release. Only the branch `master` can do this. The run stops at once if a setting of SignPath is missing. A release never has unsigned files. |
| `test-signing` | Build and sign with the test certificate. It makes no release. The signed files are in the artifact `signed-test` of the run. Any branch can do this. |
| `release-signing-test` | Build and sign with the release certificate, and check that Windows trusts each signature. It makes no tag, no release, and no commit. The signed files are in the artifact `signed-release-test` of the run. Only the branches `master` and `jrywu/dime-2.0` can do this. The owner approves the 4 requests. |

- `build_installer.yml` never signs. Its files, and the development files in the repository, stay unsigned.
- A pull request cannot start a signature. Only a person with write access can start `new_release.yml`, and no other workflow uses the token. GitHub does not give secrets to a pull request from a fork.
- SignPath signs only files that the same workflow run built. So a signed release does not use the files in the repository. Its version is the number of commits on `master` at the start of the run.
- The checksums in the README and in the release text come from the signed files.
- The tag of a signed release is on the commit that SignPath verified.
- Each action in the signing job has a fixed commit hash. The SignPath action is v3.3, `f6fab66967157cd0cb21458b70a4dcf0d0c273eb`.
- The setup of the build tools moved to `.github/actions/installer-tools`. The workflows that build DIME use it.
- Each request waits for one hour at most. After that, the run fails and makes no release. Start it again.

`deploy-wix-installer.ps1` has a new option `-Stage`, so that the workflow can sign between the steps. Without this option, the script does the same work as before.

To stop the signatures and the releases, delete the variable `SIGNPATH_ORGANIZATION_ID`.

`scripts/check_release_settings.sh` checks the settings, and `scripts/test_release_settings.py` tests it.

## Steps for the owner

Do the steps in this order. If SignPath already made a part for you, for example the project, use it and do not make a second one. If a slug is different, type the slug of SignPath in step 9.

**Before SignPath**

1. Turn on two-factor authentication for your GitHub account: <https://github.com/settings/security>.
2. Read the open points in [Terms](#terms).
3. Install the [GitHub App of SignPath](https://github.com/apps/signpath) for the repository `jrywu/DIME`.

**In SignPath**

4. Open the invitation email from SignPath and sign in. An invitation is valid for 14 days. Also turn on multi-factor authentication for the account that you use there.
5. Open the page of your organization. Copy the **Organization ID**.
6. Open **Trusted Build Systems**. Select **Add predefined**, and then **GitHub.com**.
7. Make the project:
   - Name: `DIME`
   - Slug: `DIME`
   - Repository URL: `https://github.com/jrywu/DIME`
   - In **Trusted build systems**, select **Link**, and then **GitHub.com**.
   - Add three artifact configurations. For each one, select **Custom** in the drop-down list. Delete the text in the field, and paste the complete text of the file. Do not upload the XML file: SignPath takes an uploaded file as an example of a file to sign, and shows an error about `xml-file`.

     | Name and slug | File |
     |---|---|
     | `binaries` | `installer/signpath/binaries.xml` |
     | `msi` | `installer/signpath/msi.xml` |
     | `bundle` | `installer/signpath/bundle.xml` |

8. Make a CI user and two signing policies:
   - In **Users and Groups**, add a CI user with the name `DIME GitHub`. SignPath shows its API token only one time. Keep the page open until step 9.
   - Policy `test-signing`: test certificate, submitter `DIME GitHub`, no approval.
   - Policy `release-signing`: the certificate of SignPath Foundation, submitter `DIME GitHub`, **Use approval process** with you as the approver and 1 approval, **Verify origin**, all branches. The owner decided to accept all branches, so that a branch can use the mode `release-signing-test`. The workflow limits the branches. SignPath does not.

**In GitHub**

9. Add the secret at <https://github.com/jrywu/DIME/settings/secrets/actions>, and the variables at <https://github.com/jrywu/DIME/settings/variables/actions>. Add the last variable last, because it turns on the signatures.

   | Type | Name | Value |
   |---|---|---|
   | Secret | `SIGNPATH_API_TOKEN` | The token of the CI user |
   | Variable | `SIGNPATH_PROJECT_SLUG` | `DIME` |
   | Variable | `SIGNPATH_TEST_POLICY_SLUG` | `test-signing` |
   | Variable | `SIGNPATH_RELEASE_POLICY_SLUG` | `release-signing` |
   | Variable | `SIGNPATH_ORGANIZATION_ID` | The Organization ID from step 5 |

   Never put the token in a file, a chat, or an issue. Only if the slugs of the artifact configurations are different, also add `SIGNPATH_BINARIES_CONFIG_SLUG`, `SIGNPATH_MSI_CONFIG_SLUG`, and `SIGNPATH_BUNDLE_CONFIG_SLUG`.

**Test**

10. Open **Actions**, **New Release**, **Run workflow**. Select the branch `jrywu/dime-2.0` and the mode `test-signing`, or `release-signing-test` for the release certificate. For `release-signing-test`, approve the 4 requests as in step 14.
11. Download the artifact `signed-test` or `signed-release-test`. Install, upgrade, and remove DIME in a virtual machine. Windows does not trust the test certificate, so a warning is normal with `signed-test`.

**First signed release**

12. Check the [texts](#texts) in the README and `docs/DRAFT_RELEASE.md`. The workflow stops if `DRAFT_RELEASE.md` still says that the installer has no signature.
13. Merge into `master`. Run **New Release** on `master` with the mode `release`.
14. SignPath sends an email for each of the 4 requests. Compare the version and the commit with the run, and approve the request. The next request comes some minutes later. Approve each one in less than one hour.

### The zip file for the upload

The workflow makes and uploads the zip files. You make none by hand.

SignPath can also make a configuration from an example file. You do not need this, because the XML files are ready. If the support of SignPath asks for an example, build the program files and make the zip file in PowerShell:

```powershell
cd installer
./deploy-wix-installer.ps1 -NonInteractive -Stage Binaries
Compress-Archive -Path amd64, arm64, x86, DIMESettings.exe, DIMEInstallerCA_x64.dll, DIMEInstallerCA_x86.dll -DestinationPath "$env:TEMP\binaries.zip"
```

The folders `amd64`, `arm64`, and `x86` must be at the top of the zip file. For `msi`, put the two MSI files at the top. For `bundle`, put only `DIME-Universal.exe` at the top. SignPath asks for the parameter `version` for `binaries` and `bundle`. Type the complete version, for example `2.0.907.61224`.

## Texts

These texts are in the branch of DIME 2.0. They come to `master` with step 13.

- [CODE_SIGNING_POLICY.md](CODE_SIGNING_POLICY.md) has the complete policy in Chinese and English: the sentence that SignPath demands, the roles, and the privacy statement. The workflow also adds it to the text of a signed release.
- The license section of the README has the part 「程式碼簽章政策（Code signing policy）」. SignPath wants this term on the home page, and it sees the README of `master` as the home page.
- The installation steps of the README and the last line of `docs/DRAFT_RELEASE.md` name SignPath Foundation as the publisher.

## Terms

This list has facts from the [terms](https://signpath.org/terms.html) and from the branch of DIME 2.0. The owner and SignPath decide.

### Problems

| Term | Facts |
|---|---|
| Open-source license for all components | **`TCFreq.cin` has an unknown source and an unknown license.** It is in the repository since 2015, and the installer supplies it. `Phrase-LICENSE.txt` does not name it. The report on the branch `jrywu/character-counts` shows that DIME can calculate the order from `lime.db`. |
| Open-source license for all components | **The 行列 phrases have a limit.** `Array-Phrase.cin` and the table `array_phrase` come from a paid program. Its inventor permits their use by authors of 行列 input methods. This is not an open-source license. |
| Open-source license for all components | **115 倉頡 codes have no known license.** They come from the old table of LIME: 102 codes, most of them symbols, and 13 codes that are also in the ibus table. The files have no license text. The owner decided to supply them in DIME 2.0. 版權說明 and `Phrase-LICENSE.txt` name the source and say that it has no license text. See [CANGJIE_COMMON_TABLE.md](CANGJIE_COMMON_TABLE.md). |

### Open

| Term | Facts |
|---|---|
| OSI license for all components | The terms do not say if data files are components. These data have free terms, but no license of the OSI list: the language model (CC BY 4.0, with sources in CC0, CC BY 2.0 FR, and the 政府資料開放授權條款), the 行列30 tables (free permission of the inventor), the 行列40 table (free permission with the name of the source), the 注音 table and a part of the 倉頡 table (public domain). |
| Sign only your own binaries | The Burn engine is a file of WiX with the data of DIME. WiX demands a signature for it. Ask SignPath if request 3 is permitted. |
| Multi-factor authentication | It is mandatory for GitHub and for SignPath. We did not check the account. The owner confirms it. |
| Warning before a change of the system | Windows asks for administrator rights, and the user must select 「安裝」. The windows of the installer do not say that it adds five input methods for all users, removes an old DIME, and runs a command at the next sign-in. The README tells the user about the input methods and the removal of an old version. A possible sentence for the first page: 「安裝程式會為所有使用者新增五種 DIME 輸入法，並移除舊版 DIME。」 |
| Code signing policy on the home page | The README of DIME 2.0 has it. The README of `master` gets it with the merge of DIME 2.0. |
| Review of changes of other persons | Pull request 156 is from another person. `master` has no branch protection, so GitHub does not force a review. |
| Build from source | The workflow builds all programs from source. `lime.db` is a finished data file in the repository, and the workflow does not make it. |

### Fulfilled

| Term | Facts |
|---|---|
| License of the program | DIME and lime-core: BSD 3-Clause. The Rust packages: MIT. The code from KeyKey: BSD 3-Clause. |
| Other data with an OSI license | OpenCC table: Apache 2.0. Cangjie3-Plus and McBopomofo: MIT. The keyboard data of LIME: GPL v3. The installer supplies the texts. |
| Code from a Microsoft sample | Parts of DIME come from [SampleIME](https://github.com/microsoft/Windows-classic-samples/tree/d57fb8ce9fff44fe409a8278c438f710625c3ac2/Samples/IME/cpp/SampleIME). DIME changed the code. DIME states the MIT License, an OSI license, for it. `installer/Microsoft-SampleIME-LICENSE.txt` has the text, and the installer supplies it. |
| WiX | The source has the Microsoft Reciprocal License, an OSI license. The finished programs also have an [agreement about a fee](https://github.com/wixtoolset/wix/blob/main/OSMFEULA.txt). The fee is only for users with a yearly revenue of US$10,000 or more. |
| No proprietary part | The installer has no 大易 table. DIME reads the table of Windows on the PC of the user. |
| Maintained and documented | The README describes the functions. The project has regular commits. |
| Released in the same form | v1.3.644 has the same three files. DIME 2.0 has no release yet. |
| No hacking tools, no malware | DIME has no such function. |
| Privacy | DIME sends no data. The source has no network function. `DIME.dll` imports functions of `WS2_32.dll`, because the standard library of Rust contains them. The code of DIME and lime-core does not call them. The installer contains all its files and downloads nothing. |
| Uninstallation | Windows removes DIME through 「已安裝的應用程式」. The README describes it. The personal data of the user stays, and the README says so. |
| Origin and hosted runners | The workflow uses only GitHub-hosted runners. |
| Manual approval | Each request of `release-signing` needs the approval of the owner. |

## Version number in 2027

Until 2026-12-25, the last part of the version was the date as `YMMDD`, for example `61224`. On 2027-01-01 it would be `70101`. The maximum is 65535, so WiX 6.0.2 stopped the build of the bundle with `System.OverflowException`.

Now the last part is the year and the day of the year, for example `27001` for 2027-01-01. `src/buildInfo.cmd` makes it. This format is good until the end of 2065. `scripts/test_build_version.ps1` tests it with dates in different years.

- Windows Installer compares only the first three parts of the version. The third part is the number of commits, and it becomes larger with each commit.
- The downgrade check of the installer (`DIMEInstallerCA.cpp`) compares all four parts. `27001` is smaller than `61224`, but the third part of a later build is larger. So the check sees an upgrade.
- Two builds of the same commit have the same third part. The later build has a higher last part, also after a new year.

On 2026-12-25 we built the complete installer with the date 2027-01-01, and the MSI files and the bundle with a version of 2030. In a virtual machine, the bundle of 2027 upgraded 1.3.644, 2.0.940.61224, and 2.0.997.61225. Each upgrade left one DIME with the new version, and the downgrade check found no downgrade.

## Test

We tested the chain on a PC with a temporary certificate in place of SignPath:

- The files of request 1 were a finished build of DIME 2.0.907, with new custom action DLL files.
- After all steps, the MSI files in the bundle were the signed files. The DLL and EXE files in the 64-bit MSI had their signature.
- The engine had its signature. We made the engine again from the finished bundle, in the same way as Burn does when it starts. The result was equal to the signed engine.
- The steps for the checksums and the release text gave the correct values for these files.
- The check script refused files without version information, and a certificate that Windows does not trust.
- The three XML files agree with the [schema of SignPath](https://app.signpath.io/Web/artifact-configuration/v1.xsd). `actionlint` found no error in the two workflows.

The [test run](https://github.com/jrywu/DIME/actions/runs/51696797642) on GitHub made and signed all files with the test certificate of SignPath.

Not tested: an installation of the signed files, and the job that makes a signed release.
