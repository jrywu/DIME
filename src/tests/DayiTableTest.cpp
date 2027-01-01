// DayiTableTest.cpp - the full Windows Dayi table and the generated three-code shortcuts in lime.db
//
// The reference for the shortcuts is the in-memory list that DIME used before the dayi table.
// The reference for the other lookups is the scan of the source file.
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
#include <set>

#ifndef DIME_UNIT_TESTING
#define DIME_UNIT_TESTING
#endif
#include "../File.h"
#include "../TableDictionaryEngine.h"
#include "../CompositionProcessorEngine.h"
#include <ShlObj.h>
#include "../SmartSelection.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
namespace fs = std::filesystem;

namespace DIMEUnitTests
{
    TEST_CLASS(DayiTableTest)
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
            std::unique_ptr<Environment> roaming_;
            Profile()
            {
                static int count = 0;
                root = fs::temp_directory_path() / (L"DimeDayi-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(++count));
                fs::create_directories(root / L"programs\\DIME");
                fs::create_directories(root / L"local\\DIME");
                fs::create_directories(root / L"roaming\\DIME\\Database");
                {
                    Connection seed(root / L"programs\\DIME\\lime.db", true);
                    seed.run("CREATE TABLE ngram(context TEXT NOT NULL,word TEXT NOT NULL,basescore REAL,userscore INTEGER NOT NULL DEFAULT 0,"
                        "customorder INTEGER,PRIMARY KEY(context,word)) WITHOUT ROWID;"
                        "CREATE TABLE metadata(key TEXT PRIMARY KEY,value TEXT);INSERT INTO metadata VALUES('model','3');"
                        "INSERT INTO ngram VALUES('','ab',-2.5,0,NULL);PRAGMA user_version=3");
                }
                local = std::make_unique<Environment>(L"LOCALAPPDATA", (root / L"local").wstring());
                roaming_ = std::make_unique<Environment>(L"APPDATA", (root / L"roaming").wstring());
                programs = std::make_unique<Environment>(L"ProgramW6432", (root / L"programs").wstring());
            }
            ~Profile()
            {
                std::error_code error;
                fs::remove_all(root, error);
            }
            fs::path lime() const { return root / L"roaming\\DIME\\Database\\lime.db"; }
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
            CTableTextFile file;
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

        static fs::path windowsTable(const Profile& profile)
        {
            wchar_t windows[MAX_PATH] = {};
            ExpandEnvironmentStringsW(L"%SystemDrive%\\Program Files\\Windows NT\\TableTextService\\TableTextServiceDaYi.txt", windows, MAX_PATH);
            if (fs::exists(windows)) return windows;
            return profile.source(L"sample.txt", L"\"1FG.\"=\"詩\"\r\n\"7EO5\"=\"國\"\r\n\"ABDC\"=\"文\"\r\n\"ABEC\"=\"中\"\r\n\"ABFC\"=\"文\"\r\n");
        }

        static std::vector<std::pair<Text, Text>> nativeRows(CFile& file)
        {
            std::vector<std::pair<Text, Text>> rows;
            const Text text(file.LoadedText(), file.GetFileSize() / sizeof(wchar_t));
            for (size_t at = text.find(L"\n\"", text.find(L"[Text]")), end = text.find(L"\n[", at); at < end; at = text.find(L"\n\"", at + 1))
            {
                const size_t split = text.find(L"\"=\"", at), stop = text.find(L'"', split + 3);
                rows.emplace_back(text.substr(at + 2, split - at - 2), text.substr(split + 3, stop - split - 3));
            }
            return rows;
        }

        enum class Find { Exact, Pattern, Word, Phrase };
        static Text find(CTableDictionaryEngine& engine, Find kind, const Text& key)
        {
            CDIMEArray<CCandidateListItem> list;
            CStringRange text;
            text.Set(key.c_str(), key.size());
            engine.SetSearchSection(kind == Find::Phrase ? SEARCH_SECTION::SEARCH_SECTION_PHRASE : SEARCH_SECTION::SEARCH_SECTION_TEXT);
            if (kind == Find::Pattern) engine.CollectWordForWildcard(&text, &list);
            else if (kind == Find::Word) engine.CollectWordFromConvertedString(&text, &list);
            else engine.CollectWord(&text, &list);
            engine.SetSearchSection(SEARCH_SECTION::SEARCH_SECTION_TEXT);
            Text result;
            for (UINT i = 0; i < list.Count(); ++i)
            {
                const auto& item = *list.GetAt(i);
                result += Text(item._ItemString.Get(), item._ItemString.GetLength()) + L":" +
                    Text(item._FindKeyCode.Get(), item._FindKeyCode.GetLength()) + L" ";
            }
            return result;
        }

        static void rewrite(const fs::path& path, const fs::path& content)
        {
            const auto time = fs::last_write_time(path);
            fs::copy_file(content, path, fs::copy_options::overwrite_existing);
            fs::last_write_time(path, time + std::chrono::seconds(10));
        }

    public:
        TEST_METHOD(EveryLookupMatchesTheSourceFile)
        {
            Profile profile;
            const fs::path path = windowsTable(profile);
            Table stored(path), scanned(path);
            Assert::AreEqual(database, stored.engine->PrepareDayiTable(true));
            CMemoryFile lazy(&stored.file, false, database), big5(&scanned.file);
            CTableDictionaryEngine filtered(0x0404, &lazy, DICTIONARY_TYPE::TTS_DICTIONARY), filteredScan(0x0404, &big5, DICTIONARY_TYPE::TTS_DICTIONARY);
            if (!database) filtered.ParseConfig(IME_MODE::IME_MODE_DAYI);
            filtered.ShareDayiTable(*stored.engine);
            filteredScan.ParseConfig(IME_MODE::IME_MODE_DAYI);
            auto check = [&](Find kind, const Text& key) {
                const Text wanted = find(*scanned.engine, kind, key);
                Assert::AreEqual(wanted.c_str(), find(*stored.engine, kind, key).c_str(), key.c_str());
                Assert::AreEqual(find(filteredScan, kind, key).c_str(), find(filtered, kind, key).c_str(), key.c_str());
                return !wanted.empty();
            };
            // The scripts compare every lookup. Sample them here.
            const auto rows = nativeRows(scanned.file);
            Assert::IsTrue(rows.size() > 4);
            const size_t step = rows.size() / 10 + 1;
            for (size_t i = 0; i < rows.size(); i += step)
            {
                const Text& code = rows[i].first;
                Text lower = code;
                for (auto& ch : lower) ch = towlower(ch);
                Assert::IsTrue(check(Find::Exact, lower));
                Assert::IsTrue(check(Find::Pattern, code + L"*"));
                Assert::IsTrue(check(Find::Pattern, lower.substr(0, 1) + L"?" + lower.substr(min(lower.size(), 2))) || code.size() == 1);
                check(Find::Pattern, L"*" + lower.substr(1));
                Assert::IsTrue(check(Find::Word, rows[i].second));
            }
            // Windows treats U+F9BA and U+4E86 as equal.
            for (const wchar_t* word : { L"\xf9ba", L"\x3042", L"\x4e00\x4e01", L"\xd840\xdc00", L"" }) check(Find::Word, word);
            for (const wchar_t* code : { L"zzz", L"", L"[", L"1[*", L"\x1d2c", L"1*?", L"-*" })
            {
                check(Find::Exact, code);
                check(Find::Pattern, code);
            }
            if (database)
            {
                // The lookups did not load the text again.
                Table idle(path);
                Assert::IsNotNull(idle.file.LoadedText());
                Assert::IsTrue(idle.engine->PrepareDayiTable(true));
                Assert::IsNull(idle.file.LoadedText());
                Assert::IsFalse(find(*idle.engine, Find::Exact, L"1fg.").empty());
                Assert::IsNull(idle.file.LoadedText());
                const Text phrases = find(*scanned.engine, Find::Phrase, L"ZZZZ");
                Assert::AreEqual(phrases.c_str(), find(*idle.engine, Find::Phrase, L"ZZZZ").c_str());
                Assert::AreEqual(find(*scanned.engine, Find::Phrase, L"一").c_str(), find(*idle.engine, Find::Phrase, L"一").c_str());
                Assert::IsNotNull(idle.file.LoadedText());
                Assert::IsTrue(idle.file.GetFileSize() < scanned.file.GetFileSize());
                Assert::IsNull(wcsstr(Text(idle.file.LoadedText(), idle.file.GetFileSize() / sizeof(wchar_t)).c_str(), L"[Text]"));
            }
        }

        TEST_METHOD(ShortcutTableUpgradesToTheFullTable)
        {
            Profile profile;
            fs::copy_file(profile.root / L"programs\\DIME\\lime.db", profile.lime());
            {
                // The state after the first version of the dayi table.
                Connection db(profile.lime());
                db.run("CREATE TABLE dayi (_id INTEGER primary key autoincrement,  code text, code3r text, word text, related text, score integer, 'basescore' type integer);"
                    "CREATE INDEX [dayi_idx_code] ON [dayi] ([code]);"
                    "CREATE TABLE im (_id INTEGER PRIMARY KEY AUTOINCREMENT, code text, title text, desc text, keyboard TEXT, disable boolean, selkey TEXT, endkey TEXT, spacestyle TEXT);"
                    "INSERT INTO dayi(code,word,score,basescore) VALUES('1f.','x',5,0);"
                    "INSERT INTO im(code,title,desc) VALUES('dayi','amount','1'),('dayi','version','dime-shortcut-1-490111-0ddbbf174435692e');"
                    "UPDATE ngram SET userscore=40");
                db.text("SELECT 1");
            }
            const auto before = bytes(profile.lime());
            Table table(profile.source(L"one.txt", L"\"1FG.\"=\"x\"\r\n\"1FB.\"=\"詩\"\r\n\"1F.\"=\"x\"\r\n"));
            // Reverse lookup from another input method must not change the table.
            Assert::IsFalse(table.engine->PrepareDayiTable(false));
            Assert::IsTrue(before == bytes(profile.lime()));
            Assert::AreEqual(database, table.engine->PrepareDayiTable(true));
            Assert::AreEqual(L"x:1FG. 詩:1FB. x:1F. ", [&] { Text all; for (auto key : { L"1fg.", L"1fb." }) all += find(*table.engine, Find::Exact, key);
                return all + find(*table.engine, Find::Exact, L"1f.").substr(0, 6); }().c_str());
            Assert::AreEqual(L"x詩", lookup(*table.engine, L"1f.").c_str());
            Assert::AreEqual(L"x:1FG. 詩:1FB. ", find(*table.engine, Find::Pattern, L"1f*").c_str());
            Assert::AreEqual(L"x:1FG. x:1F. ", find(*table.engine, Find::Word, L"x").c_str());
            if (database)
            {
                Connection db(profile.lime());
                Assert::AreEqual(L"1fg.x0,1fb.詩0,1f.x5,1f.詩0", db.text("SELECT group_concat(code||word||score) FROM (SELECT * FROM dayi ORDER BY _id)").c_str());
                Assert::AreEqual(L"3,4", db.text("SELECT (SELECT desc FROM im WHERE title='native')||','||(SELECT desc FROM im WHERE title='amount')").c_str());
                Assert::AreEqual(L"dime-dayi-2-", db.text("SELECT substr(desc,1,12) FROM im WHERE title='version'").c_str());
                Assert::AreEqual(L"40", db.text("SELECT userscore FROM ngram WHERE word='ab'").c_str());
                Assert::AreEqual(L"3", db.text("PRAGMA user_version").c_str());
                Table reverse(profile.root / L"one.txt");
                Assert::IsTrue(reverse.engine->PrepareDayiTable(false));
                // The rows of rule 1 had no two-key code. The next activation builds the table again.
                const char* shortCodes = "SELECT group_concat(code||word||score||coalesce(code3r,'-')) FROM (SELECT * FROM dayi ORDER BY _id)";
                const wchar_t* filled = L"1fg.x01.,1fb.詩01.,1f.x51.,1f.詩0-";
                Assert::AreEqual(filled, db.text(shortCodes).c_str());
                db.run("UPDATE dayi SET code3r=NULL; DROP INDEX dayi_idx_code3r;"
                    "INSERT INTO dayi(code,word,score) VALUES('zxy','\xe6\x88\x91',3);"
                    "UPDATE im SET desc=replace(desc,'dime-dayi-2-','dime-dayi-1-') WHERE title='version'");
                Table next(profile.root / L"one.txt");
                Assert::IsFalse(next.engine->PrepareDayiTable(false));
                Assert::IsTrue(next.engine->PrepareDayiTable(true));
                Assert::AreEqual((Text(filled) + L",zxy我3zy").c_str(), db.text(shortCodes).c_str());
                Assert::AreEqual(L"1", db.text("SELECT count(*) FROM sqlite_master WHERE name='dayi_idx_code3r'").c_str());
                Assert::AreEqual(L"x:1FG. 詩:1FB. ", find(*next.engine, Find::Pattern, L"1f*").c_str());
                Assert::AreEqual(L"x詩", lookup(*next.engine, L"1f.").c_str());
            }
        }

        TEST_METHOD(ChangedAndUnusualSourcesKeepTheSameCandidates)
        {
            Profile profile;
            const auto path = profile.source(L"one.txt", L"\"1FG.\"=\"詩\"\r\n\"1F.\"=\"一\"\r\n");
            const auto next = profile.source(L"two.txt", L"\"1FG.\"=\"計\"\r\n\"1F.\"=\"二\"\r\n");
            Table table(path);
            Assert::AreEqual(database, table.engine->PrepareDayiTable(true));
            Assert::AreEqual(L"一詩", lookup(*table.engine, L"1f.").c_str());
            // The file changes while the input method is active.
            rewrite(path, next);
            Assert::AreEqual(L"二計", lookup(*table.engine, L"1f.").c_str());
            Assert::AreEqual(L"計:1FG. 二:1F. ", find(*table.engine, Find::Pattern, L"1*").c_str());
            Assert::AreEqual(database, table.engine->PrepareDayiTable(true));
            Assert::AreEqual(L"二計", lookup(*table.engine, L"1f.").c_str());
            if (database)
            {
                Assert::IsNull(table.file.LoadedText());
                Assert::AreEqual(L"計二計", Connection(profile.lime()).text("SELECT group_concat(word,'') FROM (SELECT * FROM dayi ORDER BY _id)").c_str());
            }
            // The table cannot keep these codes. The file stays the source.
            int number = 0;
            for (const Text rows : { L"\"1fG.\"=\"詩\"\r\n\"1F.\"=\"一\"\r\n", L"\"1*G.\"=\"詩\"\r\n\"1F.\"=\"一\"\r\n" })
            {
                const auto unusual = profile.source((L"unusual" + std::to_wstring(++number) + L".txt").c_str(), rows);
                Table stored(unusual), scanned(unusual);
                Assert::IsFalse(stored.engine->PrepareDayiTable(true));
                Assert::IsFalse(stored.engine->PrepareDayiTable(true));
                for (const wchar_t* key : { L"1fg.", L"1f.", L"1*" })
                    for (Find kind : { Find::Exact, Find::Pattern })
                        Assert::AreEqual(find(*scanned.engine, kind, key).c_str(), find(*stored.engine, kind, key).c_str());
            }
            // Windows treats U+9F9C and U+F907 as equal. A wildcard list keeps both characters.
            const auto similar = profile.source(L"similar.txt", L"\"1A\"=\"\x9f9c\"\r\n\"1B\"=\"\xf907\"\r\n\"1C\"=\"\x9f9c\"\r\n");
            Table exact(similar), exactScan(similar);
            Assert::AreEqual(database, exact.engine->PrepareDayiTable(true));
            Assert::AreEqual(L"\x9f9c:1A \xf907:1B ", find(*exact.engine, Find::Pattern, L"1*").c_str());
            Assert::AreEqual(L"\x9f9c:1A \xf907:1B ", find(*exactScan.engine, Find::Pattern, L"1*").c_str());
            // A phrase or a long code does not fit in the fixed row.
            const auto phrases = profile.source(L"long.txt", L"\"ABCDE\"=\"大易輸入法\"\r\n\"AB\"=\"𠀀\"\r\n");
            Table stored(phrases), scanned(phrases);
            Assert::AreEqual(database, stored.engine->PrepareDayiTable(true));
            Assert::AreEqual(L"大易輸入法:ABCDE 𠀀:AB ", find(*stored.engine, Find::Pattern, L"a*").c_str());
            Assert::AreEqual(find(*scanned.engine, Find::Word, L"𠀀").c_str(), find(*stored.engine, Find::Word, L"𠀀").c_str());
            Assert::AreEqual(find(*scanned.engine, Find::Word, L"大易輸入法").c_str(), find(*stored.engine, Find::Word, L"大易輸入法").c_str());
        }

        TEST_METHOD(UserCinFileReplacesTheTable)
        {
            Profile profile;
            wchar_t roaming[MAX_PATH] = {};
            Assert::IsTrue(SHGetSpecialFolderPathW(nullptr, roaming, CSIDL_APPDATA, TRUE) != 0);
            const fs::path folder = fs::path(roaming) / L"DIME";
            fs::create_directories(folder);
            // Set the files of this profile aside and put them back at the end.
            struct Aside
            {
                fs::path file, kept;
                explicit Aside(const fs::path& path) : file(path), kept(path.wstring() + L".dayi-test")
                {
                    if (fs::exists(file)) fs::rename(file, kept);
                }
                ~Aside()
                {
                    std::error_code error;
                    fs::remove(file, error);
                    if (fs::exists(kept, error)) fs::rename(kept, file, error);
                }
            } cin(folder / L"Dayi.cin"), table(folder / L"TableTextServiceDaYi.txt");
            struct Mode
            {
                IME_MODE saved = Global::imeMode;
                BOOL filter = CConfig::GetBig5Filter();
                ~Mode() { Global::imeMode = saved; CConfig::SetBig5Filter(filter); }
            } restore;
            CConfig::SetBig5Filter(FALSE);
            // SetupDictionaryFile reads the [Radical] section only if it is in the file.
            {
                std::ofstream file(table.file, std::ios::binary);
                const Text content = L"\xfeff[Radical]\r\n\"1\"=\"言\"\r\n\"F\"=\"土\"\r\n[Text]\r\n\"1FG.\"=\"詩\"\r\n[Phrase]\r\n\"一\"=\"般\"\r\n";
                file.write(reinterpret_cast<const char*>(content.data()), content.size() * sizeof(wchar_t));
            }
            auto reverse = [](IME_MODE active, const wchar_t* word) {
                Global::imeMode = active;
                CCompositionProcessorEngine engine(nullptr);
                engine.SetupDictionaryFile(IME_MODE::IME_MODE_DAYI);
                CDIMEArray<CCandidateListItem> list;
                engine.GetReverseConversionResults(IME_MODE::IME_MODE_DAYI, word, &list);
                return list.Count() ? Text(list.GetAt(0)->_FindKeyCode.Get(), list.GetAt(0)->_FindKeyCode.GetLength()) : Text();
            };
            const auto dayi = IME_MODE::IME_MODE_DAYI, phonetic = IME_MODE::IME_MODE_PHONETIC;
            // Reverse lookup does not create the personal database.
            Assert::AreEqual(L"1FG.", reverse(phonetic, L"詩").c_str());
            Assert::IsFalse(fs::exists(profile.lime()));
            Assert::AreEqual(L"1FG.", reverse(dayi, L"詩").c_str());
            Assert::AreEqual(database, fs::exists(profile.lime()));
            if (database)
            {
                Connection db(profile.lime());
                Assert::AreEqual(L"1f=言|土", db.text("SELECT (SELECT desc FROM im WHERE title='imkeys')||'='||(SELECT desc FROM im WHERE title='imkeynames')").c_str());
                // This change shows which source answers.
                db.run("UPDATE dayi SET code='zz' WHERE _id=1");
            }
            const wchar_t* stored = database ? L"ZZ" : L"1FG.";
            Assert::AreEqual(stored, reverse(dayi, L"詩").c_str());
            Assert::AreEqual(stored, reverse(phonetic, L"詩").c_str());
            if (database)
            {
                // No composition engine is left, so no connection keeps the file open.
                const HANDLE file = CreateFileW(profile.lime().c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
                Assert::IsTrue(file != INVALID_HANDLE_VALUE, L"lime.db is still open");
                CloseHandle(file);
            }
            {
                std::ofstream file(cin.file, std::ios::binary);
                const Text content = L"\xfeff%keyname begin\r\n1\t言\r\n%keyname end\r\n%chardef begin\r\n1fgh\t詩\r\n%chardef end\r\n";
                file.write(reinterpret_cast<const char*>(content.data()), content.size() * sizeof(wchar_t));
            }
            const auto before = database ? bytes(profile.lime()) : std::string();
            Assert::AreEqual(L"1fgh", reverse(dayi, L"詩").c_str());
            Assert::AreEqual(L"1fgh", reverse(phonetic, L"詩").c_str());
            if (database) Assert::IsTrue(before == bytes(profile.lime()), L"Dayi.cin changed a ready table");
            auto keep = [&](const wchar_t* message) {
                const auto now = bytes(profile.lime());
                Assert::AreEqual(L"1fgh", reverse(dayi, L"詩").c_str());
                Assert::IsTrue(now == bytes(profile.lime()), message);
            };
            if (database)
            {
                const char* state = "SELECT group_concat(code||word||score||coalesce(code3r,'-')) FROM (SELECT * FROM dayi ORDER BY _id)";
                const char* version = "SELECT substr(desc,1,12) FROM im WHERE title='version'";
                const Text built = L"1fg.詩01.,1f.詩0-";
                auto run = [&](const char* sql) { Connection(profile.lime()).run(sql); };
                auto read = [&](const char* sql) { return Connection(profile.lime()).text(sql); };
                // An empty table, a missing table, and an older rule number need an import.
                for (const char* change : { "DELETE FROM dayi", "DROP TABLE dayi", "DROP TABLE dayi; DROP TABLE im",
                    "UPDATE im SET desc=replace(desc,'dime-dayi-2-','dime-dayi-1-') WHERE title='version'; UPDATE dayi SET code3r=NULL" })
                {
                    run(change);
                    const auto changed = bytes(profile.lime());
                    // Another active input method does not build the table.
                    Assert::AreEqual(L"1fgh", reverse(phonetic, L"詩").c_str());
                    Assert::IsTrue(changed == bytes(profile.lime()));
                    Assert::AreEqual(L"1fgh", reverse(dayi, L"詩").c_str());
                    Assert::AreEqual(built.c_str(), read(state).c_str());
                    Assert::AreEqual(L"dime-dayi-2-", read(version).c_str());
                }
                // Learned scores and user rows stay after a new rule.
                run("UPDATE dayi SET score=4 WHERE _id=1; INSERT INTO dayi(code,word,score) VALUES('abc','x',2);"
                    "UPDATE im SET desc=replace(desc,'dime-dayi-2-','dime-dayi-1-') WHERE title='version'");
                Assert::AreEqual(L"1fgh", reverse(dayi, L"詩").c_str());
                Assert::AreEqual(L"1fg.詩41.,1f.詩0-,abcx2ac", read(state).c_str());
                // A different source hash or a newer rule number does not matter while Dayi.cin is in use.
                for (const char* other : { "dime-dayi-2-1-00", "dime-dayi-3-1-00" })
                {
                    run((std::string("UPDATE im SET desc='") + other + "' WHERE title='version'").c_str());
                    keep(L"Dayi.cin read the source again");
                }
                // The table of the user stays.
                run("DELETE FROM im WHERE title='version'");
                keep(L"Dayi.cin changed the table of the user");
                // A failed import leaves Dayi.cin in use.
                run("DROP TABLE dayi");
                {
                    Connection writer(profile.lime());
                    writer.run("BEGIN IMMEDIATE");
                    Assert::AreEqual(L"1fgh", reverse(dayi, L"詩").c_str());
                    writer.run("ROLLBACK");
                }
                Assert::AreEqual(L"0", read("SELECT count(*) FROM sqlite_master WHERE name='dayi'").c_str());
                {
                    Aside source(table.file);
                    // The profile folder has no copy, and this Program Files folder has no Windows table.
                    keep(L"A missing source changed the database");
                }
                // A new profile gets the table.
                fs::remove(profile.lime());
                Assert::AreEqual(L"1fgh", reverse(dayi, L"詩").c_str());
                Assert::AreEqual(built.c_str(), read(state).c_str());
                run("UPDATE dayi SET code='zz' WHERE _id=1");
            }
            fs::remove(cin.file);
            const auto last = database ? bytes(profile.lime()) : std::string();
            Assert::AreEqual(stored, reverse(dayi, L"詩").c_str());
            if (database) Assert::IsTrue(last == bytes(profile.lime()), L"The table was imported again");
        }

        // The Windows table must not be in the installer. DIME reads the rows on the PC of the user.
        TEST_METHOD(InstallerDatabaseHasNoDayiRows)
        {
            wchar_t directory[MAX_PATH] = {};
            GetEnvironmentVariableW(L"DIME_TEST_INSTALLER_DIR", directory, MAX_PATH);
            const fs::path installer = *directory ? fs::path(directory) : fs::path(_CRT_WIDE(__FILE__)).parent_path() / L"..\\..\\installer";
            Profile profile;
            const fs::path copy = profile.root / L"installer.db";
            fs::copy_file(installer / L"lime.db", copy);
            Connection db(copy);
            Assert::AreNotEqual(L"0", db.text("SELECT count(*) FROM ngram").c_str());
            if (db.text("SELECT count(*) FROM sqlite_master WHERE name='dayi'") != L"0")
                Assert::AreEqual(L"0", db.text("SELECT count(*) FROM dayi").c_str());
            for (const auto& file : fs::recursive_directory_iterator(installer))
                Assert::IsTrue(_wcsnicmp(file.path().filename().c_str(), L"TableTextService", 16) != 0, file.path().c_str());
        }

        TEST_METHOD(EveryShortcutMatchesTheFormerList)
        {
            Profile profile;
            const fs::path path = windowsTable(profile);
            Table stored(path), scanned(path);
            Assert::AreEqual(database, stored.engine->PrepareDayiTable(true));
            CMemoryFile big5(&stored.file);
            CTableDictionaryEngine filtered(0x0404, &big5, DICTIONARY_TYPE::TTS_DICTIONARY);
            filtered.ParseConfig(IME_MODE::IME_MODE_DAYI);
            filtered.ShareDayiTable(*stored.engine);

            const auto words = reference(scanned.file, scanned.file.GetFileSize());
            Assert::IsTrue(words.size() > 2);
            Assert::AreEqual(L"詩", words.at(L"1F.").c_str());
            Assert::AreEqual(L"國", words.at(L"7E5").c_str());
            size_t index = 0;
            // The table does not repeat a native mapping as a shortcut. The native row is already in the list.
            auto check = [&](const Text& key, const Text& found, const Text& kept) {
                const Text first = found.empty() ? L"字" : found.substr(0, 1), last = found.empty() ? L"字" : found.substr(found.size() - 1);
                // A custom word, a native word, a four-key hint that repeats a shortcut, and another hint.
                const std::vector<std::pair<Text, Text>> rows = {
                    { L"自訂", key }, { index % 2 ? last : L"甲", key }, { L"乙", key }, { first, key + L"X" }, { L"丙", key + L"Y" } };
                Text lower = key;
                for (auto& ch : lower) ch = towlower(ch);
                const Text wanted = expected(rows, 2, key, found);
                const Text table = database ? expected(rows, 2, key, kept) : wanted;
                Assert::AreEqual(table.c_str(), actual(*stored.engine, rows, 2, lower).c_str());
                Assert::AreEqual(table.c_str(), actual(filtered, rows, 2, key).c_str());
                // The scan reads the complete source for each code. Check every eighth code in the unit test.
                if (index++ % 8 == 0) Assert::AreEqual(wanted.c_str(), actual(*scanned.engine, rows, 2, key).c_str());
            };
            const auto rows = nativeRows(scanned.file);
            const std::set<std::pair<Text, Text>> native(rows.begin(), rows.end());
            for (const auto& row : words)
            {
                Text kept;
                for (const wchar_t word : row.second)
                    if (kept.find(word) == Text::npos && !native.count({ row.first, Text(1, word) })) kept += word;
                check(row.first, row.second, kept);
            }
            for (const wchar_t* key : { L"ZZZ", L"1F?", L"***" }) check(key, L"", L"");
            const std::vector<std::pair<Text, Text>> none;
            for (const wchar_t* key : { L"1F", L"1FG.", L"" }) Assert::IsTrue(actual(*stored.engine, none, 0, key).empty());
        }

        TEST_METHOD(ProfileGeneratesOnceAndFollowsTheSource)
        {
            Profile profile;
            const auto first = profile.source(L"one.txt", L"\"1FG.\"=\"詩\"\r\n\"1FB.\"=\"譸\"\r\n\"ABDC\"=\"文\"\r\n\"ABEC\"=\"中\"\r\n");
            const auto second = profile.source(L"two.txt", L"\"1FG.\"=\"計\"\r\n\"ABDC\"=\"中\"\r\n");
            Table old(first);
            Assert::AreEqual(database, old.engine->PrepareDayiTable(true));
            Assert::AreEqual(L"詩", lookup(*old.engine, L"1f.").c_str());
            Assert::AreEqual(L"文中", lookup(*old.engine, L"abc").c_str());
            if (database)
            {
                // A new profile keeps the seed data and gets the LIME table.
                Connection db(profile.lime());
                Assert::AreEqual(L"1f.詩,abc文,abc中", db.text("SELECT group_concat(code||word) FROM (SELECT * FROM dayi WHERE _id>4 ORDER BY _id)").c_str());
                Assert::AreEqual(L"1fg.詩,1fb.譸,abdc文,abec中", db.text("SELECT group_concat(code||word) FROM (SELECT * FROM dayi WHERE _id<=4 ORDER BY _id)").c_str());
                Assert::AreEqual(L"one.txt", db.text("SELECT desc FROM im WHERE code='dayi' AND title='source'").c_str());
                Assert::AreEqual(L"1", db.text("SELECT count(*) FROM sqlite_master WHERE name='dayi_idx_code'").c_str());
                db.run("UPDATE ngram SET userscore=40; INSERT INTO ngram(context,word,customorder) VALUES('','xy',2)");
            }
            const auto before = bytes(profile.lime());
            {
                Table again(first);
                Assert::AreEqual(database, again.engine->PrepareDayiTable(true));
                Assert::AreEqual(L"文中", lookup(*again.engine, L"abc").c_str());
            }
            Assert::IsTrue(before == bytes(profile.lime()), L"The second start changed the database");

            Table changed(second);
            Assert::AreEqual(database, changed.engine->PrepareDayiTable(true));
            Assert::AreEqual(L"計", lookup(*changed.engine, L"1f.").c_str());
            Assert::AreEqual(L"中", lookup(*changed.engine, L"abc").c_str());
            // The open input method still uses the first table. It must not mix the two sources.
            Assert::AreEqual(L"詩", lookup(*old.engine, L"1f.").c_str());
            Assert::AreEqual(L"文中", lookup(*old.engine, L"abc").c_str());
            if (database)
            {
                Connection db(profile.lime());
                Assert::AreEqual(L"4", db.text("SELECT count(*) FROM dayi").c_str());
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
                Assert::IsFalse(table.engine->PrepareDayiTable(true));
                Assert::AreEqual(L"詩", lookup(*table.engine, L"1f.").c_str());
                Assert::IsTrue(before == bytes(legacy));
                Assert::IsFalse(fs::exists(profile.lime()));
                fs::rename(legacy, profile.lime());
                Assert::AreEqual(database, table.engine->PrepareDayiTable(true));
                Assert::AreEqual(L"詩", lookup(*table.engine, L"1f.").c_str());
            }
            {
                // Another process writes. The next activation tries again.
                Profile profile;
                fs::copy_file(profile.root / L"programs\\DIME\\lime.db", profile.lime());
                Connection writer(profile.lime());
                Table table(profile.source(L"one.txt", rows));
                writer.run("BEGIN IMMEDIATE");
                Assert::IsFalse(table.engine->PrepareDayiTable(true));
                Assert::AreEqual(L"文", lookup(*table.engine, L"abc").c_str());
                writer.run("ROLLBACK");
                Assert::AreEqual(database, table.engine->PrepareDayiTable(true));
                writer.run("BEGIN EXCLUSIVE");
                Assert::AreEqual(L"文", lookup(*table.engine, L"abc").c_str());
                Assert::AreEqual(L"文:ABDC ", find(*table.engine, Find::Pattern, L"a*").c_str());
                Assert::AreEqual(L"詩:1FG. ", find(*table.engine, Find::Word, L"詩").c_str());
                writer.run("ROLLBACK");
                Assert::AreEqual(L"文", lookup(*table.engine, L"abc").c_str());
                Assert::AreEqual(database, table.engine->PrepareDayiTable(true));
                if (database) Assert::IsNull(table.file.LoadedText());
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
                Assert::IsFalse(table.engine->PrepareDayiTable(true));
                Assert::AreEqual(L"文", lookup(*table.engine, L"abc").c_str());
                Connection db(profile.lime());
                Assert::AreEqual(L"abcx9", db.text("SELECT group_concat(code||word||score) FROM dayi").c_str());
            }
            {
                // No seed and no personal database.
                Profile profile;
                fs::remove(profile.root / L"programs\\DIME\\lime.db");
                Table table(profile.source(L"one.txt", rows));
                Assert::IsFalse(table.engine->PrepareDayiTable(true));
                Assert::AreEqual(L"詩", lookup(*table.engine, L"1f.").c_str());
            }
        }
    };
}
