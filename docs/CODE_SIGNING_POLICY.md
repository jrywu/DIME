# Code signing policy（程式碼簽章政策）

Free code signing provided by [SignPath.io](https://about.signpath.io), certificate by [SignPath Foundation](https://signpath.org).

DIME 的免費程式碼簽章由 [SignPath.io](https://about.signpath.io) 提供，憑證由 [SignPath Foundation](https://signpath.org) 提供。

## 簽章範圍

正式發行版本的 `DIME.dll`、`DIMESettings.exe`、安裝程式的自訂動作 DLL、兩個 MSI 檔和 `DIME-Universal.exe` 都有簽章。Windows 顯示的發行者是 SignPath Foundation。開發版本，以及開始簽章之前的版本，沒有簽章。

The files of a release have a signature: `DIME.dll`, `DIMESettings.exe`, the custom action DLL files of the installer, both MSI files, and `DIME-Universal.exe`. Windows shows SignPath Foundation as the publisher. Development builds, and releases before the first signed release, have no signature.

## 成員與職責（Team roles）

- 提交者與審查者（Committers and reviewers）：[jrywu](https://github.com/jrywu)
- 簽章核准者（Approvers）：[jrywu](https://github.com/jrywu)

其他人提出的變更，須由審查者檢查後才能合併。每個正式發行版本的簽章，都須由核准者手動核准。

A reviewer checks each change of another person before the merge. An approver approves the signatures of each release by hand.

## 隱私權聲明（Privacy policy）

This program will not transfer any information to other networked systems unless specifically requested by the user or the person installing or operating it.

除非使用者、安裝者或操作者明確要求，本程式不會將任何資訊傳送到其他連網系統。

- DIME、DIME 設定程式和安裝程式沒有傳送或下載資料的功能，也不檢查更新。
- DIME 將學習紀錄和您新增的詞存放在您電腦的 `%APPDATA%\DIME\Database`，將設定和自訂碼表存放在 `%APPDATA%\DIME`。這些檔案未加密。Microsoft Store 的應用程式可以讀取個人詞庫。
- 備份檔只在您使用備份功能時建立，並存放在您選擇的位置。還原前的自動備份存放在 `%APPDATA%\DIME\Database\Safety`。
- 移除 DIME 時，安裝程式會保留這些個人資料。您可以自行刪除。
- Windows 檢查數位簽章時，可能自行連線到憑證機構。

In English:

- DIME, its settings program, and its installer have no function that sends or downloads data. They do not check for updates.
- DIME keeps the learned words and your own words in `%APPDATA%\DIME\Database` on your PC. It keeps the settings and your own tables in `%APPDATA%\DIME`. These files are not encrypted. Microsoft Store applications can read the learned words.
- DIME makes a backup file only if you use the backup function, and saves it in the place that you select. The automatic backup before a restore is in `%APPDATA%\DIME\Database\Safety`.
- The removal of DIME keeps this personal data. You can delete it.
- Windows itself can connect to a certificate authority when it checks a signature.
