// InputTableTest.cpp - the supplied tables of 行列 and 注音 in lime.db, and the .cin files as the fallback
//
// Each test sets LOCALAPPDATA and ProgramW6432 to its own folder in %TEMP%. The files of the test user are set aside.
// scripts/compare_table_lists.py compares all codes. These tests check which source DIME reads.
// A C++ core build has no database tables, so it always reads the .cin files.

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
    TEST_CLASS(InputTableTest)
    {
        using Text = std::wstring;
        static constexpr IME_MODE array = IME_MODE::IME_MODE_ARRAY, phonetic = IME_MODE::IME_MODE_PHONETIC;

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
            explicit Connection(const fs::path& file)
            {
                Assert::IsTrue(api.available());
                Assert::AreEqual(SQLITE_OK, api.open_v2(file.u8string().c_str(), &db, SQLITE_OPEN_READWRITE, nullptr));
            }
            ~Connection() { api.close(db); }
            void run(const char* sql) { Assert::AreEqual(SQLITE_OK, api.exec(db, sql, nullptr, nullptr, nullptr), Text(sql, sql + strlen(sql)).c_str()); }
        };

        static fs::path installer()
        {
            wchar_t directory[MAX_PATH] = {};
            GetEnvironmentVariableW(L"DIME_TEST_INSTALLER_DIR", directory, MAX_PATH);
            return *directory ? fs::path(directory) : fs::path(_CRT_WIDE(__FILE__)).parent_path() / L"..\\..\\installer";
        }

        static std::string bytes(const fs::path& path)
        {
            std::ifstream file(path, std::ios::binary);
            return { std::istreambuf_iterator<char>(file), {} };
        }

        static const std::vector<Text>& names()
        {
            static const std::vector<Text> list = { L"Array.cin", L"Array40.cin", L"Array-Ext-B.cin", L"Array-Ext-CD.cin", L"Array-Ext-EF.cin",
                L"Array-Phrase.cin", L"Array-shortcode.cin", L"Array-special.cin" };
            return list;
        }

        // The sources of the tables: the database of the user, the installed database, and the installed files
        struct Profile
        {
            fs::path root, folder;
            Text kept; // The end of the name of each file of the user that this profile set aside
            std::unique_ptr<Environment> local, programs, programs32;
            std::unique_ptr<Environment> roaming_;
            IME_MODE mode = Global::imeMode;
            ARRAY_SCOPE scope = CConfig::GetArrayScope();
            int charset = CConfig::GetCharsetScope(), selection = CConfig::GetPreselectCandidate();
            BOOL punctuation = CConfig::GetPhoneticPunctuation();
            UINT codes = CConfig::GetMaxCodes();
            Profile(bool personal, bool installed, bool files)
            {
                static int count = 0;
                root = fs::temp_directory_path() / (L"DimeTables-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(++count));
                kept = L".table-test-" + std::to_wstring(count);
                fs::create_directories(root / L"programs\\DIME\\Tables");
                fs::create_directories(root / L"local\\DIME");
                fs::create_directories(root / L"roaming\\DIME\\Database");
                // Without Phrase.cin, DIME gets the phrases from this table of Windows. Without both files, it does not load the extra tables.
                fs::create_directories(root / L"programs\\Windows NT\\TableTextService");
                windows(L"\"fjz\"=\"契\"\r\n");
                if (personal) copy(installer() / L"lime.db", lime());
                if (installed) copy(installer() / L"lime.db", seed());
#ifdef DIME_RUST_STORE
                // It gives the order of * and ? when there is no installed database.
                copy(installer() / L"TCFreq.cin", root / L"programs\\DIME\\TCFreq.cin");
#endif
                if (files)
                {
                    for (const auto& name : names()) copy(installer() / name, root / L"programs\\DIME\\Tables" / name);
                    for (const Text name : { L"bpmf-ext.cin", L"bpmf-punctuations.cin" }) copy(installer() / name, root / L"programs\\DIME" / name);
                }
                local = std::make_unique<Environment>(L"LOCALAPPDATA", (root / L"local").wstring());
                roaming_ = std::make_unique<Environment>(L"APPDATA", (root / L"roaming").wstring());
                programs = std::make_unique<Environment>(L"ProgramW6432", (root / L"programs").wstring());
                programs32 = std::make_unique<Environment>(L"ProgramFiles", (root / L"programs").wstring());
                wchar_t roaming[MAX_PATH] = {};
                Assert::IsTrue(SHGetSpecialFolderPathW(nullptr, roaming, CSIDL_APPDATA, TRUE) != 0);
                folder = fs::path(roaming) / L"DIME";
                fs::create_directories(folder);
                for (const auto& path : all()) fs::rename(path, path.wstring() + kept);
                CConfig::SetPhoneticPunctuation(TRUE);
                CConfig::SetPreselectCandidate(0);
            }
            ~Profile()
            {
                std::error_code error;
                for (const auto& path : all()) fs::remove(path, error);
                std::vector<fs::path> paths;
                for (const auto& entry : fs::directory_iterator(folder))
                    if (entry.path().extension() == kept) paths.push_back(entry.path());
                for (const auto& path : paths) fs::rename(path, path.parent_path() / path.stem(), error);
                fs::remove_all(root, error);
                Global::imeMode = mode;
                CConfig::SetArrayScope(scope);
                CConfig::SetCharsetScope(charset);
                CConfig::SetPreselectCandidate(selection);
                CConfig::SetPhoneticPunctuation(punctuation);
                CConfig::SetMaxCodes(codes);
            }
            static void copy(const fs::path& from, const fs::path& to)
            {
                fs::copy_file(from, to);
                fs::permissions(to, fs::perms::owner_write, fs::perm_options::add);
            }
            // The table files in the folder of the user
            std::vector<fs::path> own() const
            {
                std::vector<fs::path> paths;
                for (const auto& entry : fs::directory_iterator(folder))
                {
                    const Text name = entry.path().filename().wstring();
                    if (entry.path().extension() == L".cin" && (name.rfind(L"Array", 0) == 0 || name.rfind(L"ARRAY-", 0) == 0 ||
                        name.rfind(L"Phone", 0) == 0 || name.rfind(L"PHONETIC-", 0) == 0)) paths.push_back(entry.path());
                }
                return paths;
            }
            // Also the copies of the 行列 table of Windows. DIME reads the copy before the table of Windows, and an earlier test
            // can make a copy of the real table.
            std::vector<fs::path> all() const
            {
                std::vector<fs::path> paths = own();
                for (const auto& entry : fs::directory_iterator(folder))
                    if (entry.path().extension() == L".txt" && entry.path().filename().wstring().rfind(L"TableTextServiceArray", 0) == 0)
                        paths.push_back(entry.path());
                return paths;
            }
            // The 行列 table of Windows
            void windows(const Text& mappings) const
            {
                const Text table = L"\xFEFF[Radical]\r\n\"a\"=\"Ａ\"\r\n[Text]\r\n" + mappings;
                std::ofstream(root / L"programs\\Windows NT\\TableTextService\\TableTextServiceArray.txt", std::ios::binary)
                    .write(reinterpret_cast<const char*>(table.data()), table.size() * sizeof(wchar_t));
            }
            fs::path lime() const { return root / L"roaming\\DIME\\Database\\lime.db"; }
            fs::path seed() const { return root / L"programs\\DIME\\lime.db"; }
            void write(const Text& name, const Text& mappings) const
            {
                std::ofstream file(folder / name, std::ios::binary);
                const Text content = L"\xfeff%keyname begin\r\na\t甲鍵\r\nb\t乙鍵\r\n%keyname end\r\n%chardef begin\r\n" + mappings + L"%chardef end\r\n";
                file.write(reinterpret_cast<const char*>(content.data()), content.size() * sizeof(wchar_t));
            }
            void damage(const fs::path& path) const { std::ofstream(path, std::ios::binary) << std::string(100000, 'x'); }
        };

        struct Input
        {
            CCompositionProcessorEngine engine{nullptr};
            IME_MODE mode;
            explicit Input(IME_MODE m, ARRAY_SCOPE scope = ARRAY_SCOPE::ARRAY30_UNICODE_EXT_A_TO_J, int charset = 2) : mode(m)
            {
                Global::imeMode = mode;
                CConfig::SetIMEMode(mode);
                CConfig::SetArrayScope(scope);
                CConfig::SetCharsetScope(charset);
                CConfig::SetMaxCodes(mode == array ? 5 : 4);
                setup();
            }
            void setup()
            {
                engine.SetImeMode(mode);
                engine.SetupDictionaryFile(mode);
                engine.SetupKeystroke(mode); // This adds the punctuation keys of 注音.
            }
            Text words(const Text& code, bool phrases = false, bool live = false)
            {
                engine.PurgeVirtualKey();
                for (const WCHAR key : code) Assert::IsTrue(!!engine.AddVirtualKey(key));
                CDIMEArray<CCandidateListItem> items;
                engine.GetCandidateList(&items, live, wcspbrk(code.c_str(), L"*?") != nullptr, phrases);
                return list(items);
            }
            Text codes(const wchar_t* word)
            {
                CDIMEArray<CCandidateListItem> items;
                engine.GetReverseConversionResults(mode, word, &items);
                return list(items);
            }
            static Text list(CDIMEArray<CCandidateListItem>& items)
            {
                Text result;
                for (UINT i = 0; i < items.Count(); ++i)
                {
                    const auto& item = *items.GetAt(i);
                    result.append(item._ItemString.Get(), item._ItemString.GetLength());
                    result += L":" + Text(item._FindKeyCode.Get(), item._FindKeyCode.GetLength()) + L" ";
                }
                return result;
            }
        };

        // Lists from each of the ten tables. Each part must have candidates.
        static std::map<Text, Text> lists()
        {
            std::map<Text, Text> result;
            {
                Input input(array);
                for (const wchar_t* code : { L"a", L"aj", L",,ami", L"aa", L"w1", L"hg0", L"aa*", L"a?c" }) result[Text(L"行列 ") + code] = input.words(code);
                result[L"簡碼"] = input.words(L"/", false, true);
                result[L"詞"] = input.words(L",,jk", true);
                result[L"行列 反查"] = input.codes(L"一");
                result[L"行列 相容漢字反查"] = input.codes(L"\xF9BA"); // 了
                CStringRange word, codes;
                Assert::IsTrue(!!input.engine.GetArraySpeicalCodeFromConvertedText(&word.Set(L"痕", 1), &codes), L"特別碼");
                result[L"特別碼"] = Text(codes.Get(), codes.GetLength());
                delete[] codes.Get();
            }
            { Input input(array, ARRAY_SCOPE::ARRAY30_BIG5); result[L"行列 Big5"] = input.words(L"aa*"); }
            { Input input(array, ARRAY_SCOPE::ARRAY40_BIG5); result[L"行列40"] = input.words(L"a", false, true); }
            for (int charset = 0; charset < 3; ++charset)
            {
                Input input(phonetic, ARRAY_SCOPE::ARRAY30_UNICODE_EXT_A_TO_J, charset);
                for (const wchar_t* code : { L"su3", L"u", L"a" }) result[L"注音 " + std::to_wstring(charset) + code] = input.words(code);
                result[L"注音 反查 " + std::to_wstring(charset)] = input.codes(L"好");
                result[L"標點 " + std::to_wstring(charset)] = input.words(L"`");
                // The .cin file has no scores, so an equal list shows the order of the table.
                for (const wchar_t* code : { L"su", L"cl" })
                    result[L"注音 同步組字 " + std::to_wstring(charset) + code] = input.words(code, false, true);
                if (charset == 2)
                    for (const auto& radical : *input.engine.GetRadicalMap(phonetic)) result[L"鍵名"] += Text(1, radical.first) + radical.second;
            }
            for (const auto& item : result) Assert::IsFalse(item.second.empty(), (item.first + L" has no candidate").c_str());
            return result;
        }

        static void same(const std::map<Text, Text>& wanted, const std::map<Text, Text>& value, const wchar_t* message)
        {
            for (const auto& item : wanted) Assert::AreEqual(item.second.c_str(), value.at(item.first).c_str(), (Text(message) + L": " + item.first).c_str());
        }
        static void same(const Text& wanted, const Text& value, const wchar_t* message = nullptr) { Assert::AreEqual(wanted.c_str(), value.c_str(), message); }

    public:
        TEST_METHOD(EachSourceGivesTheSameLists)
        {
            std::map<Text, Text> files;
            {
                Profile profile(false, false, true);
                files = lists();
                Assert::AreEqual(size_t(0), profile.own().size(), L"DIME copied a supplied table to the folder of the user");
            }
            {
                Profile profile(true, true, true);
                profile.damage(profile.lime());
                profile.damage(profile.seed());
                same(files, lists(), L"damaged databases");
            }
#ifdef DIME_RUST_STORE
            // Without the files, the database is the only source.
            { Profile profile(true, false, false); same(files, lists(), L"the database of the user"); }
            { Profile profile(false, true, false); same(files, lists(), L"the installed database"); }
            {
                Profile profile(true, true, false);
                profile.damage(profile.lime());
                same(files, lists(), L"a damaged database of the user");
            }
            for (const char* change : { "INSERT OR REPLACE INTO metadata VALUES('unfinished_tables','array,array40,phonetic,array_shortcode');DELETE FROM phonetic",
                "UPDATE im SET desc='user' WHERE title='version'", "DELETE FROM array;DELETE FROM array_special;DROP TABLE phonetic_symbol",
                "DELETE FROM im" })
            {
                Profile profile(true, true, false);
                { Connection db(profile.lime()); db.run(change); }
                same(files, lists(), Text(change, change + strlen(change)).c_str());
            }
#endif
        }

        // The table of Windows in this profile has only the word 契.
        TEST_METHOD(NoSourceGivesNoCandidates)
        {
            Profile profile(false, false, false);
            { Input input(array); same(L"", input.codes(L"一")); }
            { Input input(phonetic); same(L"", input.codes(L"好")); }
        }

        // DIME uses the table of Windows only when lime.db and the .cin files are missing. 注音 has no table of Windows.
        TEST_METHOD(TableOfWindowsIsTheLastSource)
        {
            {
                Profile profile(false, false, false);
                profile.windows(L"\"a\"=\"甲\"\r\n");
                { Input input(array); same(L"甲:a ", input.words(L"a")); same(L"甲:a ", input.codes(L"甲")); same(L"", input.codes(L"一")); }
                { Input input(phonetic); same(L"", input.codes(L"甲")); }
            }
            const auto supplied = [](const Profile& profile) {
                profile.windows(L"\"a\"=\"甲\"\r\n");
                Input input(array);
                const Text list = input.words(L"a");
                Assert::IsFalse(list.empty());
                Assert::IsTrue(list.find(L'甲') == Text::npos, L"The table of Windows comes before the supplied table");
            };
            supplied(Profile(false, false, true));
#ifdef DIME_RUST_STORE
            supplied(Profile(false, true, false));
#endif
        }

        TEST_METHOD(OwnTableComesFirst)
        {
            Profile profile(true, true, true);
            Input input(array);
            const Text phrase = input.words(L",,jk", true), special = input.words(L",,ami");
            profile.write(L"Array.cin", L"a\t甲\r\naj\t乙\r\n");
            const std::string content = bytes(profile.folder / L"Array.cin");
            // An old file of the user stays in use, also if the installed file is newer.
            fs::last_write_time(profile.folder / L"Array.cin", fs::last_write_time(installer() / L"Array.cin") - std::chrono::hours(24 * 365));
            input.setup();
            same(L"甲:a ", input.words(L"a"));
            same(L"a:甲鍵", Text(1, L'a') + L":" + (*input.engine.GetRadicalMap(array))[L'A'], L"The key names come from the file");
            same(phrase, input.words(L",,jk", true), L"Only one table has an own file");
            same(special, input.words(L",,ami"));
            Assert::IsTrue(content == bytes(profile.folder / L"Array.cin"), L"DIME changed the file of the user");
            Assert::AreEqual(size_t(1), profile.own().size());
            // Each table can have an own file, and a change of a file shows.
            profile.write(L"Array-Phrase.cin", L",,jk\t甲乙\r\n");
            profile.write(L"Array.cin", L"a\t丙\r\n");
            input.setup();
            same(L"甲乙:,,jk ", input.words(L",,jk", true));
            same(L"丙:a ", input.words(L"a"));
            // Without the files, the supplied tables are back.
            for (const auto& path : profile.own()) fs::remove(path);
            input.setup();
            same(phrase, input.words(L",,jk", true));
            Assert::AreNotEqual(L"丙:a ", input.words(L"a").c_str());
        }

        TEST_METHOD(OwnPhoneticTableIsForEachCharacterSet)
        {
            Profile profile(true, true, true);
            for (int charset = 0; charset < 3; ++charset)
            {
                // The set does not hide a rare character of an own table.
                profile.write(L"Phone.cin", L"su3\t甲\r\nsu3\t\xD840\xDC00\r\n");
                Input input(phonetic, ARRAY_SCOPE::ARRAY30_UNICODE_EXT_A_TO_J, charset);
                same(L"甲:su3 \xD840\xDC00:su3 ", input.words(L"su3"));
                // Another set selects the same table.
                CConfig::SetCharsetScope((charset + 1) % 3);
                input.setup();
                same(L"甲:su3 \xD840\xDC00:su3 ", input.words(L"su3"));
                fs::remove(profile.folder / L"Phone.cin");
                input.setup();
                Assert::IsTrue(input.words(L"su3").find(L'你') != Text::npos);
            }
        }

        // Big5 繁體中文 in 手動選字 gives the lists of DIME 1.3. scripts/list_new_phonetic_readings.py prints the number and the hash of its phone.cin.
        TEST_METHOD(PhoneticListsOfVersion13)
        {
            // The user can type one consonant, one medial, one vowel and then one tone. bpmf-ext.cin also has codes such as a0a0.
            const auto typed = [](const Text& code) {
                size_t last = 0;
                for (const WCHAR key : code)
                {
                    const size_t group = wcschr(L"1qaz2wsxedcrfv5tgbyhn", key) ? 1 : wcschr(L"ujm", key) ? 2 : wcschr(L"8ik,9ol.0p;/-", key) ? 3 : last ? 4 : 0;
                    if (group <= last) return false;
                    last = group;
                }
                return true;
            };
            const auto check = [&](bool database) {
                Profile profile(database, false, true);
                std::set<Text> codes;
                std::ifstream file(installer() / L"bpmf-ext.cin", std::ios::binary);
                const std::string raw{ std::istreambuf_iterator<char>(file), {} };
                const Text table(reinterpret_cast<const wchar_t*>(raw.data()), raw.size() / sizeof(wchar_t));
                for (size_t at = table.find(L"%chardef begin"); (at = table.find(L"\n\"", at)) != Text::npos; ++at)
                    codes.insert(table.substr(at + 2, table.find(L'"', at + 2) - at - 2));
                Assert::AreEqual(size_t(1541), codes.size());
                Input input(phonetic, ARRAY_SCOPE::ARRAY30_UNICODE_EXT_A_TO_J, 0);
                unsigned lists = 0, value = 2166136261u;
                for (const auto& code : codes)
                {
                    if (!typed(code)) continue;
                    input.engine.PurgeVirtualKey();
                    for (const WCHAR key : code) Assert::IsTrue(!!input.engine.AddVirtualKey(key), code.c_str());
                    CDIMEArray<CCandidateListItem> items;
                    input.engine.GetCandidateList(&items, FALSE, FALSE, FALSE);
                    if (!items.Count())
                    {
                        if (database) Assert::IsTrue(input.engine.CharsetHidesCode(), code.c_str());
                        continue;
                    }
                    ++lists;
                    Text line = code + L"\t";
                    for (UINT i = 0; i < items.Count(); ++i) line.append(items.GetAt(i)->_ItemString.Get(), items.GetAt(i)->_ItemString.GetLength());
                    for (const WCHAR unit : line + L"\n") value = (value ^ unit) * 16777619u;
                }
                Assert::AreEqual(1319u, lists);
                Assert::AreEqual(0xdfc232ecu, value);
                // 癌 has the new reading ㄞˊ. 智慧選字, the other sets and the reverse lookup have it.
                Assert::IsTrue(input.words(L"96").find(L'癌') == Text::npos);
                if (database) Assert::IsTrue(input.codes(L"癌").find(L"96") != Text::npos);
                CConfig::SetPreselectCandidate(2);
                input.setup();
                Assert::IsTrue(input.words(L"96").find(L'癌') != Text::npos);
                CConfig::SetPreselectCandidate(0);
                CConfig::SetCharsetScope(1);
                input.setup();
                Assert::IsTrue(input.words(L"96").find(L'癌') != Text::npos);
            };
#ifdef DIME_RUST_STORE
            check(true);
#endif
            check(false);
        }

#ifdef DIME_RUST_STORE
        // The message needs the installed table in lime.db.
        // The message tells the user that the code is correct, but only when the setting hides all its characters.
        TEST_METHOD(CodeWithOnlyHiddenCharacters)
        {
            Profile profile(true, true, true);
            const auto check = [](Input& input, const wchar_t* code, bool hidden) {
                Assert::AreEqual(size_t(0), input.words(code).size(), code);
                Assert::AreEqual(hidden, input.engine.CharsetHidesCode(), code);
            };
            {
                Input input(phonetic, ARRAY_SCOPE::ARRAY30_UNICODE_EXT_A_TO_J, 0);
                check(input, L"1ji6", true);
                Assert::IsTrue(!input.words(L"su3").empty());
                Assert::IsFalse(input.engine.CharsetHidesCode());
                check(input, L"1ji6", true);
                input.engine.PurgeVirtualKey();
                Assert::IsTrue(input.engine.CharsetHidesCode(), L"The message comes after the code is removed");
                Assert::IsTrue(!!input.engine.AddVirtualKey(L's'));
                Assert::IsFalse(input.engine.CharsetHidesCode(), L"The next key starts again");
                check(input, L"1m3", false);
            }
            { Input input(phonetic); Assert::IsTrue(!input.words(L"1ji6").empty()); Assert::IsFalse(input.engine.CharsetHidesCode()); check(input, L"1m3", false); }
            { Input input(array, ARRAY_SCOPE::ARRAY30_UNICODE_EXT_A); check(input, L"aaci", true); check(input, L"qzqz", false); }
            { Input input(array); Assert::IsTrue(!input.words(L"aaci").empty()); Assert::IsFalse(input.engine.CharsetHidesCode()); }
        }
#endif

        // Before 2.0, DIME copied the supplied tables to the folder of the user.
        TEST_METHOD(CopyOfASuppliedTableIsNotAnOwnTable)
        {
            Profile profile(false, false, true);
            for (const auto& name : names()) Profile::copy(installer() / name, profile.folder / name);
            // The installed tables have another content than the copies.
            for (const auto& name : names())
            {
                std::ofstream file(profile.root / L"programs\\DIME\\Tables" / name, std::ios::binary);
                const Text content = L"\xfeff%keyname begin\r\na\t甲鍵\r\n%keyname end\r\n%chardef begin\r\na\t新\r\n%chardef end\r\n";
                file.write(reinterpret_cast<const char*>(content.data()), content.size() * sizeof(wchar_t));
            }
            Input input(array, ARRAY_SCOPE::ARRAY30_UNICODE_EXT_A);
            same(L"新:a ", input.words(L"a"));
            for (const auto& name : names())
                Assert::IsTrue(bytes(installer() / name) == bytes(profile.folder / name), (name + L" changed").c_str());
            Assert::AreEqual(names().size(), profile.own().size());
        }

#ifdef DIME_RUST_STORE
        TEST_METHOD(DatabaseOfTheUserComesBeforeTheInstalledOne)
        {
            Profile profile(true, true, true);
            { Connection db(profile.lime()); db.run(u8"UPDATE array SET word='甲' WHERE code='a'"); }
            { Connection db(profile.seed()); db.run(u8"UPDATE array SET word='乙' WHERE code='a'"); }
            Input input(array, ARRAY_SCOPE::ARRAY30_UNICODE_EXT_A);
            same(L"甲", input.words(L"a").substr(0, 1));
            same(L"乙", [&] { Profile other(false, true, true); { Connection db(other.seed()); db.run(u8"UPDATE array SET word='乙' WHERE code='a'"); }
                Input second(array, ARRAY_SCOPE::ARRAY30_UNICODE_EXT_A); return second.words(L"a").substr(0, 1); }());
        }

        TEST_METHOD(LockedDatabaseIsReadAgainLater)
        {
            Profile profile(true, false, true);
            { Connection db(profile.lime()); db.run(u8"UPDATE array SET word='甲' WHERE code='a'"); }
            Input input(array, ARRAY_SCOPE::ARRAY30_UNICODE_EXT_A);
            same(L"甲", input.words(L"a").substr(0, 1));
            const Text keep = input.words(L"a");
            Text file;
            {
                Connection db(profile.lime());
                db.run("PRAGMA locking_mode=EXCLUSIVE;BEGIN EXCLUSIVE");
                file = input.words(L"a");
                Assert::IsFalse(file.empty(), L"The file gives the candidates");
                Assert::AreNotEqual(L"甲", file.substr(0, 1).c_str());
                // The next keys do not wait for the database again.
                const ULONGLONG start = GetTickCount64();
                for (int i = 0; i < 20; ++i) same(file, input.words(L"a"));
                Assert::IsTrue(GetTickCount64() - start < 1000, L"Each key waits");
                db.run("ROLLBACK");
            }
            Sleep(2100);
            same(keep, input.words(L"a"), L"The database is not in use again");
        }

        // Another program holds the installed lime.db. The first key does not wait for it.
        TEST_METHOD(HeldDatabaseDoesNotDelayTheKeys)
        {
            Profile profile(false, true, true);
            { Connection db(profile.seed()); db.run(u8"UPDATE array SET word='乙' WHERE code='a'"); }
            const HANDLE file = CreateFileW(profile.seed().c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
            Assert::IsTrue(file != INVALID_HANDLE_VALUE);
            const ULONGLONG start = GetTickCount64();
            Input input(array, ARRAY_SCOPE::ARRAY30_UNICODE_EXT_A);
            const Text words = input.words(L"a");
            const ULONGLONG time = GetTickCount64() - start;
            CloseHandle(file);
            Logger::WriteMessage((L"wait: " + std::to_wstring(time) + L" ms\n").c_str());
            Assert::IsFalse(words.empty(), L"The file gives the candidates");
            Assert::AreNotEqual(L"乙", words.substr(0, 1).c_str());
            Assert::IsTrue(time < 1000, (std::to_wstring(time) + L" ms").c_str());
            Sleep(2100);
            same(L"乙", input.words(L"a").substr(0, 1), L"The database is not in use again");
        }

        TEST_METHOD(ReadingSharesAreTheSame)
        {
            for (int charset = 0; charset < 3; ++charset)
            {
                std::vector<double> shares[2];
                for (int source = 0; source < 2; ++source)
                {
                    Profile profile(source == 0, false, source == 1);
                    CConfig::SetPreselectCandidate(2);
                    Input input(phonetic, ARRAY_SCOPE::ARRAY30_UNICODE_EXT_A_TO_J, charset);
                    for (const wchar_t* code : { L"cl3", L"cl4", L"xk4", L"fu/6", L"5j/4" })
                    {
                        input.words(code);
                        CDIMEArray<CCandidateListItem> items;
                        input.engine.GetCandidateList(&items, FALSE, FALSE);
                        Assert::IsTrue(items.Count() > 0, code);
                        for (UINT i = 0; i < items.Count(); ++i) shares[source].push_back(input.engine.PhoneticReadingShare(*items.GetAt(i)));
                    }
                }
                Assert::IsTrue(shares[0] == shares[1]);
                Assert::IsTrue(std::any_of(shares[0].begin(), shares[0].end(), [](double share) { return share < 1; }));
            }
        }

        // DIME keeps the order of the table in each list, also if a later lime.db has other scores. Here the scores are the place in the code, so the
        // rows of all codes alternate.
        TEST_METHOD(ScoresChangeNoList)
        {
            const auto read = [] {
                std::map<Text, Text> result;
                CConfig::SetPreselectCandidate(2);
                {
                    Input input(phonetic);
                    for (const wchar_t* code : { L"cl3", L"cl4", L"c;6", L"vu/6", L"5j/4" })
                    {
                        result[Text(L"注音 ") + code] = input.words(code);
                        CDIMEArray<CCandidateListItem> items;
                        input.engine.GetCandidateList(&items, FALSE, FALSE);
                        for (UINT i = 0; i < items.Count(); ++i)
                            result[Text(L"讀音比重 ") + code] += std::to_wstring(input.engine.PhoneticReadingShare(*items.GetAt(i))) + L" ";
                    }
                    for (const wchar_t* code : { L"s", L"su", L"cl", L"vu/" }) result[Text(L"注音 同步組字 ") + code] = input.words(code, false, true);
                    for (const wchar_t* code : { L"su?", L"?u3" }) result[Text(L"注音 ") + code] = input.words(code);
                    for (const wchar_t* word : { L"行", L"重", L"兒" }) result[Text(L"注音 反查 ") + word] = input.codes(word);
                }
                {
                    Input input(array);
                    for (const wchar_t* code : { L"a", L"aj", L",,ami", L"c?b", L"aa*" }) result[Text(L"行列 ") + code] = input.words(code);
                    for (const wchar_t* word : { L"眾", L"燿" }) result[Text(L"行列 反查 ") + word] = input.codes(word);
                }
                Input input(array, ARRAY_SCOPE::ARRAY40_BIG5);
                for (const wchar_t* code : { L"a", L"aj" }) result[Text(L"行列40 同步組字 ") + code] = input.words(code, false, true);
                result[L"行列40 a*"] = input.words(L"a*");
                result[L"行列40 反查"] = input.codes(L"眾");
                return result;
            };
            Profile profile(true, false, false);
            const auto wanted = read();
            {
                Connection db(profile.lime());
                for (const std::string table : { "phonetic", "array", "array40" })
                    db.run(("UPDATE " + table + " SET basescore=1000-(SELECT count(*) FROM " + table + " AS other WHERE other.code=" + table +
                        ".code AND other._id<" + table + "._id)").c_str());
            }
            same(wanted, read(), L"other scores");
        }
#endif
    };
}
