# Daily sync of DIME 2 on Windows

This page has only the Windows parts. The files, the daily run, the merge rules and the setup steps are in the shared design, [DESIGN_MERGE_SYNC.md](https://github.com/jrywu/lime-core/blob/jrywu/lime-core-common/docs/DESIGN_MERGE_SYNC.md) of lime-core. LIME has its parts in [`docs/LIME_MERGE_SYNC.md`](https://github.com/lime-ime/limeime/pull/413).

**Marks.** **Decided**: the owner said it or confirmed it. **Proposed**: the owner has not answered. **Open**: not decided. **Doc**: vendor documentation, read on January 1, 2027. **Not tested**: neither.

**State: design only.** Nothing of the sync is built or tested. DIME has no call of the sync functions of lime-core today.

## 1. Rules for DIME

- **Decided:** the sync is off until the user turns it on. Typing and learning work the same with and without it.
- **Decided:** the 大易 of Windows is outside the sync. The 大易 of LIME syncs between LIME devices, and DIME must keep those records.
- **Proposed:** a filter on the context `@#dayi/` is not enough. Windows 大易 also stores words under the key prefixes `#d/` and `#e/` (`src/DayiTwoCode.cpp`), and LIME uses the same prefixes. So DIME filters by the source program. It does not send its own rows with `@#dayi/`, `#d/` or `#e/`, also when it is the runner. It passes on such rows of LIME unchanged and does not apply them to its own `lime.db`. A pair word can also hold such a key.
- **Decided:** 大易, 行列, 注音 and 倉頡 stay in DIME when another device removes them.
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

DIME does not meet this today ([issue 280](https://github.com/jrywu/DIME/issues/280)). `src/SmartSelection.h` tries to save a picked word with sleeps from 50 to 1600 ms and then gives up, and the caller ignores the failure. The word is dropped after about 10 seconds of a write lock, and after about 3.4 seconds if reads are locked too. 還原 of a LIME backup in DIME Settings already merges in one write transaction.

**To build:** keep a busy job and try it again later, and keep the generation check. The sync merges in short transactions.

### Imported tables

**Decided:** a table that the user imported is one `.limedb` file in the folder `tables` of the cloud folder. Only a note goes through the sync files (shared design, section 3). The upgrade of a table is not part of the sync.

**Code:** DIME does not keep its imported tables in `lime.db`, and it has no function that reads or writes a LIME table file.

- An import of a main table writes a `.cin` file in `%APPDATA%\DIME`, for example `Generic.cin` for 自建 (`src/ConfigDialog.cpp`, `src/SetupCompositionProcesseorEngine.cpp`). The custom phrase lists are `*-CUSTOM.txt` files with compiled `*-CUSTOM.cin` files.
- DIME types with these files. From `lime.db` it reads only the 行列 and 注音 tables (`src/TableDatabase.h`) and the 大易 table. A 自建 table of LIME that is installed in `lime.db` therefore does not change typing in DIME.
- The `.limedb` that DIME Settings writes and restores is a backup of all data (`src/DIMESettings/SettingsWindow.cpp`). A table file has the same extension and another content.

So DIME needs one of these, and the choice is **open**:

1. **Proposed:** DIME converts at both ends. It writes a table file from its imported `.cin` file, and writes a received table back to a `.cin` file. Whether a `.cin` header and a LIME table hold the same settings is **not checked**.
2. DIME takes no part in imported tables, and passes the notes on.

**Open:** whether the custom phrase lists are imported tables in this sense.

`main.db` has no table rows and no language model, only the learned records, the removals and the table notes (shared design, section 3). What DIME does with its own imported tables, which are outside `lime.db`, is **open**.

**The Windows 大易 table** never leaves the PC. DIME builds it from the file of Windows and keeps it in `lime.db` (`src/TableDictionaryEngine.h`). A backup of the user can carry it. A `Dayi.cin` that the user imported is a file of the user, but DIME cannot tell whether its content came from Windows. **Proposed:** DIME does not send any 大易 table.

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
| Note | 同步檔案包含您輸入過的詞語，且未加密。 |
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
