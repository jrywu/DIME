#pragma once
#include <windows.h>
#include <functional>
#include <memory>
#include <string>
#include <vector>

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
    // own 表示自建輸入法選用的碼表，不要求是隨附的碼表。
    bool Rows(LPCWSTR table, Search search, const std::wstring& text, const std::function<void()>& start,
        const std::function<void(const Row&)>& visit, bool own = false);
    // 以 CIN 格式提供字根名稱、選字鍵和結束鍵。
    bool Header(LPCWSTR table, std::wstring& text);
    // 詞庫中有資料列的碼表。code 是輸入法的代號，學習紀錄使用這個代號。name 可能是空字串。
    struct Input { std::wstring table, code, name; };
    // 先列出個人詞庫，再列出只在安裝資料夾的詞庫中的碼表。無法讀取個人詞庫時回傳 false。
    bool InputTables(std::vector<Input>& list);
    // 自建輸入法選用的碼表。header 是 CIN 格式的字根名稱、選字鍵和結束鍵。mark 代表讀取時的版本。
    // longest 是最長的字碼長度。longestBig5 只計算 Big5 字集中的字。
    struct Choice { std::wstring mark, code, header; UINT longest = 0, longestBig5 = 0; };
    // 回傳 1 表示可以使用，0 表示沒有這個碼表，-1 表示目前無法讀取。mark 和現有的版本相同時，不讀取其他欄位。
    int Choose(const std::wstring& table, Choice& choice);
    // 沙箱中的程式不能讀取個人詞庫。
    static bool PersonalForbidden();
    // 關閉詞庫。下次讀取時重新開啟。
    void Close();

private:
    // 詞庫忙碌或損壞時，等這段時間再重試，避免每次按鍵都等待。單位是毫秒。
    static constexpr ULONGLONG RetryTime = 2000;
    struct Source { std::shared_ptr<Smart::Model> model; ULONGLONG retry = 0; };
    // read 回傳 1 表示完成，0 表示詞庫沒有完整的碼表，-1 表示無法讀取。
    bool Read(const std::function<int(Smart::Model&)>& read);
    // 選用的碼表沒有可以代替的檔案，所以在按鍵的時限內重試，也不等候 RetryTime。無法讀取個人詞庫時，不改用另一個詞庫。
    // all 表示兩個詞庫都要讀取。
    int ReadOwn(const std::function<int(Smart::Model&)>& read, bool all = false);
    // absent 表示沒有這個詞庫，或這個程序不使用它。
    static std::shared_ptr<Smart::Model> Open(bool personal, bool* absent = nullptr);
    Source _sources[2]; // 個人詞庫、安裝資料夾的詞庫
    std::wstring _missing; // 最近一次找不到的碼表。列出全部碼表需要較長的時間，所以 RetryTime 內不重新尋找。
    ULONGLONG _missingUntil = 0;
};
