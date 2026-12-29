// Backup.h — 備份、合併與還原：將使用者的檔案交給 Rust 核心處理。
//
// 只有 Rust 核心的建置會定義 DIME_BACKUP。其他建置不顯示備份頁面，命令列則回報錯誤。

#pragma once

#ifdef DIME_BACKUP
#include <windows.h>
#include <string>
#include <vector>
#include "../rust/include/dbserver.h"

namespace Backup
{
using LimeStore::Code;
using LimeStore::Part;
using LimeStore::Status;

// 一個項目的結果。name 是備份檔內的路徑，或備份檔的位置。
struct Entry { Part part; Status status; std::wstring name, detail; };
using Entries = std::vector<Entry>;

Code create(const std::wstring& file, Entries& entries);

// 加入 DIME 和 LIME 共用的資料表，並換成安裝的詞庫所用的語言模型。使用者的資料都會保留。
// 第一次使用新模型時約需數秒，所以只在背景執行緒呼叫。中途停止時詞庫仍可使用，下次會繼續。
// 回傳 0 表示失敗或其他程序正在處理，1 表示不需要變更，2 表示已變更。
int upgrade();
// 其他程序正在處理時，稍後再試。finishUpgrade 會停止等候。
void keepUpgrading();
// 還原的備份檔可能含有舊模型。這個函式不等候結果，只由視窗的執行緒呼叫。
void startUpgrade();
// 視窗關閉後呼叫。等候正在執行的步驟，不再重試。
void finishUpgrade();

// 已通過檢查的備份檔。open 不會變更使用者的資料。
class Package
{
public:
    Package() = default;
    Package(const Package&) = delete;
    Package& operator=(const Package&) = delete;
    ~Package() { LimeStore::lime_restore_close(handle); }
    Code open(const std::wstring& file, Entries& entries);
    // 每次還原前都會建立新的備份。entries 的 Part::Safety 是這次備份的位置。
    Code apply(Entries& entries);
    // 將備份檔的資料加入目前的資料，不取代任何資料。合併前也會建立新的備份。失敗時，目前的資料不變。
    Code merge(Entries& entries);
private:
    LimeStore::Restore* handle = nullptr;
};

// 畫面文字
std::wstring errorText(Code code);
std::wstring errorText(Code code, const Entries& entries); // 另外說明 LIME 建立備份時中斷的變更
std::wstring label(const Entry& entry);          // 例如「大易主碼表」
std::wstring createdText(const Entries& entries);
std::wstring confirmText(const Entries& entries);
std::wstring resultText(const Entries& entries);
std::wstring mergeErrorText(Code code, const Entries& content);
std::wstring mergeText(const Entries& entries);
// 還原或合併前備份的位置，或無法建立備份的說明。沒有備份時是空字串。
std::wstring safetyText(const Entries& entries, bool finished, bool merging = false);
bool complete(const Entries& entries);           // 沒有還原或合併失敗的檔案或資料表
bool partial(const Entries& entries);            // 部分資料列沒有還原或合併
}
#endif
