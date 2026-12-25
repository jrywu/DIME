#pragma once
#include "rust/include/model.h"

namespace Smart
{
class Model
{
    LimeStore::Model* store = nullptr;
    const bool readOnly;

    static LimeStore::Text view(const Text& text) { return {text.data(), text.size()}; }
    static Entry entry(const LimeStore::Entry& value) { return {value.base, value.uses, value.order}; }

    struct Rows
    {
        const LimeStore::Row* data = nullptr;
        size_t size = 0;
        LimeStore::Batch* owner;
        Rows(LimeStore::Model* db, const Text& context, const Text& head, bool complete)
            : owner(lime_model_scan(db, view(context), view(head), complete, &data, &size)) {}
        Rows(const Rows&) = delete;
        Rows& operator=(const Rows&) = delete;
        ~Rows() { lime_model_free_rows(owner); }
    };

    // 使用者重新加入在 LIME 移除的詞時，lime_model_add 會取消所有字碼的移除標記。
    bool reserved(const Text&, const Text&) { return false; }

    // supplied 是 1 時，只讀取隨附的碼表。
    // Entered 是碼表檔案的順序。basescore 可以改為 LIME 使用的字頻，所以 DIME 不依它排列。
    int tableRows(const Text& table, LimeStore::TableSearch search, const Text& text, LimeStore::TableVisit visit, void* context, int supplied = 1,
        LimeStore::TableOrder order = LimeStore::TableOrder::Entered)
    {
        const LimeStore::TableSource source{view(table), order, supplied};
        return static_cast<int>(lime_model_table_rows(store, &source, 1, search, view(text), visit, context));
    }

    bool storePhrase(const Text& reading, const Text& word, int expected)
    {
        return lime_model_add(store, view(reading), view(word), expected) != 0;
    }

public:
    Model(const Model&) = delete;
    Model& operator=(const Model&) = delete;
    explicit Model(Text file = {}, Text seed = {}, bool seedOnly = inAppContainer()) : readOnly(seedOnly)
    {
        const bool firstUse = file.empty() && !readOnly;
        // 沿用尚未改名的 Phrase.db 時，不從初始詞庫建立檔案。
        bool legacy = false;
        if (file.empty())
        {
            seed = installedDatabase();
            if (readOnly) file = seed;
            else
            {
                file = directory(L"LOCALAPPDATA");
                if (!file.empty()) file = profileDatabase(file, legacy);
            }
        }
        if (!file.empty()) store = LimeStore::lime_model_open(view(file), view(seed), readOnly, firstUse && !legacy);
    }

    LimeStore::Model* handle() const { return *this ? store : nullptr; }
    ~Model() { lime_model_close(store); }
    explicit operator bool() const { return lime_model_valid(store) != 0; }
    bool beginRead() { return lime_model_begin(store) != 0; }
    struct Read
    {
        Model& owner;
        ~Read() { lime_model_end(owner.store); }
    };

    // 最近一次讀取時的資料世代。還原或匯入碼表後，世代會改變。
    int generation() const { return lime_model_generation(store); }

    Entry lookup(const Text& previous, const Text& word)
    {
        LimeStore::Entry value{};
        return lime_model_lookup(store, view(previous), view(word), &value) ? entry(value) : Entry{};
    }

    template<class Visit>
    void scan(const Text& context, const Text& head, Visit visit)
    {
        Rows rows(store, context, head, false);
        for (size_t i = 0; i < rows.size; ++i)
            visit(rows.data[i].word.data, entry(rows.data[i].entry));
    }

    bool addPhrase(Buffer& buffer);

    // expected 是選字時的資料世代，-1 表示不檢查。世代不同時不學習。
    bool learnChoices(const Words& words, const Pairs& pairs = {}, int expected = -1)
    {
        std::vector<LimeStore::Pair> changes;
        changes.reserve(words.size() + pairs.size());
        for (const auto& word : words) changes.push_back({{}, view(word)});
        for (const auto& pair : pairs) changes.push_back({view(pair.first), view(pair.second)});
        return lime_model_learn(store, changes.data(), changes.size(), words.size(), expected) != 0;
    }

    // 聯想字。last 是最後一次上字的字數。own 是使用者的字詞，接在最後一個字後面。
    // 前文的結尾不是中文字時，lime-core 只比對最後一次上字的完整文字。
    bool next(const Text& text, int last, const Words& own, int limit, std::vector<NextWord>& words)
    {
        const int before = tail(text, 1).empty() ? last : 1;
        std::vector<LimeStore::NextPair> pairs;
        pairs.reserve(own.size());
        for (const auto& word : own) pairs.push_back({view(word), before, 0});
        struct State { std::vector<NextWord>& words; bool failed; } state{words, false};
        words.clear();
        const int done = lime_model_next(store, view(text), last, pairs.data(), pairs.size(), limit,
            [](void* context, const LimeStore::NextWord* list, size_t count) {
                auto& state = *static_cast<State*>(context);
                // 例外不能穿過 Rust。
                try
                {
                    for (size_t i = 0; i < count; ++i)
                        state.words.push_back({Text(list[i].text.data, list[i].text.size), list[i].before, list[i].kind});
                }
                catch (...) { state.failed = true; }
            }, &state);
        return done != 0 && !state.failed;
    }

    bool learnNext(const NextUse& use, int expected)
    {
        return (use.kind ? lime_model_next_picked(store, view(use.before), use.characters, view(use.word), use.kind, expected) :
            lime_model_next_typed(store, view(use.before), view(use.word), expected)) != 0;
    }

    bool sync(const Text& head, const Words& suffixes)
    {
        std::vector<LimeStore::Text> values;
        values.reserve(suffixes.size());
        for (const auto& suffix : suffixes) values.push_back(view(suffix));
        return lime_model_sync(store, view(head), values.data(), values.size()) != 0;
    }

    // lime.db 的大易碼表。字碼使用小寫，版本代表來源碼表的內容。
    // 1 可以使用，0 需要匯入，-1 屬於使用者或無法讀取。
    int dayiState(const Text& version) { return lime_model_dayi_state(store, view(version)); }
    // 只比較匯入規則的編號，不需要來源碼表的內容。
    int dayiRule(unsigned rule) { return lime_model_dayi_rule(store, rule); }
    // rows 的前 native 筆是原有對應，其餘是簡碼。fields 是 im 資料表的欄位。
    bool storeDayi(const Text& version, const Pairs& fields, const Pairs& rows, size_t native)
    {
        auto convert = [](const Pairs& pairs) {
            std::vector<LimeStore::Pair> values;
            values.reserve(pairs.size());
            for (const auto& pair : pairs) values.push_back({view(pair.first), view(pair.second)});
            return values;
        };
        const auto metadata = convert(fields), values = convert(rows);
        return lime_model_dayi_store(store, view(version), metadata.data(), metadata.size(),
            values.data(), values.size(), native) != 0;
    }
    enum class Dayi { Exact, Shortcut, Pattern, Word };
    // 依來源順序列出對應。版本不符或無法讀取時回傳 false，此時不得使用已列出的對應。
    template<class Visit>
    bool dayiRows(const Text& version, Dayi search, const Text& text, Visit visit)
    {
        struct State { Visit& visit; bool failed; } state{visit, false};
        auto call = [](void* context, int id, LimeStore::Text code, LimeStore::Text word) {
            auto& state = *static_cast<State*>(context);
            // 例外不能穿過 Rust。
            try { if (!state.failed) state.visit(id, code, word); }
            catch (...) { state.failed = true; }
        };
        return lime_model_dayi_rows(store, view(version), int(search), view(text), call, &state) != 0 && !state.failed;
    }

    // lime.db 的倉頡碼表。字碼使用小寫。
    bool cjReady() { return lime_model_cj_ready(store) == 1; }
    // 一個字碼的字依碼表原有的順序（_id）列出，選字次數不影響順序。無法讀取時回傳 false，此時不得使用已列出的對應。
    template<class Visit>
    bool cjRows(LimeStore::CangjieSearch search, const Text& text, Visit visit)
    {
        using LimeStore::CangjieSearch;
        using LimeStore::TableOrder;
        using LimeStore::TableSearch;
        const auto kind = search == CangjieSearch::Codes ? TableSearch::Codes : search == CangjieSearch::Pattern ? TableSearch::Pattern :
            search == CangjieSearch::Word ? TableSearch::Word : TableSearch::Exact;
        return tableRows(L"cj", kind, text, [&](const LimeStore::TableRow& row) { visit(row.id, row.code, row.word); }, 0,
            kind == TableSearch::Exact ? TableOrder::Entered : TableOrder::Table) == 1;
    }

    // 智慧選字不會自行選用的字。清單仍然列出這些字，使用者選過以後，智慧選字就能選用。
    bool cjListedOnly(const Text& code, std::vector<Text>& words)
    {
        words.clear();
        bool added = false;
        if (tableRows(L"cj", LimeStore::TableSearch::Exact, code, [&](const LimeStore::TableRow& row) {
            added |= row.base < 0;
            words.emplace_back(row.word.data, row.word.size);
        }, 0, LimeStore::TableOrder::Entered) != 1) return false;
        if (!added) { words.clear(); return true; }
        auto usual = [](void* context, int, LimeStore::Text, LimeStore::Text word) {
            auto& rest = *static_cast<std::vector<Text>*>(context);
            rest.erase(std::remove(rest.begin(), rest.end(), std::wstring_view(word.data, word.size)), rest.end());
        };
        return lime_model_cj_rows(store, LimeStore::CangjieSearch::Supplied, view(code), usual, &words) != 0;
    }

    // 隨附的行列和注音碼表。1 可以使用，0 沒有完整的碼表，-1 無法讀取。
    int tableState(const Text& table) { return tableRows(table, LimeStore::TableSearch::Exact, {}, nullptr, nullptr); }
    // 依碼表原有的順序列出對應。回傳值不是 1 時，不得使用已列出的對應。
    template<class Visit>
    int tableRows(const Text& table, LimeStore::TableSearch search, const Text& text, Visit visit, int supplied = 1,
        LimeStore::TableOrder order = LimeStore::TableOrder::Entered)
    {
        struct State { Visit& visit; bool failed; } state{visit, false};
        auto call = [](void* context, const LimeStore::TableRow* row) -> int {
            auto& state = *static_cast<State*>(context);
            try { state.visit(*row); }
            catch (...) { state.failed = true; }
            return !state.failed;
        };
        const int result = tableRows(table, search, text, call, &state, supplied, order);
        return state.failed ? -1 : result;
    }
    // 碼表的說明欄位，例如字根名稱。
    bool tableInfo(const Text& table, const Text& title, Text& value)
    {
        value.clear();
        return lime_model_table_info(store, view(table), view(title), [](void* context, LimeStore::Text text) {
            try { static_cast<Text*>(context)->assign(text.data, text.size); } catch (...) {}
        }, &value) == 1;
    }

    // 依二碼字碼列出字，每個字一次。lime.db 沒有可用的二碼字碼時回傳 false。
    template<class Visit>
    bool dayiTwoKeys(unsigned rule, const Text& code, Visit visit)
    {
        return lime_model_dayi2_rows(store, rule, view(code),
            [](void* context, LimeStore::Text word) { (*static_cast<Visit*>(context))(word); }, &visit) != 0;
    }

    // A LimeEmoji* with the rows of the table emoji_data, or null. It does not need the model later. Close it with lime_emoji_close.
    void* openEmoji() { return lime_model_emoji_open(store); }
    // A LimeScores* with the scores of the characters, or null. It does not need the model later. Close it with lime_scores_close.
    void* openScores() { return lime_model_scores_open(store); }
    // The table emoji_user. The result is false for a database without this table.
    bool countEmoji(const Text& emoji, long long seconds) { return lime_model_emoji_use(store, view(emoji), seconds) != 0; }
    // The last used emoji come first.
    template<class Visit>
    bool recentEmoji(size_t limit, Visit visit)
    {
        struct State { Visit& visit; bool failed; } state{visit, false};
        auto call = [](void* context, LimeStore::Text emoji, long long seconds) {
            auto& state = *static_cast<State*>(context);
            // An exception must not go through lime-core.
            try { if (!state.failed) state.visit(Text(emoji.data, emoji.size), seconds); }
            catch (...) { state.failed = true; }
        };
        return lime_model_emoji_recent(store, limit, call, &state) != 0 && !state.failed;
    }

#ifdef DIME_UNIT_TESTING
    int number(const char* sql) { return lime_model_number(store, sql); }
    bool clearLearning() { return lime_model_clear(store) != 0; }
    Words complete(const Text& head)
    {
        Rows rows(store, {}, head, true);
        Words words;
        for (size_t i = 0; i < rows.size; ++i)
            words.emplace_back(rows.data[i].word.data, rows.data[i].word.size);
        return words;
    }
#endif
};
}
