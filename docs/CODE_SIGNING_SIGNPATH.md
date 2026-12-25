# Code signing with SignPath Foundation

SignPath Foundation accepted DIME on 2026-12-25. This document has the plan, the steps for the owner, the draft texts, and the check of the terms. The information about SignPath is from its [documentation](https://docs.signpath.io) and its [terms](https://signpath.org/terms.html), read on 2026-12-25.

## State

| Part | State |
|---|---|
| Artifact configurations, workflow, check script | Ready. Nobody tested them with SignPath, because there is no account yet. |
| The order of the signatures | Tested on a PC with a temporary certificate |
| Account, token, variables | The owner makes them. See [Steps for the owner](#steps-for-the-owner). |
| Texts for the README and the release page | [Draft](#draft-texts) |
| Terms | Some are open. See [Terms](#terms). |

**A release after 2026-12-31 fails without a change of the version number.** See [Version number in 2027](#version-number-in-2027).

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
- `DIME-Universal.zip` gets no signature. It contains the signed `DIME-Universal.exe`.
- Files of WiX in the installer stay as WiX made them.

Each request of a release needs its own approval. So the owner approves 4 times.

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
| `release` | Without the variables of SignPath: the same as today, with the unsigned files of the repository. With them: build, sign with `release-signing`, and make the release. Only the branch `master` can do this. |
| `test-signing` | Build and sign with the test certificate. It makes no release. The signed files are in the artifact `signed-test` of the run. Any branch can do this. |

- `build_installer.yml` never signs. Its files, and the development files in the repository, stay unsigned.
- A pull request cannot start a signature. Only a person with write access can start `new_release.yml`, and no other workflow uses the token. GitHub does not give secrets to a pull request from a fork.
- SignPath signs only files that the same workflow run built. So a signed release does not use the files in the repository. Its version is the number of commits on `master` at the start of the run.
- The checksums in the README and in the release text come from the signed files.
- The tag of a signed release is on the commit that SignPath verified.
- Each action in the signing job has a fixed commit hash. The SignPath action is v3.3, `f6fab66967157cd0cb21458b70a4dcf0d0c273eb`.
- The setup of the build tools moved to `.github/actions/installer-tools`. Both workflows use it.
- Each request waits for one hour at most. After that, the run fails and makes no release. Start it again.

`deploy-wix-installer.ps1` has a new option `-Stage`, so that the workflow can sign between the steps. Without this option, the script does the same work as before.

To stop the signatures, delete the variable `SIGNPATH_ORGANIZATION_ID`.

## Steps for the owner

Do the steps in this order. If SignPath already made a part for you, for example the project, use it and do not make a second one. If a slug is different, type the slug of SignPath in step 9.

**Before SignPath**

1. Turn on two-factor authentication for your GitHub account: <https://github.com/settings/security>.
2. Decide about the open points in [Terms](#terms). First: `TCFreq.cin` and the 行列 phrases. If you are not sure, ask SignPath.
3. Merge this branch into the branch of DIME 2.0 and push it. Then put the [new section](#readme-new-section) into the README, and `docs/CODE_SIGNING_POLICY.md`, on `master`. SignPath sees the README of `master` as the home page.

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
   - Policy `release-signing`: the certificate of SignPath Foundation, submitter `DIME GitHub`, **Use approval process** with you as the approver and 1 approval, **Verify origin**, allowed branch `master`.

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

10. Open **Actions**, **New Release**, **Run workflow**. Select the branch of DIME 2.0 and the mode `test-signing`.
11. Download the artifact `signed-test`. Install, upgrade, and remove DIME in a virtual machine. Windows does not trust the test certificate, so a warning is normal here.

**First signed release**

12. Put the [draft texts](#draft-texts) into the README and `docs/DRAFT_RELEASE.md`. The workflow stops if `DRAFT_RELEASE.md` still says that the installer has no signature.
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

## Draft texts

### Policy page

[CODE_SIGNING_POLICY.md](CODE_SIGNING_POLICY.md) has the complete policy in Chinese and English: the sentence that SignPath demands, the roles, and the privacy statement. The workflow also adds it to the text of a signed release.

### README: new section

SignPath wants the term "Code signing policy" on the home page. Put this section behind 「安裝」, together with step 3 of the owner:

```markdown
## Code signing policy（程式碼簽章政策）

Free code signing provided by [SignPath.io](https://about.signpath.io), certificate by [SignPath Foundation](https://signpath.org).

- 提交者與審查者（Committers and reviewers）：[jrywu](https://github.com/jrywu)
- 簽章核准者（Approvers）：[jrywu](https://github.com/jrywu)
- 隱私權（Privacy）：This program will not transfer any information to other networked systems unless specifically requested by the user or the person installing or operating it. 除非使用者、安裝者或操作者明確要求，本程式不會將任何資訊傳送到其他連網系統。

完整內容請見[程式碼簽章政策](docs/CODE_SIGNING_POLICY.md)。
```

### README: corrections for the first signed release

Do not use these texts before the first signed release. Replace `<版本>` with its version.

「為什麼需要驗證？」 in step 3 of the installation:

```markdown
> **為什麼需要驗證？** 從 v<版本> 起，正式發行版本有 SignPath Foundation 的數位簽章，Windows 會檢查檔案是否遭到竄改。開發版本沒有簽章，請比對 SHA-256 CHECKSUM，確認下載的檔案與 DIME 發布的檔案相同。
```

「為什麼顯示『未知的發行者』？」 and its three points, in step 4:

```markdown
> **為什麼發行者是 SignPath Foundation？**
>
> DIME 的憑證由 SignPath Foundation 免費提供，所以 UAC 對話框的發行者是「SignPath Foundation」。詳見[程式碼簽章政策](docs/CODE_SIGNING_POLICY.md)。
>
> 如果仍顯示「未知的發行者」，您使用的是開發版本或舊版本，或檔案已遭修改。請從[發行頁面](https://github.com/jrywu/DIME/releases/latest)重新下載。
```

Also change 「儘管顯示未知發行者警告，DIME 仍然是安全的，原因如下：」 to 「您可以從下列幾點判斷：」, and make a new picture for `docs/UAC.png`.

### Release text

Replace the last line of `docs/DRAFT_RELEASE.md`:

```markdown
安裝程式和 DIME 的程式檔案都有 SignPath Foundation 的數位簽章。您也可以比對下方的 SHA-256 檢查碼。
```

## Terms

This list has facts from the [terms](https://signpath.org/terms.html) and from the branch of DIME 2.0. The owner and SignPath decide.

### Problems

| Term | Facts |
|---|---|
| Open-source license for all components | **`TCFreq.cin` has an unknown source and an unknown license.** It is in the repository since 2015, and the installer supplies it. `Phrase-LICENSE.txt` does not name it. The report on the branch `jrywu/character-counts` shows that DIME can calculate the order from `lime.db`. |
| Open-source license for all components | **The 行列 phrases have a limit.** `Array-Phrase.cin` and the table `array_phrase` come from a paid program. Its inventor permits their use by authors of 行列 input methods. This is not an open-source license. |
| Same version in all files | The build of the bundle fails from 2027-01-01. See [Version number in 2027](#version-number-in-2027). |

### Open

| Term | Facts |
|---|---|
| OSI license for all components | The terms do not say if data files are components. These data have free terms, but no license of the OSI list: the language model (CC BY 4.0, with sources in CC0, CC BY 2.0 FR, and the 政府資料開放授權條款), the 行列30 tables (free permission of the inventor), the 行列40 table (free permission with the name of the source), the 注音 table and a part of the 倉頡 table (public domain). Ask SignPath. |
| Sign only your own binaries | The Burn engine is a file of WiX with the data of DIME. WiX demands a signature for it. Ask SignPath if request 3 is permitted. |
| Multi-factor authentication | It is mandatory for GitHub and for SignPath. We did not check the account. The owner confirms it. |
| Warning before a change of the system | Windows asks for administrator rights, and the user must select 「安裝」. The windows of the installer do not say that it adds five input methods for all users, removes an old DIME, and runs a command at the next sign-in. The README tells the user about the input methods and the removal of an old version. A possible sentence for the first page: 「安裝程式會為所有使用者新增五種 DIME 輸入法，並移除舊版 DIME。」 |
| Code signing policy on the home page | The text is a draft. The README does not have it yet. |
| Review of changes of other persons | Pull request 156 is from another person. `master` has no branch protection, so GitHub does not force a review. |
| Build from source | The workflow builds all programs from source. `lime.db` is a finished data file in the repository, and the workflow does not make it. |

### Fulfilled

| Term | Facts |
|---|---|
| License of the program | DIME and lime-core: BSD 3-Clause. The Rust packages: MIT. The code from KeyKey: BSD 3-Clause. |
| Other data with an OSI license | OpenCC table: Apache 2.0. Cangjie3-Plus and McBopomofo: MIT. The keyboard data of LIME: GPL v3. The installer supplies the texts. |
| WiX | The source has the Microsoft Reciprocal License, an OSI license. The finished programs also have an [agreement about a fee](https://github.com/wixtoolset/wix/blob/main/OSMFEULA.txt). The fee is only for users with a yearly revenue of US$10,000 or more. |
| 倉頡 codes without a known license | They are **not** in DIME 2.0. The document `docs/CANGJIE_COMMON_TABLE.md` is on the branch `jrywu/cj-common`. It keeps 387 pairs without a free source, and 13 pairs from the ibus table, out of the table. This term becomes a problem if someone adds them. |
| No proprietary part | The installer has no 大易 table. DIME reads the table of Windows on the PC of the user. |
| Maintained and documented | The README describes the functions. The project has regular commits. |
| Released in the same form | v1.3.644 has the same three files. DIME 2.0 has no release yet. |
| No hacking tools, no malware | DIME has no such function. |
| Privacy | DIME sends no data. The source has no network function. `DIME.dll` imports functions of `WS2_32.dll`, because the standard library of Rust contains them. The code of DIME and lime-core does not call them. The installer contains all its files and downloads nothing. |
| Uninstallation | Windows removes DIME through 「已安裝的應用程式」. The README describes it. The personal data of the user stays, and the README says so. |
| Origin and hosted runners | The workflow uses only GitHub-hosted runners. |
| Manual approval | Each request of `release-signing` needs the approval of the owner. |

## Version number in 2027

The last part of the version is the date as `YMMDD`, for example `61224`. On 2027-01-01 it becomes `70101`. The maximum in a Windows file version is 65535.

We tested WiX 6.0.2 with the version `2.0.930.70101`. The MSI file is possible. The bundle stops with `System.OverflowException`. So `deploy-wix-installer.ps1` cannot make `DIME-Universal.exe` from that day, with or without a signature.

This branch does not change the version number. A possible correction in `src/buildInfo.cmd` is the date as the year and the day of the year, for example `27001`. This number is smaller than `61224`. The number of commits is the third part of the version and always becomes larger, so a new build still has a higher version.

## Test

We tested the chain on a PC with a temporary certificate in place of SignPath:

- The files of request 1 were a finished build of DIME 2.0.907, with new custom action DLL files.
- After all steps, the MSI files in the bundle were the signed files. The DLL and EXE files in the 64-bit MSI had their signature.
- The engine had its signature. We made the engine again from the finished bundle, in the same way as Burn does when it starts. The result was equal to the signed engine.
- The steps for the checksums and the release text gave the correct values for these files.
- The check script refused files without version information, and a certificate that Windows does not trust.
- The three XML files agree with the [schema of SignPath](https://app.signpath.io/Web/artifact-configuration/v1.xsd). `actionlint` found no error in the two workflows.

Not tested: SignPath itself, the workflow on GitHub, and an installation of the signed files.
