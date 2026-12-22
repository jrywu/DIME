// DayiShortcutTableTest.cpp - generated Dayi three-code shortcuts in lime.db
//
// The reference in this file is the in-memory list that DIME used before the dayi table.
// Each test sets LOCALAPPDATA and ProgramW6432 to its own folder in %TEMP%.
// A C++ core build has no database table. It uses the table scan for the same candidates.

#include "pch.h"
#include "CppUnitTest.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>

#ifndef DIME_UNIT_TESTING
#define DIME_UNIT_TESTING
#endif
#include "../File.h"
#include "../TableDictionaryEngine.h"
#include "../SmartSelection.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
namespace fs = std::filesystem;

namespace DIMEUnitTests
{
    TEST_CLASS(DayiShortcutTableTest)
    {
        using Text = std::wstring;
        using Reference = std::map<Text, Text>;
#ifdef DIME_RUST_STORE
        static constexpr bool database = true;
#else
        static constexpr bool database = false;
#endif

        struct Environment
        {
            const wchar_t* name;
            Text saved;
            Environment(const wchar_t* variable, const Text& value) : name(variable)
            {
                wchar_t old[MAX_PATH * 2] = {};
                GetEnvironmentVariableW(variable, old, ARRAYSIZE(old));
                saved = old;
                Assert::IsTrue(SetEnvironmentVariableW(variable, value.c_str()) != 0);
            }
            ~Environment() { SetEnvironmentVariableW(name, saved.empty() ? nullptr : saved.c_str()); }
        };

        struct Connection
        {
            Smart::Sql api;
            sqlite3* db = nullptr;
            Connection(const fs::path& file, bool create = false)
            {
                Assert::IsTrue(api.available());
                Assert::AreEqual(SQLITE_OK, api.open_v2(file.u8string().c_str(), &db,
                    SQLITE_OPEN_READWRITE | (create ? SQLITE_OPEN_CREATE : 0), nullptr));
            }
            ~Connection() { api.close(db); }
            void run(const char* sql) { Assert::AreEqual(SQLITE_OK, api.exec(db, sql, nullptr, nullptr, nullptr)); }
            Text text(const char* sql)
            {
                sqlite3_stmt* stmt = nullptr;
                Assert::AreEqual(SQLITE_OK, api.prepare_v2(db, sql, -1, &stmt, nullptr));
                Text value;
                if (api.step(stmt) == SQLITE_ROW)
                    if (auto data = static_cast<const wchar_t*>(api.column_text16(stmt, 0))) value = data;
                api.finalize(stmt);
                return value;
            }
        };

        // A temporary profile, an installed seed, and one Dayi source table.
        struct Profile
        {
            fs::path root;
            std::unique_ptr<Environment> local, programs;
            Profile()
            {
                static int count = 0;
                root = fs::temp_directory_path() / (L"DimeDayi-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(++count));
                fs::create_directories(root / L"programs\\DIME");
                fs::create_directories(root / L"local\\DIME");
                {
                    Connection seed(root / L"programs\\DIME\\lime.db", true);
                    seed.run("CREATE TABLE ngram(context TEXT NOT NULL,word TEXT NOT NULL,basescore REAL,userscore INTEGER NOT NULL DEFAULT 0,"
                        "customorder INTEGER,PRIMARY KEY(context,word)) WITHOUT ROWID;"
                        "CREATE TABLE metadata(key TEXT PRIMARY KEY,value TEXT);INSERT INTO metadata VALUES('model','3');"
                        "INSERT INTO ngram VALUES('','ab',-2.5,0,NULL);PRAGMA user_version=3");
                }
                local = std::make_unique<Environment>(L"LOCALAPPDATA", (root / L"local").wstring());
                programs = std::make_unique<Environment>(L"ProgramW6432", (root / L"programs").wstring());
            }
            ~Profile()
            {
                std::error_code error;
                fs::remove_all(root, error);
            }
            fs::path lime() const { return root / L"local\\DIME\\lime.db"; }
            fs::path source(const wchar_t* name, const Text& rows) const
            {
                const fs::path path = root / name;
                std::ofstream file(path, std::ios::binary);
                const Text content = L"\xfeff[Text]\r\n" + rows + L"[Phrase]\r\n\"ZZZZ\"=\"字\"\r\n";
                file.write(reinterpret_cast<const char*>(content.data()), content.size() * sizeof(wchar_t));
                return path;
            }
        };

        struct Table
        {
            CFile file;
            std::unique_ptr<CTableDictionaryEngine> engine;
            explicit Table(const fs::path& path)
            {
                Assert::IsTrue(!!file.CreateFile(path.c_str(), GENERIC_READ, OPEN_EXISTING, FILE_SHARE_READ));
                engine = std::make_unique<CTableDictionaryEngine>(0x0404, &file, DICTIONARY_TYPE::TTS_DICTIONARY);
                engine->ParseConfig(IME_MODE::IME_MODE_DAYI);
            }
        };

        static std::string bytes(const fs::path& path)
        {
            std::ifstream file(path, std::ios::binary);
            return { std::istreambuf_iterator<char>(file), {} };
        }

        // The former BuildDayiShortcuts, grouped by code.
        static Reference reference(const CFile& loaded, size_t size)
        {
            Reference result;
            const Text text(loaded.LoadedText(), size / sizeof(wchar_t));
            bool inside = false;
            for (size_t at = 0; at < text.size();)
            {
                size_t end = text.find(L'\n', at);
                if (end == Text::npos) end = text.size();
                Text line = text.substr(at, end - at);
                at = end + 1;
                if (!line.empty() && line.back() == L'\r') line.pop_back();
                if (!line.empty() && line[0] == L'[')
                {
                    if (inside) break;
                    inside = _wcsicmp(line.c_str(), L"[Text]") == 0;
                }
                else if (inside && line.size() == 10 && line[0] == L'"' && line.compare(5, 3, L"\"=\"") == 0 &&
                    line[9] == L'"' && CMemoryFile::IsOriginalBig5Han(line[8], true))
                    result[Text{ line[1], line[2], line[4] }] += line[8];
            }
            return result;
        }

        // Items hold pointers. Keep the input text in the caller.
        static void fill(CDIMEArray<CCandidateListItem>& list, const std::vector<std::pair<Text, Text>>& rows)
        {
            for (const auto& row : rows)
            {
                auto* item = list.Append();
                item->_ItemString.Set(row.first.c_str(), row.first.size());
                item->_FindKeyCode.Set(row.second.c_str(), row.second.size());
            }
        }

        // The former AppendDayiShortcuts, on plain values.
        static Text expected(std::vector<std::pair<Text, Text>> rows, size_t firstMain, const Text& key, const Text& words)
        {
            if (!words.empty())
            {
                for (const wchar_t word : words)
                {
                    const auto same = std::find_if(rows.begin(), rows.end(), [&](const auto& row) { return row.first == Text(1, word); });
                    if (same != rows.end())
                    {
                        if (size_t(same - rows.begin()) < firstMain || same->second.size() <= 3) continue;
                        rows.erase(same);
                    }
                    rows.emplace_back(Text(1, word), key);
                }
                std::stable_partition(rows.begin() + firstMain, rows.end(), [](const auto& row) { return row.second.size() == 3; });
            }
            Text result;
            for (const auto& row : rows) result += row.first + L":" + row.second + L" ";
            return result;
        }

        static Text actual(CTableDictionaryEngine& engine, const std::vector<std::pair<Text, Text>>& rows, UINT firstMain, const Text& key)
        {
            CDIMEArray<CCandidateListItem> list;
            fill(list, rows);
            CStringRange code;
            engine.AppendDayiShortcuts(code.Set(key.c_str(), key.size()), &list, firstMain);
            Text result;
            for (UINT i = 0; i < list.Count(); ++i)
            {
                const auto& item = *list.GetAt(i);
                result += Text(item._ItemString.Get(), item._ItemString.GetLength()) + L":" +
                    Text(item._FindKeyCode.Get(), item._FindKeyCode.GetLength()) + L" ";
            }
            return result;
        }

        static Text lookup(CTableDictionaryEngine& engine, const wchar_t* key)
        {
            CDIMEArray<CStringRange> words;
            CStringRange code;
            engine.CollectWord(&code.Set(key, wcslen(key)), &words);
            Text result;
            for (UINT i = 0; i < words.Count(); ++i) result.append(words.GetAt(i)->Get(), words.GetAt(i)->GetLength());
            return result;
        }

    public:
        TEST_METHOD(EveryShortcutMatchesTheFormerList)
        {
            Profile profile;
            wchar_t windows[MAX_PATH] = {};
            ExpandEnvironmentStringsW(L"%SystemDrive%\\Program Files\\Windows NT\\TableTextService\\TableTextServiceDaYi.txt", windows, MAX_PATH);
            fs::path path = windows;
            if (!fs::exists(path))
                path = profile.source(L"sample.txt", L"\"1FG.\"=\"詩\"\r\n\"7EO5\"=\"國\"\r\n\"ABDC\"=\"文\"\r\n\"ABEC\"=\"中\"\r\n\"ABFC\"=\"文\"\r\n");
            Table stored(path), scanned(path);
            Assert::AreEqual(database, stored.engine->PrepareDayiShortcuts());
            CMemoryFile big5(&stored.file);
            CTableDictionaryEngine filtered(0x0404, &big5, DICTIONARY_TYPE::TTS_DICTIONARY);
            filtered.ParseConfig(IME_MODE::IME_MODE_DAYI);
            filtered.ShareDayiShortcuts(*stored.engine);

            const auto words = reference(stored.file, stored.file.GetFileSize());
            Assert::IsTrue(words.size() > 2);
            Assert::AreEqual(L"詩", words.at(L"1F.").c_str());
            Assert::AreEqual(L"國", words.at(L"7E5").c_str());
            size_t index = 0;
            auto check = [&](const Text& key, const Text& found) {
                const Text first = found.empty() ? L"字" : found.substr(0, 1), last = found.empty() ? L"字" : found.substr(found.size() - 1);
                // A custom word, a native word, a four-key hint that repeats a shortcut, and another hint.
                const std::vector<std::pair<Text, Text>> rows = {
                    { L"自訂", key }, { index % 2 ? last : L"甲", key }, { L"乙", key }, { first, key + L"X" }, { L"丙", key + L"Y" } };
                Text lower = key;
                for (auto& ch : lower) ch = towlower(ch);
                const Text wanted = expected(rows, 2, key, found);
                Assert::AreEqual(wanted.c_str(), actual(*stored.engine, rows, 2, lower).c_str());
                Assert::AreEqual(wanted.c_str(), actual(filtered, rows, 2, key).c_str());
                // The scan reads the complete source for each code. Check every eighth code in the unit test.
                if (index++ % 8 == 0) Assert::AreEqual(wanted.c_str(), actual(*scanned.engine, rows, 2, key).c_str());
            };
            for (const auto& row : words) check(row.first, row.second);
            for (const wchar_t* key : { L"ZZZ", L"1F?", L"***" }) check(key, L"");
            const std::vector<std::pair<Text, Text>> none;
            for (const wchar_t* key : { L"1F", L"1FG.", L"" }) Assert::IsTrue(actual(*stored.engine, none, 0, key).empty());
        }

        TEST_METHOD(ProfileGeneratesOnceAndFollowsTheSource)
        {
            Profile profile;
            const auto first = profile.source(L"one.txt", L"\"1FG.\"=\"詩\"\r\n\"1FB.\"=\"譸\"\r\n\"ABDC\"=\"文\"\r\n\"ABEC\"=\"中\"\r\n");
            const auto second = profile.source(L"two.txt", L"\"1FG.\"=\"計\"\r\n\"ABDC\"=\"中\"\r\n");
            Table old(first);
            Assert::AreEqual(database, old.engine->PrepareDayiShortcuts());
            Assert::AreEqual(L"詩", lookup(*old.engine, L"1f.").c_str());
            Assert::AreEqual(L"文中", lookup(*old.engine, L"abc").c_str());
            if (database)
            {
                // A new profile keeps the seed data and gets the LIME table.
                Connection db(profile.lime());
                Assert::AreEqual(L"1f.詩,abc文,abc中", db.text("SELECT group_concat(code||word) FROM (SELECT * FROM dayi ORDER BY _id)").c_str());
                Assert::AreEqual(L"one.txt", db.text("SELECT desc FROM im WHERE code='dayi' AND title='source'").c_str());
                Assert::AreEqual(L"1", db.text("SELECT count(*) FROM sqlite_master WHERE name='dayi_idx_code'").c_str());
                db.run("UPDATE ngram SET userscore=40; INSERT INTO ngram(context,word,customorder) VALUES('','xy',2)");
            }
            const auto before = bytes(profile.lime());
            {
                Table again(first);
                Assert::AreEqual(database, again.engine->PrepareDayiShortcuts());
                Assert::AreEqual(L"文中", lookup(*again.engine, L"abc").c_str());
            }
            Assert::IsTrue(before == bytes(profile.lime()), L"The second start changed the database");

            Table changed(second);
            Assert::AreEqual(database, changed.engine->PrepareDayiShortcuts());
            Assert::AreEqual(L"計", lookup(*changed.engine, L"1f.").c_str());
            Assert::AreEqual(L"中", lookup(*changed.engine, L"abc").c_str());
            // The open input method still uses the first table. It must not mix the two sources.
            Assert::AreEqual(L"詩", lookup(*old.engine, L"1f.").c_str());
            Assert::AreEqual(L"文中", lookup(*old.engine, L"abc").c_str());
            if (database)
            {
                Connection db(profile.lime());
                Assert::AreEqual(L"2", db.text("SELECT count(*) FROM dayi").c_str());
                Assert::AreEqual(L"ab40,xy0", db.text("SELECT group_concat(word||userscore) FROM (SELECT * FROM ngram ORDER BY word)").c_str());
                Assert::AreEqual(L"2", db.text("SELECT customorder FROM ngram WHERE word='xy'").c_str());
            }
        }

        TEST_METHOD(UnavailableDatabaseKeepsTheCandidates)
        {
            const Text rows = L"\"1FG.\"=\"詩\"\r\n\"ABDC\"=\"文\"\r\n";
            {
                // Phrase.db stays free for the pending rename.
                Profile profile;
                const auto legacy = profile.root / L"local\\DIME\\Phrase.db";
                fs::copy_file(profile.root / L"programs\\DIME\\lime.db", legacy);
                const auto before = bytes(legacy);
                Table table(profile.source(L"one.txt", rows));
                Assert::IsFalse(table.engine->PrepareDayiShortcuts());
                Assert::AreEqual(L"詩", lookup(*table.engine, L"1f.").c_str());
                Assert::IsTrue(before == bytes(legacy));
                Assert::IsFalse(fs::exists(profile.lime()));
                fs::rename(legacy, profile.lime());
                Assert::AreEqual(database, table.engine->PrepareDayiShortcuts());
                Assert::AreEqual(L"詩", lookup(*table.engine, L"1f.").c_str());
            }
            {
                // Another process writes. The next activation tries again.
                Profile profile;
                fs::copy_file(profile.root / L"programs\\DIME\\lime.db", profile.lime());
                Connection writer(profile.lime());
                Table table(profile.source(L"one.txt", rows));
                writer.run("BEGIN IMMEDIATE");
                Assert::IsFalse(table.engine->PrepareDayiShortcuts());
                Assert::AreEqual(L"文", lookup(*table.engine, L"abc").c_str());
                writer.run("ROLLBACK");
                Assert::AreEqual(database, table.engine->PrepareDayiShortcuts());
                writer.run("BEGIN EXCLUSIVE");
                Assert::AreEqual(L"文", lookup(*table.engine, L"abc").c_str());
                writer.run("ROLLBACK");
                Assert::AreEqual(L"文", lookup(*table.engine, L"abc").c_str());
            }
            {
                // A complete Dayi table from LIME belongs to the user.
                Profile profile;
                fs::copy_file(profile.root / L"programs\\DIME\\lime.db", profile.lime());
                {
                    Connection db(profile.lime());
                    db.run("CREATE TABLE dayi (_id INTEGER primary key autoincrement,  code text, code3r text, word text, related text, score integer, 'basescore' type integer);"
                        "INSERT INTO dayi(code,word,score) VALUES('abc','x',9)");
                }
                Table table(profile.source(L"one.txt", rows));
                Assert::IsFalse(table.engine->PrepareDayiShortcuts());
                Assert::AreEqual(L"文", lookup(*table.engine, L"abc").c_str());
                Connection db(profile.lime());
                Assert::AreEqual(L"abcx9", db.text("SELECT group_concat(code||word||score) FROM dayi").c_str());
            }
            {
                // No seed and no personal database.
                Profile profile;
                fs::remove(profile.root / L"programs\\DIME\\lime.db");
                Table table(profile.source(L"one.txt", rows));
                Assert::IsFalse(table.engine->PrepareDayiShortcuts());
                Assert::AreEqual(L"詩", lookup(*table.engine, L"1f.").c_str());
            }
        }
    };
}
