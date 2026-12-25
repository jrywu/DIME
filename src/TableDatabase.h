#pragma once
#include <windows.h>
#include <functional>
#include <memory>
#include <string>

namespace Smart { class Model; }

// 隨附的行列和注音碼表。先讀取個人詞庫，再讀取安裝資料夾的詞庫。DIME 不寫入這些碼表。
// 兩個詞庫都不能提供完整的碼表時回傳 false，呼叫端改用安裝資料夾的 .cin 檔案。
class CTableDatabase
{
public:
    // 每種查詢都依碼表檔案的順序列出對應。
    enum class Search { Exact, Pattern, Word };
    struct Row { int id; const WCHAR* code; size_t codeLength; const WCHAR* word; size_t wordLength; };
    // 字碼使用小寫。讀取每個詞庫以前呼叫 start，此時清除已列出的對應。回傳 false 時不得使用已列出的對應。
    bool Rows(LPCWSTR table, Search search, const std::wstring& text, const std::function<void()>& start,
        const std::function<void(const Row&)>& visit);
    // 以 CIN 格式提供字根名稱、選字鍵和結束鍵。
    bool Header(LPCWSTR table, std::wstring& text);
    // 關閉詞庫。下次讀取時重新開啟。
    void Close();

private:
    // 詞庫忙碌或損壞時，等這段時間再重試，避免每次按鍵都等待。單位是毫秒。
    static constexpr ULONGLONG RetryTime = 2000;
    struct Source { std::shared_ptr<Smart::Model> model; ULONGLONG retry = 0; };
    // read 回傳 1 表示完成，0 表示詞庫沒有完整的碼表，-1 表示無法讀取。
    bool Read(const std::function<int(Smart::Model&)>& read);
    static std::shared_ptr<Smart::Model> Open(bool personal);
    Source _sources[2]; // 個人詞庫、安裝資料夾的詞庫
};
