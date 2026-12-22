// Compare the Windows Rust store with the C++ reference on the same read-only seed.
// Run this client with scripts/test_rust_model.ps1.
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <string_view>
#include "../../SmartSelection.h"
#include "../../rust/include/model.h"

namespace Store = LimeStore;

static Store::Text view(const Smart::Text& text)
{
    return {text.data(), text.size()};
}

static bool same(const Smart::Entry& a, const Store::Entry& b)
{
    return a.base == b.base && a.uses == b.uses && a.order == b.order;
}

#define CHECK(condition) do { if (!(condition)) { std::fprintf(stderr, "Line %d failed: %s\n", __LINE__, #condition); return 1; } } while (0)

int wmain(int argc, wchar_t** argv)
{
    CHECK(argc == 2);
    const Smart::Text path(argv[1]);
    Smart::Model reference(path, {}, true);
    std::unique_ptr<Store::Model, decltype(&Store::lime_model_close)> rust(
        Store::lime_model_open(view(path), {}, 1, 0), Store::lime_model_close);
    CHECK(reference && rust);
    Smart::Sql api;
    CHECK(api.available());
    char name[MAX_PATH * 4] = {};
    CHECK(WideCharToMultiByte(CP_UTF8, 0, path.c_str(), -1, name, sizeof(name), nullptr, nullptr));
    sqlite3* db = nullptr;
    CHECK(api.open_v2(name, &db, SQLITE_OPEN_READONLY, nullptr) == SQLITE_OK);
    sqlite3_stmt* keys = nullptr;
    CHECK(api.prepare_v2(db, "SELECT context,word FROM ngram ORDER BY context,word", -1, &keys, nullptr) == SQLITE_OK);
    size_t compared = 0;
    int rc = SQLITE_ROW;
    while (rc == SQLITE_ROW)
    {
        CHECK(reference.beginRead() && lime_model_begin(rust.get()));
        Smart::Model::Read snapshot{reference};
        for (size_t i = 0; i < 5000 && (rc = api.step(keys)) == SQLITE_ROW; ++i)
        {
            Smart::Text context(static_cast<const wchar_t*>(api.column_text16(keys, 0)));
            Smart::Text word(static_cast<const wchar_t*>(api.column_text16(keys, 1)));
            Store::Entry actual{};
            CHECK(lime_model_lookup(rust.get(), view(context), view(word), &actual));
            CHECK(same(reference.lookup(context, word), actual));
            ++compared;
        }
        lime_model_end(rust.get());
    }
    CHECK(rc == SQLITE_DONE && compared > 0 && reference && lime_model_valid(rust.get()));
    CHECK(api.finalize(keys) == SQLITE_OK && api.close(db) == SQLITE_OK);

    size_t scanned = 0;
    const Smart::Pairs queries = {{L"", L"天"}, {L"", L"人"}, {L"天氣", L""},
        {L"@wu0 fu4", L""}, {L"~天", L""}, {L"missing", L""}};
    for (const auto& query : queries)
    {
        const Store::Row* data = nullptr;
        size_t count = 0;
        std::unique_ptr<Store::Batch, decltype(&Store::lime_model_free_rows)> rows(
            lime_model_scan(rust.get(), view(query.first), view(query.second), 0, &data, &count),
            Store::lime_model_free_rows);
        size_t index = 0;
        bool equal = true;
        reference.scan(query.first, query.second, [&](const wchar_t* word, const Smart::Entry& value) {
            if (index >= count || std::wstring_view(word) != std::wstring_view(data[index].word.data, data[index].word.size)
                || !same(value, data[index].entry)) equal = false;
            ++index;
        });
        CHECK(equal && index == count && reference && lime_model_valid(rust.get()));
        scanned += count;
    }
    CHECK(scanned > 0);
    std::printf("Matched %zu model entries and %zu ordered scan rows.\n", compared, scanned);
}
