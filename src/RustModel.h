#pragma once
#include "rust/include/model.h"

namespace Smart
{
class Model
{
    DimeStore::Model* store = nullptr;
    const bool readOnly;

    static DimeStore::Text view(const Text& text) { return {text.data(), text.size()}; }
    static Entry entry(const DimeStore::Entry& value) { return {value.base, value.uses, value.order}; }

    struct Rows
    {
        const DimeStore::Row* data = nullptr;
        size_t size = 0;
        DimeStore::Batch* owner;
        Rows(DimeStore::Model* db, const Text& context, const Text& head, bool complete)
            : owner(dime_model_scan(db, view(context), view(head), complete, &data, &size)) {}
        Rows(const Rows&) = delete;
        Rows& operator=(const Rows&) = delete;
        ~Rows() { dime_model_free_rows(owner); }
    };

    bool storePhrase(const Text& reading, const Text& word)
    {
        return dime_model_add(store, view(reading), view(word)) != 0;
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
        if (!file.empty()) store = DimeStore::dime_model_open(view(file), view(seed), readOnly, firstUse && !legacy);
    }

    DimeStore::Model* handle() const { return *this ? store : nullptr; }
    ~Model() { dime_model_close(store); }
    explicit operator bool() const { return dime_model_valid(store) != 0; }
    bool beginRead() { return dime_model_begin(store) != 0; }
    struct Read
    {
        Model& owner;
        ~Read() { dime_model_end(owner.store); }
    };

    Entry lookup(const Text& previous, const Text& word)
    {
        DimeStore::Entry value{};
        return dime_model_lookup(store, view(previous), view(word), &value) ? entry(value) : Entry{};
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
        std::vector<DimeStore::Pair> changes;
        changes.reserve(words.size() + pairs.size());
        for (const auto& word : words) changes.push_back({{}, view(word)});
        for (const auto& pair : pairs) changes.push_back({view(pair.first), view(pair.second)});
        return dime_model_learn(store, changes.data(), changes.size(), words.size()) != 0;
    }

    bool sync(const Text& head, const Words& suffixes)
    {
        std::vector<DimeStore::Text> values;
        values.reserve(suffixes.size());
        for (const auto& suffix : suffixes) values.push_back(view(suffix));
        return dime_model_sync(store, view(head), values.data(), values.size()) != 0;
    }

#ifdef DIME_UNIT_TESTING
    int number(const char* sql) { return dime_model_number(store, sql); }
    bool clearLearning() { return dime_model_clear(store) != 0; }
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
