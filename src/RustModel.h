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

    bool storePhrase(const Text& reading, const Text& word)
    {
        return lime_model_add(store, view(reading), view(word)) != 0;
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
            seed = directory(L"ProgramW6432");
            if (seed.empty()) seed = directory(L"ProgramFiles");
            if (!seed.empty()) seed += L"\\lime.db";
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

    bool learnChoices(const Words& words, const Pairs& pairs = {})
    {
        std::vector<LimeStore::Pair> changes;
        changes.reserve(words.size() + pairs.size());
        for (const auto& word : words) changes.push_back({{}, view(word)});
        for (const auto& pair : pairs) changes.push_back({view(pair.first), view(pair.second)});
        return lime_model_learn(store, changes.data(), changes.size(), words.size()) != 0;
    }

    bool sync(const Text& head, const Words& suffixes)
    {
        std::vector<LimeStore::Text> values;
        values.reserve(suffixes.size());
        for (const auto& suffix : suffixes) values.push_back(view(suffix));
        return lime_model_sync(store, view(head), values.data(), values.size()) != 0;
    }

    // lime.db 的大易三碼簡碼。字碼使用小寫，版本代表來源碼表的內容。
    bool dayiReady(const Text& version) { return lime_model_dayi_ready(store, view(version)) != 0; }
    bool storeDayi(const Text& version, const Text& source, const Pairs& rows)
    {
        std::vector<LimeStore::Pair> values;
        values.reserve(rows.size());
        for (const auto& row : rows) values.push_back({view(row.first), view(row.second)});
        return lime_model_dayi_store(store, view(version), view(source), values.data(), values.size()) != 0;
    }
    // 版本不符或無法讀取時回傳 false。沒有簡碼時回傳 true，words 為空字串。
    bool dayiWords(const Text& version, const Text& code, Text& words)
    {
        const LimeStore::Row* data = nullptr;
        size_t size = 0;
        int current = 0;
        std::unique_ptr<LimeStore::Batch, decltype(&LimeStore::lime_model_free_rows)> rows(
            lime_model_dayi_lookup(store, view(version), view(code), &current, &data, &size), LimeStore::lime_model_free_rows);
        if (!current) return false;
        for (size_t i = 0; i < size; ++i) words.append(data[i].word.data, data[i].word.size);
        return true;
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
