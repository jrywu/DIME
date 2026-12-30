#include "Private.h"
#include "TableDatabase.h"
// DIMESettings 的 DIME_BACKUP 建置也連結相同的核心。它只讀取自建輸入法可以選用的碼表。
#if defined(DIME_BACKUP) && !defined(DIME_RUST_STORE)
#define DIME_RUST_STORE
#define DIME_RUST_SELECTION
#define DIME_RUST_SESSION
#endif
#ifdef DIME_RUST_STORE
#include "SmartSelection.h"
#include "File.h"
#include <algorithm>

std::shared_ptr<Smart::Model> CTableDatabase::Open(bool personal, bool* absent)
{
    std::wstring path;
    if (!personal) path = Smart::installedDatabase();
    // 沙箱不能讀取個人詞庫。
    else if (!Smart::inAppContainer())
    {
        if (!LimePrivate::ensureDatabase()) return nullptr;
        const std::wstring directory = LimePrivate::folder();
        bool legacy = false;
        if (!directory.empty()) path = Smart::profileDatabase(directory, legacy);
        if (legacy) path.clear();
    }
    if (absent) *absent = path.empty() || GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES;
    if (path.empty() || !Smart::readable(path)) return nullptr;
    auto model = std::make_shared<Smart::Model>(path, std::wstring(), true);
    return *model ? model : nullptr;
}

bool CTableDatabase::Read(const std::function<int(Smart::Model&)>& read)
{
#ifdef DIMESettings
    // 設定程式檢查隨附的碼表時，使用安裝資料夾的 .cin 檔案。
    UNREFERENCED_PARAMETER(read);
    return false;
#else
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
#endif
}

int CTableDatabase::ReadOwn(const std::function<int(Smart::Model&)>& read, bool all)
{
    int found = 0;
    for (auto& source : _sources)
    {
        const bool personal = &source == _sources;
        int state = -1;
        try
        {
            bool absent = false;
            if (!source.model) source.model = Open(personal, &absent);
            if (absent) continue;
            if (source.model)
                Smart::retryRead(*source.model, [&] { return (state = read(*source.model)) >= 0; });
        }
        catch (...) { state = -1; }
#ifdef DIMESettings
        // 開啟的檔案會妨礙還原和合併。
        source.model.reset();
#else
        // 開啟的檔案會使下次升級或移除需要重新開機，和 Read 相同。
        if (state < 0 || (!personal && !Smart::inAppContainer())) source.model.reset();
#endif
        if (state < 0 && personal) return -1;
        found = found ? found : state;
        if (found && !all) break;
    }
    return found;
}

bool CTableDatabase::Rows(LPCWSTR table, Search search, const std::wstring& text, const std::function<void()>& start,
    const std::function<void(const Row&)>& visit, bool own)
{
    using LimeStore::TableSearch;
    const auto kind = search == Search::Word ? TableSearch::Word : search == Search::Pattern ? TableSearch::Pattern : TableSearch::Exact;
    const auto read = [&](Smart::Model& model) {
        start();
        return model.tableRows(table, kind, text, [&](const LimeStore::TableRow& row) {
            visit({row.id, row.code.data, row.code.size, row.word.data, row.word.size});
        }, own ? 0 : 1);
    };
    return own ? ReadOwn(read) == 1 : Read(read);
}

static std::wstring Quoted(const std::wstring& value)
{
    std::wstring result = L"\"";
    for (const WCHAR ch : value)
    {
        if (ch == L'"' || ch == L'\\') result += L'\\';
        result += ch;
    }
    return result + L'"';
}

bool CTableDatabase::InputTables(std::vector<Input>& list)
{
    list.clear();
    const auto text = [](LimeStore::Text value) { return std::wstring(value.data, value.size); };
    return ReadOwn([&](Smart::Model& model) {
        std::vector<Input> found;
        if (!model.inputTables([&](const LimeStore::InputTable& one) {
            found.push_back({text(one.table), text(one.code), text(one.name)}); })) return -1;
        for (auto& one : found)
            if (std::none_of(list.begin(), list.end(), [&](const Input& other) { return other.table == one.table; }))
                list.push_back(std::move(one));
        return 1;
    }, true) >= 0;
}

int CTableDatabase::Choose(const std::wstring& table, Choice& choice)
{
    if (_missing == table && GetTickCount64() < _missingUntil) return 0;
    const auto text = [](LimeStore::Text value) { return std::wstring(value.data, value.size); };
    const int state = ReadOwn([&](Smart::Model& model) {
        if (!model.beginRead()) return -1;
        const Smart::Model::Read scope{model};
        const int ready = model.tableState(table, 0);
        if (ready < 0) return -1;
        // 匯入或還原碼表會改變資料世代。
        const std::wstring mark = (&model == _sources[0].model.get() ? L"p" : L"i") + std::to_wstring(model.generation());
        if (ready == 1 && mark == choice.mark) return 1;
        Choice next;
        next.mark = mark;
        std::wstring selection, end, keys, names;
        bool found = false, usable = false;
        if (!model.inputTables([&](const LimeStore::InputTable& one) {
            if (text(one.table) != table) return;
            found = true;
            usable = one.ready != 0;
            next.code = text(one.code);
            selection = text(one.selkey);
            end = text(one.endkey);
            keys = text(one.imkeys);
            names = text(one.imkeynames);
        })) return -1;
        if (!found) return 0;
        // 升級正在加入這個碼表。
        if (!usable || ready != 1) return -1;
        bool used[128] = {};
        if (model.tableRows(table, LimeStore::TableSearch::Pattern, L"*", [&](const LimeStore::TableRow& row) {
            const UINT length = static_cast<UINT>(row.code.size);
            next.longest = max(next.longest, length);
            if (length > next.longestBig5 && CMemoryFile::KeepsRow(row.code.data, row.code.size, row.word.data, row.word.size, false))
                next.longestBig5 = length;
            for (size_t i = 0; i < row.code.size; ++i)
                if (row.code.data[i] < _countof(used)) used[row.code.data[i]] = true;
        }, 0) != 1) return -1;

        if (!selection.empty()) next.header += L"%selkey\t" + Quoted(selection) + L'\n';
        if (!end.empty()) next.header += L"%endkey\t" + Quoted(end) + L'\n';
        next.header += L"%keyname begin\n";
        bool named[128] = {};
        const auto add = [&](WCHAR key, const std::wstring& name) {
            const WCHAR upper = static_cast<WCHAR>(towupper(key));
            if (key <= L' ' || key >= 0x7F || named[upper]) return;
            named[upper] = true;
            next.header += Quoted(std::wstring(1, key)) + L'\t' + Quoted(name.empty() ? std::wstring(1, key) : name) + L'\n';
        };
        // 倉頡的字根名稱固定。詞庫沒有名稱時使用這些名稱。
        static const WCHAR letters[] = L"日月金木水火土竹戈十大中一弓人心手口尸廿山女田難卜重";
        const bool cangjie = next.code == L"cj4" || next.code == L"cj5" || next.code == L"scj" || next.code == L"ecj";
        const auto name = [&](WCHAR key) {
            return cangjie && key >= L'a' && key <= L'z' ? std::wstring(1, letters[key - L'a']) : std::wstring();
        };
        size_t from = 0;
        for (const WCHAR key : keys)
        {
            const size_t to = min(names.find(L'|', min(from, names.size())), names.size());
            const std::wstring given = from < names.size() ? names.substr(from, to - from) : std::wstring();
            add(key, given.empty() ? name(static_cast<WCHAR>(towlower(key))) : given);
            from = to + 1;
        }
        // 字碼中的其他按鍵也可以輸入。* 和 ? 是萬用字元。
        for (WCHAR key = L'!'; key < 0x7F; ++key)
            if (used[key] && key != L'*' && key != L'?') add(key, name(key));
        next.header += L"%keyname end\n%chardef begin\n%chardef end\n";
        choice = std::move(next);
        return 1;
    });
    if (state == 0)
    {
        _missing = table;
        _missingUntil = GetTickCount64() + RetryTime;
    }
    else _missing.clear();
    return state;
}

bool CTableDatabase::Header(LPCWSTR table, std::wstring& text)
{
    return Read([&](Smart::Model& model) {
        const int state = model.tableState(table);
        if (state != 1) return state;
        text.clear();
        std::wstring value, keys;
        for (const WCHAR* title : { L"selkey", L"endkey" })
            if (model.tableInfo(table, title, value) && !value.empty())
                text += L'%' + std::wstring(title) + L'\t' + Quoted(value) + L'\n';
        text += L"%keyname begin\n";
        if (model.tableInfo(table, L"imkeys", keys) && model.tableInfo(table, L"imkeynames", value))
        {
            size_t from = 0;
            for (size_t i = 0; i < keys.size() && from <= value.size(); ++i)
            {
                const size_t to = min(value.find(L'|', from), value.size());
                text += Quoted(std::wstring(1, keys[i])) + L'\t' + Quoted(value.substr(from, to - from)) + L'\n';
                from = to + 1;
            }
        }
        text += L"%keyname end\n%chardef begin\n%chardef end\n";
        return 1;
    });
}

bool CTableDatabase::PersonalForbidden() { return Smart::inAppContainer(); }

void CTableDatabase::Close()
{
    for (auto& source : _sources) source = {};
    _missing.clear();
}
#else
bool CTableDatabase::Rows(LPCWSTR, Search, const std::wstring&, const std::function<void()>&, const std::function<void(const Row&)>&, bool) { return false; }
bool CTableDatabase::Header(LPCWSTR, std::wstring&) { return false; }
bool CTableDatabase::InputTables(std::vector<Input>& list) { list.clear(); return true; }
int CTableDatabase::Choose(const std::wstring&, Choice&) { return 0; }
bool CTableDatabase::PersonalForbidden() { return false; }
void CTableDatabase::Close() {}
#endif
