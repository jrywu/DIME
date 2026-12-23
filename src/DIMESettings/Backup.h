// Backup.h — 備份與還原：將使用者的檔案交給 Rust 核心處理。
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
std::wstring safetyText(const Entries& entries, bool restored); // 還原前備份的位置。沒有備份時是空字串
bool complete(const Entries& entries);           // 沒有還原失敗的檔案或資料表
bool partial(const Entries& entries);            // LIME 的部分資料沒有還原
}
#endif
