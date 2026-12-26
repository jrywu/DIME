# #161 自建輸入法的重碼選字方式與滿碼自動上字

自建輸入法已能使用 [#129](https://github.com/jrywu/DIME/issues/129) 的三種重碼選字方式。本次在自建輸入法新增「滿碼自動上字」，預設關閉。開啟後，DIME 依載入碼表的最長字碼判斷滿碼，不使用行列的固定四碼。

- **議題** [jrywu/DIME#161](https://github.com/jrywu/DIME/issues/161)
- **範圍** 自建輸入法（設定程式的「自建」，命令列的 `generic`）。行列、大易和注音的行為不變。
- **狀態** 2026-12-22 已實作，自動測試全數通過。虛擬機器手動測試的 8 項全數通過。各項目的狀態見文末的「實作狀態」。
- **相關文件** [#128 與 #129 的設計](%23128_129_ISSUE.md)、[#129 的前文讀取](%23129_ISSUE.md)、[重碼選字方式與共用詞庫](SMART_SELECTION.md)

## 需求（Problem Statement）

#161 的提出者是「三碼輸入法」的作者。該輸入法的 CIN 碼表已能載入自建輸入法。提出者詢問如何設定以下兩項行為。

| 代號 | 需求 | 原文 |
| --- | --- | --- |
| (a) | 打滿碼且只有一個候選字時，自動上字。 | 滿碼無重碼字自動上字 |
| (b) | 打滿碼且有重碼時，按下一個字的字碼，就送出第一優先字，並開始組下一個字。 | 滿碼有重碼字時按下一編碼自動上第一優先字 |

本文件所稱「滿碼」，是指目前字碼的長度等於載入碼表的最長字碼。三碼輸入法的最長字碼是 3。

## 自建輸入法原有的行為

本節記錄新增「滿碼自動上字」之前的行為。關閉這項設定時，自建輸入法仍是這樣運作。

### 重碼選字方式已可使用

三種重碼選字方式沒有限定輸入法。以下功能在自建輸入法都已生效。

| 項目 | 程式位置 | 現況 |
| --- | --- | --- |
| 設定程式的「重碼選字方式」選單 | [SettingsPageLayout.cpp](../src/DIMESettings/SettingsPageLayout.cpp) 的 `CTRL_PRESELECT_CANDIDATE` | 顯示範圍是 `SM_MODE_ALL`，四種輸入法都有這個選單。 |
| 命令列的 `PreselectCandidate` | [CLI.cpp](../src/DIMESettings/CLI.cpp) 的 `g_keyRegistry` | 適用範圍是 `CLI_MASK_ALL`。 |
| 設定值的儲存 | [Config.cpp](../src/Config.cpp) | 各輸入法分別儲存。自建輸入法寫入 `GenericConfig.ini`。 |
| 一般候選字清單的預選 | [KeyHandler.cpp](../src/KeyHandler.cpp) 的 `_HandleCompositionConvert` 和 `_Preselect` | 不檢查輸入法。 |
| 同步組字時的預選 | `_HandleCompositionInputWorker` 的 `live` 條件 | 已包含 `IME_MODE_GENERIC`。 |
| 智慧選字的字碼紀錄 | `_Preselect` | 自建輸入法的字碼加上 `#g/`。 |

[#128 與 #129 的測試紀錄](%23128_129_ISSUE.md)已在虛擬機器用測試碼表確認聯想預選。輸入「人」再打 `ab`，自建輸入法反白「性」，按空白鍵得到「人性」。

### 滿碼自動上字只限行列

[#128](https://github.com/jrywu/DIME/issues/128) 的「打滿四碼自動上字」由下列程式限定在行列輸入法。

| 程式位置 | 限制 |
| --- | --- |
| [Config.h](../src/Config.h) 的 `CConfig::FourCodeMode` | 輸入法必須是行列，字集必須是 Big5，而且已開啟 `ArrayAutoCommit`。 |
| [KeyHandler.cpp](../src/KeyHandler.cpp) 的 `_ShouldConvertFourthCode` | 字碼長度固定比對 4。 |
| [KeyEventSink.cpp](../src/KeyEventSink.cpp) 的 `_SkipAutoSpace` | 只在 `FourCodeMode` 成立時略過自動上字後的第一次空白鍵。 |
| [SettingsPageLayout.cpp](../src/DIMESettings/SettingsPageLayout.cpp) 的 `CTRL_ARRAY_AUTO_COMMIT` | 顯示範圍是 `SM_MODE_ARRAY`。 |
| [CLI.cpp](../src/DIMESettings/CLI.cpp) 的 `ArrayAutoCommit` | 適用範圍是 `CLI_MASK_ARRAY`。 |

### 原有行為無法滿足 (a) 和 (b)

自建輸入法打滿碼後，DIME 不查字，也不上字。使用者必須按空白鍵。

| 情況 | 目前的操作 | 與需求的差異 |
| --- | --- | --- |
| 滿碼，只有一個候選字 | 按空白鍵後上字。 | (a) 要求不按空白鍵。 |
| 滿碼，有重碼 | 按空白鍵開啟清單，再按下一個字的字碼。DIME 送出反白的字，並開始組下一個字。 | (b) 要求省去空白鍵。 |
| 滿碼後直接按下一個字的字碼 | 字碼長度未達「組字區最大長度」時，DIME 把按鍵加入目前的字碼。達到上限時，[KeyProcesser.cpp](../src/KeyProcesser.cpp) 的 `AddVirtualKey` 拒絕按鍵，DIME 發出提示音，並依設定清除字根。 | 兩種結果都無法上字。 |

「組字區最大長度」的預設值是 4，由使用者設定。DIME 原本沒有記錄碼表的最長字碼。

## 設計

### 設定與預設值

| 設定 | 介面位置 | 設定檔鍵值 | 預設 | 說明 |
| --- | --- | --- | --- | --- |
| 重碼選字方式 | 自建 → 輸入設定 | `PreselectCandidate` | 0（手動選字） | 現有設定，沒有變更。 |
| 滿碼自動上字 | 自建 → 輸入設定 | `FullCodeAutoCommit` | 0（關閉） | 新增。只在自建輸入法顯示和儲存。 |

兩項設定可以分開使用。舊設定檔沒有 `FullCodeAutoCommit`，載入後視為關閉。現有使用者的輸入行為不變。

使用者也可以用命令列設定。其他輸入法使用這個鍵值時，命令列回報不適用。

```powershell
DIMESettings.exe --mode generic --set FullCodeAutoCommit 1
DIMESettings.exe --mode generic --set PreselectCandidate 1
```

「組字區最大長度」小於碼表的最長字碼時，使用者打不到滿碼。此時設定程式把「滿碼自動上字」的說明文字換成提示，例如：「組字區最大長度小於碼表的最長字碼（3 碼），無法自動上字。」使用者調高「組字區最大長度」後，提示消失。DIME 不自動修改「組字區最大長度」。

### 碼表的最長字碼

DIME 載入自建輸入法的碼表時，掃描 `%chardef` 區段，記錄最長的字碼長度。碼表更新後重新計算。

- 掃描由 [TableDictionaryEngine.cpp](../src/TableDictionaryEngine.cpp) 的 `MaxCodeLength` 執行。`ParseConfig` 只對自建輸入法的 CIN 碼表呼叫它。其他輸入法的載入流程不變。
- 同時支援 DIME 轉存的格式（字碼和文字各加上引號）和未加引號的格式。
- 開啟「Big5 字集篩選」時，輸入法使用篩選後碼表的最長字碼。
- 找不到 `%chardef` 區段時，最長字碼為 0，滿碼自動上字不會觸發。
- 最長字碼取自整份碼表。碼表若有少數較長的字碼，例如三碼碼表內有五碼的詞，滿碼就是五碼，打三碼時不會自動查字。

### 觸發條件

使用者輸入一個字根後，下列條件全部成立時，DIME 自動查字。

1. 輸入法是自建輸入法，而且已開啟「滿碼自動上字」。
2. 目前字碼的長度不小於碼表的最長字碼。
3. 字碼不含萬用字元。
4. 自建詞庫沒有以目前字碼開頭的更長字碼。
5. 最後一碼不是碼表 `%endkey` 定義的結束鍵。結束鍵原本就會查字。

退格、重繪視窗和重新載入設定都不觸發。這項規則沿用 #128。

### 滿碼時的行為

以下用測試碼表說明。這份碼表的最長字碼是 3。

| 字碼 | 候選字 |
| --- | --- |
| `abc` | 甲 |
| `abd` | 乙、丙 |
| `abe` | 無 |

滿碼有重碼時，DIME 依「重碼選字方式」決定預設選取的候選字。以下分三種情況說明。

#### 情況一：手動選字

| 字碼 | 結果 |
| --- | --- |
| 唯一候選字（`abc`） | 立即送出「甲」。這就是需求 (a)。 |
| 重碼（`abd`） | 顯示候選字清單，選取第一個候選字「乙」。 |
| 查無候選字（`abe`） | 發出錯誤組字提示音，依「錯誤組字時清除字根」的設定處理。 |

#### 情況二：聯想預選

| 字碼 | 結果 |
| --- | --- |
| 唯一候選字（`abc`） | 立即送出「甲」。 |
| 重碼（`abd`） | 顯示候選字清單。DIME 選取第一頁內第一個能和前一個字組成二字詞的候選字。沒有這樣的候選字時，選取第一個候選字「乙」。 |
| 查無候選字（`abe`） | 與情況一相同。 |

這是聯想預選原有的預選規則，本次沒有新增排序。例如聯想詞表有「前丙」。前一個字是「前」時，DIME 選取「丙」。前一個字是「後」時，DIME 選取「乙」。

#### 情況三：智慧選字

| 字碼 | 結果 |
| --- | --- |
| 唯一候選字（`abc`） | 把「甲」加入尚未送出的組字，不立即送出。 |
| 重碼（`abd`） | 把智慧選字建議的字加入尚未送出的組字。候選字清單維持隱藏，按 ↓ 開啟。 |
| 查無候選字（`abe`） | 發出錯誤組字提示音。開啟「錯誤組字時清除字根」時，只清除目前的字碼，保留已組好的字。 |

選字由智慧選字引擎處理。詳見下一節。

#### 重碼清單出現後的按鍵

情況一和情況二顯示重碼清單後，沿用現有的選字操作。

| 接著按什麼鍵 | 結果 |
| --- | --- |
| 下一個字的字根 | 送出選取的字，並以這個字根開始組下一個字。這就是需求 (b)。 |
| 空白鍵 | 送出選取的字。候選字超過一頁且已開啟「以空白鍵換頁」時，改為換頁。 |
| 選字鍵 | 送出指定的字。 |
| 方向鍵 | 移動選取位置。之後以使用者選的字為準。 |

碼表的選字鍵（`%selkey`）若同時是字根，重碼清單出現時，這個鍵用來選字。這是候選字清單原有的規則。

### 與智慧選字的關係

智慧選字把每個字先留在組字中，等使用者按 Enter 或空白鍵才一起送出。DIME 會依後面輸入的字，回頭修正前面的建議字。

需求 (a) 要求唯一候選字立即送出。這與智慧選字的做法衝突。專案擁有者已決定沿用智慧選字的做法。

- 打滿碼時，DIME 比照使用者按了空白鍵，把這個字加入組字。唯一候選字也不立即送出。
- 下一個字根開始組下一個字。使用者不必按空白鍵分隔每個字。
- 已組好的字仍可用左右鍵和 ↓ 修改。Enter 或空白鍵送出整段。
- 密碼欄位和沒有文字服務的遊戲視窗不使用智慧選字的組字。在這些地方，唯一候選字直接送出。
- 行列的四碼模式維持 #128 的做法。組字是空的時，行列直接送出唯一候選字。

### 自動上字後的第一次空白鍵

#128 規定，DIME 自動送出唯一候選字後，略過緊接著的第一次空白鍵。這項規則讓習慣在每個字後面按空白鍵的使用者不會多打一個空格。

自建輸入法沿用這項規則和中斷條件。使用者要在自動上字後輸入空格，必須按兩次空白鍵。有重碼時，空白鍵是選字，不適用這項規則。智慧選字不立即送出，也不適用。

### 與其他設定的關係

- **組字區最大長度。** 這項設定小於碼表的最長字碼時，滿碼自動上字不會觸發，設定程式會顯示提示。
- **打字時同步組字。** 同步組字只決定打字時是否顯示候選字。打滿碼時，DIME 改列出完全符合字碼的候選字。
- **自建詞庫。** 自建詞庫可以有比碼表更長的字碼。目前的字碼若是某個自建詞條的開頭，DIME 不自動查字，使用者可以繼續輸入或按空白鍵。
- **提示聯想字詞。** 自動上字後照常顯示聯想清單。

### 不變更的行為

- 關閉「滿碼自動上字」時，自建輸入法的輸入行為與先前版本相同。
- 行列的「打滿四碼自動上字」維持四碼和 Big5 字集的限制。
- 大易和注音不顯示新設定，也不觸發滿碼查字。
- 傳統設定對話框沒有加入新設定。這個對話框也沒有「重碼選字方式」和行列的「打滿四碼自動上字」。

## 變更的檔案

| 檔案 | 用途 |
| --- | --- |
| [Config.h](../src/Config.h)、[Config.cpp](../src/Config.cpp)、[DictionarySearch.cpp](../src/DictionarySearch.cpp) | `FullCodeAutoCommit` 的讀取、寫入和預設值。`CConfig::FullCodeMode` 判斷設定是否生效。 |
| [TableDictionaryEngine.h](../src/TableDictionaryEngine.h)、[TableDictionaryEngine.cpp](../src/TableDictionaryEngine.cpp) | `MaxCodeLength` 計算碼表的最長字碼。`GetMaxCodeLength` 回傳載入碼表的結果。 |
| [CompositionProcessorEngine.h](../src/CompositionProcessorEngine.h)、[KeyProcesser.cpp](../src/KeyProcesser.cpp) | `IsFullCode` 判斷目前的字碼是否滿碼。 |
| [DIME.h](../src/DIME.h)、[KeyHandler.cpp](../src/KeyHandler.cpp) | `_ShouldAutoConvert` 在滿碼時查字。`_KeepsAutomaticSmartUnit` 讓智慧選字把字加入組字。 |
| [KeyEventSink.cpp](../src/KeyEventSink.cpp) | `_SkipAutoSpace` 在自建輸入法略過自動上字後的第一次空白鍵。 |
| [SettingsPageLayout.cpp](../src/DIMESettings/SettingsPageLayout.cpp)、[SettingsController.h](../src/DIMESettings/SettingsController.h)、[SettingsController.cpp](../src/DIMESettings/SettingsController.cpp)、[SettingsWindow.cpp](../src/DIMESettings/SettingsWindow.cpp)、[SettingsKeys.h](../src/DIMESettings/SettingsKeys.h) | 在自建輸入法的「輸入設定」加入「滿碼自動上字」和提示文字。 |
| [CLI.cpp](../src/DIMESettings/CLI.cpp)、[DIME_CLI.md](DIME_CLI.md) | 命令列讀寫 `FullCodeAutoCommit`。 |
| [README.md](../README.md) | 在「各輸入法專屬設定」加入「滿碼自動上字」的說明。 |
| [ConfigTest.cpp](../src/tests/ConfigTest.cpp)、[TableDictionaryEngineTest.cpp](../src/tests/TableDictionaryEngineTest.cpp)、[TSFCoreLogicIntegrationTest.cpp](../src/tests/TSFCoreLogicIntegrationTest.cpp)、[SettingsControllerTest.cpp](../src/tests/SettingsControllerTest.cpp)、[CLIParserTest.cpp](../src/tests/CLIParserTest.cpp) | 新增 10 個自動測試。 |
| [vm_type_capture.sh](../scripts/vm_type_capture.sh) | 新增。手動測試時對虛擬機器送出按鍵並截圖。 |

## 測試

### 自動測試（已完成）

| 測試 | 檢查內容 |
| --- | --- |
| `Issue161_FullCodeAutoCommitSetting` | 預設關閉。寫入自建輸入法的設定檔後重新載入，值不變。行列的設定檔沒有這個鍵值，載入後為關閉。設定只在自建輸入法生效。 |
| `Issue161_MaxCodeLengthComesFromChardef` | 加引號和未加引號的碼表都得到正確長度。`%keyname` 區段和 `%chardef end` 之後的內容不計入。沒有 `%chardef` 區段時為 0。其他輸入法不計算。 |
| `Issue161_FullCodeUsesTheLoadedTable` | `abc`、`abd`、`abe` 是滿碼，分別查到一個、兩個和零個候選字。未滿碼、萬用字元、結束鍵、自建詞庫有更長字碼、沒有碼表和其他輸入法都不是滿碼。開啟 Big5 篩選時使用篩選後的碼表。 |
| `Issue161_FullCode_Case1_ManualSelection` | 情況一。設定關閉時，唯一、重碼和查無都不自動查字，也不略過空白鍵。設定開啟時三者都自動查字，重碼的第一個候選字是「乙」，自動上字後只略過一次空白鍵。退格和萬用字元不觸發。行列和大易的判斷不變。 |
| `Issue161_FullCode_Case2_AssociationPreselect` | 情況二。設定開啟和關閉的觸發結果與情況一相同。前一個字是「前」時預選「丙」。前一個字是「後」時選第一個字。能組成詞的候選字不在第一頁時選第一個字。 |
| `Issue161_FullCode_Case3_SmartSelection` | 情況三。設定開啟時，自建輸入法把自動查到的字加入組字。兩個字加入組字後仍可改選第二個字。設定關閉時和行列的四碼模式維持原有做法。 |
| `Issue161_FullCodeRowOnlyInGeneric` | 「滿碼自動上字」只在自建輸入法顯示。行列的「打滿四碼自動上字」和「重碼選字方式」的顯示範圍不變。 |
| `Issue161_FullCodeSnapshotAndToggle` | 設定程式的開關會讀取和寫回這項設定。 |
| `Issue161_FullCodeHintWhenMaxCodesIsTooSmall`、`Issue161_TableMaxCodeLengthFromFile` | 組字區最大長度小於碼表的最長字碼時顯示提示。設定程式從碼表檔讀到正確的最長字碼。 |
| `FullCodeAutoCommit_Applicable_OnlyToGeneric` | 命令列的 `FullCodeAutoCommit` 只適用於自建輸入法。 |

**測試結果（2026-12-22）**

| 項目 | 結果 |
| --- | --- |
| 建置 | `DIME.dll`（Release x64）、`DIMETests.dll`（Release x64）和 `DIMESettings.exe`（Release Win32）都建置成功。本次變更的檔案沒有編譯警告。測試專案有 4 個原有的警告，都在本次沒有變更的檔案。 |
| 自動測試（Release x64） | 共 725 個，通過 725 個，失敗 0 個。其中 10 個是本次新增。 |
| 命令列 | 用建置出的 `DIMESettings.exe` 測試。`--mode generic` 的預設值是 0，設定為 1 後可讀回 1，`GenericConfig.ini` 寫入 `FullCodeAutoCommit = 1`。`--mode array` 回報這個鍵值不適用。 |

測試在暫時的使用者設定檔資料夾內執行。測試前後比對使用者真正的 `%APPDATA%\DIME`，22 個檔案都沒有變更。

自動測試的範圍有以下限制。

- 測試檢查「是否自動查字」的判斷、碼表查到的候選字和預選規則。這些測試沒有經過 TSF 的完整按鍵流程。
- 上字、顯示清單和「下一個字根送出選取的字」沿用 #128 和候選字清單原有的程式。這部分由下方的手動測試確認。

### 手動測試（2026-12-22 已執行）

在虛擬機器的記事本用實體按鍵測試。8 項全數通過。測試沒有發現 #161 的程式錯誤，所以沒有修改程式。README 的說明和測試結果一致。

**環境**

| 項目 | 內容 |
| --- | --- |
| 虛擬機器 | VMPal 新建的 `DIME-161-test`：Windows 11 Pro 24H2（組建 26100.4202），4 個處理器，8 GB 記憶體。原有的 `DIME` 虛擬機器正在執行，無法複製。本次沒有變更它。 |
| 安裝 | 先安裝 `installer/DIME-64bit.msi`（1.3.730）。再把 `amd64\DIME.dll` 和 `DIMESettings.exe` 換成本分支建置的 1.3.735。`x86\DIME.dll` 仍是 1.3.730。主機沒有安裝測試版。 |
| 應用程式 | 記事本 11.2402.22.0（64 位元）。 |
| 測試碼表 | 三碼碼表：`aaa` 前、`aab` 後、`abc` 甲、`abd` 乙丙丁、`ab` 短。`abe` 查無候選字。聯想詞表：「前」接「丙」，「武」接「聽」。 |
| 按鍵與截圖 | [vm_type_capture.sh](../scripts/vm_type_capture.sh) 送出按鍵並截圖。截圖存放在 `txt/TestResults/issue161/vm/`，不提交。 |

**結果**

| 編號 | 測試 | 結果 | 觀察 |
| --- | --- | --- | --- |
| 1 | 設定關閉 | 通過 | 打 `aaa` 只顯示字根，按空白鍵才送出「前」。`abd` 加空白鍵顯示清單，按 `2` 得到「丙」。`abe` 加空白鍵清除字根。智慧選字也維持原有做法。 |
| 2 | 設定開啟，手動選字 | 通過 | `abc` 立即送出「甲」。`abd` 顯示清單並反白第一個候選字「乙」。接著打 `a`，DIME 送出「乙」並開始下一個字。清單出現時按 `2` 得到「丙」，按空白鍵得到「乙」。 |
| 3 | 設定開啟，聯想預選 | 通過 | 「前」之後打 `abd`，DIME 反白第二個候選字「丙」，下一個字根送出「丙」。「後」之後打 `abd`，DIME 反白「乙」，下一個字根送出「乙」。按 `1` 仍可改選「乙」。 |
| 4 | 設定開啟，智慧選字 | 通過 | 連續打 `abc`、`abd`、`aaa`、`abd`，四個字都留在組字區，清單維持隱藏。「前」之後的 `abd` 得到「丙」。按 ↓ 開啟清單，按 `4` 改為「丁」。按 Enter 送出全部的字。 |
| 5 | 查無候選字 | 通過 | 手動選字和聯想預選：`abe` 清除字根。手動選字的截圖有「錯誤組字」的提示。智慧選字：DIME 清除這次的字根，保留組字區原有的字。「錯誤組字時清除字根」為開啟。 |
| 6 | 自動上字後的空白鍵 | 通過 | DIME 自動送出唯一候選字後，第一次空白鍵不輸入空格，第二次輸入一個空格。智慧選字把字留在組字區：第一次空白鍵送出組字，第二次輸入空格。 |
| 7 | 設定程式 | 通過 | 「滿碼自動上字」只在自建輸入法的頁面出現。大易、行列和注音的頁面沒有這一列。組字區最大長度改為 2 時，說明變成「組字區最大長度小於碼表的最長字碼（3 碼），無法自動上字。」改為 3 後，說明恢復原來的文字。設定程式把兩項設定寫入 `GenericConfig.ini`。 |
| 8 | 行列30 Big5，開啟「打滿四碼自動上字」 | 通過 | 手動選字：`aaex` 立即送出「武」，第一次空白鍵略過。`aean` 顯示清單並反白「惡」，下一個字根送出「惡」，按 `2` 得到「聽」。聯想預選：「武」之後的 `aean` 反白「聽」，下一個字根送出「聽」。「次」之後的 `aean` 反白「惡」。智慧選字：組字區沒有字時，`aaex` 立即送出「武」，`aean` 在游標處顯示建議的「聽」，下一個字根送出「聽」。組字區已有字時，`aaex` 和 `aean` 都加入組字，Enter 送出。 |

**未測試的項目**

- 行列40 Big5。
- 32 位元應用程式。`x86\DIME.dll` 沒有換成本分支的建置。
- 字集查詢範圍設為「繁體中文」的自建輸入法。
- 自建詞庫有更長字碼的情況、萬用字元和結束鍵。這些只有自動測試。
- 「錯誤組字時清除字根」關閉時的查無候選字。
- 記事本以外的應用程式。
- 提出者的實際碼表。

**測試中發現的其他問題**

以下兩個問題和 #161 的變更無關，之後都已修正。

1. **記事本在失去焦點後結束。** 步驟：在記事本用 DIME 輸入幾個字，再開啟 DIMESettings 的視窗或檔案總管的視窗。記事本在 1 到 3 秒後結束，例外代碼是 `0xc0000374`（堆積損毀）。本分支的建置重現 6 次，包含自建輸入法的智慧選字和手動選字，以及行列。換回 MSI 的 1.3.730 後也重現 1 次。DIMESettings 的命令列不會觸發。傾印檔指出損毀的區塊是已釋放的 `CNotifyWindow`，錯誤類型是 `heap_failure_segment_lfh_delay_free_corruption`。推論：通知視窗的物件在釋放後又被寫入，或被釋放兩次。開啟整頁堆積檢查後試了 2 次，都沒有重現。原因和修正見 [NOTIFY_WINDOW_HEAP_CORRUPTION.md](NOTIFY_WINDOW_HEAP_CORRUPTION.md)。
2. **`--load-main` 在新的使用者設定檔失敗。** `%APPDATA%\DIME` 不存在時，`DIMESettings.exe --mode generic --load-main` 回傳 2。DIME 2.0 的設定程式會先建立這個資料夾。

## 已決定的事項

專案擁有者已確認以下各點。

1. **第一次空白鍵。** 自建輸入法沿用 #128，略過自動上字後的第一次空白鍵。
2. **智慧選字的唯一候選字。** 不立即送出，改為加入組字。
3. **重碼時預設選取的字。** 依重碼選字方式分三種情況：手動選字選第一個候選字。聯想預選沿用原有的預選規則，沒有符合的候選字時選第一個。智慧選字由智慧選字引擎處理。
4. **自建詞庫的較長字碼。** 自建詞庫有更長字碼時不自動查字。
5. **組字區最大長度。** 這項設定小於碼表的最長字碼時，設定程式顯示提示。
6. **設定名稱。** 介面文字是「滿碼自動上字」，設定檔鍵值是 `FullCodeAutoCommit`。

## 限制

1. **提出者的碼表。** 測試沒有使用提出者的碼表。碼表若有超過三碼的字碼，或選字鍵同時是字根，行為會和上述說明不同。
2. **設定程式的提示與 Big5 篩選。** 提示依未篩選的主碼表計算。開啟 Big5 篩選時，輸入法使用篩選後碼表的最長字碼，兩者可能不同。

## 實作狀態

| 項目 | 狀態 |
| --- | --- |
| 自建輸入法的重碼選字方式（設定程式、命令列、預選、智慧選字） | 已實作（原有功能） |
| `FullCodeAutoCommit` 設定、設定程式和命令列 | 已實作，已測試 |
| 設定程式的組字區最大長度提示 | 已實作，已測試。畫面已在虛擬機器確認 |
| 碼表最長字碼 | 已實作，已測試 |
| 滿碼查字的判斷：唯一、重碼、查無 | 已實作，已測試 |
| 滿碼後的上字、清單和下一個字根 | 已實作（沿用 #128 的流程），已在虛擬機器測試 |
| 智慧選字的滿碼處理 | 已實作，已在虛擬機器測試 |
| 自動上字後略過第一次空白鍵 | 已實作，已測試 |
| 自動測試 | 已完成，725 個全數通過 |
| 虛擬機器手動測試 | 已完成，8 項全數通過。未測試的項目見「手動測試」 |
