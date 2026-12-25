#pragma once
#include <memory>
#include <string>
#include <vector>

namespace Smart
{
class Model;

// 聯想字：可以接在前文後面的字詞。
struct NextWord
{
    std::wstring text;
    int before = 0; // text 接在前文的最後幾個字後面。
    int kind = 0;   // LimeStore::NextKind 的位元。
};

// 使用者的一次輸入。word 一律是從清單送出的字詞，不是逐字輸入的文字。
// kind 是 0 時，word 來自輸入法的候選字清單，characters 是最後一次上字的字數，不知道時是 0。
// 其他值表示從聯想字清單選出 word，characters 和 kind 是該項目的 before 和 kind。
struct NextUse
{
    std::wstring before, word;
    int characters = 0, kind = 0;
};

// 聯想字清單、聯想預選和學習共用的狀態。內容、順序和學習規則都在 lime-core。
// 使用舊的 C++ 核心時，find 一律回傳 false，呼叫端改用 Windows 的聯想詞。
class NextWords
{
public:
    static constexpr int ListSize = 50;     // 聯想字清單，每頁 10 個時是 5 頁。
    static constexpr int SearchSize = 1000; // 聯想預選比對的個數。

    // 前文的繁體原文。last 是最後一次上字的字數，不知道時是 0。
    struct Context
    {
        std::wstring text;
        int last = 0;
    };

    // document 是應用程式中插入點前面的文字。開啟繁簡轉換時，把最近送出的簡體字換回繁體原文。
    Context context(const std::wstring& document) const;
    // 送出 word 以後呼叫。shown 是寫入應用程式的文字。
    void sent(const std::wstring& document, const std::wstring& word, const std::wstring& shown);
    // 最近連續送出，而且寫入應用程式的文字。
    const std::wstring& recent() const { return _shown; }

    // own 是自訂聯想詞表中，可以接在最後一個字後面的字詞。無法讀取詞庫時回傳 false。
    bool find(const Context& context, const std::vector<std::wstring>& own, int limit, std::vector<NextWord>& words);
    // 在背景寫入。呼叫端先確認欄位允許學習。lime-core 不計入規則以外的文字。
    void typed(const Context& before, const std::wstring& word) const;
    void picked(const std::wstring& word) const;

    // 離開輸入欄位時關閉詞庫，並忘記最近送出的文字。清單可能仍在畫面上，因此保留它的字串。
    void reset();

    // 畫面上的清單。候選字清單直接使用這些字串。
    std::wstring before;
    std::vector<NextWord> list;

private:
    std::shared_ptr<Model> _model;
    unsigned long long _retry = 0;
    int _generation = -1; // 最近一次讀取時的資料世代。
    std::wstring _original, _shown;
    int _last = 0;
};
}
