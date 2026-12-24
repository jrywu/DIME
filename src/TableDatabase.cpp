#include "Private.h"
#include "TableDatabase.h"
#ifdef DIME_RUST_STORE
#include "SmartSelection.h"

std::shared_ptr<Smart::Model> CTableDatabase::Open(bool personal)
{
    std::wstring path;
    if (!personal) path = Smart::installedDatabase();
    // 沙箱不能讀取個人詞庫。Phrase.db 改名前不佔用檔案。
    else if (!Smart::inAppContainer())
    {
        const std::wstring directory = Smart::directory(L"LOCALAPPDATA");
        bool legacy = false;
        if (!directory.empty()) path = Smart::profileDatabase(directory, legacy);
        if (legacy) path.clear();
    }
    if (path.empty() || GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) return nullptr;
    auto model = std::make_shared<Smart::Model>(path, std::wstring(), true);
    return *model ? model : nullptr;
}

bool CTableDatabase::Read(const std::function<int(Smart::Model&)>& read)
{
    for (auto& source : _sources)
    {
        try
        {
            if (GetTickCount64() < source.retry) continue;
            if (!source.model) source.model = Open(&source == _sources);
            const int state = source.model ? read(*source.model) : -1;
            if (state == 1)
            {
                // 開啟的檔案會使下次升級或移除需要重新開機。只有沙箱一直使用安裝資料夾的詞庫。
                if (!Smart::inAppContainer()) _sources[1].model.reset();
                return true;
            }
            // 升級完成前，個人詞庫沒有完整的碼表。
            if (state == 0) continue;
        }
        catch (...) {}
        source.model.reset();
        source.retry = GetTickCount64() + RetryTime;
    }
    return false;
}

bool CTableDatabase::Rows(LPCWSTR table, Search search, const std::wstring& text, const std::function<void()>& start,
    const std::function<void(const Row&)>& visit)
{
    using LimeStore::TableSearch;
    const auto kind = search == Search::Word ? TableSearch::Word : search == Search::Pattern ? TableSearch::Pattern : TableSearch::Exact;
    return Read([&](Smart::Model& model) {
        start();
        return model.tableRows(table, kind, text, [&](const LimeStore::TableRow& row) {
            visit({row.id, row.code.data, row.code.size, row.word.data, row.word.size});
        });
    });
}

bool CTableDatabase::Header(LPCWSTR table, std::wstring& text)
{
    return Read([&](Smart::Model& model) {
        const int state = model.tableState(table);
        if (state != 1) return state;
        text.clear();
        const auto quoted = [](const std::wstring& value) {
            std::wstring result = L"\"";
            for (const WCHAR ch : value)
            {
                if (ch == L'"' || ch == L'\\') result += L'\\';
                result += ch;
            }
            return result + L'"';
        };
        std::wstring value, keys;
        for (const WCHAR* title : { L"selkey", L"endkey" })
            if (model.tableInfo(table, title, value) && !value.empty())
                text += L'%' + std::wstring(title) + L'\t' + quoted(value) + L'\n';
        text += L"%keyname begin\n";
        if (model.tableInfo(table, L"imkeys", keys) && model.tableInfo(table, L"imkeynames", value))
        {
            size_t from = 0;
            for (size_t i = 0; i < keys.size() && from <= value.size(); ++i)
            {
                const size_t to = min(value.find(L'|', from), value.size());
                text += quoted(std::wstring(1, keys[i])) + L'\t' + quoted(value.substr(from, to - from)) + L'\n';
                from = to + 1;
            }
        }
        text += L"%keyname end\n%chardef begin\n%chardef end\n";
        return 1;
    });
}

void CTableDatabase::Close()
{
    for (auto& source : _sources) source = {};
}
#else
bool CTableDatabase::Rows(LPCWSTR, Search, const std::wstring&, const std::function<void()>&, const std::function<void(const Row&)>&) { return false; }
bool CTableDatabase::Header(LPCWSTR, std::wstring&) { return false; }
void CTableDatabase::Close() {}
#endif
