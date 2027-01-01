# Daily sync of DIME 2 on Windows

This page has only the Windows parts. The files, the daily run, the merge rules and the setup steps are in the shared design, [DESIGN_MERGE_SYNC.md](https://github.com/jrywu/lime-core/blob/jrywu/lime-core-common/docs/DESIGN_MERGE_SYNC.md) of lime-core. LIME has its parts in [`docs/LIME_MERGE_SYNC.md`](https://github.com/lime-ime/limeime/pull/413).

**Marks.** **Decided**: the owner said it or confirmed it. **Proposed**: the owner has not answered. **Open**: not decided. **Doc**: vendor documentation, read on January 1, 2027. **Not tested**: neither.

**State: design only.** Nothing of the sync is built or tested. DIME has no call of the sync functions of lime-core today.

## 1. Rules for DIME

- **Decided:** the sync is off until the user turns it on. Typing and learning work the same with and without it.
- **Decided:** the Windows 大易 table is outside the sync. The 大易 of LIME syncs between LIME devices, and DIME must keep those records. A word that the user added by hand to 大易 syncs like other added words. Only the added words go.
- **Proposed:** Windows 大易 stores keyed words under the prefixes `#d/` and `#e/` (`src/DayiTwoCode.cpp`), and LIME uses the same prefixes. So DIME filters by the source program. It does not send its own keyed words, and passes on those of LIME unchanged. **Open:** whether these words and the Windows 大易 pick counts sync (shared design, section 2).
- **Decided:** only Windows keeps 大易, 行列, 注音 and 倉頡 when another device removes them. A Mac follows the removal, as phones do.
- **Decided:** settings sync between computers only, each setting by itself. Recent emoji and English scores sync too (shared design, sections 3 and 10). **To build:** DIME and LIME for macOS need common names for the same setting.
- **Decided:** 清除學習 does not go across devices. DIME does not screen or filter words.

## 2. Which process runs the sync

DIME has no background process. It is a DLL inside each application. An application in an AppContainer reads only the installed database ([`src/SmartSelection.h`](../src/SmartSelection.h), [`src/RustModel.h`](../src/RustModel.h)). So the text service cannot be the runner.

**Proposed:**

- `DIMESettings.exe` runs the sync with a switch that shows no window, for example `--sync`.
- A Scheduled Task of each user starts it at sign-in, on wake and once each day. The task runs a missed start as soon as possible.
- The switch must act before the single-instance check of `DIMESettings.exe`, as `--rename-phrase-db` does. A second named lock stops two sync runs at the same time.
- Turning sync on creates the task. Turning it off, or uninstalling DIME, removes it.
- **Not tested:** the triggers of the task after sleep.

**Typing goes first.** The shared design asks for a merge in short write steps, and a learned word that finds the database busy waits and is written later.

DIME 2 meets this since [pull request 282](https://github.com/jrywu/DIME/pull/282). A word that cannot be written waits in memory and is tried again until it is written or the data is replaced. A word that still waits when the program closes is lost, and the queue holds at most 1000 waiting jobs. 還原 of a LIME backup in DIME Settings already merges in one write transaction.

**To build:** keep a busy job and try it again later, and keep the generation check. The sync merges in short transactions.

### Imported tables

**Decided:** a table that the user imported is one `.limedb` file in the folder `tables` of the cloud folder. Only a note goes through the sync files (shared design, section 3). The upgrade of a table is not part of the sync.

**Decided:** when the user imports a `.cin`, it goes into the table of that input method in `lime.db`, as the built-in tables. DIME types from there. The `.cin` stays as the fallback. This replaces the decision of 2026-12-22 that the rows of an own `Dayi.cin` do not go into `lime.db` (`docs/LIME_CORE.md`).

**Decided:** the sync of the device makes the `.limedb` from the table in `lime.db`, in the next run after the import. It uploads the file first and then writes the note into the bridge. This is the same on every platform.

**Code today:** DIME types from the imported file, and it has no function that reads or writes a LIME table file.

- An import of a main table writes a `.cin` file in `%APPDATA%\DIME`, for example `Generic.cin` for 自建 (`src/ConfigDialog.cpp`, `src/SetupCompositionProcesseorEngine.cpp`). The custom phrase lists are `*-CUSTOM.txt` files with compiled `*-CUSTOM.cin` files.
- DIME types with these files. From `lime.db` it reads only the 行列 and 注音 tables (`src/TableDatabase.h`) and the 大易 table. A 自建 table of LIME that is installed in `lime.db` therefore does not change typing in DIME.
- The `.limedb` that DIME Settings writes and restores is a backup of all data (`src/DIMESettings/SettingsWindow.cpp`). A table file has the same extension and another content.

#### To build

**Proposed**, except where the text above says decided:

- **Tables.** 自建 goes to `custom`, 大易 to `dayi`, 行列 to `array` or `array40`, 注音 to `phonetic`, and 倉頡 to `cj`.
- **Version code (decided).** A table without a version code, such as one from before LIME 7, is a user table. DIME does not upgrade it and does not compare it with known releases. If the user installs the table of LIME, it replaces the whole table. **To build:** the supplied tables of DIME need a version code, so that they do not count as user tables.
- **A mark for the source.** The `version` in `im` says that the user imported the table, and has a hash of the file. Without this mark, the renewal of lime-core treats rows that it did not supply as a LIME table. For `array` and `phonetic`, it moves them to `lime_*` and puts the supplied rows back (`docs/TABLES_IN_LIME_DB.md`). DIME then also does not use them. The renewal and the build of the Windows 大易 table must leave a marked table as it is.
- **Order.** The import writes the rows in the order of the file, and DIME lists them by `_id`. A pick moves no row. The rows get a `basescore` above 0, so that a later added word can be told apart. The order of the file stays.
- **What `lime.db` cannot hold.** A code is not case sensitive there. A file with lower-case or wildcard codes, or with other content that the table cannot keep, stays a file only. DIME says that this table does not sync. Whether `%selkey`, `%endkey`, `%keyname`, the longest code and the other settings of a header all fit is **not checked**.
- **The fallback.** An application in an AppContainer cannot read the personal `lime.db`, so it types from the `.cin`. A device that receives a table therefore also writes a `.cin`. It keeps a copy of a file of the user before it replaces it.
- **A changed file.** If the user edits the `.cin`, DIME sees another hash and imports it again. A removal of the import removes the rows and the file.
- **One common way.** lime-core gets one function that writes a `.limedb` table file and one that reads it. DIME does not make its own.

### 自建詞庫

**Decided:** words that the user adds by hand sync as learned words, through the bridge, the merge, `outbound.db` and `main.db`. They have no file of their own in the cloud folder. The 自建詞庫 goes into `lime.db`, and its files stay as fallback.

**Code today:** DIME compiles each `*-CUSTOM.txt` into a `*-CUSTOM.cin` (`src/Config.cpp`, `parseCINFile`) and reads that file for each code (`src/CompositionProcessorEngine.cpp`). The setting of the user puts these words before or after the words of the table.

**Decided:** each added word is a row of the input table, with `basescore` 0 or empty and a `userversion`. A removed row has a `basescore` below 0. The sync sends the rows above the last upload (shared design, section 5). This replaces the earlier proposal of `ngram` rows with `@#table/code`. It applies to 大易 too: the added words go, and no row of the Windows table.

**To build, proposed:**

- One row of the input table for each line. DAYI, ARRAY, PHONETIC, CANGJIE and GENERIC belong to `dayi`, `array` or `array40`, `phonetic`, `cj` and `custom`.
- DIME types from `lime.db`. It reads `*-CUSTOM.cin` in an AppContainer, or if `lime.db` cannot be read. It must not show one word twice, from the table and from the 自建詞庫.
- **Order.** The rows keep the order of the lines of one code, and the setting "before or after" stays. Words from another device follow the words of this device. The table rows do not move.
- **Removal and edit.** The user edits the text, in DIME Settings or in the file. DIME compares the text with `lime.db` and records a removal for each line that is gone, and an addition for each new line. A missing or unreadable file records nothing. A restore of an old file must not record removals without a question.
- **Received words.** DIME adds them to the `.txt` file and compiles the `.cin` again. It keeps a copy of the file before it changes it. If the editor is open, DIME does not overwrite the unsaved text.
- **First run.** DIME reads the existing files once into `lime.db`, as additions.
- A line with a lower-case or wildcard code stays in the files only.

**Code: what can lose an added row.**

- The renewal of 倉頡 in lime-core deletes a row with `score` 0 that the new table lacks and that has no selection (`src/rust/src/renew/table.rs:96-101`).
- The renewal of 行列 and 注音 replaces all rows (`src/rust/src/renew/supplied.rs`).
- The build of the Windows 大易 table keeps added rows (`src/rust/src/dayi.rs`, `fill`). It does not keep a removal of a supplied row, and it writes `basescore` 0 for supplied rows. Both must change.

### Open for tables and 大易

- Whether files that the user imported before this change go into `lime.db`. **Proposed:** once, at the upgrade. A copy of a supplied file and a `-Big5.cin` cache are not imports.
- The other 行列 files (`Array-Ext-*`, `Array-shortcode`, `Array-special`, `Array-Phrase`). Their tables have other columns than a LIME table file.

`main.db` has no unchanged table row and no language model. It has the records and rows of the user, the removals, the settings, recent emoji, English scores and the table notes (shared design, section 3).

**The Windows 大易 table** never leaves the PC. DIME builds it from the file of Windows and keeps it in `lime.db` (`src/TableDictionaryEngine.h`). A backup of the user can carry it. An imported `Dayi.cin` takes the same place, `dayi`, so the mark for the source must tell the two apart. The Windows table has the mark `dime-dayi-`. DIME cannot tell whether the content of a `Dayi.cin` came from Windows. **Proposed:** DIME does not send any 大易 table. Words that the user added by hand go as rows.

**A replaced table.** Label **proposed**: 「自建」碼表已換成另一部裝置匯入的版本。

## 3. Sign-in

**Decided:** DIME offers Google Drive and OneDrive. The user signs in and authorizes the app, for both services, as on every device. DIME does not look for synced folders, and the user does not need the sync program of a service. The permissions are in section 8 of the shared design.

Only `DIMESettings.exe` signs in and uses the network. The text service DLL does neither. DIME has no network code for this today.

**Proposed:**

- The sign-in opens the browser of the system. `DIMESettings.exe` waits for the answer on a loopback address of this PC, and uses PKCE. **Doc:** [Google](https://developers.google.com/identity/protocols/oauth2/native-app) supports the loopback address for desktop programs. [Microsoft](https://learn.microsoft.com/en-us/entra/identity-platform/reply-url) supports `localhost` redirect addresses.
- DIME keeps the refresh token in a file of the user that the Windows data protection interface (DPAPI) encrypts. **Doc:** [typically only the same user on the same PC can decrypt it](https://learn.microsoft.com/en-us/windows/win32/api/dpapi/nf-dpapi-cryptprotectdata). Other programs of the same user can ask Windows to decrypt it.
- The Scheduled Task runs only while the user is signed in to Windows. A task that runs without a sign-in (S4U) has no access to encrypted files (Microsoft documentation).
- DIME uses the proxy settings of the user. **Not tested:** a proxy that asks for a password, a proxy script, and a firewall that blocks `DIMESettings.exe`.

### Registration

- **Decided:** DIME and LIME use one common registration at each service. It is a new registration.
- **Decided:** registration steps, IDs and keys stay out of the public repositories. The official builds add the values at build time, from the protected secrets of GitHub Actions.
- A build from the source, a fork and a pull request from a fork do not get these values. In such a build the sync is not available, and the 同步 page says so. Everything else works. Who wants the sync in such a build adds an own registration. That build then probably does not see the files of the official builds (**not tested**).
- A desktop program cannot keep a secret. **Doc:** Google still gives a desktop client a client secret and uses it in the token request, and [says](https://developers.google.com/identity/protocols/oauth2) that it is not treated as a secret in this case.
- **Open:** the [Google API terms](https://developers.google.com/terms) say that developer credentials may not be embedded in open source projects, and the [OAuth policies](https://developers.google.com/identity/protocols/oauth2/policies) say never to commit them to a public repository. Build-time addition meets the second rule. It does not fully answer the first: the released program holds the values, and a user can read them from it. Whether this meets the terms is not established.

### How long a sign-in lasts

| Service | From the documentation |
|---|---|
| Google | With the publishing status "Testing", the refresh token [expires after 7 days](https://developers.google.com/identity/protocols/oauth2), so the registration must be "In production". A token also ends after six months without use, after a revocation, and when more than 100 tokens exist for one account and client |
| Microsoft | [90 days](https://learn.microsoft.com/en-us/entra/identity-platform/refresh-tokens), and each use gives a new token. A password change or an administrator can end it. Some sign-ins through an outside identity provider get 12 hours |

A PC that is off for months must therefore sign in again. DIME then says so. Learned words stay on the PC and go out with the next sync.

### Checks of the services

- Google: `drive.file` is a [non-sensitive permission](https://developers.google.com/workspace/drive/api/guides/api-specific-auth). To show its name and logo, the registration needs [brand verification](https://developers.google.com/identity/protocols/oauth2/production-readiness/brand-verification), with a home page, a privacy policy and a verified domain.
- Microsoft: in many organizations a user [cannot consent to a multitenant app without a verified publisher](https://learn.microsoft.com/en-us/entra/identity-platform/publisher-verification-overview), and an administrator must approve it. Publisher verification needs a Microsoft partner account.
- OneDrive of work and school accounts: Microsoft documentation says that the [app folder permission is for personal accounts](https://learn.microsoft.com/en-us/graph/permissions-reference). Without it, DIME would need access to all files of the user. **Not tested**, and the choice is **open**.

## 4. Files at the service

- **Replace a file:** DIME uploads new content to the same file. No local cloud folder and no replace on disk is needed.
- DIME builds a database locally, closes it in rollback journal mode with no side file, and uploads it. It downloads a file and checks it before it opens it.
- A failed or incomplete download counts as "cannot be read". A list of files that fails or is incomplete never counts as "no files".
- **Proposed:** right before it uploads `main.db`, the runner reads its version at the service again. If it changed, DIME uploads nothing and starts again in its next run.
- DIME updates a file by its ID. If there are two files of one name, the runner handles them as the shared design says (section 6, rule 3).
- **Doc:** [Microsoft Graph](https://learn.microsoft.com/en-us/graph/api/driveitem-createuploadsession) can refuse an upload if the file changed (`if-match`). No such condition was found in the documentation of Google Drive. The design does not need it.
- When a service slows or refuses requests, DIME waits and tries again later. **Proposed:** the Scheduled Task starts with a random delay, so that devices do not all start in the same minute.

**Cost and limits.** There is no cost for the user. **Doc:** a project on the standard level of the Drive interface [never gets Google Cloud charges](https://developers.google.com/workspace/drive/api/guides/limits), and the charges from April 1, 2027 apply to projects on the paid level. The limit is 1,000,000 quota units in a minute for all users together, and 325,000 for one user. LIME estimates about 1,500 units for a daily sync of one device.

**Wrong clocks and dates.** No clock decides which change wins: versions do. The date only plans the runs, in the local time zone. A claim is valid for 10 minutes (**decided**), counted from when this PC first saw it.

## 5. Device ID

**Proposed:** DIME gives each Windows user a random device ID. It is in the name `bridge-<id>.db`. The device name is inside the file. A restore or a copy of `lime.db` must not give the ID to a second device, so a restore makes a new ID and reads `main.db`.

The bridge of DIME is never cleaned up. DIME keeps **proposed** 3 old copies of it, named by version, and deletes only its own. As the runner, DIME checks each file and recovers a damaged or old one (shared design, section 3).

## 6. Setup screens [to build]

All labels are **proposed**.

**同步頁面（預設關閉）**

| Element | Label |
|---|---|
| Switch | 每日同步 |
| Service list | 雲端服務：Google Drive、OneDrive |
| Buttons | 登入、登出 |
| Account | 帳號（顯示已登入的帳號） |
| Button | 開始同步、立即同步 |
| Status | 上次合併時間、上次錯誤 |
| Device list | 裝置清單：名稱、類型、上次同步日期 |
| Button on a device | 移除裝置 |
| Note | 同步檔案包含您輸入、加入或刪除過的詞語、設定與匯入的碼表，且沒有密碼或加密。能存取此帳號的人都能讀取。 |
| In a build without a registration | 此版本沒有雲端同步。 |

**First device or join**

**Decided:** the setup is the same as on a phone, also right after a fresh installation. DIME finds out by itself if this is the first device. The user is not asked. DIME lists its files at the service, shows the account and what it found, and then seeds or joins. The user can skip the setup and do it later on the 同步 page. Typing works without it. Learned words on this PC stay in both cases and are merged with those of the group.

| DIME finds | Message, and what DIME does |
|---|---|
| No files | 「（帳號）」還沒有同步資料，此裝置是第一部裝置。Seeds the folder |
| A sync group | 顯示裝置清單與上次同步日期。Reads the table notes of `main.db`, gets the imported tables from `tables`, merges the records and writes its own bridge. It never seeds over a group |
| Bridges without a usable `main.db` | 同步資料不完整，將從各裝置的資料重建。Builds `main.db` from the bridges, and gets the tables of the notes |
| Newer format | 請更新 DIME。此裝置的資料未變更。 |
| No answer from the service | 無法連接雲端服務，稍後再試。Does not seed and does not join |

**Proposed:** the group has a random ID inside its files. DIME never merges two groups without a question, for example after a change of the account.

**Other messages**

| State | Message |
|---|---|
| Seed finished, after the service accepted the files | 請在其他裝置開啟同步，並選擇相同的服務與帳號。 |
| The authorization ended | 請重新登入雲端服務。 |
| This device was removed | 此裝置已從同步清單移除，同步已停止。 |
| Before 移除裝置 | 要移除這部裝置嗎？它教過其他裝置的內容會保留。移除不會停止它存取雲端資料夾。 |
| After a restore | 已還原，同步已暫停。重新開啟同步後，還原時移除的內容可能回來。 |

- The device list comes from local copies of the bridges.
- **Proposed:** where the service has not accepted an upload, DIME says so and does not claim success.

## 7. Open and not tested

**Open for the owner:** the questions in section 2 of the shared design, and these:

- How the Google credential terms fit an open source program (section 3).
- What OneDrive work and school accounts get, and whether to verify the publisher.

**Not tested:**

- The whole sign-in and file access. No registration was made.
- Whether DIME and LIME see the same files with one common registration, above all with `drive.file` and different client types.
- How soon an uploaded file appears in the list on another device.
- How Google Drive behaves when two devices upload one file.
- The real number of requests of a daily sync, and the limits of OneDrive.
