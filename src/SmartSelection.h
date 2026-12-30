/*
Copyright (c) 2012, Yahoo! Inc.  All rights reserved.

Redistribution and use of this software in source and binary forms,
with or without modification, are permitted provided that the following
conditions are met:

* Redistributions of source code must retain the above
  copyright notice, this list of conditions and the
  following disclaimer.

* Redistributions in binary form must reproduce the above
  copyright notice, this list of conditions and the
  following disclaimer in the documentation and/or other
  materials provided with the distribution.

* Neither the name of Yahoo! Inc. nor the names of its
  contributors may be used to endorse or promote products
  derived from this software without specific prior
  written permission of Yahoo! Inc.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS
IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A
PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
*/
#pragma once
#include <winsqlite/winsqlite3.h>
#include "PrivateDatabase.h"
#include "SmartBuffer.h"
#include "NextWords.h"
#include <string>
#include <vector>
#include <map>
#include <algorithm>
#include <set>
#include <cmath>
#include <memory>
#include <deque>
#include <mutex>
#include <atomic>
#include <chrono>
#include <condition_variable>

namespace Smart
{
using Text = std::wstring;
using Words = std::vector<Text>;
using Pairs = std::vector<std::pair<Text,Text>>;

inline Text tail(const Text& s, size_t limit = 8)
{
    size_t end = s.size();
    while (end && limit--)
    {
        unsigned ch = s[end - 1];
        if (end > 1 && IS_SURROGATE_PAIR(s[end - 2], ch))
        {
            unsigned cp = 0x10000 + ((s[end - 2] - 0xd800) << 10) + ch - 0xdc00;
            if (cp < 0x20000 || cp > 0x323af) break;
            end -= 2;
        }
        else if ((ch >= 0x3400 && ch <= 0x4dbf) || (ch >= 0x4e00 && ch <= 0x9fff)) --end;
        else break;
    }
    return s.substr(end);
}

// 同一程序的 AppContainer 身分固定。沙箱只讀取安裝目錄的詞庫。
inline bool inAppContainer()
{
    static const bool sandboxed = [] {
        HANDLE token = nullptr;
        if (!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token)) return false;
        DWORD flag = 0, bytes = 0;
        const bool result = GetTokenInformation(token,TokenIsAppContainer,&flag,sizeof(flag),&bytes) && flag != 0;
        CloseHandle(token);
        return result;
    }();
    return sandboxed;
}

inline Text directory(const wchar_t* variable)
{
    wchar_t path[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(variable, path, MAX_PATH);
    return n && n < MAX_PATH ? Text(path) + L"\\DIME" : Text();
}

// 個人詞庫被其他程式鎖定時，一個按鍵的所有讀取共用一個期限。應用程式的停頓不超過 250 毫秒：
// Windows 的計時精度會使 SQLite 每次嘗試約需 50 毫秒。期限到達時，可能還有一次寫入和一次讀取。
// 讀取等到期限，或第一次讀取失敗後，同一個按鍵不再讀取個人詞庫，改用安裝目錄的詞庫或碼表的順序。
constexpr ULONGLONG longestRead = 120;
class KeyBudget
{
public:
    KeyBudget() : _outer(!limit())
    {
        if (!_outer) return;
        limit() = GetTickCount64() + longestRead;
        spent() = false;
    }
    ~KeyBudget()
    {
        if (!_outer) return;
        limit() = 0;
        spent() = false;
    }
    KeyBudget(const KeyBudget&) = delete;
    KeyBudget& operator=(const KeyBudget&) = delete;
    // 0 表示目前不是在處理按鍵。
    static ULONGLONG& limit() { static thread_local ULONGLONG value = 0; return value; }
    static bool& spent() { static thread_local bool value = false; return value; }
    static void fail() { if (limit()) spent() = true; }
private:
    const bool _outer;
};

// 其他程式不共用檔案，或沒有讀取權限時，SQLite 會重試約 1.4 秒。先在這裡檢查，按鍵就不必等候。
inline bool readable(const Text& file)
{
    const HANDLE handle = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return false;
    CloseHandle(handle);
    return true;
}

// 安裝目錄的初始詞庫。找不到安裝目錄時是空字串。
inline Text installedDatabase()
{
    Text path = directory(L"ProgramW6432");
    if (path.empty()) path = directory(L"ProgramFiles");
    return path.empty() ? path : path + L"\\lime.db";
}

// 個人詞庫位於私用資料夾。DIME 2 不檢查舊版的 Local AppData 檔案。
inline Text profileDatabase(const Text& dir, bool& legacy)
{
    legacy = false;
    return dir + L"\\lime.db";
}

#if !defined(DIME_RUST_STORE) || defined(DIME_UNIT_TESTING)
#define DIME_SQL_FUNCS(X) X(open_v2) X(close) X(prepare_v2) X(step) X(reset) X(finalize) \
    X(bind_text16) X(column_text16) X(column_double) X(column_int) X(column_type) X(exec)
struct Sql
{
    HMODULE dll = LoadLibraryExW(L"winsqlite3.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
#define SQL_LOAD(f) decltype(&sqlite3_##f) f = dll ? reinterpret_cast<decltype(&sqlite3_##f)>(GetProcAddress(dll, "sqlite3_" #f)) : nullptr;
    DIME_SQL_FUNCS(SQL_LOAD)
#undef SQL_LOAD
    bool available() const
    {
#define SQL_TEST(f) && f
        return dll DIME_SQL_FUNCS(SQL_TEST);
#undef SQL_TEST
    }
    ~Sql() { if (dll) FreeLibrary(dll); }
};
#undef DIME_SQL_FUNCS
#endif

// 模型使用常用對數。個人選字次數會調整對應的權重。
constexpr double usageWeight = 30.0;
// 智慧選字中一個字的選字紀錄。keys 是「@」和這個字的字碼。字首是碼表的全名時，「@#cj5/ab」是清單的選字次數，
// 所以選字紀錄再加上一次字首：「@#cj5/ab #cj5/」。字首是簡稱時不變，例如「@#c/ab」。規則和 lime-core 的 uses::correction 相同。
inline Text correctionKeys(const Text& keys)
{
    const size_t end = keys.compare(0,2,L"@#") ? Text::npos : keys.find(L'/');
    if (end == Text::npos || end < 4) return keys;
    for (size_t i=2; i<end; ++i)
        if (!(keys[i]>=L'a' && keys[i]<=L'z') && !(keys[i]>=L'0' && keys[i]<=L'9') && keys[i]!=L'_') return keys;
    const Text second = L" "+keys.substr(1,end);
    return keys.find(second) == Text::npos ? keys+second : keys;
}

constexpr double learnedPairScore = -0.1;
constexpr double learnedCharacterScore = -2.5;
constexpr double learnedPhraseScore = -0.6;
constexpr double addedPhraseScore = -2.5;
// 注音選過的單字，在選字當時的前一個詞後面的分數。
constexpr double characterAfterWordScore = -1.0;
constexpr double readingBonus = 0.75;
// 比重（對數）比 1/3 小的讀音是罕用讀音。
constexpr double rareReading = -0.478;

struct Entry
{
    double base = -100;
    int uses = 0;
    int order = 0;
    double score() const
    {
        double value = (order || uses) && base < -10 ? -6.0 : base;
        return value + log10(1.0 + usageWeight * uses);
    }
};

#ifdef DIME_RUST_STORE
} // namespace Smart
#include "RustModel.h"
namespace Smart
{
#else
class Model
{
    Sql api;
    sqlite3* db = nullptr;
    sqlite3_stmt* query = nullptr;
    sqlite3_stmt* range = nullptr;
    sqlite3_stmt* following = nullptr;
    std::map<std::pair<Text, Text>, Entry> cache;
    std::set<Text> removed; // 使用者在 LIME 移除的詞。資料庫改變後重新讀取。
    bool removedRead = false;
    int version = -1;
    bool valid = false;
    const bool readOnly;

    bool prepare(const char* sql, sqlite3_stmt** stmt)
    {
        return api.prepare_v2(db, sql, -1, stmt, nullptr) == SQLITE_OK;
    }
    bool bind(sqlite3_stmt* stmt, int pos, const Text& value)
    {
        return api.bind_text16(stmt, pos, value.c_str(), int(value.size()*sizeof(wchar_t)), SQLITE_TRANSIENT) == SQLITE_OK;
    }
    bool execute(const char* sql)
    {
        return api.exec(db, sql, nullptr, nullptr, nullptr) == SQLITE_OK;
    }
public:
    Model(const Model&) = delete;
    Model& operator=(const Model&) = delete;
    explicit Model(Text file = {}, Text seed = {}, bool seedOnly = inAppContainer()) : readOnly(seedOnly)
    {
        if (!api.available()) return;
        if (file.empty())
        {
            seed = installedDatabase();
            if (readOnly) file = seed;
        }
        if (file.empty())
        {
            if (readOnly) return;
            if (!LimePrivate::ensureDatabase()) return;
            Text dir = LimePrivate::folder();
            if (dir.empty()) return;
            bool legacy = false;
            file = profileDatabase(dir, legacy);
            if (!legacy && GetFileAttributesW(file.c_str()) == INVALID_FILE_ATTRIBUTES)
            {
                if (seed.empty()) return;
                CreateDirectoryW(dir.c_str(), nullptr);
                Text temp = file + L"." + std::to_wstring(GetCurrentProcessId()) + L"." + std::to_wstring(GetCurrentThreadId());
                if (CopyFileW(seed.c_str(), temp.c_str(), TRUE))
                {
                    SetFileAttributesW(temp.c_str(), FILE_ATTRIBUTE_NORMAL);
                    if (!MoveFileW(temp.c_str(), file.c_str())) DeleteFileW(temp.c_str());
                }
            }
            if (!LimePrivate::ensureDatabase()) return;
        }
        char path[MAX_PATH * 4];
        if (!WideCharToMultiByte(CP_UTF8, 0, file.c_str(), -1, path, sizeof(path), nullptr, nullptr)) return;
        if (api.open_v2(path, &db, readOnly ? SQLITE_OPEN_READONLY : SQLITE_OPEN_READWRITE, nullptr) != SQLITE_OK) return;
        // SQLite 的等候時間遠超過設定的值，因此由 DIME 計時。
        if (!execute("PRAGMA busy_timeout=0")) return;
        const ULONGLONG start = GetTickCount64();
        int schema = number("PRAGMA user_version");
        while (schema < 0 && GetTickCount64() - start < 60)
        {
            Sleep(1);
            schema = number("PRAGMA user_version");
        }
        if (!readOnly && (schema==1 || schema==2) && !seed.empty() && GetFileAttributesW(seed.c_str()) != INVALID_FILE_ATTRIBUTES)
        {
            sqlite3_stmt* attach = nullptr;
            bool attached = prepare("ATTACH DATABASE ? AS seed",&attach) && bind(attach,1,seed) &&
                api.step(attach) == SQLITE_DONE;
            api.finalize(attach);
            if (attached)
            {
                // 105 是 DIME 和 LIME 共用的資料表版本。這時由 ngram_schema 記錄詞庫的版本。
                const int supplied = number("PRAGMA seed.user_version");
                if ((supplied==3 || (supplied==105 &&
                        number("SELECT CAST(value AS INTEGER) FROM seed.metadata WHERE key='ngram_schema'")==3)) &&
                    execute("BEGIN IMMEDIATE") &&
                    !execute("INSERT INTO main.ngram(context,word,basescore) "
                             "SELECT context,word,basescore FROM seed.ngram WHERE context LIKE '@%' OR context LIKE '~%' "
                             "ON CONFLICT(context,word) DO UPDATE SET basescore=excluded.basescore;"
                             "UPDATE main.metadata SET value='3' WHERE key='model';PRAGMA main.user_version=3;COMMIT"))
                    execute("ROLLBACK");
                execute("DETACH DATABASE seed");
            }
        }
        // 與 lime-core 相同：-3 視為沒有標記，並略過 -2 和較新版本的標記。
        valid = prepare("SELECT basescore,userscore,nullif(customorder,-3) FROM ngram WHERE context=? AND word=? "
                        "AND (customorder IS NULL OR customorder>=-1 OR customorder=-3)", &query);
    }
    int number(const char* sql)
    {
        sqlite3_stmt* stmt = nullptr;
        int value = prepare(sql,&stmt) && api.step(stmt)==SQLITE_ROW ? api.column_int(stmt,0) : -1;
        api.finalize(stmt);
        return value;
    }
    ~Model()
    {
        if (following) api.finalize(following);
        if (range) api.finalize(range);
        if (query) api.finalize(query);
        if (db) api.close(db);
    }
    explicit operator bool() const { return valid; }
    Entry lookup(const Text& previous, const Text& word)
    {
        if (!valid) return {};
        auto key = std::make_pair(previous, word);
        auto it = cache.find(key);
        if (it != cache.end()) return it->second;
        Entry e;
        if (!bind(query, 1, previous) || !bind(query, 2, word)) valid = false;
        int rc = valid ? api.step(query) : SQLITE_ERROR;
        if (rc == SQLITE_ROW)
        {
            if (api.column_type(query,0) != SQLITE_NULL) e.base = api.column_double(query,0);
            e.uses = api.column_int(query,1);
            e.order = api.column_int(query,2);
        }
        else if (rc != SQLITE_DONE) valid = false;
        api.reset(query);
        cache.emplace(key,e);
        return e;
    }
    // 使用者移除了這個詞。單字不算詞。
    bool blocked(const Text& phrase)
    {
        if (!removedRead && valid)
        {
            sqlite3_stmt* stmt = nullptr;
            int rc = prepare("SELECT word FROM ngram WHERE customorder=-2 AND substr(context,1,1)='@'",&stmt) ? SQLITE_ROW : SQLITE_ERROR;
            while (rc == SQLITE_ROW && (rc = api.step(stmt)) == SQLITE_ROW)
            {
                const auto word = static_cast<const wchar_t*>(api.column_text16(stmt,0));
                if (word && tail(word,1) != word) removed.insert(word);
            }
            api.finalize(stmt);
            valid = removedRead = rc == SQLITE_DONE;
        }
        return removed.count(phrase) != 0;
    }
    // 依詞首讀取可能延伸的詞，或依前詞讀取有紀錄的雙詞組合。
    template<class Visit>
    void scan(const Text& context, const Text& head, Visit visit)
    {
        if (!valid) return;
        const bool pair = !context.empty();
        // 同一類查詢共用一個陳述式。回呼不得遞迴執行同一類查詢。
        auto& stmt = pair ? following : range;
        if (!stmt && !prepare(pair ?
            "SELECT word,basescore,userscore,nullif(customorder,-3) FROM ngram WHERE context=? AND "
            "(customorder IS NULL OR customorder>=-1 OR customorder=-3 AND (userscore>0 OR basescore IS NOT NULL))" :
            "SELECT word,basescore,userscore,nullif(customorder,-3) FROM ngram WHERE context='' AND word>? AND word<? AND "
            "(customorder IS NULL OR customorder>=-1 OR customorder=-3 AND (userscore>0 OR basescore IS NOT NULL))",&stmt))
        {
            valid = false;
            return;
        }
        bool ok = pair ? bind(stmt,1,context) : bind(stmt,1,head) && bind(stmt,2,head+L"\U0010ffff");
        int rc = SQLITE_ERROR;
        while (ok && (rc = api.step(stmt)) == SQLITE_ROW)
        {
            auto word = static_cast<const wchar_t*>(api.column_text16(stmt,0));
            if (!word) { ok = false; break; }
            Entry e;
            if (api.column_type(stmt,1) != SQLITE_NULL) e.base = api.column_double(stmt,1);
            e.uses = api.column_int(stmt,2);
            e.order = api.column_int(stmt,3);
            visit(word,e);
        }
        api.reset(stmt);
        valid = valid && ok && rc == SQLITE_DONE; // 回呼也會讀取詞庫。
    }
    bool addPhrase(Buffer& buffer);
private:
    // 較新的版本為這個詞加上了不認得的標記。使用者可以重新加入在 LIME 移除的詞（-2）。無法讀取時也回傳 true。
    bool reserved(const Text& readingKey, const Text& word)
    {
        sqlite3_stmt* stmt = nullptr;
        const bool ok = prepare("SELECT 1 FROM ngram WHERE context=? AND word=? AND customorder<0 "
                                "AND customorder NOT IN (-1,-2,-3)",&stmt) && bind(stmt,1,readingKey) && bind(stmt,2,word);
        const int rc = ok ? api.step(stmt) : SQLITE_ERROR;
        api.finalize(stmt);
        return rc != SQLITE_DONE;
    }
    bool storePhrase(const Text& readingKey, const Text& word, int)
    {
        sqlite3_stmt* stmt = nullptr;
        bool ok = prepare("INSERT INTO ngram(context,word,customorder) VALUES(?,?,1) "
                          "ON CONFLICT(context,word) DO UPDATE SET customorder=1",&stmt) &&
            bind(stmt,1,readingKey) && bind(stmt,2,word) && api.step(stmt)==SQLITE_DONE;
        api.finalize(stmt);
        if (!ok) return false;
        cache.clear();
        return true;
    }
public:
#ifdef DIME_UNIT_TESTING
    bool clearLearning()
    {
        cache.clear();
        if (!valid || !execute("BEGIN IMMEDIATE")) return false;
        if (execute("UPDATE ngram SET userscore=0 WHERE userscore<>0;"
                    "DELETE FROM ngram WHERE basescore IS NULL AND customorder IS NULL;COMMIT")) return true;
        execute("ROLLBACK");
        return false;
    }
#endif
    bool beginRead()
    {
        if (!valid || !execute("BEGIN")) return false;
        // BEGIN 不會鎖定資料庫。第一次讀取才會遇到其他程式的鎖定，失敗時結束交易，讓呼叫端再試一次。
        int current = number("PRAGMA data_version");
        if (current < 0) { execute("ROLLBACK"); return false; }
        if (version != current)
        {
            removed.clear();
            removedRead = false;
        }
        if (version != current || cache.size()>4096) cache.clear();
        version = current;
        return true;
    }
    // C++ 核心沒有備份與還原，不使用資料世代。
    int generation() const { return 0; }
    struct Read
    {
        Model& owner;
        ~Read() { if (!owner.execute("ROLLBACK")) owner.valid = false; }
    };
    bool learnChoices(const Words& words, const Pairs& pairs = {}, int = -1)
    {
        if (!valid || readOnly || (words.empty() && pairs.empty()) || !execute("PRAGMA busy_timeout=1000") || !execute("BEGIN IMMEDIATE")) return false;
        sqlite3_stmt* stmt = nullptr;
        bool ok = prepare("INSERT INTO ngram(context,word,userscore) VALUES(?,?,1) "
                          "ON CONFLICT(context,word) DO UPDATE SET userscore=min(userscore+1,1000000)", &stmt);
        auto record = [&](const Text& context, const Text& word) {
            if (!ok) return;
            ok = !word.empty() && bind(stmt,1,context) && bind(stmt,2,word) && api.step(stmt)==SQLITE_DONE;
            api.reset(stmt);
        };
        for (const auto& word : words) record(L"",word);
        sqlite3_stmt* replace = nullptr;
        if (ok && !pairs.empty())
            ok = prepare("UPDATE ngram SET userscore=0 WHERE context=? AND word<>? "
                         "AND userscore>0 AND substr(word,1,length(?))=?",&replace);
        for (const auto& pair : pairs)
        {
            if (!ok) break;
            const auto& word = pair.second;
            // 相鄰字只累計次數。只有選字紀錄才取代同一組字碼的舊選擇。
            if (pair.first.find(L'@') != 0 && word.find(L'@') != 0)
            {
                record(pair.first,word);
                continue;
            }
            Text prefix = word.substr(0,word.rfind(L':')+1);
            ok = bind(replace,1,pair.first) && bind(replace,2,word) &&
                bind(replace,3,prefix) && bind(replace,4,prefix) && api.step(replace)==SQLITE_DONE;
            api.reset(replace);
            record(pair.first,word);
        }
        if (replace) api.finalize(replace);
        api.finalize(stmt);
        cache.clear();
        if (ok && execute("COMMIT")) return true;
        execute("ROLLBACK");
        return false;
    }
    bool sync(const Text& head, const Words& suffixes)
    {
        if (readOnly) return valid;
        sqlite3_stmt* stmt = nullptr;
        if (!valid || !prepare("SELECT word FROM ngram WHERE context='' AND customorder IS NOT NULL AND word>? AND word<? ORDER BY customorder",&stmt)) return false;
        const Text upper = head + L"\U0010ffff";
        bool ok = bind(stmt,1,head) && bind(stmt,2,upper);
        size_t count = 0;
        bool same = true;
        int rc;
        while ((rc = api.step(stmt)) == SQLITE_ROW)
        {
            auto p = static_cast<const wchar_t*>(api.column_text16(stmt,0));
            if (!p || count >= suffixes.size() || head + suffixes[count] != p) same = false;
            ++count;
        }
        api.finalize(stmt);
        if (!ok || rc != SQLITE_DONE) return false;
        if (same && count == suffixes.size()) return true;
        if (!execute("BEGIN IMMEDIATE")) return false;
        ok = prepare("UPDATE ngram SET customorder=NULL WHERE context='' AND customorder IS NOT NULL AND word>? AND word<?",&stmt);
        if (ok) ok = bind(stmt,1,head) && bind(stmt,2,upper) && api.step(stmt)==SQLITE_DONE;
        api.finalize(stmt);
        if (ok)
        {
            ok = prepare("DELETE FROM ngram WHERE context='' AND word>? AND word<? "
                         "AND basescore IS NULL AND userscore=0 AND customorder IS NULL",&stmt);
            if (ok) ok = bind(stmt,1,head) && bind(stmt,2,upper) && api.step(stmt)==SQLITE_DONE;
            api.finalize(stmt);
        }
        if (ok && !suffixes.empty())
        {
            ok = prepare("INSERT INTO ngram(context,word,customorder) VALUES('',?,CAST(? AS INTEGER)) ON CONFLICT(context,word) DO UPDATE SET customorder=excluded.customorder",&stmt);
            int i = 0;
            for (const auto& s : suffixes)
            {
                if (!ok) break;
                ok = bind(stmt,1,head+s) && bind(stmt,2,std::to_wstring(++i)) && api.step(stmt)==SQLITE_DONE;
                api.reset(stmt);
            }
            api.finalize(stmt);
        }
        cache.clear();
        if (ok && execute("COMMIT")) return true;
        execute("ROLLBACK");
        return false;
    }
#ifdef DIME_UNIT_TESTING
    Words complete(const Text& head)
    {
        Words words;
        sqlite3_stmt* stmt = nullptr;
        if (!valid || !prepare("SELECT word FROM ngram WHERE context='' AND word>? AND word<? AND (basescore IS NOT NULL OR customorder IS NOT NULL OR userscore>0) ORDER BY userscore DESC,customorder IS NULL,customorder,basescore DESC,word LIMIT 100",&stmt)) return words;
        if (bind(stmt,1,head) && bind(stmt,2,head+L"\U0010ffff"))
        {
            int rc;
            while ((rc = api.step(stmt)) == SQLITE_ROW)
            {
                auto p = static_cast<const wchar_t*>(api.column_text16(stmt,0));
                if (p) words.emplace_back(p + head.size());
            }
            if (rc != SQLITE_DONE) words.clear();
        }
        api.finalize(stmt);
        return words;
    }
#endif
};

#endif

inline bool Model::addPhrase(Buffer& buffer)
{
    if (!*this || readOnly || buffer.learningBlocked || !buffer.marked() || buffer.last()-buffer.first()>=8) return false;
    Text readingKey, word;
    for (size_t i=buffer.first(); i<=buffer.last(); ++i)
    {
        const auto& unit = buffer.units[i];
        if (unit.key.empty() || unit.value().empty() || tail(unit.value(),1)!=unit.value()) return false;
        readingKey += (readingKey.empty() ? L"@" : L" ") + unit.key;
        word += unit.value();
    }
    // 保留較新版本的標記，不新增這個詞。
    if (reserved(readingKey,word)) return false;
#ifdef DIME_RUST_SESSION
    Session::Edit edit(buffer);
    if (edit.run(Session::Operation::LockPhrase)==Text::npos || !storePhrase(readingKey,word,buffer.dataGeneration)) return false;
    edit.apply(buffer);
#else
    if (!storePhrase(readingKey, word, buffer.dataGeneration)) return false;
    buffer.graph.reset();
    buffer.splitAt(buffer.first());
    for (size_t i=buffer.first(); i<=buffer.last(); ++i)
    {
        buffer.units[i].locked = true;
        buffer.units[i].span = i==buffer.first() ? buffer.last()-i+1 : 0;
        buffer.units[i].segmentEnd = i==buffer.last();
    }
    buffer.cursor = buffer.last();
    buffer.unmark();
#endif
    return true;
}

#ifdef DIME_RUST_SELECTION
} // namespace Smart
#include "RustSelection.h"
namespace Smart
{
#else
// 改寫自 Manjusri 的 Node::findHighestScorePair 及 Graph::fastWalk。
// 已上字的前文固定。相同位置、相同前詞的路徑只保留最高分。
inline double findHighestScorePair(double unigram, double bigram, double backoffWeight)
{
    double result = unigram + backoffWeight;
    if (bigram > result) return bigram;
    return result;
}

// 每個位置保留所有可到達的詞，以及各詞得分最高的前一條路徑。
// 新增輸入時只延伸最後一層，回溯時可修正整段尚未確認的文字。
struct Graph
{
    static constexpr double notSupplied = -100; // 內建語言模型沒有這個詞
    struct Path
    {
        Text word;
        double score;
        size_t start;
        size_t prior;
        bool linked;
        double supplied = notSupplied; // 內建語言模型的分數。學習不改變這個分數，清單依它排序。
        bool known = false; // 內建語言模型有這個詞，或使用者加入了這個詞。其他的詞只是學到的詞。
    };
    struct Partial
    {
        Text word;
        Entry entry;
        size_t start;
        size_t offset;
    };
    struct Layer
    {
        std::map<Text,unsigned> choices;
        std::vector<double> readings; // 各候選字這個讀音的比重（對數）。使用者選定的字沒有比重。
        std::vector<Path> paths;
        std::vector<Partial> longer;
        size_t best = 0;
        bool evidence = false;
        struct Transition { double score; size_t prior; bool learned; };
        std::map<Text,Transition> transitions;
        std::map<Text,Transition> taught; // 只有使用者教過的雙詞
        bool ready = false;
        Text key;
        double fallback = 0;
        size_t prior = 0;
    };
    std::vector<Layer> layers;
    size_t fixed = 0;
    size_t skipped = 0;
    bool phonetic = false;

    // 測試使用的詞庫沒有移除的詞。
    template<class Dictionary>
    static auto blocked(Dictionary& model, const Text& word, int) -> decltype(model.blocked(word)) { return model.blocked(word); }
    template<class Dictionary>
    static bool blocked(Dictionary&, const Text&, long) { return false; }

    // 罕用讀音的扣分加倍。
    static double deduction(double share) { return share < rareReading ? 2*share : share; }

    static double knownScore(const Entry& e) { return e.base < -10 ? -6 : e.base; }
    static double characterBonus(int uses) { return (std::min)(0.3*uses,log10(1+30.0*uses)); }

    // 沒有讀音的學習紀錄可能來自這個詞的其他讀音。詞庫有原始分數時，罕用讀音不採用這筆紀錄。
    static void ignoreOtherReadings(Entry& e) { if (e.base > -100 && !e.order) e.uses = 0; }

    // 沒有雙詞紀錄時，沿用前一層的最高分。只快取詞庫中實際出現的轉移。
    // share 是詞的扣分，reading 是雙詞的扣分。使用者教過的雙詞不扣分。
    template<class Dictionary>
    void add(Dictionary& model, Layer& out, size_t start, const Text& word, const Entry& e, double share = 0, double reading = 0)
    {
        const double base = e.base <= -100 && !e.order && !e.uses ? -10 : e.score() + share;
        Path path{word,base,start,0,false};
        if (start)
        {
            auto& prev = layers[start-1];
            if (!prev.ready)
            {
                for (size_t i = 0; i < prev.paths.size(); ++i)
                {
                    const auto& node = prev.paths[i];
                    double mass = 0;
                    auto transition = [&](const wchar_t* next, const Entry& pair) {
                        if (*next == L'@' && !pair.uses) return;
                        double value = pair.score();
                        if (pair.uses)
                        {
                            // 「@讀音:」後面只有一個字。
                            const wchar_t* keys = phonetic && *next == L'@' ? wcsrchr(next,L':') : nullptr;
                            const bool character = keys && keys[1] && tail(Text(keys+1),1) == keys+1;
                            value = (character ? characterAfterWordScore : learnedPairScore) / pair.uses;
                        }
                        double score = node.score + value;
                        auto keep = [&](std::map<Text,Layer::Transition>& pairs) {
                            auto item = pairs.emplace(next,Layer::Transition{score,i,pair.uses != 0});
                            if (!item.second && score > item.first->second.score)
                                item.first->second = {score,i,pair.uses != 0};
                        };
                        keep(prev.transitions);
                        if (pair.uses) keep(prev.taught);
                    };
                    model.scan(node.word,L"",[&](const wchar_t* next, const Entry& pair) {
                        if (pair.base > -100) mass += pow(10.0,pair.base);
                        transition(next,pair);
                    });
                    if (node.word.size()==1) model.scan(L"~"+node.word,L"",transition);
                    double score = node.score + log10((std::max)(0.001,1.0-mass));
                    if (!i || score > prev.fallback)
                    {
                        prev.fallback = score;
                        prev.prior = i;
                    }
                }
                prev.ready = true;
            }
            path.prior = prev.prior;
            path.score += prev.fallback;
            auto hit = prev.transitions.find(word);
            if (!out.key.empty())
            {
                Text query = L"@";
                for (size_t i=start; i<layers.size(); ++i) query += layers[i].key + L" ";
                auto preferred = prev.transitions.find(query + out.key + L":" + word);
                if (preferred != prev.transitions.end()) hit = preferred;
            }
            if (hit != prev.transitions.end())
            {
                out.evidence = true;
                Layer::Transition pair = hit->second;
                if (!pair.learned && reading < 0)
                {
                    // 扣分後，教過的雙詞可能比較好。
                    pair.score += reading;
                    auto taught = prev.taught.find(word);
                    if (taught != prev.taught.end() && taught->second.score > pair.score) pair = taught->second;
                }
                const double best = findHighestScorePair(path.score,pair.score,0.0);
                if (best > path.score)
                {
                    path.score = best;
                    path.prior = pair.prior;
                    path.linked = true;
                }
            }
        }
        if (start < layers.size() || e.uses) out.evidence = true;
        if (out.paths.empty() || path.score > out.paths[out.best].score) out.best = out.paths.size();
        out.paths.push_back(std::move(path));
    }

    template<class Dictionary>
    bool extend(Dictionary& model, const Words& words, unsigned selected = 0, bool locked = false,
        const std::vector<double>& readingScores = {}, const Text& key = {})
    {
        Layer out;
        out.key = key;
        if (!locked) out.readings = readingScores;
        const size_t end = layers.size();
        for (unsigned i = 0; i < words.size(); ++i)
        {
            const auto& c = words[i];
            if ((locked && i != selected) || c.empty() || tail(c,1) != c) continue;
            if (!out.choices.emplace(c,i).second) continue;
            Entry single = model.lookup(L"",c);
            const double share = i < out.readings.size() ? out.readings[i] : 0;
            if (share < rareReading) ignoreOtherReadings(single);
            const bool known = single.base > -100 && !single.uses && !single.order;
            if (phonetic && single.uses)
            {
                single.base = knownScore(single) + characterBonus(single.uses);
                single.uses = 0;
            }
            add(model,out,end,c,single,known ? share : 0,known ? deduction(share) : 0);
        }
        if (out.paths.empty()) return false;
        std::map<std::pair<size_t,Text>,Entry> ignored; // 沒有採用學習紀錄的詞
        if (end)
        {
            // 先比對前兩個字，再逐字延伸仍可能符合的詞，避免列舉所有同音字組合。
            auto match = [&](const Text& word, Entry e, size_t start, size_t offset) {
                if (offset >= word.size()) return;
                const size_t width = IS_HIGH_SURROGATE(word[offset]) ? 2 : 1;
                if (!out.choices.count(word.substr(offset,width))) return;
                offset += width;
                if (offset == word.size())
                {
                    if (blocked(model,word,0)) return;
                    // 沒有前文的詞沒有讀音資料，所以加上各字的扣分。學過或匯入的詞不扣分。
                    double reading = 0;
                    const Entry original = e;
                    for (size_t j = start, at = 0; j <= end; ++j)
                    {
                        const Layer& layer = j==end ? out : layers[j];
                        const size_t size = IS_HIGH_SURROGATE(word[at]) ? 2 : 1;
                        const unsigned choice = layer.choices.at(word.substr(at,size));
                        if (choice < layer.readings.size())
                        {
                            reading += deduction(layer.readings[choice]);
                            if (layer.readings[choice] < rareReading) ignoreOtherReadings(e);
                        }
                        at += size;
                    }
                    const double supplied = original.base > notSupplied ? original.base + reading : notSupplied;
                    if (e.uses || e.order) reading = 0;
                    else if (original.uses) ignored.emplace(std::make_pair(start,word),original);
                    add(model,out,start,word,e,reading,reading);
                    out.paths.back().supplied = supplied;
                    out.paths.back().known = original.base > notSupplied || original.order;
                }
                else if (end+1-start < 8) out.longer.push_back({word,e,start,offset});
            };
            if (!phonetic || !layers.back().key.empty() || end <= fixed)
            {
                for (const auto& first : layers.back().choices)
                    model.scan(L"",first.first,[&](const wchar_t* word, const Entry& e) {
                        match(word,e,end-1,first.first.size());
                    });
            }
            for (const auto& partial : layers.back().longer)
                match(partial.word,partial.entry,partial.start,partial.offset);
        }
        if (!key.empty())
        {
            Text query;
            for (size_t n = 1; n <= 8 && n <= end+1; ++n)
            {
                const size_t start = end+1-n;
                const auto& syllable = start == end ? key : layers[start].key;
                if (syllable.empty()) break;
                query = syllable + (query.empty() ? Text() : L" "+query);
                Text context = L"@"+query;
                if (n==1)
                {
                    // 選過這個字碼時，只看選字的紀錄。舊版把選字記在清單的紀錄中，所以沒有選過時仍讀取清單的紀錄。
                    const Text own = correctionKeys(context);
                    bool corrected = false;
                    if (own != context) model.scan(own,L"",[&](const wchar_t*, const Entry& e) { corrected |= e.uses > 0; });
                    if (corrected) context = own;
                }
                model.scan(context,L"",[&](const wchar_t* raw, Entry e) {
                    if (n==1 && !e.uses) return;
                    Text word(raw);
                    size_t offset = 0;
                    for (size_t j = start; j <= end; ++j)
                    {
                        if (offset >= word.size()) return;
                        size_t width = IS_HIGH_SURROGATE(word[offset]) ? 2 : 1;
                        if (!(j==end ? out : layers[j]).choices.count(word.substr(offset,width))) return;
                        offset += width;
                    }
                    if (offset != word.size() || blocked(model,word,0)) return;
                    // 讀音對照有這個詞，所以沒有讀音的學習紀錄也適用於這個讀音。
                    const auto known = ignored.find({start,word});
                    if (known != ignored.end()) add(model,out,start,word,known->second);
                    const double supplied = e.base > notSupplied ? e.base + readingBonus : notSupplied;
                    const bool added = e.order != 0;
                    if (e.uses)
                    {
                        const double full = (n==1 ? learnedCharacterScore : learnedPhraseScore) / e.uses;
                        // 許多字有相同的注音，所以選過一個字只有小的影響，由前後文決定。
                        e.base = phonetic && n==1 ? (std::min)(full,knownScore(model.lookup(L"",word)) + characterBonus(e.uses)) : full;
                        e.uses = 0;
                        out.evidence = true;
                    }
                    else if (e.order) e.base = (std::max)(model.lookup(L"",word).score(),addedPhraseScore);
                    else e.base += readingBonus;
                    e.order = 0; // 這個分數已經包含使用者的選擇。
                    add(model,out,start,word,e);
                    out.paths.back().supplied = supplied;
                    out.paths.back().known = supplied > notSupplied || added;
                });
            }
        }
        layers.push_back(std::move(out));
        return true;
    }

    // 已上字的部分只能提供前文。手動選定的字在該位置只有一條路徑。
    template<class Dictionary>
    void build(Dictionary& model, const Buffer& buffer)
    {
        phonetic = buffer.phonetic;
        if (layers.empty() && !skipped)
        {
            const Text prefix = tail(buffer.before);
            for (size_t i = 0; i < prefix.size();)
            {
                const size_t width = IS_HIGH_SURROGATE(prefix[i]) ? 2 : 1;
                extend(model,{prefix.substr(i,width)});
                i += width;
            }
            fixed = layers.size();
        }
        for (size_t i = skipped + layers.size()-fixed; i < buffer.units.size(); ++i)
        {
            const auto& unit = buffer.units[i];
            if (phonetic && unit.punctuation)
            {
                Layer boundary;
                boundary.choices.emplace(unit.value(),unit.selected);
                boundary.paths.push_back({unit.value(),0,layers.size(),layers.empty()?0:layers.back().best,false});
                boundary.evidence = true;
                layers.push_back(std::move(boundary));
                continue;
            }
            if (!extend(model,unit.words,unit.selected,unit.locked,unit.readingScores,unit.key))
            {
                layers.clear();
                fixed = 0;
                skipped = i+1;
            }
        }
    }

    unsigned apply(Buffer& buffer) const
    {
        if (layers.size() <= fixed) return 0;
        size_t end = layers.size(), index = layers.back().best;
        bool linked = false;
        unsigned result = 0;
        while (end > fixed)
        {
            const auto& layer = layers[end-1];
            const auto& path = layer.paths[index];
            size_t offset = 0;
            for (size_t i = path.start; i < end; ++i)
            {
                const size_t width = IS_HIGH_SURROGATE(path.word[offset]) ? 2 : 1;
                if (i >= fixed)
                {
                    const size_t position = skipped+i-fixed;
                    const unsigned choice = layers[i].choices.at(path.word.substr(offset,width));
                    // 沒有詞、雙詞或學習紀錄可供判斷時，保留碼表的第一個字。
                    unsigned selected = (layer.evidence || linked) ? choice : 0;
                    if (position == buffer.units.size()) result = selected;
                    else
                    {
                        auto& unit = buffer.units[position];
                        unit.segmentEnd = i+1==end;
                        if (!unit.locked) unit.selected = selected;
                    }
                }
                offset += width;
            }
            linked = path.linked;
            index = path.prior;
            end = path.start;
        }
        return result;
    }
};

inline unsigned revise(Model& model, Buffer& buffer, const Words& candidates,
    const std::vector<double>& readingScores = {}, const Text& key = {})
{
    auto graph = std::move(buffer.graph);
    if (!graph || graph.use_count() != 1 || graph->skipped + graph->layers.size()-graph->fixed != buffer.units.size())
        graph = std::make_shared<Graph>();
    // 輸入標點後，只重新計算最後一段，避免前文移出組字區時改動已完成的句子。
    if (buffer.phonetic)
    {
        size_t start = buffer.units.size();
        while (start && !buffer.units[start-1].key.empty()) --start;
        if (start && start != graph->skipped)
        {
            graph = std::make_shared<Graph>();
            graph->skipped = start;
        }
    }
    graph->build(model,buffer);
    if (!graph->extend(model,candidates,0,false,readingScores,key) || !model) return 0;
    unsigned index = graph->apply(buffer);
    buffer.graph = std::move(graph);
    return index;
}

// 依游標位置列出整詞，再列出單字。保留原碼表索引，供確認選字時使用。
// 順序固定：單字依碼表，詞依內建的語言模型。學習只改變反白的項目。
// 只是學到的詞排在清單最後，先列較長的詞，再依各字在碼表的位置。資料庫沒有學習的時間，
// 所以後來學到的詞可能排在另一個學到的詞之前。其他項目和選字鍵都不會移動。
inline void options(Buffer& buffer, Model& model)
{
    buffer.menu.clear();
    if (buffer.empty()) return;
    if (buffer.current().punctuation) return;
    Buffer copy = buffer;
    // 形碼的符號或整串文字會中斷斷詞，避免後面的符號清掉游標所在段落。
    if (!buffer.phonetic)
    {
        size_t end = buffer.cursor;
        while (end < copy.units.size() && tail(copy.units[end].value(),1)==copy.units[end].value()) ++end;
        copy.units.resize(end);
    }
    for (auto& unit : copy.units) unit.locked = false;
    Graph graph;
    if (model) graph.build(model,copy);
    std::set<Text> seen, known;
    if (buffer.cursor >= graph.skipped)
    {
        size_t pos = graph.fixed + buffer.cursor - graph.skipped;
        for (size_t end = pos; end < graph.layers.size() && end < pos+8; ++end)
        {
            for (const auto& path : graph.layers[end].paths)
            {
                if (path.start < graph.fixed || path.start > pos || path.start == end) continue;
                const size_t start = graph.skipped+path.start-graph.fixed;
                if (path.known) known.insert(path.word);
                if (!seen.insert(path.word).second)
                {
                    // 同一個詞可能另有讀音資料，清單採用較高的分數。
                    for (auto& item : buffer.menu)
                        if (item.start == start && item.word == path.word) item.score = (std::max)(item.score,path.supplied);
                    continue;
                }
                Option item{path.word,start,{},path.supplied};
                size_t offset = 0;
                for (size_t i = path.start; i <= end; ++i)
                {
                    size_t width = IS_HIGH_SURROGATE(path.word[offset]) ? 2 : 1;
                    item.indices.push_back(graph.layers[i].choices.at(path.word.substr(offset,width)));
                    offset += width;
                }
                buffer.menu.push_back(std::move(item));
            }
        }
    }
    std::stable_sort(buffer.menu.begin(),buffer.menu.end(),[](const Option& a,const Option& b){
        if (a.indices.size() != b.indices.size()) return a.indices.size() > b.indices.size();
        return a.score != b.score ? a.score > b.score : a.word < b.word;
    });
    const auto firstLearned = std::stable_partition(buffer.menu.begin(),buffer.menu.end(),
        [&](const Option& item) { return known.count(item.word) != 0; });
    std::vector<Option> learned(std::make_move_iterator(firstLearned),std::make_move_iterator(buffer.menu.end()));
    buffer.menu.erase(firstLearned,buffer.menu.end());
    std::stable_sort(learned.begin(),learned.end(),[](const Option& a,const Option& b){
        if (a.indices.size() != b.indices.size()) return a.indices.size() > b.indices.size();
        return a.indices != b.indices ? a.indices < b.indices : a.start < b.start;
    });
    const auto& words = buffer.current().words;
    for (unsigned i=0; i<words.size(); ++i)
        buffer.menu.push_back({words[i],buffer.cursor,{i}});
    for (auto& item : learned)
        if (std::find(words.begin(),words.end(),item.word) == words.end()) buffer.menu.push_back(std::move(item));
}

inline size_t firstSegment(const Buffer& buffer)
{
    if (!buffer.graph || buffer.graph->skipped ||
        buffer.graph->layers.size()!=buffer.graph->fixed+buffer.units.size())
    {
        for (size_t i=0; i<buffer.units.size(); ++i)
            if (buffer.units[i].segmentEnd) return i+1;
        return 1;
    }
    const auto& graph = *buffer.graph;
    size_t end = graph.layers.size();
    if (end <= graph.fixed || end-graph.fixed != buffer.units.size()) return 1;
    size_t index = graph.layers.back().best;
    while (end > graph.fixed)
    {
        const auto& path = graph.layers[end-1].paths[index];
        if (path.start <= graph.fixed) return end-graph.fixed;
        index = path.prior;
        end = path.start;
    }
    return 1;
}

#endif

// 更新語言模型時，磁碟忙碌會使詞庫短暫無法讀取。沒有詞庫時，候選字只能依碼表順序排列，所以多等一下。
// 等滿 longestRead 後，在下次讀取成功前，每次讀取只嘗試一次。
// 送出文字以前，再讀取一次。畫面上的文字不需要詞庫也能送出，所以這次等候不能讓應用程式停頓。
constexpr ULONGLONG longestLastRead = 90;
inline std::atomic<bool>& patience() { static std::atomic<bool> value{true}; return value; }
// 最後一次讀取也等滿時間後，資料庫可能被其他程式長時間鎖定。在下次讀取成功前，最後一次讀取只嘗試一次。
inline std::atomic<bool>& lastPatience() { static std::atomic<bool> value{true}; return value; }
inline ULONGLONG lastReadDeadline() { return GetTickCount64() + (lastPatience() ? longestLastRead : 0); }
// deadline 是最後一次讀取的期限，以 GetTickCount64 表示。先前的讀取失敗不會縮短這個期限。
template<class Read> bool retryRead(Model& model, Read read, ULONGLONG deadline = 0)
{
    if (KeyBudget::spent()) return false;
    auto& patient = patience();
    const ULONGLONG key = KeyBudget::limit();
    ULONGLONG end = deadline ? deadline : key ? key : GetTickCount64() + longestRead;
    if (key && key < end) end = key;
    while (!read())
    {
        if (!model) return false;
        if ((!deadline && !patient) || GetTickCount64() >= end)
        {
            patient = false;
            KeyBudget::fail();
            return false;
        }
        Sleep(1);
    }
    patient = true;
    lastPatience() = true;
    return true;
}

// 個人詞庫的檔案存在。沙箱使用安裝目錄的詞庫。
inline bool databaseExists()
{
    bool legacy = false;
    const Text dir = LimePrivate::folder();
    const Text file = inAppContainer() ? installedDatabase() :
        !LimePrivate::ensureDatabase() || dir.empty() ? Text() : profileDatabase(dir,legacy);
    return !file.empty() && GetFileAttributesW(file.c_str()) != INVALID_FILE_ATTRIBUTES;
}

// 每次組字都會開啟詞庫。詞庫鎖定時無法開啟，所以最後一次讀取在期限以前重新開啟。
inline bool openModel(std::shared_ptr<Model>& model, ULONGLONG deadline = 0)
{
    while (!model || !*model)
    {
        model = std::make_shared<Model>();
        if (*model) break;
        if (GetTickCount64() >= deadline || !databaseExists()) return false;
        Sleep(1);
    }
    return true;
}

// 開始讀取，並記住這次組字使用的資料世代。確認選字後，學習紀錄只能寫入相同世代的詞庫。
inline bool beginRead(Buffer& buffer, Model& model, ULONGLONG deadline = 0)
{
    if (!retryRead(model,[&] { return model.beginRead(); },deadline)) return false;
    if (buffer.dataGeneration < 0) buffer.dataGeneration = model.generation();
    return true;
}

inline void reconsider(Buffer& buffer, ULONGLONG deadline = 0)
{
    if (buffer.empty()) return;
    buffer.unread = true;
    try
    {
        openModel(buffer.model,deadline);
        auto& model = *buffer.model;
#ifdef DIME_RUST_SESSION
        auto graph = std::make_shared<Graph>();
        Bridge::Input input(buffer);
        if (!retryRead(model,[&] { return lime_session_recalculate(graph->handle,Bridge::source(model),input.borrow(buffer),graph.get()) != 0; },deadline)) return;
        if (buffer.dataGeneration < 0) buffer.dataGeneration = model.generation();
#else
        if (!beginRead(buffer,model,deadline)) return;
        Model::Read readScope{model};
        auto graph = std::make_shared<Graph>();
        graph->build(model,buffer);
        if (!model) return;
#endif
        graph->apply(buffer);
        buffer.graph = std::move(graph);
        buffer.unread = false;
    }
    catch (...) { buffer.graph.reset(); }
}

#ifdef DIME_TWO_CODE
// 字接在最後面時，沿用已有的圖，只計算新的字。
inline void rescore(Buffer& buffer)
{
    if (buffer.empty()) return;
    buffer.unread = true;
    try
    {
        if (!buffer.model || !*buffer.model) buffer.model = std::make_shared<Model>();
        auto graph = std::move(buffer.graph);
        if (!graph || graph.use_count() != 1 ||
            graph->skipped + graph->count - graph->fixed + 1 != buffer.units.size()) graph = std::make_shared<Graph>();
        Bridge::Input input(buffer);
        auto& model = *buffer.model;
        if (!retryRead(model,[&] { return lime_session_recalculate(graph->handle,Bridge::source(model),input.borrow(buffer),graph.get()) != 0; })) return;
        if (buffer.dataGeneration < 0) buffer.dataGeneration = buffer.model->generation();
        graph->apply(buffer);
        buffer.graph = std::move(graph);
        buffer.unread = false;
    }
    catch (...) { buffer.graph.reset(); }
}
#endif

template<class List>
bool syncPhrases(Model& model, const Text& head, const List& items, bool custom, ULONGLONG deadline = 0)
{
    Words words;
    std::set<Text> seen;
    if (custom)
        for (UINT i = 0; i < items.Count(); ++i)
        {
            const auto& part = items.GetAt(i)->_ItemString;
            if (part.Get() && part.GetLength())
            {
                Text suffix(part.Get(),part.GetLength());
                if (seen.insert(suffix).second) words.push_back(suffix);
            }
        }
    // 其他程式正在寫入時，仍可讀取詞庫。因此寫入失敗不影響同一個按鍵後面的讀取。
    if (KeyBudget::spent()) return false;
    const bool done = retryRead(model,[&] { return model.sync(head,words); },deadline);
    KeyBudget::spent() = false;
    return done;
}

#ifndef DIME_RUST_SELECTION
inline bool learnableCharacter(const Unit& unit)
{
    return unit.arrayInput != ArrayInput::Symbol && !unit.value().empty() && tail(unit.value(),1)==unit.value();
}

// 只記錄這次組字中實際選過的字。相鄰兩字都選過時，該詞只計一次。
// 在注音中只選一個字時，記錄這個字和前後兩字組成的詞。單獨一個字無法表示讀音。
inline Words corrections(const Buffer& buffer)
{
    Words result;
    if (buffer.learningBlocked) return result;
    if (buffer.phonetic)
    {
        for (size_t i=0; i<buffer.units.size();)
        {
            if (!buffer.units[i].locked || buffer.units[i].key.empty()) { ++i; continue; }
            const size_t first = i;
            Text word = buffer.units[i++].value();
            while (i<buffer.units.size() && buffer.units[i].locked && !buffer.units[i].key.empty() &&
                   buffer.units[i].span<=1 && word.size()<8)
                word += buffer.units[i++].value();
            const auto beside = [&](size_t at) {
                return at<buffer.units.size() && !buffer.units[at].key.empty() && !buffer.units[at].locked && learnableCharacter(buffer.units[at]);
            };
            const bool before = first && beside(first-1), after = beside(i);
            if (i-first==1 && learnableCharacter(buffer.units[first]) && (before || after))
            {
                if (before) result.push_back(buffer.units[first-1].value()+word);
                if (after) result.push_back(word+buffer.units[i].value());
            }
            else if (!word.empty() && tail(word)==word) result.push_back(word);
        }
        return result;
    }
    for (size_t i = 0; i < buffer.units.size(); ++i)
    {
        const auto& unit = buffer.units[i];
        // 詞中其餘的字和拆開後的片段都沒有獨立選過，不能用來學習新詞。
        if (!unit.locked || !unit.span || !learnableCharacter(unit)) continue;
        if (unit.span > 1 && unit.span <= 8 && unit.span <= buffer.units.size()-i)
        {
            Text word = unit.value();
            size_t j = 1;
            for (; j < unit.span && learnableCharacter(buffer.units[i+j]) && buffer.units[i+j].locked && !buffer.units[i+j].span; ++j)
                word += buffer.units[i+j].value();
            if (j == unit.span && tail(word)==word)
            {
                result.push_back(word);
                i += j-1;
            }
            continue;
        }
        if (unit.arrayInput == ArrayInput::ShortCode && buffer.units.size() > 1)
            result.push_back(unit.value());
        if (i && learnableCharacter(buffer.units[i-1]))
        {
            if (i+1 == buffer.units.size() || !buffer.units[i+1].locked || buffer.units[i-1].locked)
                result.push_back(buffer.units[i-1].value()+unit.value());
        }
        else if (i+1 < buffer.units.size() && !buffer.units[i+1].locked &&
                 learnableCharacter(buffer.units[i+1]))
            result.push_back(unit.value()+buffer.units[i+1].value());
        else if (buffer.units.size()==1) result.push_back(unit.value());
    }
    return result;
}

inline Pairs contextChoices(const Buffer& buffer)
{
    Pairs result;
    if (buffer.learningBlocked) return result;
    // 簡碼沒有完整字碼。只記錄相鄰的字，不把選字鍵當成字碼。
    for (size_t i=1; !buffer.phonetic && i<buffer.units.size(); ++i)
    {
        const auto& left = buffer.units[i-1];
        const auto& right = buffer.units[i];
        if (((left.arrayInput == ArrayInput::ShortCode && left.locked) ||
             (right.arrayInput == ArrayInput::ShortCode && right.locked)) &&
            learnableCharacter(left) && learnableCharacter(right))
            result.emplace_back(left.value(),right.value());
    }
    Text previous;
    for (size_t i=0; i<buffer.units.size();)
    {
        const auto& unit = buffer.units[i];
        if (unit.key.empty() || (!buffer.phonetic && unit.locked && !unit.span))
        {
            previous.clear();
            ++i;
            continue;
        }
        size_t end = i+1;
        if (unit.locked)
        {
            while (end < buffer.units.size() && end-i < 8 && buffer.units[end].locked &&
                   !buffer.units[end].key.empty() && (end-i < unit.span ||
                   (buffer.phonetic ? buffer.units[end].span <= 1 : buffer.units[end].span == 1))) ++end;
        }
        else if (buffer.graph && i>=buffer.graph->skipped)
        {
            const auto& g = *buffer.graph;
            size_t limit = g.layers.size();
            if (limit > g.fixed)
            {
                size_t idx = g.layers.back().best;
                while (limit > g.fixed)
                {
                    const auto& path = g.layers[limit-1].paths[idx];
                    if (path.start == i-g.skipped+g.fixed)
                    {
                        while (end < limit-g.fixed+g.skipped && end < buffer.units.size() && !buffer.units[end].locked) ++end;
                        break;
                    }
                    idx = path.prior;
                    limit = path.start;
                }
            }
        }
        Text word, query;
        for (size_t j=i; j<end; ++j)
        {
            word += buffer.units[j].value();
            query += (j==i ? L"@" : L" ") + buffer.units[j].key;
        }
        if (unit.locked && tail(word)==word && !word.empty())
        {
            result.emplace_back(end-i==1 ? correctionKeys(query) : query,word);
            if (!previous.empty()) result.emplace_back(previous,query+L":"+word);
        }
        previous = word;
        i = end;
    }
    return result;
}

#endif

// 使用者的一次選字。詞庫忙碌時留在記憶體，寫入後才移除。內容、時間和資料夾都是選字當時的值。
// 呼叫端先確認欄位允許學習，所以等候中的紀錄不再檢查。
struct Pending
{
    Words words;
    Pairs pairs;
    std::unique_ptr<NextUse> next; // 有值時，不使用 words 和 pairs。
    Text emoji;                    // 有值時，只計入這個表情符號。
    long long seconds = 0;         // 選用表情符號的時間，從 1970 年起算。
    Text folder;                   // 選字當時的個人資料夾。
    int generation = -1;           // -1 表示選字以前沒有讀到詞庫。第一次讀到時，使用當時的資料世代。
    LimePrivate::Identity database; // 背景執行緒收到紀錄時的資料庫檔案。
    bool hasDatabase = false;       // false 表示還沒有看到資料庫。第一次看到時，使用當時的檔案。
};

enum class Stored
{
    Later, // 詞庫忙碌，或暫時無法開啟或寫入。紀錄留在記憶體。
    Done,
    Old    // 選字以後還原了資料，或刪除了個人詞庫。紀錄屬於以前的詞庫，不再寫入。
};

// 記下紀錄所屬的資料庫檔案。傳回目前的檔案是否另一個。只由背景執行緒呼叫。
inline bool otherDatabase(Pending& job)
{
    LimePrivate::Identity file;
    if (LimePrivate::identify((job.folder.empty() ? LimePrivate::folder() : job.folder) + L"\\lime.db",false,file) !=
        LimePrivate::Found::Plain) return false;
    if (job.hasDatabase) return !(file == job.database);
    job.database = file;
    job.hasDatabase = true;
    return false;
}

// 寫入一筆紀錄。每次寫入都是一個交易，失敗時詞庫不變，所以重試不會重複計算。
inline Stored store(Pending& job)
{
    const LimePrivate::MayWait wait; // 背景執行緒可以等候個人詞庫。
    std::unique_ptr<Model> opened;
    const Text folder = LimePrivate::folder();
    if (job.folder.empty() || !_wcsicmp(job.folder.c_str(),folder.c_str())) opened.reset(new Model);
    else
    {
        bool legacy = false;
        const Text file = profileDatabase(job.folder,legacy);
        if (GetFileAttributesW(file.c_str()) == INVALID_FILE_ATTRIBUTES) return Stored::Old;
        opened.reset(new Model(file));
    }
    auto& model = *opened;
    const auto current = [&] {
        if (!model || !model.beginRead()) return false;
        Model::Read scope{model};
        if (job.generation < 0) job.generation = model.generation();
        return true;
    };
    // 模型開啟時，檔案無法刪除。DIME 換新資料、還原和合併，都保留原來的檔案。
    if (otherDatabase(job))
    {
        // 世代 0 是剛複製的初始詞庫：使用者刪除了原來的詞庫。修復時建立的詞庫有其他世代。
        if (!current()) return Stored::Later;
        if (model.generation() == 0) return Stored::Old;
    }
    // 表情符號的寫入函式不檢查資料世代，所以先檢查。
    if (job.generation < 0 || !job.emoji.empty())
    {
        if (!current()) return Stored::Later;
        if (model.generation() != job.generation) return Stored::Old;
    }
#ifdef DIME_RUST_STORE
    const bool done = !job.emoji.empty() ? model.countEmoji(job.emoji,job.seconds) :
        job.next ? model.learnNext(*job.next,job.generation) : model.learnChoices(job.words,job.pairs,job.generation);
#else
    const bool done = job.emoji.empty() && !job.next && model.learnChoices(job.words,job.pairs,job.generation);
#endif
    if (done) return Stored::Done;
    return current() && model.generation() != job.generation ? Stored::Old : Stored::Later;
}

inline void CALLBACK save(PTP_CALLBACK_INSTANCE instance, void* data);

// 後來的選字可以取代先前的紀錄，所以依照送出的順序寫入。一個背景執行緒寫入所有紀錄。
// 詞庫忙碌時，紀錄留在記憶體，背景執行緒稍後再試，沒有期限。按鍵不等候它。
struct LearningQueue
{
    static constexpr DWORD ShortestPause = 50, LongestPause = 5000; // 兩次嘗試之間的時間，單位是毫秒。
    std::mutex guard; // 保護 jobs、running 和 hurry。
    std::condition_variable wake;
    std::deque<std::unique_ptr<Pending>> jobs;
    bool running = false;          // 背景執行緒正在寫入或等候。
    bool hurry = false;            // 有新的紀錄，或 DIME 即將停用。不再等候，立即再試一次。
    std::atomic<unsigned> open{0}; // 還沒寫完的紀錄，包括正在寫入的一筆。
    std::atomic<bool> stuck{false};// 上次等滿時間後仍未寫完。
    static LearningQueue& get() { static LearningQueue queue; return queue; }

    void add(std::unique_ptr<Pending> job)
    {
        std::lock_guard<std::mutex> lock(guard);
        jobs.push_back(std::move(job));
        ++open;
        start();
    }
    // 呼叫端持有 guard。無法建立背景工作時，紀錄仍在記憶體，下一次選字或停用輸入法時再試。
    void start()
    {
        if (jobs.empty()) return;
        hurry = true;
        wake.notify_all();
        if (running) return;
        HMODULE module = nullptr;
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,reinterpret_cast<LPCWSTR>(&save),&module)) return;
        running = TrySubmitThreadpoolCallback(save,module,nullptr) != FALSE;
        if (!running) FreeLibrary(module);
    }
    // 背景執行緒。先寫入同一類中最早的紀錄。表情符號使用另一個資料表，所以兩類不必互相等候。
    void run()
    {
        DWORD pause = ShortestPause;
        std::unique_lock<std::mutex> lock(guard);
        while (!jobs.empty())
        {
            hurry = false;
            // 新紀錄一到就記下資料庫檔案，不等前面的紀錄寫完。讀取檔案時不持有 guard。
            for (size_t n = 0; n < jobs.size(); ++n)
            {
                Pending* const job = jobs[n].get();
                if (job->hasDatabase) continue;
                lock.unlock();
                try { otherDatabase(*job); }
                catch (...) {} // 記憶體不足時，寫入前再記下。
                lock.lock();
            }
            bool changed = false;
            for (const bool emoji : { false, true })
            {
                const auto first = [&] {
                    return std::find_if(jobs.begin(),jobs.end(),[&](const auto& job) { return job->emoji.empty() != emoji; });
                };
                for (auto item = first(); item != jobs.end(); item = first())
                {
                    Pending* const job = item->get();
                    lock.unlock();
                    Stored result = Stored::Later;
                    try { result = store(*job); }
                    catch (...) {} // 記憶體不足時稍後再試。
                    lock.lock();
                    if (result == Stored::Later) break;
                    // 其他執行緒只在最後加入紀錄，所以 job 仍是同一類的第一筆。
                    jobs.erase(first());
                    --open;
                    changed = true;
                }
            }
            if (jobs.empty()) break;
            pause = changed ? ShortestPause : (std::min)(pause*2,LongestPause);
            wake.wait_for(lock,std::chrono::milliseconds(pause),[&] { return hurry; });
        }
        stuck = false;
        running = false;
    }
    // 應用程式結束時，Windows 會立即停止背景執行緒。停用輸入法以前呼叫，讓最後的選字寫入詞庫。
    // 一般情況下，寫入只需要幾毫秒。詞庫被鎖定時，應用程式只等到期限。
    // 已等滿一次時，失去焦點不再等候。last 表示 DIME 即將停用，每次都等候。
    bool finish(bool last = true, DWORD longest = 250)
    {
        if (!open) return true;
        { std::lock_guard<std::mutex> lock(guard); start(); }
        if (stuck && !last) return false;
        // 送出最後的文字時，可能已經等候詞庫。這段時間也計入。
        const ULONGLONG key = KeyBudget::limit();
        for (const ULONGLONG end = key ? key - longestRead + longest : GetTickCount64() + longest; open; Sleep(1))
            if (GetTickCount64() >= end) { stuck = true; return false; }
        return true;
    }
    // 測試使用：等到所有紀錄寫入。
    bool wait(DWORD longest = 60000)
    {
        for (const ULONGLONG end = GetTickCount64() + longest; open; Sleep(5))
        {
            if (GetTickCount64() >= end) return false;
            std::lock_guard<std::mutex> lock(guard);
            if (!hurry) start();
        }
        return true;
    }
};

inline void CALLBACK save(PTP_CALLBACK_INSTANCE instance, void* data)
{
    FreeLibraryWhenCallbackReturns(instance,static_cast<HMODULE>(data));
    CallbackMayRunLong(instance);
    LearningQueue::get().run();
}

inline void submit(std::unique_ptr<Pending> job)
{
    if (inAppContainer()) return;
    job->folder = LimePrivate::folder();
    if (job->folder.empty()) return; // 沒有個人詞庫。
    LearningQueue::get().add(std::move(job));
}

inline void remember(Words words, Pairs pairs, int generation)
{
    if (words.empty() && pairs.empty()) return;
    std::unique_ptr<Pending> job(new Pending);
    job->pairs = std::move(pairs);
    job->words = std::move(words);
    job->generation = generation;
    submit(std::move(job));
}

#ifdef DIME_RUST_STORE
inline void rememberNext(NextUse use, int generation)
{
    std::unique_ptr<Pending> job(new Pending);
    job->next.reset(new NextUse(std::move(use)));
    job->generation = generation;
    submit(std::move(job));
}

inline void rememberEmoji(Text emoji, long long seconds)
{
    if (emoji.empty()) return;
    std::unique_ptr<Pending> job(new Pending);
    job->emoji = std::move(emoji);
    job->seconds = seconds;
    submit(std::move(job));
}
#endif

#ifdef DIME_RUST_STORE
// 在個人詞庫加入 DIME 和 LIME 共用的資料表。每個程序對同一個詞庫只試一次。
// 失敗時詞庫不變，仍可使用，由下一個啟用 DIME 的程序再試。
struct Upgrade
{
    std::mutex guard;
    std::set<Text> tried;
    int running = 0;
    int result = -1; // 最近一次的結果。0 是失敗，1 是不需要升級，2 是升級完成。
#ifdef DIME_UNIT_TESTING
    bool enabled = false; // 只有升級的測試會啟用。
#else
    static constexpr bool enabled = true;
#endif
    static Upgrade& get() { static Upgrade upgrade; return upgrade; }
};

struct UpgradeJob
{
    HMODULE module = nullptr;
    Text file, seed;
};

inline void CALLBACK upgrade(PTP_CALLBACK_INSTANCE instance, void* data)
{
    const std::unique_ptr<UpgradeJob> job(static_cast<UpgradeJob*>(data));
    FreeLibraryWhenCallbackReturns(instance,job->module);
    CallbackMayRunLong(instance);
    const int result = LimeStore::lime_model_upgrade({job->file.data(),job->file.size()},{job->seed.data(),job->seed.size()});
    auto& state = Upgrade::get();
    std::lock_guard<std::mutex> lock(state.guard);
    state.result = result;
    --state.running;
}

// 啟用輸入法時呼叫。升級在背景執行，按鍵不等候它。
inline void upgradeDatabase()
{
    auto& state = Upgrade::get();
    if (!state.enabled || inAppContainer()) return;
    try
    {
        if (!LimePrivate::ensureDatabase()) return;
        const Text folder = LimePrivate::folder();
        bool legacy = false;
        if (folder.empty()) return;
        std::unique_ptr<UpgradeJob> job(new UpgradeJob);
        job->file = profileDatabase(folder,legacy);
        job->seed = installedDatabase();
        // 還沒有個人詞庫時，DIME 會複製初始詞庫。
        if (legacy || job->seed.empty() || GetFileAttributesW(job->file.c_str()) == INVALID_FILE_ATTRIBUTES) return;
        std::lock_guard<std::mutex> lock(state.guard);
        if (!state.tried.insert(job->file).second) return;
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,reinterpret_cast<LPCWSTR>(&upgrade),&job->module)) return;
        ++state.running;
        if (TrySubmitThreadpoolCallback(upgrade,job.get(),nullptr)) { job.release(); return; }
        --state.running;
        FreeLibrary(job->module);
    }
    catch (...) {}
}
#endif
}
