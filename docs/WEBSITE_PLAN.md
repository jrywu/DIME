# DIME website plan

This document gives the page list of the website and the open points.
The home page is `docs/website/index.html`. The manual pages do not exist yet.

## Files

- `docs/website/` contains only the website. Publish this folder with a GitHub Pages workflow.
- The other documents in `docs/` stay in place. They do not become part of the website.
- `docs/website/assets/lime-logo.png` is an exact copy of `docs/assets/lime-icon.png` from `lime-ime/limeime`. Do not change it.
- `scripts/crop_website_pictures.py` cuts the pictures of the first view from `txt/website-source/`.
- `scripts/capture_website.mjs` takes the pictures in `txt/website-preview/`.

All links between the files of the website are relative. You can move the folder without a change.

## Proposed manual pages

The groups follow the manual of LIME.

| Group | No. | Title | Content |
| --- | --- | --- | --- |
| 開始 | 00 | 手冊首頁 | 依您要做的事，找到對應的頁面。 |
| 開始 | 01 | 安裝與升級 | 安裝、升級、移除 DIME，以及只保留需要的輸入法。 |
| 日常使用 | 02 | 打字與選字 | 候選視窗、快捷鍵、萬用字元、標點、聯想字和表情符號。 |
| 日常使用 | 03 | 智慧選字 | 開啟智慧選字、修改字詞、新增自己的詞，以及 DIME 記住哪些字詞。 |
| 日常使用 | 04 | 各輸入法的用法 | 大易二碼、行列自動上字、注音符號表、倉頡符號碼和自建輸入法。 |
| 日常使用 | 05 | 設定 | 說明外觀、聲音與通知、輸入設定的每個選項。 |
| 資料與進階 | 06 | 自建詞庫 | 新增、檢查、匯入和匯出自己的字詞。 |
| 資料與進階 | 07 | 備份與還原 | 備份資料、換電腦、還原 LIME 的備份檔和刪除學習紀錄。 |
| 資料與進階 | 08 | 自訂碼表 | 載入 .cin 碼表，以及碼表和聯想詞彙表的格式。 |
| 支援 | 09 | 疑難排解 | 輸入法沒有出現、升級後仍是舊版、查不到字等問題的處理步驟。 |
| 支援 | 10 | 常見問題 | 簡短回答跨主題的問題，並列出已知限制。 |
| 說明 | 11 | 隱私說明 | DIME 記錄什麼、存在哪裡，以及如何刪除。 |
| 說明 | 12 | 授權 | 所有授權、來源、致謝和標誌聲明。只有這一頁列出這些內容。 |

The home page shows pages 01 to 08. A page for developers comes later and is not part of the manual.

## Details that the manual must give

The home page leaves out these details. Put each detail on the page in the table.

| No. | Detail |
| --- | --- |
| 01 | Check that the publisher is 「SignPath Foundation」 before you select 「是」. |
| 02 | 聯想字 shows the words that often follow the last character. It learns which words the user types one after the other, and how often. |
| 02 | The switch for 聯想字 in 「輸入設定」 has the name 「提示聯想字詞」. The settings hide it while 智慧選字 is on, and no 聯想字 appear. |
| 02 | 聯想預選 compares only the first page of the candidate list, and only words with two characters. |
| 02 | 聯想預選 does not change the selection key of a candidate. Enter sends the highlighted candidate. |
| 02 | 字根反查 shows nothing while 智慧選字 is on. This comes from the code. Test it before you write it. |
| 04 | In 倉頡, codes that start with Z give symbols. For example, `zbc` gives ①. |
| 05 | 行列 30 can use the characters of CJK extensions A to J, and 注音 those of extensions A and B. The computer must have a font for these characters. |
| 05 | The user selects either 聯想預選 or 智慧選字 for each input method. |
| 05 | 繁簡轉換 converts each character separately. It does not look at the word. |
| 07 | From LIME, use a complete backup. |
| 07 | The backup file is not encrypted. Keep it in a safe place. |
| 07 | DIME adds the learning records of a LIME backup to the personal data. DIME and LIME share the data only through a backup file. |
| 11 | See the outline in the next section. |
| 12 | The home page shows the logo of LIME. Give the source of the logo here, together with the license of LIME. |

## Outline of page 11, 隱私說明

The order follows the privacy page of LIME. The parts about Android and iOS do not apply.
Do not copy the text of LIME. The page opens with one sentence: DIME works without a network and does not send what you type.

1. **輸入學習資料**
   - 智慧選字 records the characters and words that you select from the candidate list, and the words that you add.
   - 智慧選字 does not record a suggestion that you accept without a change.
   - In 大易二碼模式, DIME also records the text that you send with Enter.
   - 倉頡 records how many times you select each character, also without 智慧選字.
   - DIME records the emoji that you use, so that it can show them first.
   - 聯想字 records which words you type one after the other, and how often.
   - DIME records nothing from a password field or a private window. Part 5 gives the details.
   - DIME keeps these records only in the personal data on your computer.
2. **使用者詞庫與設定**
   - The words that you add, the tables that you load and the settings stay on your computer.
3. **備份檔由您保管**
   - DIME writes the backup file to the place that you select. DIME does not upload it.
   - The backup file is not encrypted. It contains words that you typed. Keep it in a safe place.
   - Before each restore, DIME makes a backup of the present data. It keeps the last five.
   - DIME and LIME share data only when you restore a backup file. There is no automatic transfer.
   - LIME can restore a DIME backup only if that version of LIME supports the new format.
4. **網路使用**
   - DIME does not connect to the network. It does not send your keys, your text or the learned words.
5. **密碼欄位和私密視窗**
   - In a password field, DIME does not compose text, show candidates or learn.
   - In a private window of a browser, DIME converts text as usual, but it does not learn.
   - If an application does not mark the purpose of a field, DIME possibly cannot recognize the field or the window.
6. **刪除資料**
   - DIME cannot delete only the learning records or one added word. You can delete the complete personal data.
   - This also deletes the words that you added and the counts of 倉頡.
   - Give the steps of the section 「刪除學習紀錄」 in the README.
   - The automatic backups and your own backup files also contain learning records. Delete them if you do not need them.
   - If you remove DIME, the personal data stays on the computer.

## Differences from the manual of LIME

- 「管理輸入法」 becomes 「各輸入法的用法」, because DIME installs all input methods at once.
- 「智慧選字」 gets its own page, because it has its own keys and rules.
- 「進階自訂」 becomes 「自建詞庫」 and 「自訂碼表」, because most users need only the first.

## Points to complete before publication

- Publish the website only together with the DIME 2.0 that contains the learning of 聯想字. Compare the texts about 聯想字 with that version.
- Replace the README links in the section 「使用手冊」 and the link 「授權」 with links to the new pages.
- Check that the latest release is DIME 2.0. The download links always give the latest release.
