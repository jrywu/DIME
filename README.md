# DIME 輸入法

<p>
  <img src="docs/DIME_Logo.png" alt="DIME 標誌：美國 10 分硬幣上放著一個印有 DIME 的藍色鍵帽" width="128" height="128" /><br />
  <sub>硬幣照片：United States Mint image，經修改後用於本標誌。DIME 與美國鑄幣局（United States Mint）無任何關聯，亦未獲其認可或背書。</sub>
</p>

[![License](https://img.shields.io/badge/License-BSD_3--Clause-blue.svg)](LICENSE.md)
[![Windows](https://img.shields.io/badge/Windows-10%20%7C%2011-blue)](https://github.com/jrywu/DIME)
[![Test](https://github.com/jrywu/DIME/workflows/Test/badge.svg)](https://github.com/jrywu/DIME/actions/workflows/DIME_tests.yml)
[![Build](https://github.com/jrywu/DIME/workflows/Build/badge.svg)](https://github.com/jrywu/DIME/actions/workflows/build_installer.yml)

DIME 是一套適用於 Windows 10/11 的輸入法框架，支援多種中文輸入法，包含大易、行列、注音、倉頡、自建輸入法。DIME 2.0 需要 Windows 10 以上版本，Windows 8 請使用 v1.3。

## 功能特色

- **原生支援Windows各平台**
  - 同一套程式碼同時支援 Windows x86/x64/ARM64 架構
  - 遵循 Windows TSF（Text Services Framework）標準，同時支援傳統桌面應用程式與 Microsoft Store 應用程式
- **大易輸入法**
  - 標準大易輸入法 (Windows 內建碼表或自行提供碼表)
  - 使用 Windows 內建大易碼表時，Big5 第一字集的常用字可省略四碼中的第三碼。例如「詩」可輸入 `1fg.` 或 `1f.`，「國」可輸入 `7eo5` 或 `7e5`。若有重碼，原有的三碼字會排在簡碼字前面。
  - 載入自訂 `Dayi.cin` 後，DIME 只使用碼表中的取碼方式，不會自動加入三碼簡碼。
- **行列輸入法 (行列30/行列40)**
  - 標準行列輸入法 (內建行列最新碼表)
  - 支援 Unicode CJK Ext-A~J (行列30)
- **注音輸入法**
  - 支援標準/倚天 鍵盤排列
  - 支援標準字集、Unicode ExtA 及 Unicode ExtAB，詳見[碼表來源與授權](#碼表來源與授權)
- **倉頡輸入法 (倉頡三代)**
  - 內建倉頡三代碼表，收錄 CJK 擴充區的漢字
  - 可查詢完整字集，或只查詢繁體中文
- **自訂字根檔**
  - 所有輸入法支援自行載入 .cin 碼表
- **自建詞庫輸入**
  - 所有輸入法支援自建詞庫
  - 支援自建詞庫匯入匯出
- **支持字根反查**
  - 支持Widnows TSF 標準反查界面，可與Windows 內建輸入法互相反查
- **輕量化設計**
  - 以原生程式碼開發。輸入法和設定程式使用 C++，智慧選字、詞庫存取及備份使用 [lime-core](https://github.com/jrywu/lime-core) 的 Rust 核心
  - 不必另外安裝執行環境。資料庫使用 Windows 內建的 SQLite（`winsqlite3.dll`）
  - 備份功能使用的開源 Rust 套件列於 [Phrase-LICENSE.txt](installer/Phrase-LICENSE.txt)
- **隱私保護**
  - 不連線網路，也不傳送您輸入的內容
  - DIME 會記住您選過和自行新增的字詞，使用大易二碼模式時也會記住送出的文字。這些紀錄只存在您電腦上的個人詞庫，可以[刪除](#刪除學習紀錄)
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
   <!-- DOWNLOAD_START -->     
     <details>
     <summary><b>最新開發版本 DIME v2.0.907 (更新日期: 2026-12-24)</b></summary>
   <!-- DOWNLOAD_END -->
       
   [DIME-Universal.zip](https://github.com/jrywu/DIME/raw/refs/heads/master/installer/DIME-Universal.zip)
     （單一安裝檔同時支援 x86/x64/ARM64 三種平台，安裝程式會自動偵測並安裝對應檔案）

   或依您的平台下載對應的 MSI 安裝檔：

   | 檔案 | 支援平台 |
   |------|----------|
   | [DIME-64bit.msi](https://github.com/jrywu/DIME/raw/refs/heads/master/installer/DIME-64bit.msi) | Windows x64/ARM64 (64位元) |
   | [DIME-32bit.msi](https://github.com/jrywu/DIME/raw/refs/heads/master/installer/DIME-32bit.msi) | Windows x86（32位元） |

   </details>

2. 解壓縮 `DIME-Universal.zip` 取得 `DIME-Universal.exe` 安裝檔至任意目錄

3. **（建議）驗證檔案完整性：**

   **最新穩定發行版本 DIME v.1.3.644 SHA-256 CHECKSUM (更新日期: 2026-05-08):**
   <!-- RELEASE_CHECKSUM_START -->    
    | 檔案 | SHA-256 CHECKSUM |
    |------|----------------|
    | DIME-Universal.exe | `CD82EC8A81B9A1E722DB8F4A64596A1E913BD20906A75B33A6A3B1D0C301271B` |
    | DIME-Universal.zip | `AF914F8CA9ED02BB2D4C1888E77FA46596DE43763AA7590B4066251518AC2317` |
    | DIME-64bit.msi | `4DA9D8FC52A782328D34DD6EA9AADFEC477AC72F2314C5E24CB62E07A0E9DFDA` |
    | DIME-32bit.msi | `95E27015FAC5557869857CD80BC930BA41B8D14BE031A9730BBD1D1055F99E37` |
   <!-- RELEASE_CHECKSUM_END -->   

   <!-- CHECKSUM_START -->
     <details>     
     <summary><b>最新開發版本 DIME v2.0.907 SHA-256 CHECKSUM (更新日期: 2026-12-24)</b></summary>
   
    | 檔案 | SHA-256 CHECKSUM |
    |------|----------------|
    | DIME-Universal.exe | `0F4DB331C0D9A2237C68EC5B81843F85F0D0CB458B3D21C15F6B7B53A7E7FDCD` |
    | DIME-Universal.zip | `618A591B537C0F3240C81577BA179CDE0A3AA27693EC200F415D018C8DBD0D32` |
    | DIME-64bit.msi | `9389C512F53A0B5F19E5EC7A0C9FB406A1548C897B939C4591A23363152C86A5` |
    | DIME-32bit.msi | `CFE5E959CBBE2A8CE0A840FF587D466A4A1AB8218845F5C6BDB72A591CC21539` |
   <!-- CHECKSUM_END -->
     </details>
   
   建議用如下Powershell指令，取得 SHA-256 CHECKSUM，將顯示的CHECKSUM 與上方表格中公布的值比對。
   ```powershell
   # 驗證 .exe 檔案
   Get-FileHash DIME-Universal.exe -Algorithm SHA256
   # 或驗證 .zip 檔案
   Get-FileHash DIME-Universal.zip -Algorithm SHA256
   # 驗證 MSI 檔案
   Get-FileHash DIME-64bit.msi -Algorithm SHA256
   Get-FileHash DIME-32bit.msi -Algorithm SHA256
   ```
   
   > **為什麼需要驗證？** 安裝程式未經數位簽章，因此無法透過 Windows 驗證發行商身分。透過比對 SHA-256 CHECKSUM 可確保下載的檔案與DIME正式發布版本完全一致，未經竄改。

4. 執行 `DIME-Universal.exe` 進行安裝，安裝後會自動新增以下五種輸入法：
    - **DIME自建** - 自建 .cin 碼表輸入法
    - **DIME注音** - 注音輸入法
    - **DIME大易** - 大易輸入法
    - **DIME行列** - 行列輸入法
    - **DIME倉頡** - 倉頡三代輸入法

    > **安裝時的安全警告**
    > 
    > 執行 DIME 安裝程式時，Windows 會顯示使用者帳戶控制 (UAC) 提示，如下所示：
    > 
    > <img src="docs/UAC.png" alt="使用者帳戶控制提示" width="50%" />
    > 
    > **為什麼需要系統管理員權限？**
    >
    > DIME 安裝程式需要系統管理員權限 (elevation rights) 才能完成以下操作：
    >
    > - **註冊輸入法服務**：將 DIME 註冊為 Windows Text Services Framework (TSF) 輸入法，需要寫入系統登錄檔
    > - **複製系統檔案**：將輸入法 DLL 檔案安裝到系統目錄（詳見[檔案說明](#檔案說明)）
    > - **設定系統組態**：配置輸入法在所有使用者帳戶中可用的相關設定
    >
    > 這些操作都需要系統管理員權限才能執行，這是所有輸入法安裝程式的標準要求。
    >
    > **為什麼顯示「未知的發行者」？**
    >
    > UAC 對話框中顯示「**未知的發行者**」(Unknown Publisher)，並且檔案資訊顯示「無法驗證發行者」，這是因為：
    >
    > - **未經數位簽章**：DIME 安裝程式未使用程式碼簽章憑證 (Code Signing Certificate) 進行數位簽章
    > - **簽章成本考量**：程式碼簽章憑證每年需要數百至數千美元的費用，對於免費開源專案來說成本過高
    > - **Windows 安全機制**：Windows 無法驗證安裝程式的發行者身分，因此會顯示此警告
    >
    > **這樣安全嗎？**
    >
    > 儘管顯示未知發行者警告，DIME 仍然是安全的，原因如下：
    >
    > ✅ **100% 開源**：所有原始碼公開於 [GitHub](https://github.com/jrywu/DIME)，任何人都可以檢視和審查
    >
    > ✅ **來源透明**：使用 C++ 和 Rust 開發。第三方程式碼與資料的來源及授權都列在 [Phrase-LICENSE.txt](installer/Phrase-LICENSE.txt)
    >
    > ✅ **可驗證完整性**：請務必從[DIME GitHub 頁面下載安裝包](https://github.com/jrywu/DIME) 並比對 SHA-256 CHECKSUM，以確認下載的檔案未經竄改（見步驟 3）
    >
    > ✅ **無網路連線**：輸入法和設定程式不連線網路，也不傳送任何使用者資料。安裝檔已包含所有檔案
    >
    > ✅ **社群驗證**：開源社群可以驗證程式碼的安全性

5. 如需移除部分 DIME 輸入法，請開啟「設定」→「時間與語言」，再依 Windows 版本開啟中文（台灣）的語言選項。

   - **Windows 11**：選擇「語言與地區」，點選「中文（台灣）」旁的「⋯」，再選擇「語言選項」。
   - **Windows 10**：選擇「語言」，點選「中文（台灣）」，再選擇「選項」。

   **如果「鍵盤」清單是空的**，請先點選「新增鍵盤」，逐一加入「DIME大易」、「DIME行列」、「DIME注音」、「DIME倉頡」和「DIME自建」五種輸入法。

   在「鍵盤」清單中，點選不需要的 DIME 輸入法旁的「⋯」（Windows 10 請直接點選該輸入法），再選擇「移除」。

   **從舊版升級後移除 DIME倉頡**：升級後，按 `Windows + Space` 會看到新增的 DIME倉頡，但「鍵盤」清單可能沒有列出它。請依下列步驟移除：

   1. 在上述語言選項頁面點選「新增鍵盤」，再選擇「DIME倉頡」。
   2. 在「鍵盤」清單中，點選「DIME倉頡」旁的「⋯」，再選擇「移除」。

> **v1.3+ 全新安裝程式**
>
> DIME v1.3 起採用全新安裝程式，除原有的通用安裝檔（`DIME-Universal.exe`）外，另提供針對各平台最佳化的獨立 MSI 安裝檔（`DIME-64bit.msi` 適用於 64 位元平台，含 x64 及 ARM64；`DIME-32bit.msi` 適用於 32 位元平台），可直接使用 Windows 標準套件管理工具進行部署與管理。
>
> **新安裝程式安裝、升級、降級及移除全程無需重開機**，即使輸入法正在執行中亦然。安裝程式採用不中斷服務的檔案替換技術，讓執行中的程序持續使用原版本直到下次輸入法重新載入，無需等待重開機。從舊版安裝程式升級時，新版安裝程式亦會自動靜默移除舊版，無需使用者手動操作。

### 移除

在「設定」→「應用程式」→「已安裝的應用程式」中，搜尋 DIME 並移除

## 使用說明

DIME 安裝完成後會自動新增以下五種輸入法：DIME大易、DIME行列、DIME注音、DIME倉頡、DIME自建。前四者安裝後即可使用，DIME自建則需先透過設定頁面載入自訂 .cin 碼表才能使用，碼表格式請參考[自訂碼表格式](#自訂碼表格式-cin)說明。

「DIME傳統注音」已更名為「DIME注音」，升級後會保留原有設定。如果工作列仍顯示舊名稱，可重新啟動「Windows 檔案總管」來更新顯示。

使用時，點選 Windows 工作列上的語言圖示，或按 `Windows + Space` 在已安裝的輸入法之間循環切換，選擇所需的 DIME 輸入法。

### 全新設計選字視窗與提示視窗 (v1.3.553+)

DIME 選字視窗與提示視窗採用與 Windows 11 一致的現代化 UI 風格，外觀及互動行為完整融入系統，也適用於 Windows 10：

- **圓角外框**：視窗四角圓角設計，搭配全方位柔和陰影，在各種背景下皆清晰易讀。
- **深色模式**：自動跟隨系統深色／淺色模式即時切換配色，無需手動設定。
- **圓角選取列**：目前選取的候選字以圓角矩形反白標示。
- **橫向排列**：預設由左往右顯示候選字。下圖以注音「ㄕˋ」為例，按 `→` 後，反白的候選字從「市」移到「是」。

  ![橫向候選清單收合時，第二個候選字「是」反白](docs/CANDI_HORIZONTAL.png)

  按 `↓` 或點選右側的向下箭頭，即可展開清單。每列顯示一頁，最多同時顯示五列。按 `Esc` 可收合清單。

  ![展開後顯示五列候選字，「是」仍反白，第一列顯示選字鍵](docs/CANDI_HORIZONTAL_EXPANDED.png)

- **直向排列的捲軸**：候選字超過一頁時顯示，僅一頁時自動隱藏。支援滑鼠滾輪、觸控板捲動、點擊箭頭按鈕及拖曳滑桿翻頁，較原版捲軸大幅強化（原DIME捲軸僅有箭頭按鈕，無滑桿可拖曳）。

  捲軸外觀依照 Windows 11「協助工具」→「視覺效果」→「**永遠顯示捲軸**」設定而有所不同：

  | 設定 | 捲軸行為 |
  | --- | --- |
  | 永遠顯示（開） | 完整捲軸（三角箭頭＋滑桿）隨時可見 |
  | 永遠顯示（關，預設） | 多頁時**細線滑桿**隨時可見，其位置與高度即時反映目前頁面在所有頁面中的相對位置；滑鼠移入捲軸區域時展開為完整捲軸，離開後 2 秒自動收回 |

  > **提示：** 若希望捲軸隨時完整顯示，可至「Windows 設定」→「協助工具」→「視覺效果」→ 開啟「永遠顯示捲軸」。此為 Windows 系統層級設定，DIME 會即時套用，無需重新啟動輸入法。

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
| Shift（按住） | Shift 英數輸入模式（見[Shift 英數輸入模式](#shift-英數輸入模式)說明） |
| Ctrl + Space | 切換中英模式（永遠有效） |
| Shift + Space | 切換全形/半形 |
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

### 倉頡輸入法

DIME倉頡使用倉頡三代的取碼方式。A 至 Y 鍵依序是「日月金木水火土竹戈十大中一弓人心手口尸廿山女田難卜」，Z 鍵是「重」。

1. 輸入一至五個字根。
2. 按空白鍵結束字碼。只有一個候選字時，DIME 立即上字。
3. 有多個候選字時，按數字鍵選字。

- **候選字順序**：常用字排在前面。您從候選清單選字後，DIME 會提高這個字在同一字碼的順序。使用智慧選字時，單字的初始順序不受選字次數影響，DIME 改用智慧選字的學習紀錄。
- **字集**：「完整字集」包含 CJK 擴充區的漢字。「繁體中文」只列出 Big5 漢字。請在「輸入設定」的「字集查詢範圍」選擇。電腦需有支援擴充漢字的字型，才能顯示這些字。
- **符號**：以 `Z` 開頭的字碼輸入符號，例如 `za` 是標點和圖形符號、`zbc` 是 ①、`zc` 是平假名、`zd` 是片假名、`zf` 是希臘字母。
- **自訂碼表**：在「自定碼表」頁面載入倉頡碼表後，DIME 會改用您的碼表。刪除 `%APPDATA%\DIME\Cangjie.cin` 即可恢復內建碼表。使用自訂碼表時，DIME 不記錄選字次數。
- **LIME 備份**：還原 LIME 的備份檔後，DIME倉頡會套用您在 LIME 累積的倉頡選字次數，並加入您在 LIME 學過而內建碼表沒有的字碼。DIME 仍使用內建碼表。

### 萬用字元
輸入碼中支援兩種萬用字元：`*` 代表任意數量（含零個）的字根或字碼，`?` 代表恰好一個字根或字碼。萬用字元可出現在輸入碼的任意位置（開頭、中間或結尾），也可組合使用。例如在大易輸入法中，輸入 `a*` 可匹配所有以 `a` 開頭的輸入碼；輸入 `*a` 可匹配所有以 `a` 結尾的輸入碼；輸入 `a?c` 可匹配 `abc`、`adc` 等中間恰好一個字碼的組合。萬用字元可用於快速查詢不確定的字根或字碼組合。注意：不可單獨輸入純萬用字元（如僅輸入 `*` 或 `?`）進行搜尋。

注音輸入法僅支援 `?` 作為萬用字元，不支援 `*`。注音的組字結構為「聲母＋介音＋韻母＋聲調」，`?` 會自動填入下一個尚未輸入的欄位作為萬用匹配。

### Shift 英數輸入模式 (v1.3+)

在中文輸入模式下，未開始組字時，按住 Shift 鍵可直接輸入英數字元，無需切換至英文模式。

#### 基本規則

| 條件 | 行為 |
|------|------|
| 按鍵為**字根鍵**（含大易地址字元） | 由輸入法攔截，依 CapsLock 狀態轉換後輸出 |
| 按鍵為**非字根鍵** | 繞過輸入法，由系統原樣送出 |
| 正在**組字**（輸入緩衝區非空） | Shift 英數模式不作用，按鍵由輸入法引擎處理 |
| 按鍵為**萬用字元** `*` 或 `?` | 優先進入組字引擎啟動萬用字元搜尋（注音不支援 `*`，故 Shift+8 在注音下作為 Shift 英數輸出） |

> **範例**：在行列30中，`,`、`.`、`;`、`/` 為字根鍵，`[`、`]`、`-`、`=` 不是。Shift+`,` 由輸入法處理；Shift+`[` 繞過輸入法，由系統送出 `{`。

#### CapsLock 與字根鍵的輸出對照

下表列出預設設定下，輸入法處理字根鍵時的輸出結果。

| 按鍵類型 | CapsLock OFF | CapsLock ON | 範例 |
|---------|--------------|-------------|------|
| 字母鍵 | 小寫字母 | 大寫字母 | Shift+A → `a` / `A` |
| 數字鍵（`1`~`0`） | Shift 字元 | 基礎數字 | Shift+1 → `!` / `1` |
| 其他符號鍵 | 基礎字元 | Shift 字元 | Shift+- → `-` / `_` |

> **數字鍵備註**：數字鍵的 CapsLock 行為與字母鍵相反。若數字鍵不是字根鍵（如行列 30），則 Shift+數字鍵繞過輸入法，一律由系統送出 Shift 字元（`!@#` 等），不受 CapsLock 影響。兩者差異僅在 CapsLock ON 時：字根鍵輸入法（如大易）可取得基礎數字，非字根鍵輸入法（如行列 30）則始終為 Shift 字元。若需在中文模式下輸入阿拉伯數字，建議在設定頁面將「九宮格數字鍵盤」設為數字輸入模式，直接以數字小鍵盤輸入。

#### 數字鍵行為設定

在「輸入設定」中的「Shift英數模式數字鍵行為」可調整數字鍵區在 Shift 英數模式下的輸出規則：

| 選項 | CapsLock OFF | CapsLock ON | 說明 |
| ------ | ------------- | ------------- | ------ |
| CapsLock 關輸出符號 | Shift 字元（`!`） | 基礎數字（`1`） | **預設行為** |
| CapsLock 關輸出數字 | 基礎數字（`1`） | Shift 字元（`!`） | |
| 永遠輸出符號 | Shift 字元（`!`） | Shift 字元（`!`） | 無論 CapsLock 狀態一律輸出符號 |

Shift+數字鍵的輸出對照：

- 「CapsLock 關輸出符號」（預設）：CapsLock OFF → `!@#$%^&*()`，CapsLock ON → `1234567890`
- 「CapsLock 關輸出數字」：CapsLock OFF → `1234567890`，CapsLock ON → `!@#$%^&*()`
- 「永遠輸出符號」：無論 CapsLock 狀態一律輸出 `!@#$%^&*()`

#### 其他符號鍵行為設定

在「輸入設定」中，選擇「Shift英數模式其他符號鍵行為」。大易、行列、注音、倉頡和通用輸入法可分別設定。此設定不影響數字鍵。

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

其他輸入法的字根鍵可能不同。此設定只適用於 DIME 在 Shift 英數模式下處理的符號鍵。由 Windows 處理的按鍵不受影響。

#### 使用範例

- **中英混合**：輸入「請使用」→ 按住 Shift 輸入 ` git commit ` → 輸入「命令」→「請使用 git commit 命令」。Shift 期間可連續輸入英數及空格（Shift+Space 產生空格）。
- **電子郵件**：CapsLock OFF，按住 Shift 輸入 `user`、`2`（→ `@`）、`example.com` → `user@example.com`。
- **混合數字符號**：輸入「版本」→ Shift 輸入 `v` → 放開 Shift → 數字小鍵盤輸入 `1.2` → Shift 輸入 `-beta` → 輸入「已發布」→「版本v1.2-beta已發布」。

> **注意**：當「全形/半形切換」設定為「以 Shift-Space 熱鍵切換」時，Shift+Space 保留給全形/半形切換，不會輸入空格；需放開 Shift 後按 Space 輸入空格。

### 表情符號

在「輸入設定」開啟「候選字包含表情符號」後，候選字清單會在所有字詞之後列出表情符號。這個選項預設關閉，各輸入法可分別設定。

- DIME 依清單的第一個候選字尋找表情符號，最多列出八個。使用智慧選字時，DIME 依插入點所在的字詞尋找。例如「飛機」先列出與「飛機」有關的表情符號，再列出與「飛」有關的表情符號。
- 用選字鍵、方向鍵或滑鼠選取表情符號，方法與選字相同。使用智慧選字時，表情符號會取代組字區中的字詞。
- 用過的表情符號會排在前面。DIME 不會在密碼欄位和隱私瀏覽視窗中記錄使用次數。
- DIME 直接送出唯一的候選字時，不會顯示清單，因此也不會列出表情符號。
- 使用 Big5 字集、萬用字元或符號清單時，不會列出表情符號。
- 清單以單色顯示表情符號。Windows 字型沒有的表情符號不會列出。國旗和鍵帽符號也不會列出。

### 聯想詞

所有輸入法皆支援聯想詞功能，DIME 使用Windows 內建聯想詞表。使用手動選字或聯想預選時，在輸入設定勾選「提示聯想字詞」即可啟用，每輸入一個中文字後會自動顯示相關聯想詞，以 `Shift + 1~0` 選字(詞)，例如輸入「台」後，聯想詞視窗會顯示「灣」、「北」、「中」和「北市」供選擇。使用者也可透過各輸入法設定的自建詞庫頁面`載入聯想詞表`按鈕載入自訂聯想詞表，聯想詞表格式請參考[聯想詞表格式](#聯想詞表格式)說明。

## DIME 輸入法設定

全新 Windows 11 風格設定介面，以側邊欄 + 卡片式佈局取代舊版 PropertySheet 對話方塊，支援深色模式與響應式佈局。

可透過開始選單中的「DIME設定」開啟設定程式，或在使用輸入法時按下 `Ctrl + \` 直接開啟該輸入法的設定頁面。

在「輸入設定」中展開「重碼選字方式」，即可選擇「手動選字」、「聯想預選」或「智慧選字」。下圖以行列 30 Big5 為例。

![行列輸入法的重碼選字方式選單，已選取智慧選字](docs/NewSettings_Array.png)

### 側邊欄導覽

左側側邊欄提供以下頁面切換：

| 項目 | 說明 |
|------|------|
| 大易輸入法 | 大易輸入法的所有設定 |
| 行列輸入法 | 行列輸入法的所有設定 |
| 注音輸入法 | 注音輸入法的所有設定 |
| 倉頡輸入法 | 倉頡輸入法的所有設定 |
| 自建輸入法 | 自建 .cin 碼表輸入法的所有設定 |
| 自定碼表 | 載入或更新各輸入法主碼表及額外碼表 |
| 備份與還原 | 備份或還原個人詞庫、學習紀錄、自訂碼表和設定 |

### 設定頁面結構

每個輸入法頁面包含四個設定區塊，以卡片方式呈現：

| 卡片 | 說明 |
|------|------|
| **外觀設定**（子頁面） | 橫向排列候選字、候選字視窗預覽、字型設定、色彩模式（淺色／深色／自訂／跟隨系統）、還原預設值 |
| **聲音與通知**（可展開收摺） | 錯誤提示音、錯誤通知視窗、候選字提示音（大易專屬） |
| **輸入設定**（可展開收摺） | 字集查詢範圍、組字設定、候選字操作、中英切換熱鍵、全半形模式、繁簡轉換、反查字根等所有輸入相關設定，以及各輸入法專屬選項 |
| **自建詞庫**（子頁面） | 自建詞庫編輯器（RichEdit）、匯出與匯入功能，內建即時格式檢查 |

點擊「子頁面」卡片（外觀設定、自建詞庫）會進入子頁面，上方顯示麵包屑導覽列（例如「大易輸入法 › 外觀設定」），可點擊返回。

### 外觀設定

![行列輸入法的外觀設定，已開啟橫向排列候選字，並顯示預覽](docs/NewSettings_Appearance.png)

| 設定 | 說明 |
|------|------|
| 橫向排列候選字 | 預設開啟，候選字由左往右排列。若習慣原來的直向排列，請關閉此選項。各輸入法可分別設定。 |
| 字型設定 | 候選字視窗顯示字型與大小 |
| 色彩模式 | `跟隨系統模式`、`淺色模式`、`深色模式`、`自訂` 四種色彩主題，展開後可自訂六項配色 |
| 還原預設值 | 將外觀設定還原為預設值 |

橫向排列時，按左右鍵選字。候選字或聯想詞超過一頁時，按 `↓` 或點選右側的向下箭頭，即可展開清單。每列顯示一頁，最多同時顯示五列。

- 按住候選字或清單中的空白處拖曳，即可移動視窗。拖曳時不會選字。下次開啟清單時，視窗會回到插入點旁。
- 按上下鍵換列。選字鍵只對有標示按鍵的那一列生效。也可以直接點選任一列的候選字。
- 候選字超過清單可顯示的列數時，可拖曳右側的捲軸瀏覽。也可以按 `Page Up`、`Page Down` 換頁。
- 滑鼠滾輪在清單收合時逐字移動，展開後每格移動一列，並保持在同一欄。若末列沒有該欄，則反白最後一個候選字。
- 按 `Esc` 或點選向上箭頭收合清單。收合後再按 `Esc` 可取消選字。

> **色彩模式**：`淺色模式`、`深色模式`、`自訂` 為三套各自獨立的色彩組合，每套均可透過色彩選擇器個別自訂六項配色。Windows 10 1809 版後，設定`跟隨系統模式`時 DIME 依 Windows 淺色/深色模式設定（設定→個人化→色彩）自動切換色彩組合。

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
| 字集查詢範圍 | 選擇主碼表的查詢範圍，各輸入法可分別設定 |
| 九宮格數字鍵盤 | 設定右方九宮格數字鍵盤的功能（`數字鍵盤輸入數字符號`、`數字鍵盤輸入字根`、`僅用數字鍵盤輸入字根`） |
| Shift英數模式數字鍵行為 | 設定在 Shift 英數輸入模式下，數字鍵的輸出行為（`CapsLock 關輸出符號`、`CapsLock 關輸出數字`、`永遠輸出符號`） |
| 注音標點符號 | 注音預設開啟。按 Shift 搭配逗號、句點、分號或單引號鍵輸入中文標點。按反引號（<kbd>&#96;</kbd>）開啟完整符號表。詳見[按鍵對照與選字方式](#注音標點符號)。 |
| Shift英數模式其他符號鍵行為 | 設定按住 Shift 時，其他符號鍵要依 CapsLock 狀態切換，或一律輸出上排符號。 |
| 組字區最大長度 | 設定輸入碼的最大字元數 |
| 以方向鍵換頁 | 直向排列時，用左右鍵換頁。橫向清單收合時，可用上鍵回到上一頁。下鍵一律展開多頁清單。 |
| 以空白鍵換頁 | 使用空白鍵切換至下一頁候選字 |
| 重碼選字方式 | 同一組輸入碼對應多個字時，可選擇「手動選字」（預設）、「聯想預選」或「智慧選字」。各輸入法可分別設定。 |
| 智慧選字保留長度 | 各輸入法可分別設定為 8、16、32 或 64 字。注音預設為 16 字，其他輸入法預設為 8 字。組字區中的標點也算一字。 |
| 打字時同步組字 | 輸入時即時查詢並顯示候選字 |
| 錯誤組字時清除字根 | 輸入錯誤時自動清除目前的字根。使用智慧選字時，已選好的文字和游標位置會保留。 |
| 提示聯想字詞 | 上字後顯示相關詞語。使用智慧選字時，這個選項會隱藏。 |
| 候選字包含表情符號 | 在候選字之後列出與第一個候選字有關的表情符號，最多八個。預設關閉，各輸入法可分別設定。詳見[表情符號](#表情符號)。 |
| 自建詞優先 | 輸入時優先顯示自建詞庫中的字詞（注音無此設定） |
| 中英切換熱鍵 | 設定切換中英輸入的熱鍵（`左右SHIFT鍵`、`右SHIFT鍵`、`左SHIFT鍵`、`無(僅Ctrl-Space鍵)`） |
| 全半形輸入模式 | 設定全半形模式（`以 Shift-Space 熱鍵切換`、`半型`、`全型`） |
| 輸出字元 | 繁簡轉換（`不轉換`、`繁轉簡`） |
| 反查輸入字根 | 選擇用於反查字根的輸入法（可與 Windows 內建輸入法互查） |
| 預設輸入模式 | 啟動時預設為`中文模式`或`英數模式` |

**字集查詢範圍選項（注音）：**

在「注音輸入法」的「輸入設定」中，選擇「字集查詢範圍」。

| 選項 | 漢字數 | 相異碼位數 | 注音對照筆數 | 查詢範圍 |
|------|-------:|-----------:|-------------:|----------|
| 標準字集（預設） | 13,060 | 13,101 | 17,077 | Windows CP950 中的 Big5 漢字，含倚天擴充的 7 個漢字。 |
| Unicode ExtA | 27,214 | 27,256 | 35,564 | CJK 基本區、擴充 A 區，以及標準字集的全部漢字。 |
| Unicode ExtAB | 70,433 | 81,259 | 97,925 | CJK 基本區、擴充 A、B 區及相容漢字。 |

三個選項共用 `lime.db` 中的注音碼表。選擇「標準字集」或「Unicode ExtA」時，DIME 查詢後只列出該字集的候選字。「Unicode ExtAB」列出碼表的全部候選字。

「標準字集」依 Windows CP950 的編碼計算，包含 5,401 個常用字、7,652 個次常用字及 7 個倚天擴充字。相容漢字「兀、嗀」與「兀、嗀」分別計算。Unicode ExtA 包含標準字集的全部字元，因此也收錄相容漢字「兀」（`U+FA0C`）與「嗀」（`U+FA0D`）。

碼表收錄 CJK 基本區 20,633 字、擴充 A 區 6,579 字、擴充 B 區 42,684 字及相容漢字 537 字。每個漢字碼位只計一次，多音字則依讀音分別計算注音對照筆數。

相異碼位數也包含 37 個注音符號與 4 個聲調符號。兩個 Unicode 選項另含「〇」。Unicode ExtAB 還包含 10,782 個私用區碼位和 2 個 [Unicode 非字元](https://www.unicode.org/faq/private_use.html)（`U+FFFFE`、`U+FFFFF`）。私用區字元需搭配對應字型才能正確顯示。

自行匯入注音主碼表後，選擇「標準字集」即可使用該碼表，實際字數依匯入的內容而定。切換至其他字集時，DIME 會保留自行匯入的碼表。

**字集查詢範圍選項（大易、倉頡、自建）：**

| 選項 | 說明 |
|------|------|
| 完整字集 | 查詢主碼表收錄的所有字。 |
| 繁體中文 | 依 Windows CP950 篩選漢字。 |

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
| 空白鍵為第一選字鍵 | 大易、自建 | 以空白鍵選擇第一個候選字 |
| 打滿四碼自動上字 | 行列 30、40 Big5 | 打完第四碼就自動查字，不必先按空白鍵。預設關閉。詳見[滿碼自動上字](#滿碼自動上字)。 |
| 滿碼自動上字 | 自建 | 打滿載入碼表的最長字碼就自動查字，不必先按空白鍵。預設關閉。詳見[滿碼自動上字](#滿碼自動上字)。 |
| 僅接受輸入特別碼 | 行列 | 啟用後僅能輸入特別碼，不接受一般字碼 |
| 特別碼提示 | 行列 | 輸入一般字碼時提示對應的特別碼 |
| 以 `'` 鍵查詢自建詞庫 | 行列30 | `'` 為詞彙結束鍵，勾選時查詢自建詞庫，否則查詢內建行列詞庫。行列40 沒有這個按鍵，因此隱藏此選項，並一律查詢自建詞庫。 |
| 鍵盤對應選擇 | 注音 | 選擇`標準鍵盤`或`倚天鍵盤`排列 |

**重碼選字方式**決定輸入碼對應多個字時，DIME 如何顯示候選字。開啟清單後，候選字的順序、編號和選字鍵都不變。

- **手動選字**一律反白第一個候選字。
- **聯想預選**依序檢查第一頁，反白第一個能與前一字組成兩字詞的候選字。例如使用行列 30 輸入「人」後，打 `nor` 再按空白鍵。若只有「人性」符合，清單仍列出「1 產、2 性」，並反白「性」。開啟「打字時同步組字」時，大易、倉頡、通用及行列 40 只比對即時清單第一頁中輸入碼完全相符的重碼字。若即時清單超過一頁且已開啟「以空白鍵換頁」，按空白鍵會翻到下一頁。要選取即時清單中反白的字，請按 Enter。翻到其他頁時反白第一項，回到第一頁時恢復預選。手動改選後，翻頁時保留手動選取的位置。
- **智慧選字**會參考游標前最多八個連續漢字，從所有頁面的候選字中選出建議字，顯示在游標處。繼續輸入時，DIME 會依上下文重新選字，調整整段尚未確認的文字。按 **←** 或 **→** 移動游標。游標左邊的字就是目前選取的字，按 **↓** 可展開候選清單。從清單選定的字不會再自動改選。按 Enter 確認整段文字。

大易、行列、注音、倉頡和自建輸入法都支援整詞修改。組字區會標示目前選取的字。按 **↓** 時，清單會反白目前的建議詞或單字。較長的詞排在前面，等長的詞依分數由高到低排列，最後列出單字。按 **Home** 或 **End** 移到組字區的第一個或最後一個字。移到句中再輸入，新字會插在目前選取的字後面。

要把新詞加入個人詞庫，先移到詞首或詞尾。按住 **Shift**，再按 **←** 或 **→** 標記 2 至 8 個字。標記範圍不能跨越標點。按 **Enter** 儲存新詞後，文字仍留在組字區。此時可以繼續輸入，或再按一次 **Enter** 確認整段文字。若不想儲存新詞，請在標記時按 **Esc** 取消標記。DIME 會記住新增詞語時使用的輸入法和字碼。

超過保留長度時，DIME 會先送出最前面的詞。若應用程式不支援這項操作、游標位在最前面的詞，或已啟用繁簡轉換，DIME 會繼續保留文字，超過 64 字時才送出整段。按 **Esc** 只能取消尚未送出的部分。

候選清單隱藏時，按 **Backspace** 或 **Delete** 可刪除目前選取的字。若還在輸入字碼，按 **Backspace** 會先刪除最後一碼。

萬用字元、行列詞組和行列的打滿四碼自動上字等查詢，有時只會預覽候選字，尚未加入組字區。按 **Backspace** 後，DIME 會清除原來的預覽，再用剩下的字碼查詢。如果 DIME 將查到的字加入組字區，接著輸入的字碼會用來查下一個字。若使用逸出鍵輸入符號，按 **Backspace** 會取消該次輸入。

使用智慧選字時，「打字時同步組字」和「提示聯想字詞」會暫停並隱藏。切回手動選字或聯想預選時，這兩個選項會重新顯示，並保留原來的設定。

使用智慧選字時，DIME 會在上字後自動記住你從候選清單選定的字詞。直接接受建議或取消組字時，DIME 不會記錄。大易二碼模式例外：按 **Enter** 送出的文字，即使沒有選字也會記錄。各輸入法共用本機的字詞使用次數。DIME 也會分別記住各輸入法的字碼和前一個詞，供下次選字時參考。若應用程式將欄位標示為密碼，DIME 不組字，按鍵直接送到應用程式。若欄位標示為私人輸入，例如瀏覽器的私密視窗，DIME 照常組字，但停用學習及新增詞語。應用程式若未標示欄位用途，DIME 可能無法辨識。

### 滿碼自動上字

行列和自建輸入法可以在打滿字碼時自動查字，不必先按空白鍵。兩個選項都在該輸入法的「輸入設定」中，預設關閉。

| 輸入法 | 選項 | 滿碼長度 | 使用條件 |
|--------|------|----------|----------|
| 行列 | 打滿四碼自動上字 | 固定為四碼 | 「字集查詢範圍」選擇「行列30 Big5 (繁體中文)」或「行列40 Big5」 |
| 自建 | 滿碼自動上字 | 載入的碼表中最長的字碼 | 「組字區最大長度」不小於碼表的最長字碼 |

打滿碼後，DIME 依查到的候選字數目處理。字碼含萬用字元時不自動查字。

- **只有一個候選字**：DIME 直接上字。
- **有重碼**：DIME 依「重碼選字方式」選取候選字。
  - **手動選字**顯示候選字清單，反白第一個候選字。
  - **聯想預選**顯示候選字清單，反白預選的字。沒有可預選的字時，反白第一個候選字。
  - **智慧選字**由智慧選字選出建議字，顯示在游標處。
- **查不到字**：DIME 視為錯誤組字，依「錯誤組字時清除字根」的設定處理。

使用手動選字或聯想預選時，重碼清單出現後，接著打下一個字的字碼，DIME 就送出反白的字，並開始輸入下一個字。要選其他候選字，請照常使用選字鍵或方向鍵。

使用智慧選字時，行列和自建輸入法的處理方式不同。

- **自建**：查到的字一律加入組字區，只有一個候選字時也不立即上字。接著輸入的字碼用來查下一個字，按 Enter 確認整段文字。
- **行列**：組字區已有尚未確認的文字時，查到的字加入組字區。組字區是空的時，只有一個候選字就直接上字。有重碼時，DIME 在游標處預覽建議字，接著打下一個字的字碼就送出這個字。

DIME 自動送出唯一的候選字後，會略過緊接著的第一次空白鍵。習慣打完字碼就按空白鍵的使用者，不會因此多打一個空格。要輸入空格，請再按一次空白鍵。若上字後出現聯想清單，第一次空白鍵只關閉清單，下一字仍可依剛輸入的字預選。若先按下滑鼠按鍵、捲動滾輪或切換焦點，即使游標位置不變，DIME 也不會略過下一次空白鍵。只有自動送出唯一的候選字時才略過空白鍵。用下一個字碼或選字鍵送出重碼字時，以及智慧選字把字加入組字區時，DIME 照常處理空白鍵。

**行列的「打滿四碼自動上字」**只適用於行列 30 和行列 40 的 Big5 字集。切換到 Unicode 字集時，這個選項會隱藏。切回 Big5 後，它會重新顯示，並保留原來的設定。

![行列 30 Big5 開啟打滿四碼自動上字後，以單引號查詢自建詞庫的選項隱藏](docs/NewSettings_ArrayBig5.png)

行列 30 開啟這項功能後，漢字限於原始 Big5 的 13,051 個字。除了符號碼，仍可用 `,` 輸入「，」、`.` 輸入「。」、`;` 輸入「：」「；」「〇」，以及 `ou` 輸入「〇」。DIME 會暫停用單引號查詞，並保留原來的詞庫設定。例如打完 `aaex` 就會輸入「武」。若要用 `aaex'` 查詢「三餐」，請先關閉這項功能。

**自建輸入法的「滿碼自動上字」**依載入的碼表判斷滿碼。例如碼表最長的字碼是三碼，打完第三碼就自動查字。碼表若有少數較長的字碼，滿碼長度仍以最長的字碼為準。自建詞庫若有以目前字碼開頭的更長字碼，DIME 不自動查字，可以繼續輸入或按空白鍵。

「組字區最大長度」小於碼表的最長字碼時，打不到滿碼，這項功能不會生效。設定頁面會把這個選項的說明文字換成提示，例如「組字區最大長度小於碼表的最長字碼（3 碼），無法自動上字。」調高「組字區最大長度」後，提示就會消失。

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

DIME 先查主碼表與自建碼表。兩者都查不到時，才查注音標點碼表。標點組字優先於 Shift 英數直接輸出。若要直接輸入 `,`、`.`、`<` 或 `>`，請在「輸入設定」關閉「注音標點符號」，再設定「Shift英數模式其他符號鍵行為」。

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
  > **注音自訂詞組說明**
  > 
  > 使用注音輸入法自訂詞組功能時，需使用 `\` 鍵導引導跳過注音音節處理流程並進入自訂詞組模式。請注意，`\` 僅作為引導鍵，不會作為查詢自訂詞組表的編碼查詢。

  > **自建詞庫即時格式檢查**
  >
  > 自訂詞庫編輯器內建即時驗證機制，在輸入過程中自動以顏色標記錯誤行，無需等到套用才發現格式問題。
  > 觸發時機：按下 Enter 或空白鍵（分隔符）後、貼上內容後、大量刪除後，以及持續輸入時每隔 N 個按鍵。套用或匯出時亦會執行一次驗證；若有錯誤則中止操作並提示使用者。
  > 驗證採三級層次，依嚴重程度以不同顏色標示：
  >
  >  | 層級 | 顏色 | 錯誤類型 | 說明 |
  >  |------|------|----------|------|
  >  | Level 1 | 洋紅色 | 格式錯誤 | 行不符合「輸入碼 空白 字詞」格式 |
  >  | Level 2 | 橘色 | 輸入碼過長 | 輸入碼長度超過輸入法設定組字區最大長度（行列固定為5，大易、倉頡、自建可在設定頁面設定，注音為 64） |
  >  | Level 3 | 紅色 | 無效字碼 | 輸入碼中含有非輸入法字根（注音因有引導鍵，無限制） |
  > **顏色配色會依目前介面主題（深色／淺色）自動調整。**
  >
  > Level 3 字元檢查規則依輸入法模式而異：
  >- **注音**：輸入碼允許可列印 ASCII 字元（`!` 至 `~`），但首碼不得為 `?` 萬用字元
  >- **其他輸入法**：輸入碼必須為輸入法字根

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
| 聯想詞彙表 | 載入所有輸入法共用的聯想詞彙表 |

> **自訂碼表提示：** 若要客製化碼表內容，可將內建的 .cin 檔案複製到自己的資料夾再編輯，存檔後點選對應按鈕載入。行列碼表位於 `%ProgramFiles%\DIME\Tables\`，注音碼表位於 `%ProgramFiles%\DIME\`。碼表格式請參考[自訂碼表格式](#自訂碼表格式-cin)說明。

### 備份與還原

「備份與還原」頁面可將個人資料存成一個 `.limedb` 檔案，並在同一部或另一部 Windows 電腦還原。這個頁面也可還原 LIME 的備份檔：

![備份與還原頁面](docs/NewSettings_Backup.png)

備份檔包含：

- 個人詞庫 `lime.db`，包括學習紀錄和手動新增的詞。
- 五種輸入法的設定。
- 您載入的碼表和自建詞庫。DIME 隨附的碼表和 Windows 內建的碼表檔案不在備份檔中。

> **備份檔未加密，並包含您輸入過的詞語。請存放在安全的位置。**

還原時，DIME 先檢查備份檔，再列出內容並請您確認。還原會取代目前的個人詞庫，以及備份檔中的設定和碼表。備份檔沒有的自訂碼表會保留。還原後，DIME 會分別列出個人詞庫、碼表和設定的結果。

每次還原前，DIME 都會自動備份目前的資料，存為 `%LOCALAPPDATA%\DIME` 資料夾中的新檔案，例如 `BeforeRestore-20261223-090502.limedb`。檔名包含日期和時間，還原結果的視窗會顯示這次的檔名。若要回復還原前的資料，請還原這個檔案。

全部檔案都還原成功後，DIME 才會刪除較舊的自動備份，並保留最近 5 份。還原失敗、中斷或有檔案未還原時，DIME 不會刪除自動備份。您選擇還原的檔案也不會被刪除。

若目前的個人詞庫已嚴重損壞，仍可還原備份檔。這時的自動備份會保留損壞檔案的原始內容，只供救援資料使用，DIME 不能還原它。

還原期間可以繼續輸入文字。還原前尚未寫入的學習紀錄會捨棄。新版 DIME 建立的備份檔不能用舊版 DIME 還原。

#### 還原 LIME 的備份檔

請在 Android 或 iOS 的 LIME 建立完整備份，將備份檔（`.zip` 或 `.limedb`）複製到電腦，再用「還原」選擇這個檔案。DIME 會將 LIME 的資料併入個人詞庫，不會取代目前的資料：

- 詞和相鄰詞的學習紀錄用於智慧選字。同一個詞在兩邊都有紀錄時，使用較大的次數，所以重複還原不會累加。
- DIME 不使用的 LIME 碼表和紀錄會保留在個人詞庫和之後的備份檔中，供日後還原到 LIME。
- LIME 的設定不會還原。備份後在 LIME 刪除的詞會再次出現。

還原後，DIME 會列出每一類資料的結果。若有資料沒有併入，會列出數量和原因。還原到 LIME 需要支援新格式的 LIME 版本。

### 深色模式

設定介面支援 Windows 深色模式，自動偵測系統主題並切換標題列、側邊欄、卡片及控制項配色。候選字視窗色彩可在「外觀設定 › 色彩模式」中獨立設定。

### 命令列介面（CLI）

`DIMESettings.exe` 支援 headless CLI 模式，可透過命令列查詢、設定及管理輸入法，詳見 [DIME_CLI.md](docs/DIME_CLI.md)。

> **舊版設定介面：** v1.3.588 及更早版本使用 PropertySheet 對話方塊設定介面，相關說明請參考 [docs/OLD_SETTINGS.md](docs/OLD_SETTINGS.md)。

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

**`%sorted` 索引機制（DIME 專屬）：**

`%sorted` 是 DIME 專屬的控制鍵，用於大幅加速碼表查詢效能。當 `%sorted 1` 啟用時，DIME 會在載入碼表時建立**字首索引表（Radical Index Map）**：

1. **索引建立**：解析 `%chardef` 區段時，記錄每個輸入碼首碼第一次出現的檔案位置
2. **快速定位**：查詢時直接跳轉至輸入首碼開頭的位置，無需從頭搜尋
3. **提前終止**：找到符合的字碼後，遇到不同首字母即停止搜尋

**使用條件：**
 `%chardef` 區段內的輸入碼**必須先行排序** (不區分大小寫)

**效能比較：**

| 設定 | 搜尋方式 | 適用情境 |
|------|----------|----------|
| `%sorted 0` 或未設定 | 從頭到尾逐行搜尋 | 小型碼表、未排序碼表 |
| `%sorted 1` | 索引定位 + 提前終止 | 大型已排序碼表（建議） |

**範例：** 若碼表已排序，輸入 `ba` 查詢時：
1. 透過索引直接跳至 `b` 開頭的位置
2. 搜尋直到找到所有 `ba` 的對應字
3. 遇到 `bb` 或 `c` 開頭時立即停止

**建議：** 對於超過 10,000 筆資料的碼表，強烈建議碼表先行排序並啟用 `%sorted 1`。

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

聯想詞表使用 .cin 碼表格式，可省略 `%keyname` 區段，直接使用 `%chardef` 定義輸入碼與字詞對應，請用 **UTF-8** 編碼儲存，在任何一個輸入法自建詞庫頁面用`載入聯想詞表`按鍵載入 (請見[自建詞庫與自訂碼表](#自建詞庫與自訂碼表))。輸入碼為剛輸入的中文字，對應的聯想詞。例如輸入「台」後，聯想詞視窗會顯示「灣」、「北」、「中」和「北市」供選擇。詞表格式詳見下方範例：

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

> **注意**：載入自訂聯想詞表後會取代 Windows 內建聯想詞表。若自訂詞表收錄的詞彙不夠完整，建議繼續使用內建聯想詞表以獲得較佳的聯想效果。



## 碼表來源與授權

| 碼表 | 來源與授權 |
|------|------------|
| 行列30、擴充字集、簡碼、特別碼及行列詞庫（`Array-Phrase.cin`） | 行列碼表由老刀（葉光哲，gontera）整理及轉製，碼表與詞庫均取自 [gontera/array30](https://github.com/gontera/array30)。依[行列輸入法授權聲明](https://github.com/gontera/array30/wiki)，發明人廖明德先生免費授權各中文系統採用行列輸入法及其對照表，並無償授權第三方開發者將[行列詞庫](https://github.com/gontera/array30#readme)用於行列輸入法。DIME 只在行列輸入法使用行列詞庫。 |
| 行列40（`Array40.cin`） | 取自 [gontera/array40](https://github.com/gontera/array40)，著作權為葉光哲（gontera）所有，允許複製、散布，並在註明來源後修改。DIME 增減了少數符號。 |
| 注音 | 注音碼表（`bpmf-ext.cin`）取自 [OpenVanilla](https://github.com/openvanilla/openvanilla/blob/4a5ccb74df46db6872353456acd6dae8de73651b/DataTables/bpmf-ext.cin#L1-L4)，原始碼表為公眾領域（Public Domain）。 |
| 倉頡三代 | 倉頡碼表在 `lime.db` 中，取自 [Cangjie3-Plus](https://github.com/Arthurmcarthur/Cangjie3-Plus)（MIT 授權，Copyright (c) 2025 朱邦復（發明）/倉頡之友·馬來西亞（修訂）/倉頡三代補完計劃（修訂））。部分字碼取自 [libcangjie](https://gitlab.freedesktop.org/cangjie/libcangjie)（公眾領域）、[Cangjie5](https://github.com/Jackchows/Cangjie5)（MIT 授權，Copyright (c) 2025 朱邦復（發明）/倉頡之友·馬來西亞（修訂）/倉頡五代補完計劃（修訂））和 [Unihan](https://www.unicode.org/Public/18.0.0/ucd/Unihan.zip)（Unicode License V3）。字序使用 McBopomofo 的詞頻（MIT 授權），字頻分數由 DIME 智慧選字詞庫計算（CC BY 4.0 授權）。[授權全文](installer/Phrase-LICENSE.txt)隨 DIME 安裝。 |
| 繁簡轉換表（DIME 程式的一部分） | 取自 [OpenCC](https://github.com/BYVoid/OpenCC) 1.4.2（Apache License 2.0，Copyright 2010-2026 Carbo Kuo and contributors），並經修改：每個字只對應一個字，刪去部分字，並更正部分對應。[授權全文](installer/OpenCC-LICENSE.txt)隨 DIME 安裝。 |
| 表情符號資料（在 `lime.db` 中） | 取自 [Unicode](https://unicode.org/Public/17.0.0/emoji/emoji-test.txt) 17.0（Unicode License v3，Copyright © 1991-2026 Unicode, Inc.）及 [emojibase](https://github.com/milesj/emojibase) 17.0.0（MIT 授權，Copyright (c) 2017-2019 Miles Johnson），並經修改：刪去有膚色的表情符號，並合併名稱與標籤。[授權全文](installer/Emoji-LICENSE.txt)隨 DIME 安裝。 |
| 大易主碼表及聯想詞表 | DIME 安裝程式不附這兩份碼表。DIME 預設從 Windows 內建的 Table Text Service（TTS）讀取資料，首次使用時會將所需檔案複製到 `%APPDATA%\DIME`。 |

行列詞庫供行列輸入法依詞組編碼查詢。手動選字及聯想預選使用自訂的 `Phrase.cin` 提示聯想字詞。未提供這份檔案時，DIME 會查詢 Windows TTS 的 `[Phrase]` 區段。

智慧選字使用隨附的 `lime.db`。詞庫取自國家教育研究院通用詞頻表（CC BY 4.0）、MozTW 繁體中文例句（CC0）、Tatoeba 華語例句（CC BY 2.0 FR）及 12 個中央機關（構）的開放資料（政府資料開放授權條款或 CC0）。注音讀音、部分詞頻和標點符號取自 McBopomofo 的 BPMFMappings.txt、phrase.occ 及 BPMFPunctuations.txt（MIT 授權）。整合後的詞庫採 CC BY 4.0 授權。選字程式參考 Yahoo! KeyKey 的 Manjusri。詳見[資料來源與授權](installer/Phrase-LICENSE.txt)及[智慧選字設計](docs/SMART_SELECTION.md)。

`lime.db` 是 DIME 和 [LIME](https://github.com/lime-ime/limeime) 共用的格式，另含下列資料。DIME 目前不使用這些資料，只供備份檔在兩個產品間還原：

| 內容 | 來源與授權 |
|------|------------|
| 聯想詞 | 由上述詞庫產生，授權與詞庫相同。 |
| 鍵盤配置的名稱與設定 | 取自 LIME 的 `lime.db`（GPL v3）。 |

`lime.db` 不含大易碼表。DIME 會用 Windows 內建的檔案，在您的電腦上建立大易碼表。完整清單見 [LIME_DB_SEED.md](docs/LIME_DB_SEED.md)。

DIME 標誌使用美國 10 分硬幣正面照片（United States Mint image），取自 Wikimedia Commons 的 [Dime_Obverse_13.png](https://commons.wikimedia.org/wiki/File:Dime_Obverse_13.png)。本專案修改了這張照片：調整硬幣的色調與光影、重製硬幣邊緣，並加上印有 DIME 的藍色鍵帽。DIME 與美國鑄幣局（United States Mint）無任何關聯，亦未獲其認可或背書。

## 檔案說明

### 安裝檔案

安裝程式會依據作業系統平台安裝對應的檔案：

**系統檔案：**

| 平台 | 檔案 | v1.2 安裝位置 | v1.3+ 安裝位置 | 說明 |
|------|------|---------------|----------------|------|
| x64 | `DIME.dll` (x64) | System32 | `%ProgramFiles%\DIME\amd64\` | 64 位元輸入法核心 |
| x64 | `DIME.dll` (x86) | SysWOW64 | `%ProgramFiles%\DIME\x86\` | 32 位元輸入法核心，供 x86 程式使用 |
| ARM64 | `DIME.dll` (ARM64EC) | System32 | `%ProgramFiles%\DIME\arm64\` | ARM64EC 輸入法核心，支援 ARM64 原生程式與 x64 程式（模擬環境） |
| ARM64 | `DIME.dll` (x86) | SysWOW64 | `%ProgramFiles%\DIME\x86\` | 32 位元輸入法核心，供 x86 程式使用（模擬環境） |
| x86 | `DIME.dll` (x86) | System32 | `%ProgramFiles%\DIME\x86\` | 32 位元輸入法核心 |

**程式檔案（`%ProgramFiles%\DIME\`）：**

| 檔案 | 說明 |
|------|------|
| `DIMESettings.exe` | DIME 設定程式 |
| `lime.db` | 智慧選字的初始詞庫，倉頡、行列及注音的碼表，表情符號資料，以及與 LIME 共用的資料表 |
| `Tables\Array.cin` | 行列30 主碼表（備用） |
| `Tables\Array40.cin` | 行列40 主碼表（備用） |
| `Tables\Array-Ext-B.cin` | 行列30 CJK Ext-B 擴充碼表（備用） |
| `Tables\Array-Ext-CD.cin` | 行列30 CJK Ext-CD 擴充碼表（備用） |
| `Tables\Array-Ext-EF.cin` | 行列30 CJK Ext E-J 擴充碼表（備用） |
| `Tables\Array-Phrase.cin` | 行列詞庫（備用） |
| `Tables\Array-shortcode.cin` | 行列簡碼表（備用） |
| `Tables\Array-special.cin` | 行列特別碼表（備用） |
| `Phrase-LICENSE.txt` | 詞庫、行列碼表及行列詞庫的資料來源與授權條款，以及繁簡轉換表的來源 |
| `GPL-3.0.txt` | `lime.db` 中 LIME 鍵盤配置資料的授權全文 |
| `OpenCC-LICENSE.txt` | 繁簡轉換表的來源與授權全文 |
| `Emoji-LICENSE.txt` | 表情符號資料的來源與授權全文 |
| `bpmf-ext.cin` | 注音主碼表（備用） |
| `bpmf-punctuations.cin` | 注音標點碼表及符號清單（備用） |

行列和注音的內建碼表都在 `lime.db`。DIME 先讀取個人資料夾的 `lime.db`，再讀取安裝目錄的 `lime.db`。兩份都無法使用，或其中沒有所需的碼表時，DIME 改讀上表的備用檔案，之後再試 `lime.db`。備用檔案的候選字與順序都和 `lime.db` 相同。

### 智慧選字的個人詞庫

在一般桌面程式首次使用智慧選字時，DIME 會將初始詞庫複製到 `%LOCALAPPDATA%\DIME\lime.db`。這份副本也會儲存學習紀錄和手動新增的詞。若要備份這份資料，請使用[備份與還原](#備份與還原)。

#### 刪除學習紀錄

DIME 目前無法單獨清除學習紀錄，也無法刪除個別新增的詞。您可以刪除整份個人詞庫。這也會刪除自行新增的詞和倉頡的選字次數。

1. 登出 Windows 再登入，讓程式不再使用個人詞庫。
2. 刪除 `%LOCALAPPDATA%\DIME` 資料夾中的 `lime.db`。若有 `Phrase.db`，也請一併刪除。
3. 下次使用時，DIME 會建立新的初始詞庫。

這個資料夾中的自動備份 `BeforeRestore-*.limedb`，以及您自己建立的備份檔，也包含學習紀錄。不再需要時，請一併刪除。移除 DIME 時，安裝程式會保留個人詞庫。

#### 個人詞庫的檔名與更新

v1.3.730 及更早版本的檔名是 `Phrase.db`。升級後，安裝程式將個人詞庫改名為 `lime.db`，內容和學習紀錄不變。安裝時已登入的使用者，在下次登入 Windows 時完成改名。改名完成前，DIME 沿用 `Phrase.db`。若 `lime.db` 已存在，安裝程式不覆寫它。

2.0 版的 `lime.db` 增加了與 LIME 共用的資料表。升級後首次啟用 DIME 時，DIME 在背景將這些資料表加入個人詞庫。輸入不需要等候，學習紀錄和自行新增的詞都會保留。DIME 同時換用新版的語言模型，因此智慧選字的候選字順序可能改變。若這個步驟失敗，個人詞庫仍可使用，下次啟動應用程式時再試。

若 DIME 在 Windows 的 AppContainer 沙箱內執行，只會以唯讀方式開啟安裝目錄的初始詞庫。此時仍可使用內建詞頻選字，但無法使用個人詞庫、記住選字結果或新增詞語。能否讀取初始詞庫仍受應用程式的檔案權限限制。

### 使用者資料（`%APPDATA%\DIME\`）

DIME 會在使用者的漫遊設定檔資料夾建立 `DIME` 目錄，存放個人化設定與碼表：

**設定檔（.ini）：**

| 檔案 | 說明 |
|------|------|
| `DayiConfig.ini` | 大易輸入法設定 |
| `ArrayConfig.ini` | 行列輸入法設定 |
| `PhoneConfig.ini` | 注音輸入法設定 |
| `CangjieConfig.ini` | 倉頡輸入法設定 |
| `GenericConfig.ini` | 自建輸入法設定 |

**主碼表：**

內建的行列、注音和倉頡碼表在 `lime.db`，不會複製到使用者目錄。使用者可透過各輸入法設定頁面的「載入主碼表」按鈕載入任意 .cin 檔案，載入時會自動轉換編碼（UTF-8 → UTF-16）並重新命名為該輸入法的固定檔名（見下表）

| 檔案 | 說明 |
|------|------|
| `Dayi.cin` | 大易主碼表 |
| `Array.cin` / `Array40.cin` | 使用者匯入的行列30/40主碼表 |
| `Phone.cin` | 使用者匯入的注音主碼表 |
| `Cangjie.cin` | 使用者匯入的倉頡主碼表 |
| `Generic.cin` | 自建輸入法主碼表 |

**Windows 內建碼表：**

首次使用時會自動從 `%PROGRAMFILES%\Windows NT\TableTextService` 目錄複製

| 檔案 | 說明 |
|------|------|
| `TableTextServiceDaYi.txt` | Windows 內建大易碼表與聯想詞表([Phrase]段落) |
| `TableTextServiceArray.txt` | Windows 內建行列碼表與聯想詞表([Phrase]段落) |

**Big5 過濾快取：**

開啟 Big5 候選字過濾時，DIME 會自動產生 `*-Big5.cin` 或 `*-Big5.txt` 快取檔案（例如 `Array-Big5.cin`、`TableTextServiceDaYi-Big5.txt`），儲存過濾後的碼表以避免每次載入時重新過濾。內建的行列碼表不需要這個檔案。當來源碼表更新時會自動重建。

**自建詞庫：**

使用者透過各輸入法設定頁面的「自建詞庫」功能新增自建字詞時，會自動建立對應的詞庫檔案：


| 檔案類型 | 檔案名稱 | 說明 |
|---------|---------|------|
| 使用者編輯格式 (.txt) | `DAYI-CUSTOM.txt` | 大易自建詞庫（可直接編輯的文字檔） |
| 輸入法引擎格式 (.cin) | `DAYI-CUSTOM.cin` | 大易自建詞庫（輸入法實際使用） |
| 使用者編輯格式 (.txt) | `ARRAY-CUSTOM.txt` | 行列自建詞庫（可直接編輯的文字檔） |
| 輸入法引擎格式 (.cin) | `ARRAY-CUSTOM.cin` | 行列自建詞庫（輸入法實際使用） |
| 使用者編輯格式 (.txt) | `PHONETIC-CUSTOM.txt` | 注音自建詞庫（可直接編輯的文字檔） |
| 輸入法引擎格式 (.cin) | `PHONETIC-CUSTOM.cin` | 注音自建詞庫（輸入法實際使用） |
| 使用者編輯格式 (.txt) | `CANGJIE-CUSTOM.txt` | 倉頡自建詞庫（可直接編輯的文字檔） |
| 輸入法引擎格式 (.cin) | `CANGJIE-CUSTOM.cin` | 倉頡自建詞庫（輸入法實際使用） |
| 使用者編輯格式 (.txt) | `GENERIC-CUSTOM.txt` | 自建輸入法自建詞庫（可直接編輯的文字檔） |
| 輸入法引擎格式 (.cin) | `GENERIC-CUSTOM.cin` | 自建輸入法自建詞庫（輸入法實際使用） |
```
.txt 檔案（使用者編輯格式）
  📝 使用者可直接用文字編輯器開啟修改
  💾 UTF-16LE 編碼（含 BOM）
  📋 簡化格式：僅包含 `輸入碼 字詞` 的內容
  🖊️ 設定頁面編輯框顯示和編輯的就是此檔案內容
  💡 可手動編輯後，下次開啟設定頁面會自動載入

.cin 檔案（輸入法引擎格式）
  ⚙️ 輸入法引擎實際載入使用的碼表
  💾 UTF-16LE 編碼
  📋 標準 .cin 格式：包含 `%chardef begin/end` 控制區段
  🔤 特殊字元自動跳脫處理（`\` → `\\`、`"` → `\"`，並視需要加上雙引號）
  🔄 每次點選「套用」時，會自動從 `.txt` 轉換生成
```

**聯想詞表：**

使用者透過各輸入法設定頁面的「載入聯想詞表」按鈕載入自訂聯想詞表時，會自動建立，以取代Windows內建聯想詞表。此檔案為所有輸入法共用：

| 檔案 | 說明 |
|------|------|
| `Phrase.cin` | 通用聯想詞表（所有輸入法共用） |

**行列專用碼表：**

使用者匯入的行列碼表使用下列檔名：

| 檔案 | 說明 |
|------|------|
| `Array.cin` | 行列30 主碼表 |
| `Array-Ext-B.cin` | CJK Ext-B 擴充字 |
| `Array-Ext-CD.cin` | CJK Ext-CD 擴充字 |
| `Array-Ext-EF.cin` | CJK Ext-E~J 擴充字 |
| `Array-Phrase.cin` | 行列詞庫 |
| `Array-shortcode.cin` | 行列簡碼 |
| `Array-special.cin` | 行列特別碼 |
| `Array40.cin` | 行列40 碼表(當選用行列40) |

每個檔案只取代同名的內建碼表，其他碼表仍使用內建版本。DIME 不修改也不刪除這些檔案，更新 DIME 後仍使用您的碼表。若要改回內建碼表，請刪除或移走對應的檔案。

2.0 以前的版本會將內建碼表複製到這個資料夾。DIME 依檔案內容辨識這些副本，不會讀取它們，而是使用內建的新碼表。


**詞頻與簡繁轉換表：**

使用萬用字元時，DIME 依 `lime.db` 的字頻排列候選字，最常用的字在前。DIME 不再安裝 `TCFreq.cin`。

`%APPDATA%\DIME` 中有自行修改過的 `TCFreq.cin` 時，DIME 依這個檔案排序。檔案內容與以前隨附的版本相同時，DIME 不使用這個檔案。DIME 不會修改或刪除這個檔案。

DIME 使用程式內建的繁簡轉換表，不讀取 `%APPDATA%\DIME` 中的 `TCSC.cin`。DIME 不會修改或刪除這個檔案。



> **注意**：不建議直接修改%APPDATA%\DIME下的碼表檔案，請透過設定頁面載入自訂碼表或自建詞庫來覆蓋使用者資料夾中的碼表，以確保格式與編碼正確。

## 開發者 / For Developers

DIME 是開源專案，歡迎開發者 fork 並基於 DIME 建立衍生專案或軟體。

DIME is an open-source project. Developers are welcome to fork and build derivative projects or software based on DIME.

**專案特色 / Project Highlights:**
- ✅ **原生程式碼** / Native code - C++ 輸入法與 Rust 核心 [lime-core](https://github.com/jrywu/lime-core)，不必另外安裝執行環境 / C++ input method and the Rust core lime-core, with no runtime to install
- ✅ **BSD 3-Clause 授權** / BSD 3-Clause License - 商業與非商業皆可使用 / Free for commercial and non-commercial use
- ✅ **多平台支援** / Multi-platform Support - x86/x64/ARM64EC 單一程式碼基底 / Single codebase for all platforms
- ✅ **完整的 TSF 實作** / Complete TSF Implementation - Windows Text Services Framework 標準實作 / Standard Windows TSF implementation

**從原始碼建置 DIME / Building DIME from Source:**

📖 **[建置指南 / Build guide](docs/HOW_TO_BUILD.md)**

請參閱建置指南，安裝 Visual Studio 元件、取得完整的 Git 紀錄、編譯各平台版本並製作安裝程式。

Follow the build guide to install Visual Studio components, clone the full Git history, compile each target and package the installer.

DIME 2.0 安裝程式一律使用 [lime-core](https://github.com/jrywu/lime-core) 的 Rust 核心。原始碼位於 Git 子模組 `src/rust`。專案預設仍使用 C++，供比較測試。請參閱 [lime-core 開發指南](docs/LIME_CORE.md)。

DIME 2.0 installers always use the [lime-core](https://github.com/jrywu/lime-core) Rust session. The source is in the `src/rust` submodule. The project defaults to C++ for comparison. See the [lime-core development guide](docs/LIME_CORE.md).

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

> **Important:** Before installing, compare the SHA-256 hash output with the checksum published in the [release notes](https://github.com/jrywu/DIME/releases/latest). The installer is unsigned — hash verification ensures the file has not been tampered with.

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

