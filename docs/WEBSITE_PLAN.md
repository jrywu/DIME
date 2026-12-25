# DIME website plan

This document gives the page list of the website and the open points.
The home page is `docs/website/index.html`. The manual pages are in `docs/website/manual/`.

## Files

- `docs/website/` contains only the website. Publish this folder with a GitHub Pages workflow.
- The other documents in `docs/` stay in place. They do not become part of the website.
- `docs/website/assets/lime-logo.png` is an exact copy of `docs/assets/lime-icon.png` from `lime-ime/limeime`. Do not change it.
- `scripts/crop_website_pictures.py` cuts the pictures of the first view from `txt/website-source/`.
- `docs/website/licenses/` contains exact copies of `LICENSE.md` and of the license files in `installer/`. `DIME-LICENSE.txt` has a BOM in addition.
- `scripts/build_manual.py` writes the shared parts of the manual pages and checks all links and pictures.
- `scripts/crop_manual_pictures.py` cuts the pictures of the manual from `txt/website-source/manual/`.
- `scripts/capture_website.mjs` takes the pictures in `txt/website-preview/`.

All links between the files of the website are relative. You can move the folder without a change.

## Manual pages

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

## Facts that must stay equal

Each fact has one main page. Other pages give only a short sentence and a link.

| Fact | Main page |
| --- | --- |
| What DIME records, and when it records nothing | 隱私說明 |
| How to delete the records | 備份與還原 |
| The meaning and the default value of each option | 設定 |
| The keys of 聯想字 and 聯想預選 | 打字與選字 |
| Licenses, sources and logos | 授權 |

The order of the candidates never changes because of use. This also applies to emoji. Only the list of 聯想字 changes its order.

## Pictures to replace

Make these pictures with the final DIME 2.0, in light and dark. The pictures must not show personal data.

- Settings: 重碼選字方式, 外觀設定, 自建詞庫, 載入碼表, and 備份與還原. The present pictures are light only, and the text in them is small.
- Input: the candidate list, closed and open. The present pictures are light only.
- Missing: the Windows question with the publisher SignPath Foundation, the list of 聯想字, 聯想預選, the marked word in 智慧選字, 二碼模式, the symbol table of 注音, the emoji, and the language options of Windows.

## Differences from the manual of LIME

- 「管理輸入法」 becomes 「各輸入法的用法」, because DIME installs all input methods at once.
- 「智慧選字」 gets its own page, because it has its own keys and rules.
- 「進階自訂」 becomes 「自建詞庫」 and 「自訂碼表」, because most users need only the first.

## Points to complete before publication

- Publish the website only together with the final DIME 2.0. Compare the texts about 聯想字 with that version.
- Copy the license files to `docs/website/licenses/` again, and compare the page 授權 with the section 「碼表來源與授權」 of the README.
- Check that `docs/CODE_SIGNING_POLICY.md` is in `master`. The page 授權 links to it.
- Check that the latest release is DIME 2.0. The download links always give the latest release.
