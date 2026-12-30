# 安裝檔案與使用者資料

這份文件供開發者參考。使用者的說明請見 [README](../README.md)。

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
| `bpmf-ext.cin` | 注音主碼表（備用） |
| `bpmf-punctuations.cin` | 注音標點碼表及符號清單（備用） |
| `TCFreq.cin` | 字頻表，用於萬用字元的候選字排序（備用） |
| `TCSC.cin` | 繁簡轉換表（備用） |
| `Phrase-LICENSE.txt` | DIME、核心、Microsoft 範例程式、Rust、碼表及資料的合併聲明 |
| `OpenCC-LICENSE.txt` | `TCSC.cin` 指定的繁簡轉換表聲明 |

行列和注音的內建碼表都在 `lime.db`。DIME 先讀取個人資料夾的 `lime.db`，再讀取安裝目錄的 `lime.db`。兩份都無法使用，或其中沒有所需的碼表時，DIME 改讀上表的備用檔案，之後再試 `lime.db`。備用檔案的候選字與順序都和 `lime.db` 相同。

使用萬用字元 `*` 或 `?` 時，DIME 依安裝目錄 `lime.db` 的語言模型計算字頻，最常用的字在前。無法讀取這份 `lime.db` 時，DIME 改讀 `TCFreq.cin`，一分鐘後再試 `lime.db`。`scripts/build_tcfreq_table.py` 從同一個語言模型產生 `TCFreq.cin`，兩者的分數相同，因此候選字的順序也相同。

繁簡轉換表在 `DIME.dll` 中，是 lime-core 的一部分，不需要 `lime.db`。lime-core 無法轉換時，DIME 改讀 `TCSC.cin`，例如原文含有不完整的 UTF-16 字元。`TCSC.cin` 和 lime-core 的繁簡轉換表相同，每個字的結果都一樣。使用者自己修改過的 `TCSC.cin` 優先，請見下方的「詞頻與簡繁轉換表」。

### 智慧選字的個人詞庫

在一般桌面程式首次使用智慧選字時，DIME 會將初始詞庫複製到 `%APPDATA%\DIME\Private\lime.db`。這份副本也會儲存學習紀錄和手動新增的詞。若要備份這份資料，請使用[備份與還原](../README.md#備份與還原)。

#### 個人詞庫的檔名與更新

DIME 2 不會讀取或變更舊版試用資料夾中的資料庫。首次使用時，DIME 會在私用 Roaming AppData 資料夾建立新的個人詞庫。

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
| `Generic.cin` | 自建輸入法主碼表。`GenericConfig.ini` 的 `GenericTable` 有值時，自建輸入法改用個人詞庫 `lime.db` 中的這個碼表。找不到或無法讀取時，仍使用 `Generic.cin`。 |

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

使用者在「自定碼表」頁面按「聯想詞彙表」的「載入」按鈕，載入自訂聯想詞表時，會自動建立，以取代Windows內建聯想詞表。此檔案為所有輸入法共用：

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

DIME 不會將 `TCFreq.cin` 和 `TCSC.cin` 複製到這個資料夾。這個資料夾有使用者自己的檔案時，DIME 不修改、不改名，也不刪除，並將它收入備份檔。

| 使用者自己的檔案 | `lime.db` 和 lime-core 可以使用時 | 無法使用時 |
|------|------|------|
| `TCFreq.cin` | DIME 依這個檔案排列萬用字元的候選字，不使用 `lime.db` 的字頻 | 相同 |
| `TCSC.cin` | DIME 只依這個檔案轉換繁簡，和 1.3 版相同。檔案中沒有的字維持原字 | 相同 |

這兩個檔案的編碼可以是 UTF-16 LE（含 BOM）或 UTF-8。檔案空白時，DIME 當作沒有這個檔案。DIME 讀不到任何一列時，暫時使用內建的資料。

這個資料夾中的碼表存在，但 DIME 無法讀取時，例如另一個程式正在使用它，DIME 會在插入點旁顯示「無法讀取您的 Array.cin，暫時使用內建的資料」。沒有內建資料可用時，訊息是「暫時無法使用」。DIME 下次載入碼表時會再試一次。

2.0 以前的版本會將這兩個檔案複製到這個資料夾。DIME 依檔案內容辨識這些副本，不會讀取它們。



> **注意**：不建議直接修改%APPDATA%\DIME下的碼表檔案，請透過設定頁面載入自訂碼表或自建詞庫來覆蓋使用者資料夾中的碼表，以確保格式與編碼正確。


## `%sorted` 索引機制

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

## 注音字集的字數

| 選項 | 漢字數 | 相異碼位數 | 注音對照筆數 | 查詢範圍 |
|------|-------:|-----------:|-------------:|----------|
| Big5 繁體中文（預設） | 13,060 | 13,101 | 17,077 | Windows CP950 中的 Big5 漢字，含倚天擴充的 7 個漢字。 |
| Unicode ExtA | 27,214 | 27,256 | 35,564 | CJK 基本區、擴充 A 區，以及 Big5 繁體中文的全部漢字。 |
| Unicode ExtAB | 70,433 | 81,259 | 97,925 | CJK 基本區、擴充 A、B 區及相容漢字。 |

三個選項使用同一份注音碼表。選擇「Big5 繁體中文」或「Unicode ExtA」時，DIME 查詢後只列出該字集的候選字。「Unicode ExtAB」列出碼表的全部候選字。

「Big5 繁體中文」依 Windows CP950 的編碼計算，包含 5,401 個常用字、7,652 個次常用字及 7 個倚天擴充字。相容漢字「兀、嗀」與「兀、嗀」分別計算。Unicode ExtA 包含 Big5 繁體中文的全部字元，因此也收錄相容漢字「兀」（`U+FA0C`）與「嗀」（`U+FA0D`）。

「Big5 繁體中文」在手動選字和聯想預選時，不列出 1.3 版沒有的 2,931 筆讀音。清單在 `src/PhoneticNewReadings.h`，由 `scripts/list_new_phonetic_readings.py` 產生。智慧選字、反查輸入字根及其他兩個選項使用全部讀音。

碼表收錄 CJK 基本區 20,633 字、擴充 A 區 6,579 字、擴充 B 區 42,684 字及相容漢字 537 字。每個漢字碼位只計一次，多音字則依讀音分別計算注音對照筆數。

相異碼位數也包含 37 個注音符號與 4 個聲調符號。兩個 Unicode 選項另含「〇」。Unicode ExtAB 還包含 10,782 個私用區碼位和 2 個 [Unicode 非字元](https://www.unicode.org/faq/private_use.html)（`U+FFFFE`、`U+FFFFF`）。私用區字元需搭配對應字型才能正確顯示。
