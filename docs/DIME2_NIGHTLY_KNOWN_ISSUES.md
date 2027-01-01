# DIME 2 nightly: test status and known issues

`scripts/Update-DimeNightlyReadme.ps1` copies this file into the DIME 2 nightly block of `README.md`.
Update this file on `jrywu/dime-2.0` before each publish.

- Set the source commit to the `dimeCommit` value in `manifest.json` of the nightly run. The publish stops if the values differ.
- Write each item on one line that starts with `- `. The script makes a link from each issue number.
- Remove an issue when the package contains the correction and the correction is confirmed.
- The items appear in the README. Write them for users, in Traditional Chinese.

適用原始碼：58d27a0be7a4b348b5b03df1fb81a4981a987dc6

## 測試狀態

- 安裝程式自動測試：2693 項全部通過。
- 單元測試：有 5 項失敗，見下方已知問題。
- 虛擬機器檢查（Windows 11 x64）：通過。檢查中發現 #295 和 #296。
- 尚未檢查：32 位元 Windows 上的 `DIME-32bit.msi`、ARM64，以及 ZIP 檔內容（只比對過 ZIP 的雜湊值和其中的 EXE）。

## 已知問題

- 部分項目可能已在本版修正，狀態仍在確認中。
- #296 用過 DIME 的程式會占用 `lime.db`，升級、修復或移除時，安裝程式可能要求重新啟動。
- #295 用 MSI 修復後，安裝套件的一個登錄機碼會消失。目前未發現影響打字、修復或移除。
- #285 在 Windows「時鐘」的計時器名稱欄位，智慧選字不會使用學過的字詞。
- #281 資料庫長時間寫入時，表情符號的使用次數可能少記（尚未重現）。
- #269 升級或移除可能留下舊版的安裝快取和登錄機碼（本版已加入修正；除 #295 的情形外，虛擬機器檢查通過）。
- #265 安裝、修復、升級或移除結束時，安裝程式直接關閉，沒有完成畫面。
- #263 備用的舊設定視窗沒有標示「夜間建置」。
- #262 使用者沒有 `%APPDATA%\DIME` 資料夾時，無法用命令列載入碼表。
- #261 部分說明文字所指的檔名，與實際安裝的檔案不符。
- #255 安裝程式的修復進度頁面顯示 `[1]`、`[9]` 等代碼。
- #254 夜間建置的安裝程式頁面標題被截斷。
- #214 DIME 2.0 不會帶入 DIME 1.3 學到的字詞和自行新增的詞。
- #200 升級時，若有程式正開著碼表檔，重新啟動後該碼表可能消失。
- #184 重複更新設定檔權限時，有少量記憶體未釋放。
- #183 安裝失敗並復原後，輸入法的註冊狀態可能不一致。
- #182 輸入法註冊失敗時，安裝程式仍可能顯示成功。
- #181 自建詞庫匯出失敗時，可能截斷原有的匯出檔。
- #180 資料庫無法使用時，內建倉頡可能沒有候選字。
- #179 資料庫忙碌時，智慧選字送出文字可能讓應用程式暫時停住。
- #178 新增的學習詞可能改變 ↓ 鍵清單中原有詞的位置。
- #177 萬用字元查詢的候選字可能依使用次數排列，而不是碼表順序。
- #175 診斷版本的記錄檔可能包含輸入的文字，且讀取權限過寬。
- #174 無法判斷欄位是否私密時，DIME 仍可能學習。
- #173 程式結束或寫入失敗時，剛完成的選字學習可能遺失。
- #172 早期試用版的資料庫改名若中斷，可能遺失部分已儲存的資料。
- #171 啟動時更新設定檔，可能覆蓋原有的設定。
- #170 個人和內建資料庫都無法使用時，還原可能未先備份就取代現有檔案。
- #169 還原期間在其他程式學到的字詞可能遺失。
- #168 匯入 UTF-16BE 編碼的自建詞庫，文字可能錯亂。
- #167 行首有空白的自建詞可能沒有生效。
- #166 調整設定視窗大小或切換輸入法時，可能遺失尚未儲存的詞庫編輯。
- #165 自建詞庫儲存失敗時，設定畫面和輸入法使用的內容可能不一致。
- #163 自建詞庫讀取失敗後再儲存，可能覆蓋原有詞庫。
- #154 #155 在《魔獸世界》無法輸入中文（本版已加入修正，尚未在遊戲中確認）。
- #141 Oracle SQL Developer 4.2 的候選字視窗可能位置錯誤或沒有出現（修正尚待回報者確認）。
- #286 #288 #289 #291 #292 #293 自動測試的問題：5 項單元測試失敗，另有 1 項曾有一次沒有結束。
