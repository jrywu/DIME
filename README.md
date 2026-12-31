# DIME 輸入法

<p>
  <img src="docs/DIME_Logo.png" alt="DIME 標誌：銀色硬幣上有藍色的 DIME 字樣" width="128" height="128" />
</p>

[![Windows](https://img.shields.io/badge/Windows-10%20%7C%2011-blue)](https://github.com/jrywu/DIME)
[![Test](https://github.com/jrywu/DIME/workflows/Test/badge.svg)](https://github.com/jrywu/DIME/actions/workflows/DIME_tests.yml)
[![Build](https://github.com/jrywu/DIME/workflows/Build/badge.svg)](https://github.com/jrywu/DIME/actions/workflows/build_installer.yml)

DIME 是一套適用於 Windows 10/11 的輸入法框架，支援多種中文輸入法，包含大易、行列、注音、倉頡、自建輸入法。DIME 2.0 需要 Windows 10 以上版本，Windows 8 請使用 v1.3。

## 功能特色

- **智慧選字**
  - 依上下文從重碼字中選出建議字，繼續輸入時會自動調整尚未確認的文字
  - 記住您選過的字詞，之後優先建議
- **支援各種 Windows 電腦**
  - 支援 Intel、AMD 及 ARM 電腦，可用於桌面程式與 Microsoft Store 應用程式
- **大易輸入法**
  - 標準大易輸入法 (Windows 內建碼表或自行提供碼表)
  - 使用 Windows 內建大易碼表時，Big5 第一字集的常用字可省略四碼中的第三碼。例如「詩」可輸入 `1fg.` 或 `1f.`，「國」可輸入 `7eo5` 或 `7e5`。若有重碼，原有的三碼字會排在簡碼字前面。
  - 二碼模式：只輸入首碼和末碼就能轉換成字
  - 載入自訂 `Dayi.cin` 後，DIME 只使用碼表中的取碼方式，不會自動加入三碼簡碼。
- **行列輸入法 (行列30/行列40)**
  - 標準行列輸入法 (內建行列最新碼表)
  - 支援 Unicode CJK Ext-A~J (行列30)
- **注音輸入法**
  - 支援標準/倚天 鍵盤排列
  - 支援 Big5 繁體中文、Unicode ExtA 及 Unicode ExtAB，詳見[碼表來源](#碼表來源與授權)
- **倉頡輸入法 (倉頡三代)**
  - 內建倉頡三代碼表，收錄 CJK 擴充區的漢字
  - 可查詢完整字集，或只查詢 Big5 繁體中文
  - 以 `Z` 開頭的字碼輸入符號，例如 `zbc` 是 ①
- **自訂字根檔**
  - 所有輸入法支援自行載入 .cin 碼表
- **自建詞庫輸入**
  - 所有輸入法支援自建詞庫
  - 支援自建詞庫匯入匯出
- **支持字根反查**
  - 可與 Windows 內建輸入法互相反查
- **輕量化設計**
  - 安裝後即可使用，不必另外安裝其他軟體
- **備份與還原**
  - 將個人詞庫、設定和自訂碼表存成一個檔案，可在另一部電腦還原，也可還原 LIME 的備份檔
- **隱私保護**
  - 不連線網路，也不傳送您輸入的內容
  - DIME 會記住您選過和自行新增的字詞。使用聯想字詞或聯想預選時，也會記住哪些字詞接在前一、兩個字後面，以及次數。使用大易二碼模式時，還會記住送出的文字。這些紀錄只存在您電腦上的個人詞庫，可以[刪除](#刪除學習紀錄)
  - 在密碼欄位和瀏覽器的私密視窗中不學習。應用程式若未標示欄位用途，DIME 可能無法辨識
- **開源專案**
  - 程式碼完全公開，歡迎檢視、使用與貢獻

## 安裝

### 下載與安裝步驟

1. 下載安裝檔

   <!-- RELEASE_DOWNLOAD_START -->
   **最新穩定發行版本 DIME v.1.3.644（更新日期: 2026-05-08）**
   <!-- RELEASE_DOWNLOAD_END -->

   [DIME-Universal.zip](https://github.com/jrywu/DIME/releases/latest/download/DIME-Universal.zip)
   （單一安裝檔同時支援 x86/x64/ARM64 三種平台，安裝程式會自動偵測並安裝對應檔案）

   或依您的平台下載對應的 MSI 安裝檔：

   | 檔案 | 支援平台 |
   |------|----------|
   | [DIME-64bit.msi](https://github.com/jrywu/DIME/releases/latest/download/DIME-64bit.msi) | Windows x64/ARM64 (64位元) |
   | [DIME-32bit.msi](https://github.com/jrywu/DIME/releases/latest/download/DIME-32bit.msi) | Windows x86（32位元） |

   > **如何確認您的平台？** 「設定」→「系統」→「系統資訊」頁面，查看「系統類型」欄位。若顯示「64位元作業系統」請選 `DIME-64bit.msi`，顯示「32位元作業系統」請選 `DIME-32bit.msi`。

   ---
   <!-- DIME2_NIGHTLY_START -->
   <!-- DOWNLOAD_START -->
     <details>
     <summary><b>最新 DIME 2.0 夜間建置 (nightly build pre-release) 2.0.1138.26365 (更新日期: 2026-12-31)</b></summary>
   <!-- DOWNLOAD_END -->

   這是未經簽章的測試版本，適用 Windows 10 以上版本。這個版本只通過自動測試。安裝前請先備份 `%APPDATA%\DIME` 和 `%LOCALAPPDATA%\DIME`。

   [DIME-Universal.zip](https://github.com/jrywu/DIME/raw/refs/heads/jrywu/dime-2.0/installer/DIME-Universal.zip)
     （單一安裝檔同時支援 x86/x64/ARM64 三種平台，安裝程式會自動偵測並安裝對應檔案）

   或依您的平台下載對應的 MSI 安裝檔：

   | 檔案 | 支援平台 |
   |------|----------|
   | [DIME-64bit.msi](https://github.com/jrywu/DIME/raw/refs/heads/jrywu/dime-2.0/installer/DIME-64bit.msi) | Windows x64/ARM64 (64位元) |
   | [DIME-32bit.msi](https://github.com/jrywu/DIME/raw/refs/heads/jrywu/dime-2.0/installer/DIME-32bit.msi) | Windows x86（32位元） |

   </details>

   <!-- CHECKSUM_START -->
     <details>
     <summary><b>最新 DIME 2.0 夜間建置 (nightly build pre-release) 2.0.1138.26365 SHA-256 CHECKSUM (更新日期: 2026-12-31)</b></summary>

    | 檔案 | SHA-256 CHECKSUM |
    |------|----------------|
    | DIME-Universal.exe | `676A4551213AAF185A5FE7157FB26ED31B3C0371357FE26D036BEEFADF28B6DD` |
    | DIME-Universal.zip | `7B613637CA7C30AD05E9867D0AAF64054EA931AACF0A9F45734094149A1DC393` |
    | DIME-64bit.msi | `6751B9B21EFB4D3F184492DA02A8B79405F994FC2126D71CBB7891B0A83DD32A` |
    | DIME-32bit.msi | `6D12795066D989ADEF5EC7EC778E7CB25B8CABCD221C7951117483AD922165C2` |

   <!-- CHECKSUM_END -->
     </details>
   <!-- DIME2_NIGHTLY_END -->

2. 解壓縮 `DIME-Universal.zip` 取得 `DIME-Universal.exe` 安裝檔至任意目錄

3. **（選用）比對檢查碼：** 正式版從 v2.0 起有數位簽章，Windows 會檢查檔案是否遭到修改，您可以略過這一步。開發版本沒有簽章，建議比對。

   **最新穩定發行版本 DIME v.1.3.644 SHA-256 CHECKSUM (更新日期: 2026-05-08):**
   <!-- RELEASE_CHECKSUM_START -->    
    | 檔案 | SHA-256 CHECKSUM |
    |------|----------------|
    | DIME-Universal.exe | `CD82EC8A81B9A1E722DB8F4A64596A1E913BD20906A75B33A6A3B1D0C301271B` |
    | DIME-Universal.zip | `AF914F8CA9ED02BB2D4C1888E77FA46596DE43763AA7590B4066251518AC2317` |
    | DIME-64bit.msi | `4DA9D8FC52A782328D34DD6EA9AADFEC477AC72F2314C5E24CB62E07A0E9DFDA` |
    | DIME-32bit.msi | `95E27015FAC5557869857CD80BC930BA41B8D14BE031A9730BBD1D1055F99E37` |
   <!-- RELEASE_CHECKSUM_END -->   

   
   在 PowerShell 執行下列指令，再將結果與上方表格比對。
   ```powershell
   # 驗證 .exe 檔案
   Get-FileHash DIME-Universal.exe -Algorithm SHA256
   # 或驗證 .zip 檔案
   Get-FileHash DIME-Universal.zip -Algorithm SHA256
   # 驗證 MSI 檔案
   Get-FileHash DIME-64bit.msi -Algorithm SHA256
   Get-FileHash DIME-32bit.msi -Algorithm SHA256
   ```
   
4. 執行 `DIME-Universal.exe`。Windows 詢問是否允許變更時，請確認發行者是「SignPath Foundation」，再選擇「是」。安裝後會新增以下五種輸入法：
    - **DIME自建** - 自建 .cin 碼表輸入法
    - **DIME注音** - 注音輸入法
    - **DIME大易** - 大易輸入法
    - **DIME行列** - 行列輸入法
    - **DIME倉頡** - 倉頡三代輸入法

    > **為什麼需要系統管理員權限？** DIME 要登錄為 Windows 輸入法，供這部電腦的所有使用者使用。
    >
    > **如果顯示「未知的發行者」**，這個檔案可能是開發版本、v1.3 或更早的版本，或下載後遭到修改。請從[發行頁面](https://github.com/jrywu/DIME/releases/latest)重新下載最新的正式版。

5. 如需移除部分 DIME 輸入法，請開啟「設定」→「時間與語言」，再依 Windows 版本開啟中文（台灣）的語言選項。

   - **Windows 11**：選擇「語言與地區」，點選「中文（台灣）」旁的「⋯」，再選擇「語言選項」。
   - **Windows 10**：選擇「語言」，點選「中文（台灣）」，再選擇「選項」。

   **如果「鍵盤」清單是空的**，請先點選「新增鍵盤」，逐一加入「DIME大易」、「DIME行列」、「DIME注音」、「DIME倉頡」和「DIME自建」五種輸入法。

   在「鍵盤」清單中，點選不需要的 DIME 輸入法旁的「⋯」（Windows 10 請直接點選該輸入法），再選擇「移除」。

   **從舊版升級後移除 DIME倉頡**：升級後，按 `Windows + Space` 會看到新增的 DIME倉頡，但「鍵盤」清單可能沒有列出它。請依下列步驟移除：

   1. 在上述語言選項頁面點選「新增鍵盤」，再選擇「DIME倉頡」。
   2. 在「鍵盤」清單中，點選「DIME倉頡」旁的「⋯」，再選擇「移除」。

從舊版升級時，安裝程式會自動移除舊版。

安裝及移除都不必重新開機。從 1.2 或 1.3 版升級後，請登出再登入，或重新開機，讓所有程式使用 2.0。

### 移除

在「設定」→「應用程式」→「已安裝的應用程式」中，搜尋 DIME 並移除

## 使用說明

DIME 安裝完成後會自動新增以下五種輸入法：DIME大易、DIME行列、DIME注音、DIME倉頡、DIME自建。前四者安裝後即可使用，DIME自建則需先透過設定頁面載入自訂 .cin 碼表才能使用，碼表格式請參考[自訂碼表格式](#自訂碼表格式-cin)說明。

「DIME傳統注音」已更名為「DIME注音」，升級後會保留原有設定。如果工作列仍顯示舊名稱，可重新啟動「Windows 檔案總管」來更新顯示。

使用時，點選 Windows 工作列上的語言圖示，或按 `Windows + Space` 在已安裝的輸入法之間循環切換，選擇所需的 DIME 輸入法。

### 選字視窗

- **橫向排列**：預設由左往右顯示候選字。下圖以注音「ㄕˋ」為例，按 `→` 後，反白的候選字從「市」移到「是」。

  ![橫向候選清單收合時，第二個候選字「是」反白](docs/CANDI_HORIZONTAL.png)

  按 `↓` 或點選右側的向下箭頭，即可展開清單。每列顯示一頁，最多同時顯示五列。按 `Esc` 可收合清單。

  ![展開後顯示五列候選字，「是」仍反白，第一列顯示選字鍵](docs/CANDI_HORIZONTAL_EXPANDED.png)

- **直向排列**：候選字超過一頁時顯示捲軸，可用滑鼠滾輪、觸控板或拖曳滑桿翻頁。捲軸平時是細線，滑鼠移到上面才展開。若希望捲軸一直完整顯示，請在 Windows 設定的「協助工具」→「視覺效果」開啟「永遠顯示捲軸」。

<table>
<tr>
<td width="50%" align="center">永遠顯示（關）— 細線滑桿</td>
<td width="50%" align="center">永遠顯示（開）或滑鼠移入捲軸區域— 完整捲軸</td>
</tr>
<tr>
<td align="center"><img src="docs/CANDI_THIN_THUMB_RECT.png" alt="細線滑桿" width="100%"></td>
<td align="center"><img src="docs/CANDI_SCROLL_BAR.png" alt="完整捲軸" width="100%"></td>
</tr>
</table>

### 快捷鍵

選擇 DIME 輸入法後，可使用以下快捷鍵切換中文/英數模式及其他功能：

| 按鍵 | 功能 |
|------|------|
| Shift | 切換中英模式 |
| Shift（按住） | Shift 英數輸入模式（見[Shift 英數輸入模式](#shift-英數輸入模式-v13)說明） |
| Ctrl + Space | 切換中英模式（永遠有效） |
| Shift + Space | 切換全形/半形。須先將「全半形輸入模式」設為「以 Shift-Space 熱鍵切換」。預設為「半型」，此時按 Shift + Space 會輸入空格。 |
| Ctrl + \\ | 開啟輸入法設定頁面 |
| Ctrl + Shift + \\ | 切換繁體/簡體中文輸出（僅中文模式下有效） |

**快捷鍵設定選項：**

以下快捷鍵可在各輸入法設定頁面中調整：

**中文/英數切換方式：**
- 左右 Shift 鍵
- 右 Shift 鍵
- 左 Shift 鍵
- 無(僅 Ctrl + Space 鍵)

**全形/半形切換方式：**
- 以 Shift + Space 熱鍵切換
- 全形
- 半形

### 萬用字元
不確定字碼時，可用萬用字元代替：`*` 代表任意數量的字碼，`?` 代表一個字碼。例如在大易中，`a*` 查詢所有以 `a` 開頭的字，`*a` 查詢以 `a` 結尾的字，`a?c` 查詢中間差一碼的字。不能只輸入 `*` 或 `?`。

注音只支援 `?`，用來代替一個不確定的聲母、介音、韻母或聲調。

### Shift 英數輸入模式 (v1.3+)

在中文輸入模式下，未開始組字時，按住 Shift 鍵可直接輸入英數字元，無需切換至英文模式。

#### 基本規則

- 已經開始輸入字碼時，Shift 英數模式不作用。
- `*` 和 `?` 優先當作萬用字元。注音沒有 `*`，所以 Shift+8 直接輸入 `*`。
- 目前輸入法的字根鍵，依下表輸出。其他按鍵的輸出和英文模式相同。

#### CapsLock 與字根鍵的輸出對照

下表是預設設定的結果。

| 按鍵類型 | CapsLock OFF | CapsLock ON | 範例 |
|---------|--------------|-------------|------|
| 字母鍵 | 小寫字母 | 大寫字母 | Shift+A → `a` / `A` |
| 數字鍵（`1`~`0`） | Shift 字元 | 基礎數字 | Shift+1 → `!` / `1` |
| 其他符號鍵 | 基礎字元 | Shift 字元 | Shift+- → `-` / `_` |

> 數字鍵不是字根鍵的輸入法（如行列 30），Shift+數字鍵一律輸出 `!@#` 等符號。要在中文模式下輸入數字，建議在設定頁面將「九宮格數字鍵盤」設為輸入數字，再使用右方的數字鍵盤。

#### 數字鍵行為設定

在「輸入設定」中的「Shift英數模式數字鍵行為」可調整 Shift 英數模式下數字鍵的輸出：

| 選項 | CapsLock OFF | CapsLock ON | 說明 |
| ------ | ------------- | ------------- | ------ |
| CapsLock 關輸出符號 | Shift 字元（`!`） | 基礎數字（`1`） | **預設行為** |
| CapsLock 關輸出數字 | 基礎數字（`1`） | Shift 字元（`!`） | |
| 永遠輸出符號 | Shift 字元（`!`） | Shift 字元（`!`） | 無論 CapsLock 狀態一律輸出符號 |

#### 其他符號鍵行為設定

在「輸入設定」中，選擇「Shift英數模式其他符號鍵行為」。大易、行列、注音、倉頡和自建輸入法可分別設定。此設定不影響數字鍵。

以大易輸入法的半形模式為例，按住 Shift，依序按下這 11 個符號鍵。

```text
`-=[]\;',./
```

最後一鍵是 `/`。按下 Shift+/ 後，放開 Shift，再按空白鍵。下表列出完整的輸出結果。

| 選項 | CapsLock 關閉 | CapsLock 開啟 |
| --- | --- | --- |
| CapsLock 關輸出基礎符號（預設） | `` `-=[]\;',.? `` | `~_+{}\|:"<>?` |
| CapsLock 關輸出上排符號 | `~_+{}\|:"<>?` | `` `-=[]\;',.? `` |
| 永遠輸出上排符號 | `~_+{}\|:"<>?` | `~_+{}\|:"<>?` |

**Shift+/ 是例外。** 大易將 `?` 視為萬用字元。單獨輸入 `?` 後按空白鍵，三種設定都會輸出 `?`，不受 CapsLock 影響。

#### 使用範例

- **中英混合**：輸入「請使用」→ 按住 Shift 輸入 ` git commit ` → 輸入「命令」→「請使用 git commit 命令」。Shift 期間可連續輸入英數及空格（Shift+Space 產生空格）。
- **電子郵件**：CapsLock OFF，按住 Shift 輸入 `user`、`2`（→ `@`）、`example.com` → `user@example.com`。
- **混合數字符號**：輸入「版本」→ Shift 輸入 `v` → 放開 Shift → 數字小鍵盤輸入 `1.2` → Shift 輸入 `-beta` → 輸入「已發布」→「版本v1.2-beta已發布」。

> **注意**：當「全形/半形切換」設定為「以 Shift-Space 熱鍵切換」時，Shift+Space 保留給全形/半形切換，不會輸入空格；需放開 Shift 後按 Space 輸入空格。

### 表情符號

在「輸入設定」開啟「候選字包含表情符號」後，候選字清單會在所有字詞之後列出表情符號。

- 用選字鍵、方向鍵或滑鼠選取表情符號，方法與選字相同。大易二碼模式開啟「即時選字」時，請用數字鍵盤或滑鼠選取，因為選字鍵也用來輸入標點。
- DIME 會在個人詞庫記錄用過的表情符號，供還原到 LIME 時使用。使用聯想字詞或聯想預選時，也會記住表情符號前後的字詞。在密碼欄位和隱私瀏覽視窗中不會記錄。
- 使用萬用字元或符號清單時，不會列出表情符號。
- 清單以單色顯示表情符號，國旗顯示為兩個英文字母。送到應用程式的仍是完整的表情符號。

### 聯想詞

所有輸入法都支援聯想詞。使用手動選字或聯想預選時，在「輸入設定」開啟「提示聯想字詞」。每次送出中文字後，DIME 會列出常接在後面的字詞，最多 50 個。按 `Shift + 1~0` 或用滑鼠選取。例如輸入「中華」後，清單的前幾個是「民國」、「隊」和「電信」。

- DIME 會參考游標前最多八個字，並自動學習您的習慣。您常連著輸入的字詞，或常從清單選取的字詞，會逐漸往前移。偶爾輸入一次的字詞不會立刻排到最前面。
- DIME 記錄哪個字詞接在前一、兩個字後面，以及次數。紀錄只存在您的電腦。在密碼欄位和瀏覽器的私密視窗中不記錄。關閉「提示聯想字詞」並使用手動選字時，也不記錄。
- 您可以載入自己的聯想詞表：在「自定碼表」頁面，按「聯想詞彙表」的「載入」按鈕。DIME 會將您的字詞和內建的字詞列在同一個清單，並讓您的字詞排在前面的位置。格式請參考[聯想詞表格式](#聯想詞表格式)。

## DIME 輸入法設定

設定程式採用 Windows 11 風格，支援深色模式。

可透過開始選單中的「DIME設定」開啟設定程式，或在使用輸入法時按下 `Ctrl + \` 直接開啟該輸入法的設定頁面。

在「輸入設定」中展開「重碼選字方式」，即可選擇「手動選字」、「聯想預選」或「智慧選字」。下圖以行列 30 Big5 為例。

![行列輸入法的重碼選字方式選單，已選取智慧選字](docs/NewSettings_Array.png)

左側選擇輸入法、「自定碼表」或「備份與還原」。每個輸入法都有「外觀設定」、「聲音與通知」、「輸入設定」和「自建詞庫」四類設定。

### 外觀設定

![行列輸入法的外觀設定，已開啟橫向排列候選字，並顯示預覽](docs/NewSettings_Appearance.png)

| 設定 | 說明 |
|------|------|
| 橫向排列候選字 | 預設開啟，候選字由左往右排列。若習慣原來的直向排列，請關閉此選項。各輸入法可分別設定。 |
| 字型設定 | 候選字視窗顯示字型與大小 |
| 色彩模式 | `跟隨系統模式`、`淡色模式`、`深色模式`、`自訂` 四種色彩主題，展開後可自訂六項配色 |
| 還原預設值 | 將外觀設定還原為預設值 |

橫向排列時，按左右鍵選字。候選字超過一頁時，按 `↓` 或點選右側的向下箭頭，即可展開清單。聯想詞超過一頁時，請點選向下箭頭展開，再用方向鍵選取。清單未展開時，方向鍵會關閉聯想詞清單，並移動應用程式的游標。展開後每列顯示一頁，最多同時顯示五列。

- 按住候選字或清單中的空白處拖曳，即可移動視窗。拖曳時不會選字。下次開啟清單時，視窗會回到插入點旁。
- 按上下鍵換列。選字鍵只對有標示按鍵的那一列生效。也可以直接點選任一列的候選字。
- 候選字超過清單可顯示的列數時，可拖曳右側的捲軸瀏覽。也可以按 `Page Up`、`Page Down` 換頁。
- 滑鼠滾輪在清單收合時逐字移動，展開後每格移動一列，並保持在同一欄。若末列沒有該欄，則反白最後一個候選字。
- 按 `Esc` 或點選向上箭頭收合清單。收合後再按 `Esc` 可取消選字。

> **色彩模式**：`淡色模式`、`深色模式`、`自訂` 為三套各自獨立的色彩組合，每套均可透過色彩選擇器個別自訂六項配色。Windows 10 1809 版後，設定`跟隨系統模式`時 DIME 依 Windows 淺色/深色模式設定（設定→個人化→色彩）自動切換色彩組合。

### 聲音與通知

| 設定 | 說明 |
|------|------|
| 錯誤提示音 | 輸入錯誤字根時發出嗶聲 |
| 錯誤提示音顯示通知 | 提示音發出時同時顯示桌面通知視窗 |
| 候選字提示音 | 出現候選字時發出提示音（大易專屬） |

### 輸入設定

以下設定在所有輸入法的「輸入設定」卡片中皆可使用：

| 設定 | 說明 |
|------|------|
| 在桌面模式顯示浮動中英切換視窗 | 跟隨系統游標顯示浮動`中文`/`英數`切換提示視窗 |
| 字集查詢範圍 | 選擇主碼表的查詢範圍，各輸入法可分別設定。範圍較小時，罕用字不會出現。如果字碼正確，但全部的字都不在範圍內，DIME 會顯示「此碼的字不在字集查詢範圍內」。 |
| 九宮格數字鍵盤 | 設定右方九宮格數字鍵盤的功能（`數字鍵盤輸入數字符號`、`數字鍵盤輸入字根`、`僅用數字鍵盤輸入字根`） |
| Shift英數模式數字鍵行為 | 設定在 Shift 英數輸入模式下，數字鍵的輸出行為（`CapsLock 關輸出符號`、`CapsLock 關輸出數字`、`永遠輸出符號`） |
| 注音標點符號 | 注音預設開啟。按 Shift 搭配逗號、句點、分號或單引號鍵輸入中文標點。按反引號（<kbd>&#96;</kbd>）開啟完整符號表。詳見[按鍵對照與選字方式](#注音標點符號)。 |
| Shift英數模式其他符號鍵行為 | 設定按住 Shift 時，其他符號鍵要依 CapsLock 狀態切換，或一律輸出上排符號。 |
| 組字區最大長度 | 設定輸入碼的最大字元數。大易、倉頡和自建有這個選項。 |
| 以方向鍵換頁 | 直向排列時，用左右鍵換頁。橫向清單收合時，可用上鍵回到上一頁。下鍵一律展開多頁清單。 |
| 以空白鍵換頁 | 使用空白鍵切換至下一頁候選字 |
| 重碼選字方式 | 同一組輸入碼對應多個字時，可選擇「手動選字」（預設）、「聯想預選」或「智慧選字」。各輸入法可分別設定。 |
| 智慧選字保留長度 | 各輸入法可分別設定為 8、16、32 或 64 字。注音預設為 16 字，其他輸入法預設為 8 字。組字區中的標點也算一字。 |
| 打字時同步組字 | 輸入時即時查詢並顯示候選字。行列 30 一律如此，沒有這個選項。使用智慧選字時，這個選項會隱藏。 |
| 錯誤組字時清除字根 | 輸入錯誤時自動清除目前的字根。使用智慧選字時，已選好的文字和游標位置會保留。 |
| 提示聯想字詞 | 上字後列出常接在後面的字詞，並學習您的習慣。使用智慧選字時，這個選項會隱藏。詳見[聯想詞](#聯想詞)。 |
| 候選字包含表情符號 | 在候選字之後列出與第一個候選字有關的表情符號，最多八個。預設關閉，各輸入法可分別設定。詳見[表情符號](#表情符號)。 |
| 自建詞優先 | 輸入時優先顯示自建詞庫中的字詞（注音無此設定） |
| 中英切換熱鍵 | 設定切換中英輸入的熱鍵（`左右SHIFT鍵`、`右SHIFT鍵`、`左SHIFT鍵`、`無(僅Ctrl-Space鍵)`） |
| 全半形輸入模式 | 設定全半形模式（`以 Shift-Space 熱鍵切換`、`半型`、`全型`） |
| 輸出字元 | 繁簡轉換（`不轉換`、`繁轉簡`） |
| 反查輸入字根 | 選擇用於反查字根的輸入法（可與 Windows 內建輸入法互查）。使用智慧選字時，這個選項會隱藏。 |
| 預設輸入模式 | 啟動時預設為`中文模式`或`英數模式` |

**字集查詢範圍選項（注音）：**

在「注音輸入法」的「輸入設定」中，選擇「字集查詢範圍」。

| 選項 | 說明 |
|------|------|
| Big5 繁體中文（預設） | 約 1 萬 3 千字。候選字較少，罕用字不會出現。 |
| Unicode ExtA | 約 2 萬 7 千字，加入較少用的字。 |
| Unicode ExtAB | 約 7 萬字，包含罕用字。常用字排在前面。電腦需有支援這些字的字型。 |

自行載入注音碼表後，DIME 使用您的碼表，並列出其中的全部候選字。這個選項只用於內建的碼表。

選擇「Big5 繁體中文」時，手動選字和聯想預選的候選字與順序和 1.3 版相同。罕用讀音可在 Unicode ExtA 或 Unicode ExtAB 使用。

**字集查詢範圍選項（大易、倉頡、自建）：**

| 選項 | 說明 |
|------|------|
| 完整字集 | 查詢所有字，包含罕用字。電腦需有支援這些字的字型。 |
| Big5 繁體中文 | 只查詢繁體中文常用的字。 |

**字集查詢範圍選項（行列）：**

| 選項 | 說明 |
|------|------|
| 行列30 Big5 (繁體中文) | 僅查詢行列30 Big5 繁體中文 |
| 行列30 Unicode Ext-A | 查詢行列30 CJK 基本區與擴充 A 區 |
| 行列30 Unicode Ext-AB | 查詢行列30 CJK 基本區與擴充 A、B 區 |
| 行列30 Unicode Ext-A~D | 查詢行列30 CJK 基本區與擴充 A~D 區 |
| 行列30 Unicode Ext-A~J | 查詢行列30 CJK 基本區與擴充 A~J 區 |
| 行列40 Big5 | 行列40 Big5 字集 |

**各輸入法專屬設定：**

| 設定 | 適用 | 說明 |
|------|------|------|
| 二碼模式 | 大易 | 只輸入首碼和末碼就轉換成字。預設關閉。按 Enter 時，DIME 也會學習送出的文字。 |
| 即時選字 | 大易二碼模式 | 持續顯示候選字。關閉後，按 **↓** 才開啟候選清單。 |
| 地址鍵輸入符號 | 大易 | 啟用後可用地址鍵輸入全形符號 |
| 空白鍵為第一選字鍵 | 自建 | 以空白鍵選擇第一個候選字。大易一律如此，沒有這個選項。 |
| 打滿四碼自動上字 | 行列 30、40 Big5 | 打完第四碼就自動查字，不必先按空白鍵。預設關閉。詳見[滿碼自動上字](#滿碼自動上字)。 |
| 滿碼自動上字 | 自建 | 打滿載入碼表的最長字碼就自動查字，不必先按空白鍵。預設關閉。詳見[滿碼自動上字](#滿碼自動上字)。 |
| 僅接受輸入特別碼 | 行列 | 啟用後僅能輸入特別碼，不接受一般字碼 |
| 特別碼提示 | 行列 | 輸入一般字碼時提示對應的特別碼 |
| 以 `'` 鍵查詢自建詞庫 | 行列30 | `'` 為詞彙結束鍵，勾選時查詢自建詞庫，否則查詢內建行列詞庫。行列40 沒有這個按鍵，因此隱藏此選項，並一律查詢自建詞庫。 |
| 鍵盤對應選擇 | 注音 | 選擇`標準鍵盤`或`倚天鍵盤`排列 |

**重碼選字方式**決定輸入碼對應多個字時，DIME 如何顯示候選字。

- **手動選字**一律反白第一個候選字。
- **聯想預選**會自動反白第一頁中最可能接在前文後面的候選字，不必逐一尋找。DIME 會學習您常連著輸入的字，但不會改變候選字的順序。按 **Enter** 就能送出。例如使用行列 30 輸入「人」後，打 `nor` 再按空白鍵，清單列出「1 產、2 性」，DIME 會反白「性」。
- **智慧選字**會參考游標前最多八個連續漢字，從所有頁面的候選字中選出建議字，顯示在游標處。繼續輸入時，DIME 會依上下文重新選字，調整整段尚未確認的文字。按 **←** 或 **→** 移動游標。游標左邊的字就是目前選取的字，按 **↓** 可展開候選清單。從清單選定的字不會再自動改選。按 Enter 確認整段文字。

大易、行列、注音、倉頡和自建輸入法都支援整詞修改。組字區會標示目前選取的字。按 **↓** 時，清單會反白目前的建議詞或單字。較長的詞排在前面，後面列出單字。DIME 從您的選字學到的新詞排在清單最後，其他候選字的位置和選字鍵不變。按 **Home** 或 **End** 移到組字區的第一個或最後一個字。移到句中再輸入，新字會插在目前選取的字後面。

要把新詞加入個人詞庫，先移到詞首或詞尾。按住 **Shift**，再按 **←** 或 **→** 標記 2 至 8 個字。標記範圍不能跨越標點。按 **Enter** 儲存新詞後，文字仍留在組字區。此時可以繼續輸入，或再按一次 **Enter** 確認整段文字。若不想儲存新詞，請在標記時按 **Esc** 取消標記。DIME 會記住新增詞語時使用的輸入法和字碼。

文字超過保留長度時，DIME 會先送出最前面的詞。已經送出的部分不能用 **Esc** 取消。

候選清單隱藏時，按 **Backspace** 或 **Delete** 可刪除目前選取的字。若還在輸入字碼，按 **Backspace** 會先刪除最後一碼。

使用智慧選字時，「打字時同步組字」、「提示聯想字詞」和「反查輸入字根」會暫停並隱藏。切回手動選字或聯想預選時，這些選項會重新顯示，並保留原來的設定。

DIME 會記住您從候選清單選定的字詞，之後優先建議。直接接受建議時不記錄。大易二碼模式例外：按 **Enter** 送出的文字也會記錄。在密碼欄位和瀏覽器的私密視窗中，DIME 不會記錄。

### 滿碼自動上字

行列和自建輸入法可以在打滿字碼時自動查字，不必先按空白鍵。兩個選項都在該輸入法的「輸入設定」中，預設關閉。

| 輸入法 | 選項 | 滿碼長度 | 使用條件 |
|--------|------|----------|----------|
| 行列 | 打滿四碼自動上字 | 固定為四碼 | 「字集查詢範圍」選擇「行列30 Big5 (繁體中文)」或「行列40 Big5」 |
| 自建 | 滿碼自動上字 | 載入的碼表中最長的字碼 | 「組字區最大長度」不小於碼表的最長字碼 |

- **只有一個候選字**：直接上字。
- **有重碼**：依「重碼選字方式」處理。繼續打下一個字的字碼，就送出目前選取的字。
- **查不到字**：視為輸入錯誤。
- **字碼含萬用字元**：不自動查字。

使用智慧選字時，自建輸入法會把字留在組字區，按 Enter 才確認整段文字。

DIME 自動送出唯一的候選字後，會略過緊接著的第一次空白鍵。習慣打完字碼就按空白鍵的人，不會多打一個空格。要輸入空格，請再按一次空白鍵。

**行列的「打滿四碼自動上字」**只適用於行列 30 和行列 40 的 Big5 字集。切換到 Unicode 字集時，這個選項會隱藏。切回 Big5 後，它會重新顯示，並保留原來的設定。

![行列 30 Big5 開啟打滿四碼自動上字後，以單引號查詢自建詞庫的選項隱藏](docs/NewSettings_ArrayBig5.png)

行列 30 開啟這項功能後，漢字限於原始 Big5 的 13,051 個字。除了符號碼，仍可用 `,` 輸入「，」、`.` 輸入「。」、`;` 輸入「：」「；」「〇」，以及 `ou` 輸入「〇」。DIME 會暫停用單引號查詞，並保留原來的詞庫設定。例如打完 `aaex` 就會輸入「武」。若要用 `aaex'` 查詢「三餐」，請先關閉這項功能。

**自建輸入法的「滿碼自動上字」**依載入的碼表判斷滿碼。例如碼表最長的字碼是三碼，打完第三碼就自動查字。碼表若有少數較長的字碼，滿碼長度仍以最長的字碼為準。自建詞庫若有以目前字碼開頭的更長字碼，DIME 不自動查字，可以繼續輸入或按空白鍵。

### 注音標點符號

注音預設開啟「注音標點符號」。在中文模式下關閉 Caps Lock，即可使用以下兩種輸入方式。手動選字、聯想預選和智慧選字都適用。

**按反引號（<kbd>&#96;</kbd>）開啟完整符號表。** 反引號鍵位於數字 1 左邊，不必按 Shift。按 **1** 可輸入左引號（「），按 **2** 可輸入右引號（」）。要輸入箭頭、數學符號、希臘字母等，請查閱[注音符號表（1,129 個符號的按鍵對照）](docs/PHONETIC_SYMBOLS.md)。

**按 Shift 搭配符號鍵輸入常用標點。** 每組按鍵只提供下列標點。

| 按鍵 | 候選標點 |
| --- | --- |
| Shift + `,`（逗號鍵） | ，　、　；　： |
| Shift + `.`（句點鍵） | 。　？　！　… |
| Shift + `;`（分號鍵） | ：　； |
| Shift + `'`（單引號鍵） | 標準注音鍵盤輸入「；」，倚天鍵盤輸入「、」 |

- **手動選字、聯想預選**：候選清單出現時，按數字鍵選取標點。只有一個選項時，DIME 會直接輸入。
- **智慧選字**：DIME 會先在組字區顯示該組的第一個標點。要改選時，將游標移到標點上，按 **↓** 展開該組候選清單。例如，打完「好嗎」後按 **Shift + .**，再按 **↓**、**2**，就會得到「好嗎？」。

若要直接輸入 `,`、`.`、`<` 或 `>`，請在「輸入設定」關閉「注音標點符號」，再設定「Shift英數模式其他符號鍵行為」。

### 自建詞庫

點擊「自建詞庫」卡片進入詞庫編輯器，所有輸入法皆支援自建詞庫功能，可新增常用字詞、專有名詞或特殊符號。

![自建詞庫編輯器](docs/NewSettings_CustomPhrase.png)

**使用方式：**
- 每行輸入一組自訂字詞，格式為：`輸入碼[空白]自訂字詞`

**範例：**
```
wto 世界貿易組織
tw 台灣
nasa 美國國家航空暨太空總署
un 聯合國
usa 美國
```
> **注音**：請先按 `\`，再輸入自訂的輸入碼。
>
> **格式檢查**：編輯時會用顏色標出有問題的行。請修正後再套用或匯出。

| 顏色 | 問題 |
|------|------|
| 洋紅色 | 格式不是「輸入碼 空白 字詞」 |
| 橘色 | 輸入碼太長 |
| 紅色 | 輸入碼含有該輸入法沒有的按鍵 |

**功能按鈕：**

| 按鈕 | 說明 |
|------|------|
| 儲存 | 儲存自建詞庫 |
| 匯出自建詞庫 | 將目前自建詞庫匯出為檔案備份 |
| 匯入自建詞庫 | 從檔案匯入自建詞庫（支援 UTF-8 及各種編碼） |

### 自定碼表

側邊欄的「自定碼表」頁面可載入或更新各輸入法的主碼表及額外碼表：

![自定碼表頁面](docs/NewSettings_LoadTables.png)

| 卡片 | 說明 |
|------|------|
| 大易主碼表 | 載入或更新大易輸入法主碼表 |
| 行列主碼表 | 載入或更新行列輸入法主碼表 |
| 行列擴充碼表 | 展開後可分別載入：特別碼、簡碼、Unicode Ext. B/CD/E-J、行列40、行列詞庫 |
| 注音主碼表 | 載入或更新注音輸入法主碼表 |
| 倉頡主碼表 | 載入倉頡碼表，取代內建的倉頡三代碼表 |
| 自建主碼表 | 載入或更新自建輸入法主碼表 |
| 聯想詞彙表 | 載入自己的聯想詞彙表，由所有輸入法共用，並與內建的聯想詞一起顯示 |

> **自訂碼表提示：** 若要客製化碼表內容，可將內建的 .cin 檔案複製到自己的資料夾再編輯，存檔後點選對應按鈕載入。行列碼表位於 `%ProgramFiles%\DIME\Tables\`，注音碼表位於 `%ProgramFiles%\DIME\`。碼表格式請參考[自訂碼表格式](#自訂碼表格式-cin)說明。

### 備份與還原

「備份與還原」頁面可將個人資料存成一個 `.limedb` 檔案，並在同一部或另一部 Windows 電腦還原。這個頁面也可還原 LIME 的備份檔：

![備份與還原頁面](docs/NewSettings_Backup.png)

備份檔包含：

- 個人詞庫，包括學習紀錄和手動新增的詞。
- 五種輸入法的設定。
- 您載入的碼表和自建詞庫。DIME 隨附的碼表和 Windows 內建的碼表檔案不在備份檔中。

> **備份檔未加密，並包含您輸入過的詞語。請存放在安全的位置。**

還原前，DIME 會列出備份檔的內容並請您確認。還原會取代目前的個人詞庫、設定，以及備份檔中有的碼表。

每次還原前，DIME 會自動備份目前的資料，並保留最近 5 份。要回復原狀，請到 `%LOCALAPPDATA%\DIME` 還原最新的 `BeforeRestore-*.limedb`。

新版 DIME 建立的備份檔不能用舊版 DIME 還原。

#### 還原 LIME 的備份檔

請在 Android 或 iOS 的 LIME 建立完整備份，將備份檔（`.zip` 或 `.limedb`）複製到電腦，再用「還原」選擇這個檔案。DIME 會將 LIME 的資料併入個人詞庫，不會取代目前的資料：

- 智慧選字和聯想詞會使用您在 LIME 的學習紀錄。重複還原同一個備份檔，不會重複計算。
- 超過八個字的詞不會加入學習紀錄。還原後，DIME 會列出這類紀錄的筆數。
- LIME 的設定不會還原。備份後在 LIME 刪除的詞會再次出現。

DIME 的備份檔也能還原到 LIME，但需要支援新格式的 LIME 版本。

#### 刪除學習紀錄

DIME 目前無法單獨清除學習紀錄，也無法刪除個別新增的詞。您可以刪除整份個人詞庫。這也會刪除自行新增的詞和從 LIME 還原的資料。

1. 登出 Windows 再登入，讓程式不再使用個人詞庫。
2. 刪除 `%LOCALAPPDATA%\DIME` 資料夾中的 `lime.db`。若有 `Phrase.db`，也請一併刪除。
3. 下次使用時，DIME 會建立新的初始詞庫。

這個資料夾中的自動備份 `BeforeRestore-*.limedb`，以及您自己建立的備份檔，也包含學習紀錄。不再需要時，請一併刪除。移除 DIME 時，安裝程式會保留個人詞庫。

## 自訂碼表格式 (.cin)

DIME 支援標準 .cin 碼表格式，此格式源自 xcin 輸入法，廣泛應用於各種中文輸入法。檔案必須以 **UTF-8** 編碼儲存。

### 控制鍵與註解

.cin 檔案使用 `%` 開頭的控制鍵定義碼表屬性，以 `#` 開頭的行為註解：

| 控制鍵 | 說明 | 範例 |
|--------|------|------|
| `#` | 註解（整行忽略） | `# 這是註解` |
| `%ename` | 英文名稱 | `%ename array30` |
| `%cname` | 中文名稱 | `%cname 行列30` |
| `%encoding` | 檔案編碼（建議 UTF-8） | `%encoding UTF-8` |
| `%selkey` | 選字鍵（最多10個） | `%selkey 1234567890` |
| `%endkey` | 組字結束鍵（注音聲調用） | `%endkey 3467` |
| `%keyname begin/end` | 字根對照表區段 | 見範例 |
| `%chardef begin/end` | 字碼對照表區段 | 見範例 |
| `%sorted` | **DIME 專屬**：索引加速（1=啟用） | `%sorted 1` |
| `%autoCompose` | 自動組字（1=啟用） | `%autoCompose 1` |

碼表資料很多時，請先依輸入碼排序（不區分大小寫），再加上 `%sorted 1`，查字會更快。沒有排序的碼表請勿使用 `%sorted 1`，否則可能查不到字。

### 檔案結構

```
# 註解
%ename    英文名稱
%cname    中文名稱
%selkey   選字鍵
%sorted   1

%keyname begin
按鍵	字根顯示
%keyname end

%chardef begin
輸入碼	輸出字詞
%chardef end
```

- **%keyname**：定義按鍵與字根符號對應，格式為 `按鍵<Tab>字根` 或 `按鍵<空格>字根`
- **%chardef**：定義輸入碼與輸出字詞對應，格式為 `輸入碼<Tab>字詞` `輸入碼<空格>字詞`
- 同一輸入碼可對應多個字詞（多行）
- 若啟用 `%sorted 1`，`%chardef` 段落必須按輸入碼排序
- **DIME 專屬**：雙引號 `"` 為選用，僅在內容包含空白時需要（原始 .cin 格式不支援空白）

### 範例

**基本範例：**
```
# 自訂輸入法
%ename	MyIME
%cname	我的輸入法
%encoding	UTF-8
%selkey	1234567890
%sorted	1

%keyname begin
a	Ａ
b	Ｂ
i	Ｉ
%keyname end

%chardef begin
a	啊
a	阿
ai	愛
b	不
ba	把
%chardef end
```

**行列輸入法 (Array.cin)：**
```
%ename	array30
%cname	行列30
%selkey	1234567890
%sorted	1

%keyname begin
a	1-
b	5v
c	3v
%keyname end

%chardef begin
,	，
,	火
,,	炎
%chardef end
```

**注音輸入法 (bpmf-ext.cin)：** 使用 `%endkey` 定義聲調鍵
```
%ename	Phonetic
%cname	注音
%selkey	123456789
%endkey	3467

%keyname begin
3	ˇ
4	ˋ
1	ㄅ
%keyname end

%chardef begin
-	兒
-3	爾
-4	二
%chardef end
```

**聯想詞表/行列詞庫 (見Array-Phrase.cin)：** 可省略 `%keyname` 區段，直接使用 `%chardef` 定義輸入碼與字詞對應，並啟用 `%sorted 1` 加速查詢
```
%sorted	1
%chardef begin
,,,	米糕
,,,,	炎炎
,,r,	炎熱
%chardef end
```

### 聯想詞表格式

聯想詞表使用 .cin 碼表格式，可省略 `%keyname` 區段，直接使用 `%chardef` 定義輸入碼與字詞對應，請用 **UTF-8** 編碼儲存。在任何一個輸入法的「自定碼表」頁面，按「聯想詞彙表」的「載入」按鈕載入（請見[自定碼表](#自定碼表)）。輸入碼為剛輸入的中文字，對應的聯想詞。例如輸入「台」後，聯想詞視窗會列出「灣」、「北」、「中」和「北市」，以及內建的字詞。詞表格式詳見下方範例：

**範例：**
```
%chardef begin
一	個
一	點
一	樣
一	些
一	次
一	下
一	種
一	定
台	灣
台	北
台  中
台	北市
%chardef end
```

> **注意**：自訂聯想詞表不會取代內建的聯想詞。DIME 會將兩者列在同一個清單。您的字詞若不在內建的詞庫中，會依檔案中的順序排在前面的位置，之後再依您的使用次數調整。



## 碼表來源與授權

DIME 採用 [BSD 3-Clause 授權](LICENSE.md)。第三方資料與程式碼的授權全文隨 DIME 安裝：[Phrase-LICENSE.txt](installer/Phrase-LICENSE.txt)、[OpenCC-LICENSE.txt](installer/OpenCC-LICENSE.txt)、[Emoji-LICENSE.txt](installer/Emoji-LICENSE.txt) 及 [GPL-3.0.txt](installer/GPL-3.0.txt)。

| 碼表 | 來源與授權 |
|------|------------|
| 行列30、擴充字集、簡碼、特別碼及行列詞庫（`Array-Phrase.cin`） | 行列碼表由老刀（gontera）整理及轉製，碼表與詞庫均取自 [gontera/array30](https://github.com/gontera/array30)。依[行列輸入法授權聲明](https://github.com/gontera/array30/wiki)，發明人廖明德先生免費授權各中文系統採用行列輸入法及其對照表，並無償授權第三方開發者將[行列詞庫](https://github.com/gontera/array30#readme)用於行列輸入法。DIME 只在行列輸入法使用行列詞庫。 |
| 行列40（`Array40.cin`） | 取自 [gontera/array40](https://github.com/gontera/array40)，著作權為老刀（gontera）所有，允許複製、散布，並在註明來源後修改。DIME 增減了少數符號。 |
| 注音 | 注音碼表（`bpmf-ext.cin`）取自 [OpenVanilla](https://github.com/openvanilla/openvanilla/blob/4a5ccb74df46db6872353456acd6dae8de73651b/DataTables/bpmf-ext.cin#L1-L4)，原始碼表為公眾領域（Public Domain）。 |
| 倉頡三代 | 取自 [Cangjie3-Plus](https://github.com/Arthurmcarthur/Cangjie3-Plus)（MIT 授權，Copyright (c) 2025 朱邦復（發明）/倉頡之友·馬來西亞（修訂）/倉頡三代補完計劃（修訂））。部分字碼取自 [libcangjie](https://gitlab.freedesktop.org/cangjie/libcangjie)（公眾領域）、[Cangjie5](https://github.com/Jackchows/Cangjie5)（MIT 授權，Copyright (c) 2025 朱邦復（發明）/倉頡之友·馬來西亞（修訂）/倉頡五代補完計劃（修訂））、[Unihan](https://www.unicode.org/Public/18.0.0/ucd/Unihan.zip)（Unicode License V3）和數位發展部 2026 [CNS11643中文標準交換碼全字庫](https://data.gov.tw/dataset/5961)（[政府資料開放授權條款第1版](https://data.gov.tw/license)，16 筆字碼）。另有 115 筆字碼（多為符號）取自 [LIME](https://github.com/lime-ime/limeime) 的舊版倉頡碼表，該檔案沒有授權文字。字序使用 McBopomofo 的詞頻（MIT 授權），字頻分數由 DIME 智慧選字詞庫計算（CC BY 4.0 授權）。[授權全文](installer/Phrase-LICENSE.txt)隨 DIME 安裝。 |
| 繁簡轉換表 | 取自 [OpenCC](https://github.com/BYVoid/OpenCC) 1.4.2（Apache License 2.0，Copyright 2010-2026 Carbo Kuo and contributors），並經修改：每個字只對應一個字，刪去部分字，並更正部分對應。[授權全文](installer/OpenCC-LICENSE.txt)隨 DIME 安裝。 |
| 字頻表（`TCFreq.cin`） | 由 DIME 智慧選字詞庫計算（CC BY 4.0 授權）。[授權全文](installer/Phrase-LICENSE.txt)隨 DIME 安裝。 |
| 表情符號資料 | 取自 [Unicode](https://unicode.org/Public/17.0.0/emoji/emoji-test.txt) 17.0（Unicode License v3，Copyright © 1991-2026 Unicode, Inc.）及 [emojibase](https://github.com/milesj/emojibase) 17.0.0（MIT 授權，Copyright (c) 2017-2019 Miles Johnson），並經修改：刪去有膚色的表情符號，並合併名稱與標籤。[授權全文](installer/Emoji-LICENSE.txt)隨 DIME 安裝。 |
| 大易主碼表 | DIME 安裝程式不附這份碼表，而是使用 Windows 內建的碼表。 |
| 聯想詞 | 由 DIME 智慧選字詞庫計算（CC BY 4.0 授權）。無法讀取個人詞庫時，改用 Windows 內建的聯想詞表。 |

智慧選字的詞庫取自國家教育研究院通用詞頻表（CC BY 4.0）、MozTW 繁體中文例句（CC0）、Tatoeba 華語例句（CC BY 2.0 FR）及 12 個中央機關（構）的開放資料（政府資料開放授權條款或 CC0）。注音讀音、部分詞頻和標點符號取自 McBopomofo 的 BPMFMappings.txt、phrase.occ 及 BPMFPunctuations.txt（MIT 授權）。整合後的詞庫採 CC BY 4.0 授權。選字程式參考 Yahoo! KeyKey 的 Manjusri。詳見[資料來源與授權](installer/Phrase-LICENSE.txt)。

DIME 另附 [LIME](https://github.com/lime-ime/limeime) 的鍵盤配置資料（GPL v3）及由上述詞庫產生的聯想詞，供兩個產品互相還原備份。設定程式另含由 LIME 的聯想詞和快倉碼表算出的分數與雜湊值（GPL v3），不含文字，用於還原 LIME 的備份。

### 程式碼簽章政策（Code signing policy）

Free code signing provided by [SignPath.io](https://about.signpath.io), certificate by [SignPath Foundation](https://signpath.org).

提交者、審查者、簽章核准者和隱私聲明請見[程式碼簽章政策](docs/CODE_SIGNING_POLICY.md)。

## 開發者 / For Developers

DIME 是開源專案，歡迎開發者 fork 並基於 DIME 建立衍生專案或軟體。

DIME is an open-source project. Developers are welcome to fork and build derivative projects or software based on DIME.

**專案特色 / Project Highlights:**
- ✅ **原生程式碼** / Native code - C++ 輸入法與 Rust 核心 [lime-core](https://github.com/jrywu/lime-core)，不必另外安裝執行環境 / C++ input method and the Rust core lime-core, with no runtime to install
- ✅ **多平台支援** / Multi-platform Support - x86/x64/ARM64EC 單一程式碼基底 / Single codebase for all platforms
- ✅ **完整的 TSF 實作** / Complete TSF Implementation - Windows Text Services Framework 標準實作 / Standard Windows TSF implementation

**技術文件 / Technical documents:**

- [安裝檔案與使用者資料 / Installed files and user data](docs/INSTALLED_FILES.md)
- [命令列介面 / Command line interface](docs/DIME_CLI.md)
- [倉頡碼表 / Cangjie table](docs/CANGJIE_COMMON_TABLE.md)
- [智慧選字設計 / Smart selection design](docs/SMART_SELECTION.md)
- [舊版設定介面 / Old settings interface](docs/OLD_SETTINGS.md)

**從原始碼建置 DIME / Building DIME from Source:**

📖 **[建置指南 / Build guide](docs/HOW_TO_BUILD.md)**

請參閱建置指南，安裝 Visual Studio 元件、取得完整的 Git 紀錄、編譯各平台版本並製作安裝程式。

Follow the build guide to install Visual Studio components, clone the full Git history, compile each target and package the installer.

DIME 2.0 使用 [lime-core](https://github.com/jrywu/lime-core) 核心，原始碼位於 Git 子模組 `src/rust`。請參閱 [lime-core 開發指南](docs/LIME_CORE.md)。

DIME 2.0 uses the [lime-core](https://github.com/jrywu/lime-core) engine. The source is in the `src/rust` submodule. See the [lime-core development guide](docs/LIME_CORE.md).

📖 **[建置與測試環境設定指南 / Build and test environment setup](docs/BUILD_TEST_ENV.md)**

請依照指南設定繁體中文（臺灣）輸入環境、執行自動化測試、驗證本機安裝結果，並在常用應用程式中測試 DIME。

Use the test guide to set up Traditional Chinese (Taiwan) input, run automated tests, verify a local installation and check DIME in common applications.

## 貢獻與 Pull Request 指南 / Contributing and pull requests

### 檔案位置 / File locations

| 路徑 / Path | 用途 | Contents |
| --- | --- | --- |
| `src/` | 輸入法原始碼 | Input method source code |
| `src/DIMESettings/` | 設定工具 | Settings utility |
| `src/tests/` | 自動化測試與回歸測試 | Automated tests, including regression tests |
| `Tables/` | 原始碼表 | Source input tables |
| `installer/` | 安裝程式與隨附碼表 | Installer files and bundled input tables |
| `docs/` | 技術文件與問題修正紀錄 | Technical guides and bug fix reports |

### 問題修正紀錄 / Bug fix reports

每個修正錯誤的 PR 都要新增或更新 `docs/#xxx_ISSUE.md`。請保留檔名中的 `#`，將 `xxx` 換成 GitHub 的 Issue 編號。例如，Issue #152 的修正紀錄是 [`docs/#152_ISSUE.md`](docs/%23152_ISSUE.md)。請將同一問題的分析與測試結果整合到這份文件。

For each bug fix, include `docs/#xxx_ISSUE.md` in the PR. Keep the `#` and replace `xxx` with the GitHub issue number. For example, see [`docs/#152_ISSUE.md`](docs/%23152_ISSUE.md). If the report exists, update it with your findings and test results.

| 章節 / Section | 內容 | What to include |
| --- | --- | --- |
| Problem Statement | 重現步驟、預期結果與實際結果 | Steps to reproduce the bug, expected result, and actual result |
| RC Analysis | 問題根因與佐證 | Root cause and supporting evidence |
| Proposed Solution | 修正方式與影響範圍 | How the fix works and which behavior it affects |
| Regression Tests / Verification | 回歸測試、手動驗證步驟與結果 | Regression tests, manual checks, and results |
| Files Changed | 修改的檔案與各項變更的目的 | Files changed and the purpose of each change |

### 提交前檢查 / PR checklist

- 每個 PR 聚焦一項變更，以 `master` 為目標分支。若有相關 Issue，請在 PR 標題加上編號，並在說明中連結該 Issue。
- 請允許維護者直接修改 PR 的來源分支。從個人帳號的 fork 提交時，請勾選 [Allow edits from maintainers](https://docs.github.com/en/pull-requests/collaborating-with-pull-requests/working-with-forks/allowing-changes-to-a-pull-request-branch-created-from-a-fork)。若選項提及存取機密資訊（secrets），請先檢查 fork 中的機密資訊與工作流程。
- 請將新增的檔案放在專案現有的資料夾中。請勿在 PR 中新增資料夾。
- 修正錯誤時，請加入回歸測試。確認測試在修正前失敗，修正後通過。若只能手動驗證，請寫出重現步驟與驗證結果。
- 依照[建置指南](docs/HOW_TO_BUILD.md)建置 DIME，再依照[測試指南](docs/BUILD_TEST_ENV.md)執行現有測試。若變更影響輸入或候選字視窗，請在受影響的應用程式中實測。
- 在 PR 說明中列出測試環境、結果與未測項目。若操作方式有變更，請更新使用說明。請勿提交本機記錄檔、建置產物或無關檔案。

- Keep each PR focused on one change. Target `master`. If an issue applies, include its number in the PR title and link to it in the description.
- Allow maintainers to edit the PR branch. For a personal fork, select [Allow edits from maintainers](https://docs.github.com/en/pull-requests/collaborating-with-pull-requests/working-with-forks/allowing-changes-to-a-pull-request-branch-created-from-a-fork). If the option mentions access to secrets, review the workflows and secrets in your fork before granting access.
- Put new files in existing project folders. Do not add new folders to the PR.
- Add a regression test for each bug fix. Check that it fails before the fix and passes after it. If the check requires manual testing, document the steps and results.
- Follow the [build guide](docs/HOW_TO_BUILD.md) to build DIME. Run the existing tests in the [test guide](docs/BUILD_TEST_ENV.md). For input or candidate window changes, test in the affected applications.
- List the test environment, results, and any skipped checks in the PR description. Update the user guide if the steps change. Exclude local logs, build output, and unrelated files.

## For AI Agents

We recommend a Windows virtual machine (VM) for building and testing DIME. You can also build and test directly on a compatible Windows PC. Follow [HOW_TO_BUILD.md](docs/HOW_TO_BUILD.md) to install the build tools, compile DIME and package the installer. Use [BUILD_TEST_ENV.md](docs/BUILD_TEST_ENV.md) to prepare the test environment, run automated tests and verify input in Office, browsers and editors.

Before you make changes or open a pull request, follow [Contributing and pull requests](#貢獻與-pull-request-指南--contributing-and-pull-requests). For bug fixes, document the fix and test results in `docs/#xxx_ISSUE.md`.

DIME provides a headless CLI via `DIMESettings.exe` for AI Agents to install, configure, and manage the IME without GUI interaction.

### Install

```powershell
# Download, extract, and silent-install (requires elevation)
Invoke-WebRequest -Uri "https://github.com/jrywu/DIME/releases/latest/download/DIME-Universal.zip" -OutFile "$env:TEMP\DIME-Universal.zip"

# Verify SHA-256 hash against the checksum published in the release notes
(Get-FileHash "$env:TEMP\DIME-Universal.zip" -Algorithm SHA256).Hash

Expand-Archive "$env:TEMP\DIME-Universal.zip" -DestinationPath "$env:TEMP\DIME" -Force
Start-Process "$env:TEMP\DIME\DIME-Universal.exe" -ArgumentList "/install /quiet /norestart" -Verb RunAs -Wait
```

> **Important:** Before installing, compare the SHA-256 hash output with the checksum published in the [release notes](https://github.com/jrywu/DIME/releases/latest). Releases from v2.0 have a digital signature. Development builds and v1.3 have no signature, so only the hash shows that nobody changed the file.

After installation: `$dime = "$env:ProgramFiles\DIME\DIMESettings.exe"`

### CLI Quick Reference

```powershell
$dime = "$env:ProgramFiles\DIME\DIMESettings.exe"

& $dime --help                                          # Show all commands
& $dime --list-modes                                    # dayi, array, phonetic, generic, cangjie
& $dime --mode dayi --get-all --json                    # Query all settings as JSON
& $dime --mode dayi --set FontSize 16 --set ColorMode 2 # Change settings
& $dime --mode array --reset                            # Reset to defaults
& $dime --mode generic --load-main "$env:USERPROFILE\Documents\my.cin"  # Load dictionary
& $dime --backup "$env:USERPROFILE\Documents\dime.limedb"   # Back up the data of the user
& $dime --restore "$env:USERPROFILE\Documents\dime.limedb"  # Restore without a question
```

All switches, mode names, key names, and table names are case-insensitive.

Exit codes: 0=success, 1=invalid argument, 2=I/O error, 3=key not applicable to mode, or backup file not accepted.

### Loading .cin Dictionaries

Many ready-to-use `.cin` files are available online (Cangjie, Wubi, Pinyin, etc.). When helping users:

1. The `.cin` file **must be UTF-8 encoded** (most `.cin` files online already are)
2. **Sort `%chardef` entries by keycode** and add `%sorted 1` to speed up lookup for large dictionaries (10,000+ entries)
3. Use `--load-main` to load into the generic (custom) IME mode

```powershell
& $dime --mode generic --load-main "$env:USERPROFILE\Documents\my_ime.cin"
& $dime --mode generic --set AutoCompose 1 --set MaxCodes 6
```

See [.cin format documentation](#自訂碼表格式-cin) for the file format and [DIME CLI Interface](docs/DIME_CLI.md) for the complete command reference and key list.

> **Note for AI Agents:** **Do not** directly modify files under `%APPDATA%\DIME\`. The config INI files and dictionary tables have internal format dependencies managed by the IME runtime. Always use the `DIMESettings.exe` CLI for all settings changes and table loading/unloading — it is the only supported interface.

## 問題回報

如遇到問題或有建議，歡迎透過以下方式回報：

### GitHub Issues

請至 [GitHub Issues](https://github.com/jrywu/DIME/issues) 提交問題回報，回報時請提供：

- **Windows 版本**：作業系統平台與版本（如 x64 Windows 11 23H2）
- **DIME 版本**：可在各輸入法設定頁面的視窗標題列中查看

### 行列輸入法功能建議

如有行列輸入法的新功能建議，請先至 [Facebook 行列輸入的家社團](https://www.facebook.com/groups/517104371955479/) 發文討論。

