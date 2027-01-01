# Daily sync of DIME 2 on Windows

This page has only the Windows parts. The files, the daily run, the merge rules and the setup steps are in the shared design, [DESIGN_MERGE_SYNC.md](https://github.com/jrywu/lime-core/blob/jrywu/lime-core-common/docs/DESIGN_MERGE_SYNC.md) of lime-core. LIME has its parts in [`docs/LIME_MERGE_SYNC.md`](https://github.com/lime-ime/limeime/pull/413).

**Marks.** **Decided**: the owner said it or confirmed it. **Proposed**: the owner has not answered. **Open**: not decided. **Doc**: vendor documentation, read on January 1, 2027. **Checked**: a read-only check on one Windows 11 PC. **Not tested**: neither.

**State: design only.** Nothing of the sync is built or tested. DIME has no call of the sync functions of lime-core today.

## 1. Rules for DIME

- **Decided:** the sync is off until the user turns it on. Typing and learning work the same with and without it.
- **Decided:** the 大易 of Windows is outside the sync. DIME must not send or apply rows with the context `@#dayi/`. The 大易 of LIME syncs between LIME devices, and DIME must keep those records. Words that a user learned while typing with Windows 大易 carry no input method, so they cannot be told apart. They travel.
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

The merge is one write transaction in `lime.db`, and typing uses the database at the same time. A large first merge of `main.db` can delay a learning write. Not measured.

## 3. Finding the cloud folders

| Service | Way to find the folder | Source and limit |
|---|---|---|
| OneDrive | Registry `HKCU\Software\Microsoft\OneDrive\Accounts\Personal` and `Business<n>`, value `UserFolder`. Environment variables `OneDriveConsumer`, `OneDriveCommercial`, `OneDrive` | **Checked:** they exist. A `Business<n>` key can have no `UserFolder`. `OneDrive` can point to a work or school folder. No Microsoft page that defines them was found, so they are not a promised interface |
| Dropbox | `%APPDATA%\Dropbox\info.json` or `%LOCALAPPDATA%\Dropbox\info.json`, keys `personal` and `business`, value `path` | **Doc:** [Dropbox help](https://help.dropbox.com/installs/locate-dropbox-folder). The folder can have another name and place. **Not tested** |
| iCloud Drive | A folder in the user profile | **Doc:** [Apple](https://support.apple.com/guide/icloud-windows/icw0144825a5/icloud) gives `C:\Users\<user>\iCloud Drive`, and version 14 or later lets the user choose another NTFS place. **Checked:** the folder can also be `%USERPROFILE%\iCloudDrive`, so look for both names. No documented way finds a moved folder |
| Google Drive | No reliable way found | **Doc:** [Google](https://support.google.com/drive/answer/13401938?hl=en): streaming uses a virtual drive, mirroring uses a folder. No drive letter, folder name or lookup is given. **Checked:** the streaming drive appears as a volume whose label contains the account address |

Windows also has `SyncRootManager` registry keys. **Doc:** [Microsoft](https://learn.microsoft.com/en-us/windows/win32/shell/integrate-cloud-storage) describes the keys that a provider writes. It does not say that other programs may read them to find folders. **Checked:** not every service with a folder has an entry. So DIME does not use them.

**Proposed:**

- Look in the order of the table, and offer each folder that exists and can be listed.
- Offer 其他資料夾 for all other cases, which includes Google Drive for now.
- Do not show or log a volume label or an account address.
- Where a service has more than one account, the user chooses the account. DIME does not store account names in the sync files.

## 4. Folder access

**Replace a file.** lime-core cannot replace a file today: its publish step never replaces (`src/lime_files.rs`, `src/files.rs` in lime-core). Fixed names need a replace step.

- The replace can fail while the sync program or a scanner holds the file. Retry for a short time, as the publish step does for access and sharing errors.
- Build the file on the same volume, outside the cloud folder if possible. A file in the cloud folder can be uploaded before it is complete.
- A replace in one step on the disk does not make the upload safe. How each service uploads a replaced file is **not tested**.

**Files that are not downloaded.** A cloud file can show its name, size and date and have no local content (**not tested** here). A read can block, and it fails without a network.

- Only the sync process reads the cloud folder. The text service never does.
- DIME copies each file to a local folder before it opens it. A copy that fails counts as "cannot be read": the runner then publishes nothing.

**SQLite side files.** A `-journal` or `-wal` file beside a replaced database can damage it. DIME publishes only closed files in rollback journal mode, with no side file, and never opens a database in the cloud folder.

**Wrong clocks and dates.** The clock of the PC gives the change time. "Once per calendar day" uses the local time zone.

## 5. Device ID

**Proposed:** DIME gives each Windows user a random device ID. It is in the name `bridge-<id>.db`. The device name is inside the file. A restore or a copy of `lime.db` must not give the ID to a second device, so a restore makes a new ID and reads `main.db`.

## 6. Setup screens [to build]

All labels are **proposed**.

**同步頁面（預設關閉）**

| Element | Label |
|---|---|
| Switch | 每日同步 |
| Service list | 雲端服務：iCloud Drive、OneDrive、Google Drive、Dropbox、其他資料夾 |
| Account, where there is more than one | 帳號 |
| Button | 立即同步 |
| Status | 上次合併時間、上次錯誤 |
| Device list | 裝置清單：名稱、類型、上次同步日期 |
| Button on a device | 移除裝置 |
| Note | 同步檔案包含您輸入過的詞語，且未加密。 |

**Setup steps and messages**

| State | Message |
|---|---|
| `main.db` is good | 找到同步資料。確認後加入此裝置。（顯示裝置清單） |
| A bridge exists, or `main.db` is not complete or not downloaded | 同步資料尚未下載完成，請稍候。 |
| Newer format | 請更新 DIME。此裝置的資料未變更。 |
| Nothing found | 這是第一部裝置嗎？（否：重新選擇服務，或稍後再檢查） |
| Seed finished, only where the service reports the upload | 請在其他裝置開啟同步，並選擇相同的服務與帳號。 |
| This device was removed | 此裝置已從同步清單移除，同步已停止。 |
| Before 移除裝置 | 要移除這部裝置嗎？它教過其他裝置的內容會保留。 |
| After a restore | 已還原，同步已暫停。重新開啟同步後，還原時移除的內容可能回來。 |

- The device list comes from local copies of the bridges.
- **Proposed:** where DIME cannot tell that the upload is complete, it says so and does not claim success.

## 7. Open and not tested

**Open for the owner:** the questions in section 2 of the shared design.

**Not tested:**

- Whether a folder belongs to a signed-in account. A folder can stay after sign-out. DIME then writes files that are never uploaded.
- The name and place of the shared folder in each service. DIME and LIME must use the same ones.
- Whether the iCloud folder that an iPhone app writes is visible on Windows, and whether DIME can write there. A folder that DIME creates may be invisible to the iPhone app.
- Whether a phone app with a limited permission of Google Drive can see files that DIME put into the local folder.
- A general way to see that an upload is complete.
