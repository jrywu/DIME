// CangjieTableTest.cpp - the 倉頡 table cj in lime.db
//
// Each test sets LOCALAPPDATA and ProgramW6432 to its own folder in %TEMP%.
// A C++ core build has no database table. There, 倉頡 needs the Cangjie.cin file of the user.

#include "pch.h"
#include "CppUnitTest.h"
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <thread>

#ifndef DIME_UNIT_TESTING
#define DIME_UNIT_TESTING
#endif
#include "../File.h"
#include "../TableDictionaryEngine.h"
#include "../CompositionProcessorEngine.h"
#include "../ReverseCodeNames.h"
#include "../ReverseConversionProvider.h"
#include <ShlObj.h>
#include "../SmartSelection.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
namespace fs = std::filesystem;

namespace DIMEUnitTests
{
    TEST_CLASS(CangjieTableTest)
    {
        using Text = std::wstring;
        static constexpr IME_MODE cangjie = IME_MODE::IME_MODE_CANGJIE;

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

        static fs::path installer()
        {
            wchar_t directory[MAX_PATH] = {};
            GetEnvironmentVariableW(L"DIME_TEST_INSTALLER_DIR", directory, MAX_PATH);
            return *directory ? fs::path(directory) : fs::path(_CRT_WIDE(__FILE__)).parent_path() / L"..\\..\\installer";
        }

        // The rows are not in code order. The rows of one code have the order of the table. 𩩪 and 𪂇 are outside of Big5.
        static constexpr const char* rows =
            "CREATE TABLE [cj](_id INTEGER PRIMARY KEY AUTOINCREMENT, code text, code3r text, word text, related text, score integer, basescore integer);"
            "CREATE INDEX [cj_idx_code] ON [cj](code);"
            u8"INSERT INTO cj(code,word,score,basescore) VALUES('abc','晶',0,40),('a','日',0,90),('a','曰',0,30),"
            u8"('ab','明',0,80),('aabbb','𩩪',0,1),('aahaf','𪂇',0,2),('mk','天',0,95),('am','旦',0,50),('am','日',0,5);";

        // A temporary profile and an installed seed. The user files of the test process are set aside.
        struct Profile
        {
            fs::path root;
            std::unique_ptr<Environment> local, programs;
            IME_MODE mode = Global::imeMode;
            int selection = CConfig::GetPreselectCandidate();
            BOOL filter = CConfig::GetBig5Filter();
            UINT codes = CConfig::GetMaxCodes();
            fs::path cin, kept;
            explicit Profile(bool real = false)
            {
                static int count = 0;
                root = fs::temp_directory_path() / (L"DimeCangjie-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(++count));
                fs::create_directories(root / L"programs\\DIME");
                fs::create_directories(root / L"local\\DIME");
                if (real) fs::copy_file(installer() / L"lime.db", seed());
                else
                {
                    Connection db(seed(), true);
                    base(db);
                    db.run(rows);
                }
                local = std::make_unique<Environment>(L"LOCALAPPDATA", (root / L"local").wstring());
                programs = std::make_unique<Environment>(L"ProgramW6432", (root / L"programs").wstring());
                wchar_t roaming[MAX_PATH] = {};
                Assert::IsTrue(SHGetSpecialFolderPathW(nullptr, roaming, CSIDL_APPDATA, TRUE) != 0);
                fs::create_directories(fs::path(roaming) / L"DIME");
                cin = fs::path(roaming) / L"DIME\\Cangjie.cin";
                kept = cin.wstring() + L".cangjie-test";
                if (fs::exists(cin)) fs::rename(cin, kept);
                Global::imeMode = cangjie;
                CConfig::SetPreselectCandidate(0);
                CConfig::SetBig5Filter(FALSE);
                CConfig::SetMaxCodes(5); // The default of the settings file.
            }
            ~Profile()
            {
                std::error_code error;
                fs::remove(cin, error);
                if (fs::exists(kept, error)) fs::rename(kept, cin, error);
                fs::remove_all(root, error);
                Global::imeMode = mode;
                CConfig::SetPreselectCandidate(selection);
                CConfig::SetBig5Filter(filter);
                CConfig::SetMaxCodes(codes);
            }
            static void base(Connection& db)
            {
                db.run("CREATE TABLE ngram(context TEXT NOT NULL,word TEXT NOT NULL,basescore REAL,userscore INTEGER NOT NULL DEFAULT 0,"
                    "customorder INTEGER,PRIMARY KEY(context,word)) WITHOUT ROWID;"
                    "CREATE TABLE metadata(key TEXT PRIMARY KEY,value TEXT);INSERT INTO metadata VALUES('model','3');"
                    "INSERT INTO ngram VALUES('','ab',-2.5,0,NULL);PRAGMA user_version=3");
            }
            fs::path seed() const { return root / L"programs\\DIME\\lime.db"; }
            fs::path lime() const { return root / L"local\\DIME\\lime.db"; }
            void userTable(const Text& mappings) const
            {
                std::ofstream file(cin, std::ios::binary);
                const Text content = L"\xfeff%keyname begin\r\na\t日\r\nb\t月\r\n%keyname end\r\n%chardef begin\r\n" + mappings + L"%chardef end\r\n";
                file.write(reinterpret_cast<const char*>(content.data()), content.size() * sizeof(wchar_t));
            }
        };

        static Text list(CDIMEArray<CCandidateListItem>& items, bool codes = true)
        {
            Text result;
            for (UINT i = 0; i < items.Count(); ++i)
            {
                const auto& item = *items.GetAt(i);
                result.append(item._ItemString.Get(), item._ItemString.GetLength());
                if (codes) result += L":" + Text(item._FindKeyCode.Get(), item._FindKeyCode.GetLength()) + L" ";
            }
            return result;
        }

        struct Input
        {
            CCompositionProcessorEngine engine{nullptr};
            Input() { setup(); }
            void setup()
            {
                engine.SetImeMode(cangjie);
                engine.SetupDictionaryFile(cangjie);
                engine.SetupConfiguration(cangjie);
            }
            void keys(const wchar_t* text)
            {
                engine.PurgeVirtualKey();
                for (; *text; ++text) Assert::IsTrue(!!engine.AddVirtualKey(*text));
            }
            // The candidates of a complete code, or of a code with a wildcard.
            Text words(const wchar_t* text)
            {
                keys(text);
                CDIMEArray<CCandidateListItem> items;
                engine.GetCandidateList(&items, FALSE, wcspbrk(text, L"*?") != nullptr);
                return list(items, false);
            }
            // The live list. It shows the keys that are not typed.
            Text live(const wchar_t* text)
            {
                keys(text);
                CDIMEArray<CCandidateListItem> items;
                engine.GetCandidateList(&items, TRUE, FALSE);
                return list(items);
            }
            Text codes(const wchar_t* word)
            {
                CDIMEArray<CCandidateListItem> items;
                engine.GetReverseConversionResults(cangjie, word, &items);
                return list(items);
            }
        };

        static void same(const wchar_t* wanted, const Text& value, const wchar_t* message = nullptr) { Assert::AreEqual(wanted, value.c_str(), message); }

        static std::string bytes(const fs::path& path)
        {
            std::ifstream file(path, std::ios::binary);
            return { std::istreambuf_iterator<char>(file), {} };
        }

    public:
        TEST_METHOD(ReverseLookupShowsTheNamesOfTheKeys)
        {
            wchar_t two[] = L"2⇡", sun[] = L"日", empty[] = L"";
            const std::map<wchar_t, wchar_t*> names = { {L'W', two}, {L'A', sun}, {L'E', empty} };
            same(L"2⇡|日日", ReverseCodeNames({ L"w", L"AA" }, names));
            // A digit without a name shows itself.
            same(L"2⇡0|日", ReverseCodeNames({ L"w0", L"a" }, names));
            // A code with another key without a name is there only if the character has no better code.
            same(L"日", ReverseCodeNames({ L",", L"a", L"e", L"" }, names));
            same(L",|日e", ReverseCodeNames({ L",", L"ae" }, names));
            same(L"", ReverseCodeNames({}, names));
        }

#ifdef DIME_RUST_STORE
        // An added row has a basescore below 0. It never takes the place of another row.
        TEST_METHOD(AddedRowsComeLast)
        {
            Profile profile;
            {
                Connection db(profile.seed());
                db.run(u8"INSERT INTO cj(code,word,score,basescore) VALUES('aa','車',0,-1),('ab','丶',0,-1),('ab','门',0,-1),"
                    u8"(',','天',0,-1),(',','，',0,-1);INSERT INTO ngram VALUES('','丶',-7,0,NULL)");
            }
            Input input;
            same(L"明丶门", input.words(L"ab"));
            same(L"日: 曰: 𩩪:ABBB 𪂇:AHAF 明:B 晶:BC 旦:M 車:A 丶:B 门:B ", input.live(L"a"));
            same(L"日明旦晶曰𪂇𩩪車丶门", input.words(L"a*"));
            CConfig::SetPreselectCandidate(2);
            same(L"明丶门", input.words(L"ab"), L"智慧選字 has all characters of the table");
            // The model has 丶, so 智慧選字 needs a selection for it. 门 is not in the model.
            const auto scores = [&](const wchar_t* code) {
                input.keys(code);
                CDIMEArray<CCandidateListItem> items;
                input.engine.GetCandidateList(&items, FALSE, FALSE);
                Text marks;
                for (const double score : input.engine.CangjieScores(code, items)) marks += std::isinf(score) ? L'-' : L'0';
                return marks;
            };
            same(L"0-0", scores(L"ab"));
            {
                // A count, for example of a phone, does not permit 智慧選字 to use an added row.
                Connection db(profile.lime());
                db.run("UPDATE cj SET score=1000 WHERE basescore<0");
                Assert::IsTrue(db.text("SELECT count(*) FROM cj WHERE score=1000") != L"0");
            }
            same(L"0-0", scores(L"ab"));
            same(L"", scores(L"a"));
            same(L"", scores(L"aa"));
            const auto shown = [&](const wchar_t* word) {
                CDIMEArray<CCandidateListItem> found;
                input.engine.GetReverseConversionResults(cangjie, word, &found);
                auto* result = new CReverseConversionList();
                result->SetResultList(&found, input.engine.GetRadicalMap(cangjie));
                BSTR text = nullptr;
                Assert::AreEqual(S_OK, result->GetString(0, &text));
                const Text names = text;
                SysFreeString(text);
                result->Release();
                return names;
            };
            same(L"一大", shown(L"天"));
            same(L",", shown(L"，"));
        }

        TEST_METHOD(CodesPatternsAndWords)
        {
            Profile profile;
            Input input;
            same(L"日曰", input.words(L"a"));
            same(L"日曰", input.words(L"A"), L"A capital letter is the same key");
            same(L"明", input.words(L"ab"));
            same(L"", input.words(L"zz"));
            // A wildcard list starts with the common characters.
            same(L"日明旦晶曰𪂇𩩪", input.words(L"a*"));
            same(L"𩩪", input.words(L"aa?bb"));
            same(L"天", input.words(L"?k"));
            // A live list starts with the short codes.
            same(L"日: 曰: 𩩪:ABBB 𪂇:AHAF 明:B 晶:BC 旦:M ", input.live(L"a"));
            // A live list with a wildcard starts with the common characters, as the list after Space.
            same(L"明: 旦: 日: ", input.live(L"a?"));
            same(L"日:A 日:AM ", input.codes(L"日"));
            same(L"𪂇:AAHAF ", input.codes(L"𪂇"));
            same(L"", input.codes(L"龘"));
        }

        // An earlier version of DIME, or a restored backup of LIME, has counts for selected characters. The order of the table stays,
        // and the counts stay in the database, because a backup gives them back to LIME.
        TEST_METHOD(StoredSelectionsKeepTheOrder)
        {
            Profile profile;
            {
                Input first;
                same(L"日曰", first.words(L"a"));
            }
            Connection db(profile.lime());
            db.run(u8"UPDATE cj SET score=20 WHERE word IN('曰','𩩪','旦')");
            const Text counts = db.text("SELECT group_concat(code||word||score) FROM (SELECT * FROM cj WHERE score<>0 ORDER BY _id)");
            for (const int selection : { 0, 1, 2 })
            {
                CConfig::SetPreselectCandidate(selection);
                Input input;
                same(L"日曰", input.words(L"a"));
                same(L"日明旦晶曰𪂇𩩪", input.words(L"a*"));
                same(L"日: 曰: 𩩪:ABBB 𪂇:AHAF 明:B 晶:BC 旦:M ", input.live(L"a"));
                same(L"明: 旦: 日: ", input.live(L"a?"));
            }
            Assert::IsTrue(counts.size() > 3);
            same(counts.c_str(), db.text("SELECT group_concat(code||word||score) FROM (SELECT * FROM cj WHERE score<>0 ORDER BY _id)"));
        }

        // A phone, or a restored backup of LIME, can count any row, also an added row. No candidate moves and no candidate goes away.
        TEST_METHOD(CountsOfAPhoneMoveAndHideNothing)
        {
            Profile profile(true);
            const wchar_t* const codes[] = { L"a", L"ab", L"zxab", L"xi", L"za", L"yyyaa", L"hqi", L"okr", L"i", L"a?", L"?k", L"a*b", L"o*r", L"*mk", L"x??a" };
            const auto lists = [&] {
                std::vector<Text> result;
                for (const int selection : { 0, 1, 2 })
                {
                    CConfig::SetPreselectCandidate(selection);
                    Input input;
                    for (const auto code : codes)
                    {
                        result.push_back(input.words(code));
                        result.push_back(input.live(code));
                    }
                    for (const auto word : { L"日", L"、", L"明" }) result.push_back(input.codes(word));
                }
                return result;
            };
            const auto before = lists();
            {
                Connection db(profile.lime());
                Assert::IsTrue(db.text("SELECT count(*) FROM cj WHERE basescore<0") != L"0", L"The table has added rows");
                // Each second row and each added row has a count. The last rows of a code have the largest counts.
                db.run("UPDATE cj SET score=1+_id%1000 WHERE _id%2=0 OR basescore<0");
                Assert::IsTrue(db.text("SELECT count(*) FROM cj WHERE score>0 AND basescore<0") != L"0");
            }
            const auto after = lists();
            Assert::AreEqual(before.size(), after.size());
            size_t filled = 0;
            for (size_t i = 0; i < before.size(); ++i)
            {
                same(before[i].c_str(), after[i], std::to_wstring(i).c_str());
                filled += !before[i].empty();
            }
            Assert::IsTrue(filled > before.size() / 2);
        }

        TEST_METHOD(Big5SettingFiltersTheCandidates)
        {
            Profile profile;
            CConfig::SetBig5Filter(TRUE);
            Input input;
            same(L"日曰", input.words(L"a"));
            same(L"", input.words(L"aabbb"));
            same(L"", input.words(L"aa*"));
            CConfig::SetBig5Filter(FALSE);
            input.setup();
            same(L"𩩪", input.words(L"aabbb"));
        }

        TEST_METHOD(RadicalNamesAreComplete)
        {
            Profile profile;
            Input input;
            Text names;
            for (wchar_t key = L'a'; key <= L'z'; ++key)
            {
                input.keys(Text(1, key).c_str());
                CStringRange reading;
                BOOL wildcard = FALSE;
                input.engine.GetReadingString(&reading, &wildcard);
                names.append(reading.Get(), reading.GetLength());
                delete[] reading.Get();
            }
            same(L"日月金木水火土竹戈十大中一弓人心手口尸廿山女田難卜重", names);
        }

        // An older personal database gets the table in the background. The seed supplies the rows until then.
        TEST_METHOD(OlderDatabaseReadsTheSeedFirst)
        {
            Profile profile;
            {
                Connection old(profile.lime(), true);
                Profile::base(old);
                old.run("UPDATE ngram SET userscore=40");
            }
            Input input;
            same(L"日曰", input.words(L"a"));
            {
                Connection db(profile.lime());
                Assert::AreEqual(L"0", db.text("SELECT count(*) FROM sqlite_master WHERE name='cj'").c_str());
                Assert::AreEqual(L"40", db.text("SELECT userscore FROM ngram").c_str());
                db.run(rows);
                db.run(u8"UPDATE cj SET word='昌' WHERE word='曰'"); // The seed does not have this word.
            }
            input.setup();
            same(L"日昌", input.words(L"a"));
        }

        // A restore can change the rows while the table is open. An old candidate must not get the new text.
        TEST_METHOD(ChangedRowKeepsTheOldCandidate)
        {
            Profile profile;
            Input input;
            input.keys(L"ab");
            CDIMEArray<CCandidateListItem> before;
            input.engine.GetCandidateList(&before, FALSE, FALSE);
            Connection(profile.lime()).run(u8"UPDATE cj SET word='朋' WHERE code='ab'");
            same(L"朋", input.words(L"ab"));
            same(L"明", list(before, false));
        }

        TEST_METHOD(ReverseLookupDoesNotCreateTheDatabase)
        {
            Profile profile;
            Global::imeMode = IME_MODE::IME_MODE_PHONETIC;
            CCompositionProcessorEngine engine(nullptr);
            engine.SetupDictionaryFile(cangjie);
            CDIMEArray<CCandidateListItem> items;
            engine.GetReverseConversionResults(cangjie, L"天", &items);
            same(L"天:MK ", list(items));
            Assert::IsFalse(fs::exists(profile.lime()));
        }

        TEST_METHOD(MissingDatabaseGivesNoCandidates)
        {
            Profile profile;
            fs::remove(profile.seed());
            Input input;
            same(L"", input.words(L"a"));
            same(L"", input.words(L"a*"));
            same(L"", input.live(L"a"));
            same(L"", input.codes(L"日"));
        }

        TEST_METHOD(BusyDatabaseRecovers)
        {
            Profile profile;
            Input input;
            same(L"明", input.words(L"ab"));
            Connection writer(profile.lime());
            writer.run("BEGIN EXCLUSIVE");
            same(L"明", input.words(L"ab"), L"The installed table gives the characters");
            writer.run("ROLLBACK");
            input.setup();
            same(L"明", input.words(L"ab"));
        }

        // DIME writes the learned words in the background. The next code must not be lost.
        TEST_METHOD(LockedDatabaseKeepsTheNextCode)
        {
            Profile profile;
            { Input first; same(L"日曰", first.words(L"a")); }
            Connection writer(profile.lime());
            writer.run(u8"UPDATE cj SET word='昌' WHERE word='曰'"); // The installed table does not have this word.
            Input input;
            for (int length : { 20, 100, 200, 300, 600 })
            {
                Text found, next;
                // On a busy PC a short lock can end after the limit, so the test tries three times.
                for (int round = 0; round < (length <= 100 ? 3 : 1) && found != L"日昌"; ++round)
                {
                    Smart::patience() = Smart::lastPatience() = true;
                    writer.run("BEGIN EXCLUSIVE");
                    std::thread end([&] { Sleep(length); writer.run("ROLLBACK"); });
                    found = input.words(L"a"), next = input.words(L"ab");
                    end.join();
                }
                // After a short lock, the table of the user gives the characters. After a long lock, the installed table does.
                if (length <= 100) same(L"日昌", found);
                else Assert::AreEqual(size_t(2), found.size());
                same(L"明", next);
            }
            Smart::patience() = Smart::lastPatience() = true;
        }

        // An upgrade still fills the table. The installed table is complete.
        TEST_METHOD(UnfinishedTableIsNotUsed)
        {
            Profile profile;
            { Input first; same(L"日曰", first.words(L"a")); }
            Connection writer(profile.lime());
            writer.run(u8"DELETE FROM cj WHERE word='日';INSERT OR REPLACE INTO metadata(key,value) VALUES('unfinished_tables','cj,cj5')");
            {
                Input input;
                same(L"日曰", input.words(L"a"));
            }
            writer.run("DELETE FROM metadata WHERE key='unfinished_tables'");
            Input input;
            same(L"曰", input.words(L"a"));
        }

        // A file of the user in the test profile. The test sets it aside.
        struct File
        {
            fs::path path, kept;
            explicit File(const fs::path& file) : path(file), kept(file.wstring() + L".cangjie-test")
            {
                if (fs::exists(path)) fs::rename(path, kept);
            }
            ~File()
            {
                std::error_code error;
                fs::remove(path, error);
                if (fs::exists(kept, error)) fs::rename(kept, path, error);
            }
        };

        // A table without its own order of the characters gets the order of the model for a wildcard.
        TEST_METHOD(WildcardOrderComesFromTheModel)
        {
            Profile profile(true);
            const File frequencies(profile.cin.parent_path() / L"TCFreq.cin");
            profile.userTable(L"a\t龘\r\nab\t甲乙\r\nac\t國\r\nad\t𠀀\r\nae\t我\r\naf\t的\r\nag\t丙丁\r\n");
            Input input;
            const wchar_t* wanted = L"的我國甲乙丙丁龘𠀀";
            same(wanted, input.words(L"a*"));
            same(L"的我國甲乙丙丁𠀀", input.words(L"a?"));
            // The live list keeps the order of the table.
            same(L"龘", input.live(L"a").substr(0, 1));
            // An earlier DIME copied its own TCFreq.cin into this folder. It is not a file of the user.
            fs::copy_file(installer() / L"TCFreq.cin", frequencies.path);
            same(wanted, input.words(L"a*"));
            Assert::IsNull(input.engine._pTCFreqTableDictionaryFile);
            // A changed file stays in use, and DIME does not change it.
            const Text own = L"\xFEFF%chardef begin\r\n龘\t9\r\n我\t8\r\n%chardef end\r\n";
            std::ofstream(frequencies.path, std::ios::binary).write(reinterpret_cast<const char*>(own.data()), own.size() * sizeof(wchar_t));
            const std::string before = bytes(frequencies.path);
            same(L"龘我甲乙丙丁國𠀀的", input.words(L"a*"));
            Assert::IsTrue(before == bytes(frequencies.path));
            // Without it, the order of the model is back.
            fs::remove(frequencies.path);
            same(wanted, input.words(L"a*"));
        }

        // DIME uses the file of the user only when it can read rows from it.
        TEST_METHOD(OwnFrequencyFileNeedsRows)
        {
            Profile profile(true);
            const File frequencies(profile.cin.parent_path() / L"TCFreq.cin");
            profile.userTable(L"a\t龘\r\nab\t甲乙\r\nac\t國\r\nad\t𠀀\r\nae\t我\r\naf\t的\r\nag\t丙丁\r\n");
            Input input;
            const auto write = [&](const std::string& data) { std::ofstream(frequencies.path, std::ios::binary).write(data.data(), data.size()); };
            const wchar_t* model = L"的我國甲乙丙丁龘𠀀";
            const wchar_t* own = L"龘我甲乙丙丁國𠀀的";
            const std::string rows = u8"%chardef begin\r\n龘\t9\r\n我\t8\r\n%chardef end\r\n";
            const struct { const wchar_t* name; std::string data; const wchar_t* wanted; } cases[] = {
                { L"0 bytes", "", model }, { L"UTF-8", rows, own }, { L"Big5", "%chardef begin\r\n\xA7\xDA\t8\r\n%chardef end\r\n", model },
                { L"UTF-8 with a mark", "\xEF\xBB\xBF" + rows, own }, { L"only a mark", "\xEF\xBB\xBF", model },
                { L"no row", "%gen_inp\r\n%chardef begin\r\n%chardef end\r\n", model } };
            for (const auto& test : cases)
            {
                write(test.data);
                same(test.wanted, input.words(L"a*"), test.name);
                Assert::IsTrue(test.data == bytes(frequencies.path), test.name);
            }
        }

        // Another program holds the installed lime.db. The keys do not wait for it.
        TEST_METHOD(WildcardDoesNotWaitForAHeldDatabase)
        {
            Profile profile(true);
            const File frequencies(profile.cin.parent_path() / L"TCFreq.cin");
            profile.userTable(L"a\t龘\r\nac\t國\r\nae\t我\r\naf\t的\r\n");
            Input input;
            same(L"的我國龘", input.words(L"a*"));
            const fs::path held = profile.root / L"held";
            fs::create_directories(held / L"DIME");
            fs::copy_file(installer() / L"TCFreq.cin", held / L"DIME" / L"TCFreq.cin");
            fs::copy_file(installer() / L"lime.db", held / L"DIME" / L"lime.db");
            const Environment programs(L"ProgramW6432", held.wstring());
            const HANDLE file = CreateFileW((held / L"DIME" / L"lime.db").c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
            Assert::IsTrue(file != INVALID_HANDLE_VALUE);
            const ULONGLONG start = GetTickCount64();
            const Text words = input.words(L"a*");
            const ULONGLONG time = GetTickCount64() - start;
            CloseHandle(file);
            same(L"的我國龘", words);
            Logger::WriteMessage((L"wait: " + std::to_wstring(time) + L" ms\n").c_str());
            Assert::IsTrue(time < 500, (std::to_wstring(time) + L" ms").c_str());
        }

        // Without the installed lime.db, DIME reads the installed TCFreq.cin. The order must be the same.
        TEST_METHOD(WildcardOrderIsTheSameWithoutTheDatabase)
        {
            Profile profile(true);
            const File frequencies(profile.cin.parent_path() / L"TCFreq.cin");
            // Each fifth character of the file, and all characters above U+FFFF. The rarest one is first in the table.
            const std::string data = bytes(installer() / L"TCFreq.cin");
            const Text file(reinterpret_cast<const wchar_t*>(data.data()), data.size() / sizeof(wchar_t));
            Text mappings = L"a\t甲乙\r\na\t\U0002A6A5\r\na\t⾒\r\na\t的\r\n";
            size_t place = 0, large = 0;
            for (size_t tab = file.rfind(L'\t'); tab != Text::npos; tab = file.rfind(L'\t', tab - 1))
            {
                const size_t start = file.rfind(L'\n', tab) + 1;
                large += tab - start == 2;
                if (tab - start == 2 || place++ % 5 == 0) mappings += L"a\t" + file.substr(start, tab - start) + L"\r\n";
            }
            Assert::AreEqual(size_t(63), large);
            profile.userTable(mappings);
            Text wanted;
            {
                Input input;
                wanted = input.words(L"a*");
                Assert::IsNull(input.engine._pTCFreqTableDictionaryFile);
            }
            same(L"的", wanted.substr(0, 1));
            const fs::path without = profile.root / L"without";
            fs::create_directories(without / L"DIME");
            fs::copy_file(installer() / L"TCFreq.cin", without / L"DIME\\TCFreq.cin");
            const Environment programs(L"ProgramW6432", without.wstring());
            Input input;
            Assert::IsTrue(wanted == input.words(L"a*"), L"The two orders are different");
            Assert::IsNotNull(input.engine._pTCFreqTableDictionaryFile);
            Assert::IsFalse(fs::exists(frequencies.path), L"DIME made a copy of the file");
            // Without both files, the order of the table stays.
            fs::remove_all(without);
            Input none;
            same(L"甲乙", none.words(L"a*").substr(0, 2));
        }

        // Facts of the supplied table. See data/README.md of lime-core for its sources.
        TEST_METHOD(InstalledTableHasTheCommonAndExtendedCharacters)
        {
            Profile profile(true);
            Input input;
            const wchar_t* first[][2] = { {L"a", L"日"}, {L"ab", L"明"}, {L"mk", L"天"}, {L"l", L"中"}, {L"k", L"大"}, {L"hqi", L"我"},
                {L"hapi", L"的"}, {L"yrmmr", L"語"}, {L"ymmr", L"言"}, {L"egi", L"法"}, {L"grbg", L"臺"}, {L"amyo", L"是"}, {L"oan", L"們"} };
            for (const auto& row : first) same(row[1], input.words(row[0]).substr(0, 1), row[0]);
            const wchar_t* extended[][2] = { {L"aabbb", L"𩩪"}, {L"aabrs", L"𰖦"}, {L"aadhe", L"𰤮"}, {L"aagtj", L"𰖹"}, {L"aahaf", L"𪂇"} };
            for (const auto& row : extended)
            {
                Assert::IsTrue(input.words(row[0]).find(row[1]) != Text::npos, row[0]);
                Text code = row[0];
                for (auto& ch : code) ch = towupper(ch);
                Assert::IsTrue(input.codes(row[1]).find(L":" + code + L" ") != Text::npos, row[0]);
            }
            // The most common character is the first one in a list of many codes.
            same(L"有", input.words(L"*b").substr(0, 1));
            Assert::IsTrue(input.words(L"*b").substr(0, 20).find(L"明") != Text::npos);
            Connection db(profile.seed());
            same(L"0", db.text("SELECT count(*) FROM cj WHERE coalesce(score,0)<>0"));
            same(L"0", db.text("SELECT count(*) FROM cj WHERE code='' OR length(code)>5 OR code GLOB '*[^a-z]*' AND basescore>=0"));
        }
#else
        TEST_METHOD(CppCoreNeedsTheTableOfTheUser)
        {
            Profile profile;
            Input input;
            Assert::IsNull(CTableDictionaryEngine::CreateCangjieFile());
        }
#endif

        TEST_METHOD(UserTableReplacesTheBuiltInTable)
        {
            Profile profile;
            profile.userTable(L"a\t甲\r\nab\t乙\r\n");
            Input input;
            same(L"甲", input.words(L"a"));
            same(L"甲:a 乙:ab ", input.codes(L"甲") + input.codes(L"乙"));
#ifdef DIME_RUST_STORE
            Assert::IsFalse(fs::exists(profile.lime()));
            // The next setup follows the file.
            fs::remove(profile.cin);
            input.setup();
            same(L"日曰", input.words(L"a"));
            profile.userTable(L"a\t丙\r\n");
            input.setup();
            same(L"丙", input.words(L"a"));
#endif
        }
    };
}
