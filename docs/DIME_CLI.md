# DIME CLI Interface Plan

## Context

`DIMESettings.exe` currently operates exclusively as a GUI application. The `lpCmdLine` parameter in `wWinMain` is explicitly ignored (`UNREFERENCED_PARAMETER`). The goal is to add a headless CLI mode so that every setting and every action available in the IMESettings property pages can also be performed from the command line — enabling AI Agents (and scripts) to configure DIME without a display or user interaction.

---

## Design Principles

- **Additive, not breaking.** When invoked with no arguments, `DIMESettings.exe` behaves exactly as today (shows the GUI launcher).
- **Headless.** When CLI arguments are detected, the process runs without any window, then exits with a status code.
- **Case-insensitive.** All command switches (`--mode`, `--get`, `--set`, etc.), mode values (`dayi`, `ARRAY`, etc.), setting key names (`FontSize`, `fontsize`, etc.), and array table names (`ext-b`, `EXT-B`, etc.) are case-insensitive.
- **Machine-readable output.** Every read/query command outputs plain `key=value` lines (or JSON with `--json`) to stdout for easy AI consumption.
- **One INI file per IME mode.** The `--mode` flag is required for all read/write operations because each mode has its own config file (`DayiConfig.ini`, `ArrayConfig.ini`, `PhoneConfig.ini`, `GenericConfig.ini`, `CangjieConfig.ini`).

---

## Command Syntax

```
DIMESettings.exe [--mode <mode>] <command> [options]
```

### `--mode` values

| Flag value | IME mode |
|-----------|----------|
| `dayi`    | 大易 (`IME_MODE_DAYI`) |
| `array`   | 行列 (`IME_MODE_ARRAY`) |
| `phonetic`| 注音 (`IME_MODE_PHONETIC`) |
| `generic` | 自建 (`IME_MODE_GENERIC`) |
| `cangjie` | 倉頡 (`IME_MODE_CANGJIE`) |

`--mode` is **required** for all commands that read or write a config file.

---

## Commands

### `--help` / `-h`

Print usage help and exit. No `--mode` needed.

```
DIMESettings.exe --help
```

---

### `--get <key>`
Print the current value of one setting key.

```
DIMESettings.exe --mode dayi --get FontSize
FontSize=12
```

Exit 0 on success, exit 2 if key is unknown.

---

### `--get-all`
Print every setting for the selected mode, one `key=value` per line (or JSON with `--json`).

```
DIMESettings.exe --mode array --get-all
AutoCompose=1
SpaceAsPageDown=0
...
```

With `--json`:

```json
{
  "mode": "array",
  "AutoCompose": 1,
  "SpaceAsPageDown": 0,
  ...
}
```

---

### `--set <key> <value>`
Write one setting and save the config file.

```
DIMESettings.exe --mode phonetic --set FontSize 14
```

Multiple `--set` pairs may appear in one invocation:

```
DIMESettings.exe --mode array --set ColorMode 2 --set FontSize 16 --set FontItalic 0
```

Exit 0 on success, exit 1 on invalid key/value, exit 2 on write failure.

---

### `--reset`
Restore all settings for the selected mode to their built-in defaults (mirrors the "恢復預設設定" button).

```
DIMESettings.exe --mode dayi --reset
```

---

### `--import-custom <file>`
Replace the custom phrase table with the contents of `<file>` (mirrors "匯入自訂詞庫").

```
DIMESettings.exe --mode array --import-custom C:\phrases\my_phrases.txt
```

---

### `--export-custom <file>`
Write the current custom phrase table to `<file>` (mirrors "匯出自訂詞庫").

```
DIMESettings.exe --mode array --export-custom C:\backup\array_phrases.txt
```

---

### `--load-main <file>` / `--load-phrase <file>`
Replace the main or phrase dictionary with the given file (Generic mode and modes with `_loadTableMode`).
The command refuses a file without codes in its `%chardef` section. Then the exit code is 2, and the present table does not change.

```
DIMESettings.exe --mode generic --load-main C:\tables\custom.cin
DIMESettings.exe --mode generic --load-phrase C:\tables\phrase.cin
```

---

### `--load-array <table-name>`
Load one of the built-in Array supplementary tables. `table-name` values:

| Name | Description |
|------|-------------|
| `sp`  | Array Special Code (特別碼) |
| `sc`  | Array Short Code (簡碼) |
| `ext-b` | Array Extension B |
| `ext-cd` | Array Extensions C+D |
| `ext-efg` | Array Extensions E+F+G |
| `array40` | Array 40 |
| `phrase` | Array Phrase table |

```
DIMESettings.exe --mode array --load-array ext-b
```

---

### `--backup <file>`
Write the phrase database, the settings, and the tables of the user to one `.limedb` file. The command replaces an existing file. No `--mode` is required.

```
DIMESettings.exe --backup "D:\backup\dime.limedb"
```

The file is not encrypted. It contains words that the user typed. The backup does not contain the tables that DIME or Windows supplies.

---

### `--restore <file>`
Restore a backup. The command asks no question. It checks the file first. It then writes a safety backup of the current data and restores the database, the tables, and the settings. No `--mode` is required.

The file can also be a full backup of LIME for Android or iOS (`.zip` or `.limedb`). The command then merges the learning and the tables of LIME into the database. The current data stays. The command does not restore the settings of LIME. A second restore of the same file changes no row.

Each safety backup is a new file in `%APPDATA%\DIME\Private`. Its name contains the local date and time, for example `BeforeRestore-20261223-090502.limedb`. To get the earlier data back, restore this file. When all files are restored, the command deletes old safety backups and keeps the newest five. In all other cases, it deletes no safety backup. It never deletes the file that you restore.

If Windows stops during a restore, a table can stay next to its old place with the name `<table>.dime-old`. The next backup or restore brings it back. If a new table with different content exists, DIME keeps the old one as `<table>.dime-old-1`.

Close the DIME settings window before this command. An open window can write its old values over the restored settings, so the command stops with the result `settings-open`.

```
DIMESettings.exe --restore "D:\backup\dime.limedb" --json
```

---

### `--merge <file>`
Add the data of a backup to the data of this computer. The command asks no question. It checks the file first. It then writes a safety backup, as `--restore` does. No `--mode` is required. The file can be a backup of DIME or a full backup of LIME.

| Data | Result |
|------|--------|
| Learning | The learned words of both sides are there. For each use, the larger number counts. |
| Added and removed phrases | The later decision counts. |
| Input tables in the database | Missing rows go to the end. No present row moves or goes away. |
| 自建詞庫 | Each present line stays in its place. Each missing line goes to the end of the file. |
| Settings, own `.cin` tables | The present files stay. A file that this computer does not have can come from a backup only with 自建詞庫 and `Generic.cin`. |

A second merge of the same file changes nothing. After an error, the data did not change. An open settings window stops the command with the result `settings-open`.

```
DIMESettings.exe --merge "D:\backup\laptop.limedb" --json
```

---

### The output of the three commands
`--backup`, `--restore` and `--merge` write one line for each item and a last line with the result. With `--json`, the output is one object with `result` and `items`. The JSON output of `--restore` and `--merge` also has `message`, the text that the settings window shows. Some errors occur before the check of the file, for example `settings-open`. They have no `message`.

```
safety-backup=done C:\Users\<name>\AppData\Roaming\DIME\Private\BeforeRestore-20261223-090502.limedb
database=done databases/dime.sqlite
table=done tables/Generic.cin
settings=done preferences/windows/DayiConfig.ini
table=kept tables/Phone.cin
result=ok
```

| Status | Meaning |
|--------|---------|
| `done` | The item is in the backup, or the restore or the merge was successful. After a merge, `added <number>` is the number of new lines in 自建詞庫. |
| `failed` | The restore or the merge of this file failed. The text in parentheses is the reason. The other items are complete. |
| `kept` | A table of the user is not in the backup, or both files are equal. It stays. |
| `ignored` | This version does not know the file in the backup. With `not-merged`, the file of the backup is different, and the merge keeps the present file. |
| `supplied` | DIME supplies this table. It is not in the backup. |
| `absent` | The computer has no data for a safety backup. |
| `partial` | Only for `rows`: some rows of the backup did not get into the table. The text in parentheses has the reasons. |

After a merge, and after the restore of a LIME backup, each table has a line that starts with `rows`. The item `ngram` is the learning. The word `removed` means that the user removed this input method in LIME, so its table went away here too. 大易, 行列, 注音 and 倉頡 stay.

```
rows=done ngram (merged phrases=1 pairs=1 characters=4 long=0 signs=0)
rows=done lime_cj (added unused)
rows=partial custom (partial other-table=2)
```

In the line of `ngram`, `long` is the number of rows with more than eight characters in the phrase. They did not get into the learning. Phrases with two to eight characters did.

The word `unused` means that DIME only keeps the table for LIME. A detail `<reason>=<number>` in a line with the status `done` is information. In a line with the status `partial`, these reasons are warnings:

| Reason | Meaning |
|--------|---------|
| `other-table` | The backup has a different table for this input method. These rows are only in the backup. |
| `old-table` | DIME took the new table. These rows were only in the old table. The safety backup has them. |
| `unknown-scores` | DIME does not know the supplied scores, so the current scores stay. |
| `only-in-tables` | This learning is only in the tables of LIME, and not in its learning file. |
| `unknown-mark` | A later version gave these phrases a mark that this version does not know. |
| `unknown-column` | These rows have a value in a column that this version does not know. The other values are in the table. |
| `unknown-table` | Only for `related`: these pairs are from a table that this version does not know. They have the supplied order. |
| `not-usable`, `wrong-type` | The rows have incorrect data. |

LIME can write a backup during a change. The line of the journal file then has the detail `repaired` or `interrupted-change`. After `repaired`, the data is complete. After `interrupted-change`, check the result.

The detail `damaged` after a safety backup means that the live database was damaged. The file keeps the bytes of the damaged database, but `--restore` refuses it.

| Result | Exit code |
|--------|-----------|
| `ok`, `partial` | 0 |
| `live-file` | 1 |
| `incomplete` (one or more files or tables failed), `busy`, `updating`, `no-database`, `io-error`, `disk-full`, `database-busy`, `database-error`, `upgrade-failed`, `live-database`, `read-only`, `settings-open`, `internal-error` | 2 |
| `not-a-backup`, `damaged`, `newer-version`, `unsafe`, `too-large`, `other-schema` | 3 |

`live-file` means that the output is a live file or is in a data folder of DIME. `busy` means that another backup, restore, or table import is active. `updating` means that DIME updates the word database. The command waits 20 seconds for the update. Try again after one minute. With a slow disk, the update can need some minutes. `live-database` means that the live database is damaged or has an incorrect format, so the command cannot back it up. `partial` means that the restore of a LIME backup is successful, but some rows stayed out. `read-only` means that Windows does not permit a change of the live database.

Except for `incomplete`, an error means that the live database, tables, and settings did not change.

A build without the Rust core has no backup, restore and merge. The three commands then return exit code 1.

---

### `--list-modes`
Print the five available IME modes. No `--mode` needed.

```
DIMESettings.exe --list-modes
dayi
array
phonetic
generic
cangjie
```

---

### `--list-keys`
Print all valid key names for the selected mode, with their current values and accepted value ranges.

```
DIMESettings.exe --mode phonetic --list-keys
```

---

### `--json`
Optional flag on any read command (`--get`, `--get-all`, `--list-keys`), `--backup`, `--restore`, and `--merge`. Output is a single JSON object.

---

### `--silent`
Suppress all stdout/stderr output. Useful in scripts that only care about the exit code.

---

### `--reset-ui`
Reset the settings window position and size to defaults. Deletes the saved `WindowPlacement` from the registry (`HKCU\SOFTWARE\DIME\SettingsUI`), then continues normal startup. The window opens at the default centered position with default dimensions.

No `--mode` required. Can combine with `--mode` to reset and launch to a specific IME tab:

```
DIMESettings.exe --reset-ui
DIMESettings.exe --reset-ui --mode array
```

---

---

## Complete Key Reference

### Boolean keys (0 = off, 1 = on) — all modes unless noted

| Key | 設定介面 | Default | Modes |
|-----|---------|---------|-------|
| `HorizontalCandidate` | 橫向排列候選字（0 為直向，1 為橫向） | 1 | all |
| `PhoneticPunctuation` | 注音標點符號 | 1 | phonetic |
| `AutoCompose` | 打字時同步組字 | 0 (1 for Array) | all |
| `SpaceAsPageDown` | 以空白鍵換頁 | 1 | all |
| `SpaceAsFirstCandSelkey` | 空白鍵為第一選字鍵 | 0 | generic |
| `ArrowKeySWPages` | 以方向鍵換頁 | 0 | all |
| `ClearOnBeep` | 錯誤組字時清除字根 | 1 | all |
| `DoBeep` | 錯誤組字嗶聲提示 | 1 | all |
| `DoBeepNotify` | 錯誤組字提示窗開啟 | 1 | all |
| `DoBeepOnCandi` | 有候選字時嗶聲提示 | 0 | dayi |
| `ActivatedKeyboardMode` | 預設輸入模式 (中文=1, 英數=0) | 1 | all |
| `MakePhrase` | 提示聯想字詞 | 1 | all |
| `EmojiCandidate` | 候選字包含表情符號 | 0 | all |
| `ShowNotifyDesktop` | 在桌面模式顯示浮動中英切換視窗 | 1 | all |
| `DoHanConvert` | 輸出字元 (繁體=0, 簡體=1) | 0 | all |
| `FontItalic` | 字型斜體 | 0 | all |
| `CustomTablePriority` | 自建詞優先 | 0 | all |
| `DayiArticleMode` | 地址鍵輸入符號 | 0 | dayi |
| `ArrayForceSP` | 僅接受輸入特別碼 | 0 | array |
| `ArrayNotifySP` | 特別碼提示 | 0 | array |
| `ArrayAutoCommit` | 打滿四碼自動上字（僅限 ArrayScope 為 4 或 5，啟用時暫停單引號查詞） | 0 | array |
| `ArraySingleQuoteCustomPhrase` | 以'鍵查詢自建詞庫（行列40 不使用此設定，一律查詢自建詞庫） | 0 | array |
| `FullCodeAutoCommit` | 滿碼自動上字（滿碼長度取自使用的碼表） | 0 | generic |

### Integer / enum keys

| Key | 設定介面 | Default | Accepted values |
|-----|---------|---------|----------------|
| `Big5Filter` | 字集查詢範圍 | 注音 1，其他 0 | 注音使用 1（Big5 繁體中文）、3（Unicode ExtA）、2（Unicode ExtAB）。注音的 0 是 1.3 版的預設值，視為目前的預設值。大易、自建和倉頡使用 0（完整字集）或 1（Big5 繁體中文）。行列使用 `ArrayScope`。 |
| `MaxCodes` | 組字區最大長度 | 4 (Array, Cangjie: 5) | 1–20 |
| `FontSize` | 字型大小 | 12 | 8–72 |
| `FontWeight` | 字型粗細 | 400 | 100–900 (400=normal, 700=bold) |
| `IMEShiftMode` | 中英切換熱鍵 | 0 | 0=左右Shift, 1=右Shift, 2=左Shift, 3=僅Ctrl+Space |
| `DoubleSingleByteMode` | 全半形輸入模式 | 1 | 0=以Shift-Space切換, 1=半形, 2=全形 |
| `ColorMode` | 色彩模式 | 0 | 0=跟隨系統, 1=淡色模式, 2=深色模式, 3=自訂 |
| `NumericPad` | 九宮格數字鍵盤 | 0 | 0=數字輸入, 1=組字, 2=僅組字 |
| `ArrayScope` | 字集查詢範圍 (行列) | 0 | 0=行列30 Ext-A, 1=Ext-AB, 2=Ext-ABCD, 3=Ext-ABCDE, 4=行列40 Big5, 5=行列30 Big5 |
| `PhoneticKeyboardLayout` | 鍵盤對應選擇 | 0 | 0=標準注音鍵盤, 1=倚天鍵盤 |
| `PreselectCandidate` | 重碼選字方式（所有輸入法） | 0 | 0=手動選字，1=聯想預選（限第一頁），2=智慧選字（不限頁次） |
| `SmartBufferMode` | 智慧選字保留長度（所有輸入法） | 0（注音：1） | 0=8 字，1=16 字，2=32 字，3=64 字 |
| `ShiftEnglishDigitMode` | Shift 英數模式數字鍵行為 | 0 | 0=CapsLock 關輸出符號，1=CapsLock 關輸出數字，2=永遠輸出符號 |
| `ShiftEnglishPunctuationMode` | Shift 英數模式其他符號鍵行為 | 0 | 0=CapsLock 關輸出基礎符號，1=CapsLock 關輸出上排符號，2=永遠輸出上排符號 |

[注音標點符號](../README.md#注音標點符號)讓你在中文模式下用 Shift 搭配符號鍵輸入中文標點。注音預設開啟此功能，適用於手動選字、聯想預選和智慧選字。

- 設為 1 時，關閉 Caps Lock 後，按 **Shift + ,** 可輸入「，」，按 **Shift + .** 可輸入「。」。按反引號（<kbd>&#96;</kbd>）可開啟[完整符號表](PHONETIC_SYMBOLS.md)。碼表有對應的標點時，DIME 會優先組字。
- 設為 0 時，DIME 會依「Shift英數模式其他符號鍵行為」的設定直接輸出符號。

### String keys

| Key | 設定介面 | Default | Notes |
|-----|---------|---------|-------|
| `FontFaceName` | 字型 | `微軟正黑體` | Up to 32 chars |
| `ReverseConversionCLSID` | 反查輸入字根 (CLSID) | empty | `{XXXXXXXX-...}` format |
| `ReverseConversionGUIDProfile` | 反查輸入字根 (GUIDProfile) | empty | `{XXXXXXXX-...}` format |
| `ReverseConversionDescription` | 反查輸入字根 (Description) | empty | Free text |
| `GenericTable` | 使用的碼表 | empty | Only `generic`. The name of an input table with rows in `lime.db`, for example `cj5`. An empty value selects `Generic.cin`. Another name gives the exit code 1, and a database that DIME cannot read gives 2. The command also raises `MaxCodes` to the longest code. |

### Color keys (hex, `0xRRGGBB`)

Each color palette (自訂/淺色/深色) has six color roles:

| Color role | 設定介面 | Custom key | Light key | Dark key |
|-----------|---------|------------|-----------|----------|
| 一般字型字體 | 一般字型字體 | `ItemColor` | `LightItemColor` | `DarkItemColor` |
| 選取字型字體 | 選取字型字體 | `SelectedItemColor` | `LightSelectedItemColor` | `DarkSelectedItemColor` |
| 一般字型背景 | 一般字型背景 | `ItemBGColor` | `LightItemBGColor` | `DarkItemBGColor` |
| 聯想字詞字體 | 聯想字詞字體 | `PhraseColor` | `LightPhraseColor` | `DarkPhraseColor` |
| 標號字型字體 | 標號字型字體 | `NumberColor` | `LightNumberColor` | `DarkNumberColor` |
| 選取字型背景 | 選取字型背景 | `SelectedBGItemColor` | `LightSelectedBGItemColor` | `DarkSelectedBGItemColor` |

- Custom-theme colors (自訂色彩) are used when `ColorMode=3`
- Light-theme colors (淡色模式) are used when `ColorMode=1`
- Dark-theme colors (深色模式) are used when `ColorMode=2`
- When `ColorMode=0` (跟隨系統), DIME auto-switches between light and dark palettes based on Windows settings

Example:
```
DIMESettings.exe --mode array --set ColorMode 3 --set ItemColor 0xFFFFFF --set ItemBGColor 0x1E1E1E
```

---

## Exit Codes

| Code | Meaning |
|------|---------|
| 0 | Success |
| 1 | Invalid argument or unknown key/value |
| 2 | I/O error (config file read/write failed) |
| 3 | Key not applicable to the selected mode, or the file for `--restore` or `--merge` is not accepted |

---

## AI Agent Usage Examples

```bash
# Query current settings
DIMESettings.exe --mode array --get-all --json

# Enable dark theme for Array
DIMESettings.exe --mode array --set ColorMode 2

# Set a custom font
DIMESettings.exe --mode dayi --set FontFaceName "Noto Sans TC" --set FontSize 14

# 選用注音的 Unicode ExtA 字集
DIMESettings.exe --mode phonetic --set Big5Filter 3

# Reset Dayi to defaults
DIMESettings.exe --mode dayi --reset

# Export custom phrases for backup
DIMESettings.exe --mode array --export-custom C:\backup\array_custom.txt

# Load supplementary Array tables
DIMESettings.exe --mode array --load-array ext-b

# Silence output, check only exit code
DIMESettings.exe --mode generic --set AutoCompose 1 --silent
echo %ERRORLEVEL%
```

