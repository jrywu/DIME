// CommonDatabaseTest.cpp - the common database of DIME and LIME: first use, upgrade, marks, and late learning
//
// Each test sets APPDATA, LOCALAPPDATA and ProgramW6432 to its own folders in %TEMP%.
// The installed database is installer\lime.db, or lime.db in DIME_TEST_INSTALLER_DIR.
// A version 3 profile is a copy of it without the LIME tables, as an earlier DIME has it.
// A C++ core build does not upgrade a database. It uses both formats.

#include "pch.h"
#include "CppUnitTest.h"
#include <filesystem>
#include <fstream>
#include <memory>

#ifndef DIME_UNIT_TESTING
#define DIME_UNIT_TESTING
#endif
#include "../SmartSelection.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
namespace fs = std::filesystem;

namespace DIMEUnitTests
{
    TEST_CLASS(CommonDatabaseTest)
    {
        using Text = std::wstring;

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
                run("PRAGMA busy_timeout=2000");
            }
            ~Connection() { api.close(db); }
            void run(const std::string& sql)
            {
                Assert::AreEqual(SQLITE_OK, api.exec(db, sql.c_str(), nullptr, nullptr, nullptr), Text(sql.begin(), sql.end()).c_str());
            }
            // All columns of all rows. A line ends each row.
            Text rows(const std::string& sql)
            {
                sqlite3_stmt* stmt = nullptr;
                Assert::AreEqual(SQLITE_OK, api.prepare_v2(db, sql.c_str(), -1, &stmt, nullptr), Text(sql.begin(), sql.end()).c_str());
                const auto columns = reinterpret_cast<decltype(&sqlite3_column_count)>(GetProcAddress(api.dll, "sqlite3_column_count"))(stmt);
                Text result;
                int code;
                while ((code = api.step(stmt)) == SQLITE_ROW)
                {
                    for (int i = 0; i < columns; ++i)
                    {
                        const auto value = static_cast<const wchar_t*>(api.column_text16(stmt, i));
                        result += (i ? L"|" : L"") + Text(value ? value : L"NULL");
                    }
                    result += L"\n";
                }
                api.finalize(stmt);
                Assert::AreEqual(SQLITE_DONE, code);
                return result;
            }
        };

        static fs::path installed()
        {
            wchar_t directory[MAX_PATH] = {};
            if (GetEnvironmentVariableW(L"DIME_TEST_INSTALLER_DIR", directory, MAX_PATH)) return fs::path(directory) / L"lime.db";
            return fs::path(_CRT_WIDE(__FILE__)).parent_path() / L"..\\..\\installer\\lime.db";
        }

        struct Profile
        {
            fs::path root;
            std::unique_ptr<Environment> local, appdata, programs, programs32;
            Profile()
            {
                static int count = 0;
                root = fs::temp_directory_path() / (L"DimeCommon-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(++count));
                fs::create_directories(root / L"programs\\DIME");
                fs::create_directories(root / L"local\\DIME");
                fs::create_directories(root / L"roaming");
                fs::copy_file(installed(), seed());
                fs::permissions(seed(), fs::perms::owner_write, fs::perm_options::add);
                local = std::make_unique<Environment>(L"LOCALAPPDATA", (root / L"local").wstring());
                appdata = std::make_unique<Environment>(L"APPDATA", (root / L"roaming").wstring());
                programs = std::make_unique<Environment>(L"ProgramW6432", (root / L"programs").wstring());
                programs32 = std::make_unique<Environment>(L"ProgramFiles", (root / L"programs").wstring());
            }
            ~Profile()
            {
                std::error_code error;
                fs::remove_all(root, error);
            }
            fs::path seed() const { return root / L"programs\\DIME\\lime.db"; }
            fs::path lime() const { return root / L"roaming\\DIME\\Private\\lime.db"; }

            // The database of an earlier DIME, with learning and phrases of the user.
            void version3() const
            {
                Assert::IsTrue(LimePrivate::ensureDatabase());
                fs::create_directories(lime().parent_path());
                fs::copy_file(seed(), lime());
                Connection db(lime());
                db.run("BEGIN;DROP TABLE IF EXISTS emoji_fts");
                Text names = db.rows("SELECT name FROM sqlite_master WHERE type='table' AND name NOT IN('ngram','metadata') "
                    "AND name NOT LIKE 'sqlite_%'");
                for (size_t start = 0, end; (end = names.find(L'\n', start)) != Text::npos; start = end + 1)
                    db.run("DROP TABLE [" + std::string(names.begin() + start, names.begin() + end) + "]");
                db.run("DELETE FROM metadata WHERE key IN('ngram_schema','ngram_data','related_rows');"
                    "INSERT OR REPLACE INTO metadata VALUES('generation','4');"
                    u8"INSERT INTO ngram VALUES('@#d/a #d/b','甲乙',NULL,3,1),('#d/a:甲','@#d/b:丙',NULL,2,NULL),"
                    u8"('@ru83 u3','甲乙',NULL,0,-2),('','甲乙丙',NULL,5,NULL)"
                    // A supplied row keeps its score.
                    " ON CONFLICT(context,word) DO UPDATE SET userscore=excluded.userscore,customorder=excluded.customorder;"
                    u8"UPDATE ngram SET userscore=9 WHERE context='' AND word IN('天氣','世界');"
                    "PRAGMA user_version=3;COMMIT");
            }
        };

        static Text learned(Connection& db)
        {
            return db.rows("SELECT context,word,basescore,userscore,customorder FROM ngram "
                "WHERE userscore<>0 OR customorder IS NOT NULL OR basescore IS NULL ORDER BY context,word");
        }

        // Candidates, their order, and the automatic text for some code sequences.
        static Text candidates(Smart::Model& model)
        {
            Text result;
            const std::vector<std::vector<Smart::Words>> sentences = {
                {{L"今",L"金",L"斤"},{L"天",L"添"},{L"天",L"添"},{L"氣",L"器",L"汽"},{L"很",L"狠"},{L"好",L"郝"}},
                {{L"市",L"是",L"事",L"世"},{L"界",L"借",L"介"},{L"和",L"合",L"何"},{L"平",L"瓶",L"評"}},
                {{L"甲",L"岬"},{L"乙",L"以",L"已"},{L"丙",L"餅"}} };
            for (const auto& sentence : sentences)
            {
                Smart::Buffer text;
                for (const auto& words : sentence)
                {
                    Smart::Unit unit{ words };
                    unit.key = L"#d/x";
                    unit.selected = Smart::revise(model, text, words, {}, unit.key);
                    text.append(std::move(unit));
                    result += text.text() + L"\n";
                }
                for (text.cursor = 0; text.cursor < text.units.size(); ++text.cursor)
                {
                    Smart::options(text, model);
                    for (const auto& item : text.menu) result += item.word + L" " + std::to_wstring(item.score) + L"\n";
                }
            }
            return result;
        }

#ifdef DIME_RUST_STORE
        // Permit the background upgrade in one test.
        struct Upgrades
        {
            Smart::Upgrade& state = Smart::Upgrade::get();
            Upgrades() { state.enabled = true; again(); }
            ~Upgrades() { wait(); state.enabled = false; again(); }
            // A new process has an empty list of files.
            void again() { std::lock_guard<std::mutex> lock(state.guard); state.tried.clear(); state.result = -1; }
            int wait()
            {
                for (int n = 0; n < 6000; ++n)
                {
                    { std::lock_guard<std::mutex> lock(state.guard); if (!state.running) return state.result; }
                    Sleep(5);
                }
                Assert::Fail(L"The upgrade did not end.");
                return -1;
            }
        };
#endif

        static double milliseconds(LARGE_INTEGER start)
        {
            LARGE_INTEGER now, frequency;
            QueryPerformanceCounter(&now);
            QueryPerformanceFrequency(&frequency);
            return double(now.QuadPart - start.QuadPart) * 1000 / double(frequency.QuadPart);
        }

        static void createDatabase()
        {
            const Smart::Model model({}, {}, false);
            Assert::IsTrue(!!model);
        }

        static void write(const fs::path& path)
        {
            std::ofstream file(path, std::ios::binary);
            Assert::IsTrue(file.is_open());
            file.put('x');
        }

        // The user can read the file, but cannot change its permissions, also as its owner.
        static void makeUnsecurable(const fs::path& path)
        {
            std::vector<BYTE> storage;
            PSID sid = nullptr;
            LPWSTR user = nullptr;
            Assert::IsTrue(LimePrivate::userSid(storage, sid) && ConvertSidToStringSidW(sid, &user));
            const Text text = Text(L"D:P(A;;FR;;;S-1-3-4)(A;;FR;;;") + user + L")";
            LocalFree(user);
            PSECURITY_DESCRIPTOR descriptor = nullptr;
            Assert::IsTrue(ConvertStringSecurityDescriptorToSecurityDescriptorW(text.c_str(), SDDL_REVISION_1,
                &descriptor, nullptr) != 0);
            const BOOL set = SetFileSecurityW(path.c_str(), DACL_SECURITY_INFORMATION, descriptor);
            LocalFree(descriptor);
            Assert::IsTrue(set != 0);
            Assert::IsFalse(LimePrivate::applyUserAcl(path.wstring(), false));
        }

        static Text permissions(const fs::path& path)
        {
            PSECURITY_DESCRIPTOR descriptor = nullptr;
            Assert::IsTrue(GetNamedSecurityInfoW(path.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION,
                nullptr, nullptr, nullptr, nullptr, &descriptor) == ERROR_SUCCESS);
            LPWSTR text = nullptr;
            Assert::IsTrue(ConvertSecurityDescriptorToStringSecurityDescriptorW(descriptor, SDDL_REVISION_1,
                DACL_SECURITY_INFORMATION, &text, nullptr) != 0);
            const Text result = text;
            LocalFree(text);
            LocalFree(descriptor);
            return result;
        }

        static HANDLE start(Text command)
        {
            STARTUPINFOW startup = { sizeof(startup) };
            PROCESS_INFORMATION process = {};
            Assert::IsTrue(CreateProcessW(nullptr, &command[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                nullptr, nullptr, &startup, &process) != 0);
            CloseHandle(process.hThread);
            return process.hProcess;
        }

        struct Junction
        {
            fs::path path;
            Junction(const fs::path& link, const fs::path& target) : path(link)
            {
                const HANDLE process = start(L"cmd.exe /d /c mklink /J \"" + link.wstring() + L"\" \"" + target.wstring() + L"\"");
                WaitForSingleObject(process, 30000);
                CloseHandle(process);
                Assert::IsTrue((GetFileAttributesW(link.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT) != 0);
            }
            // Removes the link. The target stays.
            ~Junction() { RemoveDirectoryW(path.c_str()); }
        };

        // Another process that holds the lock of the private folder. It releases the lock after 3 seconds at the latest.
        // The name is the same as in DIME, so the time is short.
        struct LockHolder
        {
            HANDLE ready = nullptr, done = nullptr, process = nullptr;
            LockHolder()
            {
                std::vector<BYTE> storage;
                PSID sid = nullptr;
                LPWSTR user = nullptr;
                Assert::IsTrue(LimePrivate::userSid(storage, sid) && ConvertSidToStringSidW(sid, &user));
                const Text lock = Text(L"Local\\DIME.PrivateDatabase.") + user;
                LocalFree(user);
                const Text name = L"Local\\DIMETests.LockHolder." + std::to_wstring(GetCurrentProcessId());
                ready = CreateEventW(nullptr, TRUE, FALSE, (name + L".ready").c_str());
                done = CreateEventW(nullptr, TRUE, FALSE, (name + L".done").c_str());
                process = start(L"powershell.exe -NoProfile -NonInteractive -Command \""
                    L"$m=New-Object Threading.Mutex($false,'" + lock + L"');$null=$m.WaitOne(10000);"
                    L"$null=[Threading.EventWaitHandle]::OpenExisting('" + name + L".ready').Set();"
                    L"$null=[Threading.EventWaitHandle]::OpenExisting('" + name + L".done').WaitOne(3000);"
                    L"$m.ReleaseMutex()\"");
                const HANDLE handles[] = { ready, process };
                Assert::AreEqual(DWORD(WAIT_OBJECT_0), WaitForMultipleObjects(2, handles, FALSE, 60000));
            }
            ~LockHolder()
            {
                SetEvent(done);
                WaitForSingleObject(process, 30000);
                CloseHandle(process);
                CloseHandle(ready);
                CloseHandle(done);
            }
        };

    public:
        TEST_METHOD(InstalledDatabaseHasTheCommonTables)
        {
            Profile profile;
            Connection db(profile.seed());
            Assert::AreEqual(Text(L"105\n"), db.rows("PRAGMA user_version"));
            Assert::AreEqual(Text(L"3\n"), db.rows("SELECT value FROM metadata WHERE key='ngram_schema'"));
            Assert::AreEqual(Text(L"1\n"), db.rows("SELECT count(*)>90000 FROM related"));
            Assert::AreEqual(Text(L"0\n"), db.rows("SELECT count(*) FROM dayi"));
            Assert::AreEqual(Text(L"0\n"), db.rows("SELECT count(*) FROM im WHERE code='dayi'"));
            Assert::AreEqual(Text(L"0\n"), db.rows("SELECT count(*) FROM ngram WHERE userscore<>0 OR customorder IS NOT NULL"));
            Assert::AreEqual(Text(L"1914\n"), db.rows("SELECT count(*) FROM emoji_data"));
            Assert::AreEqual(Text(L"0\n"), db.rows("SELECT count(*) FROM emoji_user"));
        }

        TEST_METHOD(FirstUseCopiesTheInstalledDatabase)
        {
            Profile profile;
            {
                Smart::Model model({}, {}, false);
                Assert::IsTrue(bool(model));
                Assert::AreEqual(105, model.number("PRAGMA user_version"));
                Assert::IsTrue(model.lookup(L"", L"天氣").base > -9);
                Assert::IsTrue(model.learnChoices({ L"天氣" }));
                Assert::AreEqual(1, model.lookup(L"", L"天氣").uses);
            }
            Connection db(profile.lime());
            Assert::AreEqual(Text(L"1\n"), db.rows("SELECT count(*)>100000 FROM cj"));
#ifdef DIME_RUST_STORE
            // The supplied file has the earlier form of the common schema. The first start writes the form 3, and the next one has nothing to do.
            for (const int wanted : { 2, 1 })
            {
                Upgrades upgrades;
                Smart::upgradeDatabase();
                Assert::AreEqual(wanted, upgrades.wait());
                Assert::AreEqual(Text(L"3\n"), db.rows("SELECT value FROM metadata WHERE key='common_schema'"));
            }
#endif
        }

        TEST_METHOD(PersonalDatabaseUsesPrivateRoamingFolder)
        {
            Profile profile;
            Assert::IsTrue(LimePrivate::ensureDatabase());
            Assert::AreEqual(profile.lime().wstring(), LimePrivate::database());
            Assert::IsTrue(LimePrivate::verifyUserAcl(LimePrivate::folder()));
            Smart::Model model({}, {}, false);
            Assert::IsTrue(!!model);
            Assert::IsTrue(fs::exists(profile.lime()));
            Assert::IsTrue(LimePrivate::verifyUserAcl(profile.lime().wstring()));
            Assert::IsFalse(fs::exists(profile.root / L"local\\DIME\\lime.db"));
        }

        // Files that are in the folder before the first use also get the permissions of the user.
        TEST_METHOD(TheFirstUseSecuresTheFilesInTheFolder)
        {
            Profile profile;
            const fs::path folder = profile.lime().parent_path();
            fs::create_directories(folder);
            const fs::path files[] = { folder / L"lime.db-wal", folder / L"lime.db-shm", folder / L"lime.db-journal",
                                       folder / L"backup-1.limedb" };
            for (const auto& path : files) write(path);
            Assert::IsTrue(LimePrivate::ensureFolder());
            for (const auto& path : files) Assert::IsTrue(LimePrivate::verifyUserAcl(path.wstring()), path.c_str());
        }

        // A key press does not wait while another process holds the lock of the folder.
        TEST_METHOD(AKeyPressDoesNotWaitForAnotherProcess)
        {
            Profile profile;
            LARGE_INTEGER start;
            {
                LockHolder holder;
                QueryPerformanceCounter(&start);
                Assert::IsFalse(LimePrivate::ensureDatabase());
                Smart::Model model({}, {}, false);
                Assert::IsFalse(!!model);
                const double time = milliseconds(start);
                Assert::IsTrue(time < 500, std::to_wstring(time).c_str());
            }
            Assert::IsTrue(LimePrivate::ensureDatabase());
            Smart::Model model({}, {}, false);
            Assert::IsTrue(!!model);
        }

        TEST_METHOD(TheFolderIsScannedOnce)
        {
            Profile profile;
            Assert::IsTrue(LimePrivate::ensureDatabase());
            const fs::path later = profile.lime().parent_path() / L"later.txt";
            write(later);
            Assert::IsTrue(LimePrivate::ensureDatabase());
            // The file has the permissions of the folder. A second scan would protect its own list.
            Assert::IsFalse(LimePrivate::verifyUserAcl(later.wstring()));
            // A new database gets its own permissions.
            write(profile.lime());
            Assert::IsTrue(LimePrivate::ensureDatabase());
            Assert::IsTrue(LimePrivate::verifyUserAcl(profile.lime().wstring()));
        }

        TEST_METHOD(OneItemThatCannotBeSecuredDoesNotCloseTheDatabase)
        {
            Profile profile;
            const fs::path folder = profile.lime().parent_path();
            fs::create_directories(folder);
            write(folder / L"extra.txt");
            write(folder / L"next.txt");
            makeUnsecurable(folder / L"extra.txt");
            Assert::IsTrue(LimePrivate::ensureDatabase());
            Assert::IsTrue(LimePrivate::verifyUserAcl((folder / L"next.txt").wstring()));
            Smart::Model model({}, {}, false);
            Assert::IsTrue(!!model);
        }

        TEST_METHOD(ADatabaseThatCannotBeSecuredStaysClosed)
        {
            for (const wchar_t* name : { L"lime.db", L"lime.db-journal" })
            {
                Profile profile;
                const fs::path folder = profile.lime().parent_path();
                fs::create_directories(folder);
                write(folder / name);
                makeUnsecurable(folder / name);
                Assert::IsFalse(LimePrivate::ensureDatabase(), name);
                Smart::Model model({}, {}, false);
                Assert::IsFalse(!!model, name);
            }
        }

        TEST_METHOD(AReparsePointIsNotFollowed)
        {
            Profile profile;
            const fs::path folder = profile.lime().parent_path(), outside = profile.root / L"outside";
            fs::create_directories(folder);
            fs::create_directories(outside);
            write(outside / L"other.txt");
            const Text before = permissions(outside) + permissions(outside / L"other.txt");
            {
                const Junction link(folder / L"link", outside);
                Assert::IsTrue(LimePrivate::ensureDatabase());
                Assert::AreEqual(before, permissions(outside) + permissions(outside / L"other.txt"));
            }
            const Junction database(profile.lime(), outside);
            Assert::IsFalse(LimePrivate::ensureDatabase());
            Assert::AreEqual(before, permissions(outside) + permissions(outside / L"other.txt"));
        }

        TEST_METHOD(AddPhraseReplacesTheMarksThatItKnows)
        {
            Profile profile;
            profile.version3();
            for (const Text prefix : { L"", L"#d/", L"#a/", L"#array40/", L"#g/", L"#c/" })
                for (const int mark : { 0, 1, -1, -2, -3, -9 })
                {
                    const Text keys = L"@" + prefix + L"ru83 " + prefix + L"u3";
                    Connection db(profile.lime());
                    const std::string context(keys.begin(), keys.end());
                    db.run("DELETE FROM ngram WHERE context='" + context + "'");
                    if (mark) db.run("INSERT INTO ngram VALUES('" + context + u8"','甲乙',NULL,4," + std::to_string(mark) + ")");
                    const std::string row = "SELECT * FROM ngram WHERE context='" + context + "'";
                    const Text before = db.rows(row);
                    Smart::Model model({}, {}, false);
                    Smart::Buffer text;
                    text.phonetic = prefix.empty();
                    text.append({ {L"甲"} });
                    text.current().key = prefix + L"ru83";
                    text.append({ {L"乙"} });
                    text.current().key = prefix + L"u3";
                    Assert::IsTrue(text.mark(false));
                    // The user adds a phrase again after its removal in LIME (-2). The Rust core also replaces the mark of a later version.
#ifdef DIME_RUST_SESSION
                    const bool later = false;
#else
                    const bool later = mark < -3;
#endif
                    const Text name = prefix + L" " + std::to_wstring(mark);
                    Assert::AreEqual(!later, model.addPhrase(text), name.c_str());
                    Assert::AreEqual(!later, db.rows(row) != before || mark == 1 || mark == -1, name.c_str());
                    if (later) Assert::AreEqual(before, db.rows(row), name.c_str());
                }
        }

        // LIME can remove a phrase. The mark -2 of one reading removes the text for all keys. Both cores have the same rule.
        TEST_METHOD(ARemovedPhraseIsNoCandidate)
        {
            Profile profile;
            { Smart::Model first({}, {}, false); Assert::IsTrue(bool(first)); }
            Connection db(profile.lime());
            const auto result = [&](const Text& prefix)
            {
                Smart::Model model;
                Smart::Buffer text;
                text.phonetic = prefix.empty();
                const std::vector<std::pair<Smart::Words, Text>> units = { {{L"添",L"天"}, L"wu0"}, {{L"器",L"氣"}, L"fu4"} };
                for (const auto& [words, key] : units)
                {
                    Smart::Unit unit{ words };
                    unit.key = prefix + key;
                    unit.selected = Smart::revise(model, text, words, {}, unit.key);
                    text.append(std::move(unit));
                }
                Smart::options(text, model);
                Text list = text.text() + L"|";
                for (const auto& item : text.menu) list += item.word + L" ";
                Assert::IsTrue(bool(model));
                return list;
            };
            for (const Text prefix : { L"", L"#d/" })
            {
                db.run("DELETE FROM ngram WHERE context='@other'");
                Assert::AreEqual(size_t(0), result(prefix).find(L"天氣|天氣 "), result(prefix).c_str());
                // Another mark does not remove the text.
                for (const char* mark : { "-3", "-9", "NULL" })
                {
                    db.run(std::string(u8"INSERT OR REPLACE INTO ngram VALUES('@other','天氣',NULL,1,") + mark + ")");
                    Assert::AreEqual(size_t(0), result(prefix).find(L"天氣|天氣 "), result(prefix).c_str());
                }
                db.run(u8"INSERT OR REPLACE INTO ngram VALUES('@other','天氣',NULL,1,-2)");
                const Text list = result(prefix);
                Assert::AreEqual(Text::npos, list.find(L"天氣 ", list.find(L'|')), list.c_str());
                // The characters stay.
                Assert::AreNotEqual(Text::npos, result(prefix).find(L"氣 "), result(prefix).c_str());
            }
            // A row with a mark of a later version has no effect. A replaced phrase counts as a phrase without a mark.
            db.run(u8"INSERT OR REPLACE INTO ngram VALUES('','甲乙丙',NULL,5,-9),('','甲乙丁',NULL,5,-3)");
            Smart::Model model;
            Assert::AreEqual(0, model.lookup(L"", L"甲乙丙").uses);
            Assert::AreEqual(5, model.lookup(L"", L"甲乙丁").uses);
            Assert::AreEqual(0, model.lookup(L"", L"甲乙丁").order);
        }

        // The mark of an added phrase is not a use. The Enter that sends the text counts one use, as after a selection.
        TEST_METHOD(AddedPhraseCountsOneUseWhenTheTextIsSent)
        {
            Profile profile;
            { Smart::Model first({}, {}, false); Assert::IsTrue(bool(first)); }
            Connection db(profile.lime());
            const Text word = L"甲乙";
            const auto clear = [&] { db.run(u8"DELETE FROM ngram WHERE word='甲乙' OR word LIKE '%:甲乙'"); };
            const auto make = [](const Text& prefix)
            {
                Smart::Buffer text;
                text.phonetic = prefix.empty();
                text.model = std::make_shared<Smart::Model>();
                text.append({ {L"甲"} });
                text.current().key = prefix + L"ru83";
                text.append({ {L"乙"} });
                text.current().key = prefix + L"u3";
                return text;
            };
            // The number of uses for the text and for its keys
            const auto uses = [&](const Text& prefix)
            {
                Smart::Model model;
                return std::make_pair(model.lookup(L"", word).uses, model.lookup(L"@" + prefix + L"ru83 " + prefix + L"u3", word).uses);
            };
            const auto send = [](Smart::Buffer& text)
            {
                Assert::IsTrue(text.model->learnChoices(Smart::corrections(text), Smart::contextChoices(text)));
            };
            const auto check = [&](double expected, const Text& prefix, const wchar_t* name)
            {
                Smart::Buffer text = make(prefix);
                double score = -999;
#ifdef DIME_RUST_SELECTION
                // In 注音, the list has the best score of a phrase. In the other input methods, it has the score of the
                // first path. There, a row with uses for the text comes before the row for the keys. In 注音, a phrase
                // with uses for the text gets 0.75 in the list.
                // DIME uses a list with a fixed order. The other list of the core shows the scores of the learning.
                Assert::IsTrue(text.model->beginRead());
                {
                    Smart::Model::Read scope{ *text.model };
                    Smart::Bridge::Input input(text);
                    struct Found { const Text& word; double& score; } found{ word, score };
                    LimeStore::lime_graph_menu(Smart::Bridge::source(*text.model), input.borrow(text), &found,
                        [](void* data, LimeStore::Text item, size_t, const unsigned*, size_t, double value) -> int {
                            auto& result = *static_cast<Found*>(data);
                            if (Text(item.data, item.size) == result.word) result.score = value;
                            return 1;
                        });
                }
                if (expected == -0.6 && !text.phonetic) expected = -4.509;
                else if (expected == -4.509 && text.phonetic) expected += 0.75;
#else
                Smart::reconsider(text);
                for (const auto& path : text.graph->layers.back().paths)
                    if (path.word == word && path.start == 0 && path.score > score) score = path.score;
#endif
                Assert::AreEqual(expected, score, 0.001, (prefix + L" " + name).c_str());
            };
            const auto pair = [](int text, int keys) { return std::make_pair(text, keys); };
            for (const Text prefix : { L"", L"#d/", L"#a/", L"#array40/", L"#g/", L"#c/" })
            {
                const Text other = prefix.empty() ? L"#d/" : L"";
                clear();
                check(-999, prefix, L"no phrase");
                for (int n = 0; n < 2; ++n)     // The second add without a sent text counts nothing.
                {
                    Smart::Buffer text = make(prefix);
                    Assert::IsTrue(text.mark(false) && text.model->addPhrase(text));
                    Assert::IsTrue(uses(prefix) == pair(0, 0), prefix.c_str());
                    check(-2.5, prefix, L"added");  // ONE_LEARNING_RULE.md of lime-core, section 2, has the measurement.
                    check(-999, other, L"added, another input method");
                    if (n) send(text);
                }
                Assert::IsTrue(uses(prefix) == pair(1, 1), prefix.c_str());
                check(-0.6, prefix, L"added and sent");
                check(-4.509, other, L"added and sent, another input method");

                // A selection of the same text has the same effect.
                clear();
                Smart::Buffer text = make(prefix);
                text.units[0].locked = text.units[1].locked = true;
                text.units[0].span = 2;
                text.units[1].span = 0;
                send(text);
                Assert::IsTrue(uses(prefix) == pair(1, 1), prefix.c_str());
                check(-0.6, prefix, L"selected and sent");

                clear();
                db.run(u8"INSERT INTO ngram(context,word,userscore) VALUES('','甲乙',1)");
                check(-4.509, prefix, L"used one time as text");

#ifdef DIME_RUST_SESSION
                // The user removed the phrase in LIME, with other keys. The learning of sent text keeps the removal, and an add takes it back.
                clear();
                db.run(u8"INSERT INTO ngram(context,word,userscore,customorder) VALUES('@other','甲乙',0,-2)");
                const char* const removed = u8"SELECT context FROM ngram WHERE word='甲乙' AND customorder=-2";
                check(-999, prefix, L"removed in LIME");
                text = make(prefix);
                text.units[0].locked = text.units[1].locked = true;
                text.units[0].span = 2;
                text.units[1].span = 0;
                send(text);
                Assert::AreEqual(Text(L"@other\n"), db.rows(removed), prefix.c_str());
                check(-999, prefix, L"removed in LIME, and sent as text");
                text = make(prefix);
                Assert::IsTrue(text.mark(false) && text.model->addPhrase(text));
                Assert::AreEqual(Text(), db.rows(removed), prefix.c_str());
                Smart::reconsider(text);
                Assert::IsTrue(text.text() == word, prefix.c_str());
                text = make(prefix);
                Assert::IsTrue(text.model->beginRead());
                {
                    Smart::Model::Read scope{ *text.model };
                    Smart::options(text, *text.model);
                }
                Assert::IsTrue(std::any_of(text.menu.begin(), text.menu.end(), [&](const auto& item) { return item.word == word; }), prefix.c_str());
#endif
            }
        }

        TEST_METHOD(LateLearningWaitsForTheDatabase)
        {
            Profile profile;
            profile.version3();
            const Text word = L"延後學習";
            Connection db(profile.lime());
            db.run("BEGIN EXCLUSIVE");
            LARGE_INTEGER start;
            QueryPerformanceCounter(&start);
            Smart::remember({ word }, {}, 4);
            const double time = milliseconds(start);
            Assert::IsTrue(time < 20, std::to_wstring(time).c_str());
            Sleep(400);
            db.run("COMMIT");
            Smart::LearningQueue::get().wait();
            Assert::AreEqual(Text(L"1\n"), db.rows(u8"SELECT userscore FROM ngram WHERE context='' AND word='延後學習'"));
        }

        // Another program keeps the database for more than 5 seconds. Each pick stays in memory. DIME writes it one time, in the order of
        // the picks and with its own time.
        TEST_METHOD(ALongLockLosesNoPick)
        {
            Profile profile;
            profile.version3();
            auto& queue = Smart::LearningQueue::get();
            Connection db(profile.lime());
#ifdef DIME_EMOJI
            db.run("CREATE TABLE IF NOT EXISTS emoji_user(value TEXT PRIMARY KEY,last_used INTEGER,use_count INTEGER NOT NULL DEFAULT 0)");
#endif
            db.run("BEGIN EXCLUSIVE");
            // The second correction of the same keys replaces the first one, so the order is visible.
            Smart::remember({ L"長鎖學習" }, { { L"@#d/zz", L"先" } }, 4);
            Smart::remember({ L"長鎖學習" }, { { L"@#d/zz", L"後" } }, 4);
            // No read was possible before this pick, so its generation is not known.
            Smart::remember({ L"未讀學習" }, {}, -1);
#ifdef DIME_EMOJI
            Smart::rememberEmoji(L"✈️", 1000);
            Smart::rememberEmoji(L"✈️", 2000);
#endif
            LARGE_INTEGER start;
            QueryPerformanceCounter(&start);
            Assert::IsFalse(queue.finish(false), L"The first loss of the focus waits for the limit");
            Assert::IsTrue(milliseconds(start) < 400);
            QueryPerformanceCounter(&start);
            Assert::IsFalse(queue.finish(false));
            Assert::IsTrue(milliseconds(start) < 50, L"The next loss of the focus does not wait");
            Sleep(7000);
            Assert::IsTrue(queue.open > 0, L"The picks stay in memory");
            db.run("COMMIT");
            Assert::IsTrue(queue.wait());
            Assert::AreEqual(Text(L"2\n"), db.rows(u8"SELECT userscore FROM ngram WHERE context='' AND word='長鎖學習'"));
            Assert::AreEqual(Text(L"1\n"), db.rows(u8"SELECT userscore FROM ngram WHERE context='' AND word='未讀學習'"));
            Assert::AreEqual(Text(L"後\n"), db.rows("SELECT word FROM ngram WHERE context='@#d/zz' AND userscore>0"));
#ifdef DIME_EMOJI
            Assert::AreEqual(Text(L"2\n"), db.rows("SELECT use_count FROM emoji_user"));
            Assert::AreEqual(Text(L"2000\n"), db.rows("SELECT last_used FROM emoji_user"));
#endif
            Assert::IsTrue(queue.finish(false));
        }

#ifdef DIME_RUST_STORE
        // A pick belongs to the data that the user saw. A restore during the wait makes it out of date.
        TEST_METHOD(ARestoreEndsTheWaitOfOldPicks)
        {
            Profile profile;
            profile.version3();
            auto& queue = Smart::LearningQueue::get();
            Connection db(profile.lime());
            db.run("BEGIN EXCLUSIVE");
            Smart::remember({ L"還原前學習" }, {}, 4);
            Smart::remember({ L"還原後學習" }, {}, 5);
            Sleep(300);
            db.run("INSERT OR REPLACE INTO metadata(key,value) VALUES('generation','5')");
            db.run("COMMIT");
            Assert::IsTrue(queue.wait());
            Assert::AreEqual(Text(), db.rows(u8"SELECT * FROM ngram WHERE word='還原前學習'"));
            Assert::AreEqual(Text(L"1\n"), db.rows(u8"SELECT userscore FROM ngram WHERE word='還原後學習'"));
        }
#endif

        // The pick goes to the profile folder of its time, and it ends with this folder.
        TEST_METHOD(APickKeepsItsProfile)
        {
            Smart::Pending job;
            job.words = { L"資料夾學習" };
            {
                Profile first;
                first.version3();
                job.folder = LimePrivate::folder();
                {
                    Profile second;
                    second.version3();
                    Assert::IsTrue(Smart::store(job) == Smart::Stored::Done);
                    Connection other(second.lime());
                    Assert::AreEqual(Text(), other.rows(u8"SELECT * FROM ngram WHERE word='資料夾學習'"));
                }
                Connection db(first.lime());
                Assert::AreEqual(Text(L"1\n"), db.rows(u8"SELECT userscore FROM ngram WHERE word='資料夾學習'"));
            }
            Profile third;
            third.version3();
            Assert::IsTrue(Smart::store(job) == Smart::Stored::Old);
        }

        // The private folder is deleted while DIME runs. The next pick makes it again and is kept.
        TEST_METHOD(APickAfterTheFolderIsDeletedIsKept)
        {
            Profile profile;
            profile.version3();
            Smart::remember({ L"刪除前學習" }, {}, -1);
            Assert::IsTrue(Smart::LearningQueue::get().wait());
            std::error_code error;
            fs::remove_all(LimePrivate::folder(), error);
            Assert::IsFalse(static_cast<bool>(error));
            Assert::IsFalse(fs::exists(LimePrivate::folder()));
            Smart::remember({ L"刪除後學習" }, {}, -1);
            Assert::IsTrue(Smart::LearningQueue::get().wait());
            Connection db(profile.lime());
            Assert::AreEqual(Text(L"1\n"), db.rows(u8"SELECT userscore FROM ngram WHERE context='' AND word='刪除後學習'"));
        }

        // The user deletes lime.db to remove the learned words. A pick that waited belongs to that database.
        TEST_METHOD(AWaitingPickIsNotWrittenIntoANewDatabase)
        {
            for (const int generation : { 0, -1 })
            {
                Profile profile;
                createDatabase();
                Smart::Pending job;
                job.folder = LimePrivate::folder();
                job.words = { L"刪除的學習" };
                job.generation = generation;
                {
                    Connection db(profile.lime());
                    db.run("BEGIN EXCLUSIVE");
                    Assert::IsTrue(Smart::store(job) == Smart::Stored::Later);
                    db.run("COMMIT");
                }
                Assert::IsTrue(fs::remove(profile.lime()));
                createDatabase();
                Assert::IsTrue(Smart::store(job) == Smart::Stored::Old, std::to_wstring(generation).c_str());
                Connection db(profile.lime());
                Assert::AreEqual(Text(), db.rows(u8"SELECT * FROM ngram WHERE word='刪除的學習'"));
            }
        }

        // The background thread also knows the database of a pick that waits behind another pick.
        TEST_METHOD(NoPickOfTheQueueIsWrittenIntoANewDatabase)
        {
            Profile profile;
            createDatabase();
            {
                Connection db(profile.lime());
                db.run("BEGIN EXCLUSIVE");
                Smart::remember({ L"第一筆刪除的學習" }, {}, 0);
                Smart::remember({ L"第二筆刪除的學習" }, {}, -1);
                // The pauses between two attempts become long.
                Sleep(7000);
                db.run("COMMIT");
            }
            std::error_code error;
            for (int n = 0; n < 1000 && !fs::remove(profile.lime(), error) && error; ++n) Sleep(1);
            createDatabase();
            Assert::IsTrue(Smart::LearningQueue::get().wait());
            Connection db(profile.lime());
            Assert::AreEqual(Text(), db.rows(u8"SELECT word FROM ngram WHERE word LIKE '%筆刪除的學習'"));
        }

        // DIME renews the supplied data in the same file. A pick that waits is kept.
        TEST_METHOD(AWaitingPickIsKeptThroughARenewal)
        {
#ifdef DIME_RUST_STORE
            Profile profile;
            profile.version3();
            Smart::Pending job;
            job.folder = LimePrivate::folder();
            job.words = { L"換新前的學習" };
            job.generation = 4;
            {
                Connection db(profile.lime());
                db.run("BEGIN EXCLUSIVE");
                Assert::IsTrue(Smart::store(job) == Smart::Stored::Later);
                db.run("COMMIT");
            }
            const Text file = profile.lime().wstring(), seed = profile.seed().wstring();
            Assert::AreEqual(2, LimeStore::lime_model_upgrade({ file.data(), file.size() }, { seed.data(), seed.size() }));
            Assert::IsTrue(Smart::store(job) == Smart::Stored::Done);
            Connection db(profile.lime());
            Assert::AreEqual(Text(L"1\n"), db.rows(u8"SELECT userscore FROM ngram WHERE context='' AND word='換新前的學習'"));
#endif
        }

        // A restore that repairs a damaged database makes a new file with a generation from the clock.
        TEST_METHOD(AWaitingPickIsKeptInARepairedDatabase)
        {
            Profile profile;
            createDatabase();
            Smart::Pending job;
            job.folder = LimePrivate::folder();
            job.words = { L"修復前的學習" };
            {
                Connection db(profile.lime());
                db.run("BEGIN EXCLUSIVE");
                Assert::IsTrue(Smart::store(job) == Smart::Stored::Later);
                db.run("COMMIT");
            }
            Assert::IsTrue(fs::remove(profile.lime()));
            createDatabase();
            Connection db(profile.lime());
            db.run("INSERT OR REPLACE INTO metadata(key,value) VALUES('generation','212000000')");
            Assert::IsTrue(Smart::store(job) == Smart::Stored::Done);
            Assert::AreEqual(Text(L"1\n"), db.rows(u8"SELECT userscore FROM ngram WHERE context='' AND word='修復前的學習'"));
        }

        // A pick before the first use has no database yet. It is learned.
        TEST_METHOD(APickBeforeAnyDatabaseIsLearned)
        {
            Profile profile;
            Assert::IsFalse(fs::exists(profile.lime()));
            Smart::remember({ L"最早的學習" }, {}, -1);
            Assert::IsTrue(Smart::LearningQueue::get().wait());
            Connection db(profile.lime());
            Assert::AreEqual(Text(L"1\n"), db.rows(u8"SELECT userscore FROM ngram WHERE context='' AND word='最早的學習'"));
        }

        // A pick that waits keeps the private folder of its time, not a folder in Local AppData.
        TEST_METHOD(AWaitingPickKeepsItsPrivateFolder)
        {
            Profile first;
            first.version3();
            Connection db(first.lime());
            db.run("BEGIN EXCLUSIVE");
            Smart::remember({ L"等待中學習" }, {}, 4);
            Profile second;
            second.version3();
            // The first attempt ends and DIME tries again while the other profile is current.
            Sleep(7000);
            db.run("COMMIT");
            Assert::IsTrue(Smart::LearningQueue::get().wait());
            Assert::AreEqual(Text(L"1\n"), db.rows(u8"SELECT userscore FROM ngram WHERE context='' AND word='等待中學習'"));
            Connection other(second.lime());
            Assert::AreEqual(Text(), other.rows(u8"SELECT * FROM ngram WHERE word='等待中學習'"));
        }

        TEST_METHOD(LateLearningStopsAfterARestoreAndNotAfterALock)
        {
            Profile profile;
            profile.version3();
            Smart::Pending job;
            job.words = { L"延後學習" };
#ifdef DIME_RUST_STORE
            // The C++ core does not use generations.
            job.generation = 3;
            LARGE_INTEGER start;
            QueryPerformanceCounter(&start);
            Assert::IsTrue(Smart::store(job) == Smart::Stored::Old);
            // A different generation needs no second try.
            const double time = milliseconds(start);
            Assert::IsTrue(time < 500, std::to_wstring(time).c_str());
#endif
            job.generation = 4;
            Connection db(profile.lime());
            db.run("BEGIN EXCLUSIVE");
            Assert::IsTrue(Smart::store(job) == Smart::Stored::Later);
            db.run("COMMIT");
            Assert::AreEqual(Text(), db.rows(u8"SELECT * FROM ngram WHERE word='延後學習'"));
            Assert::IsTrue(Smart::store(job) == Smart::Stored::Done);
        }

#ifdef DIME_RUST_STORE
        TEST_METHOD(UpgradeKeepsLearningPhrasesDayiAndCandidates)
        {
            Profile profile;
            profile.version3();
            Text before, rows, dayi, information;
            const Text version = L"dime-dayi-2-test";
            {
                Smart::Model model({}, {}, false);
                Assert::IsTrue(model.storeDayi(version, { {L"name", L"大易"} }, { {L"a", L"甲"}, {L"b", L"乙"} }, 2));
                Assert::AreEqual(1, model.dayiState(version));
                Assert::IsTrue(model.beginRead());
                Smart::Model::Read scope{ model };
                before = candidates(model);
            }
            {
                Connection db(profile.lime());
                rows = learned(db);
                dayi = db.rows("SELECT * FROM dayi ORDER BY _id");
                information = db.rows("SELECT code,title,desc FROM im WHERE code='dayi' ORDER BY _id");
                Assert::AreEqual(Text(L"3\n"), db.rows("PRAGMA user_version"));
            }
            // Another application has the database open during the upgrade.
            Smart::Model open({}, {}, false);
            Assert::AreEqual(9, open.lookup(L"", L"天氣").uses);
            Upgrades upgrades;
            Smart::upgradeDatabase();
            Assert::AreEqual(2, upgrades.wait());
            Assert::AreEqual(9, open.lookup(L"", L"世界").uses);
            Assert::AreEqual(1, open.dayiState(version));
            {
                Connection db(profile.lime());
                Assert::AreEqual(Text(L"105\n"), db.rows("PRAGMA user_version"));
                Assert::AreEqual(Text(L"3\n"), db.rows("SELECT value FROM metadata WHERE key='ngram_schema'"));
                Assert::AreEqual(rows, learned(db));
                Assert::AreEqual(dayi, db.rows("SELECT * FROM dayi ORDER BY _id"));
                Assert::AreEqual(information, db.rows("SELECT code,title,desc FROM im WHERE code='dayi' ORDER BY _id"));
                Assert::AreEqual(Text(L"1\n"), db.rows("SELECT count(*)>100000 FROM cj"));
                Assert::AreEqual(Text(L"1\n"), db.rows("SELECT count(*)>90000 FROM related"));
                Assert::AreEqual(Text(L"ok\n"), db.rows("PRAGMA quick_check"));
            }
            Smart::Model model({}, {}, false);
            Assert::IsTrue(model.beginRead());
            {
                Smart::Model::Read scope{ model };
                Assert::AreEqual(before, candidates(model));
                Assert::IsTrue(before.size() > 200);
            }
            // The second process finds nothing to do.
            upgrades.again();
            Smart::upgradeDatabase();
            Assert::AreEqual(1, upgrades.wait());
        }

        TEST_METHOD(UpgradeDoesNotStopTheCallerAndTriesAgainAfterAFailure)
        {
            Profile profile;
            profile.version3();
            Upgrades upgrades;
            Text rows;
            {
                Connection db(profile.lime());
                rows = learned(db);
                db.run("BEGIN IMMEDIATE");
                LARGE_INTEGER start;
                QueryPerformanceCounter(&start);
                Smart::upgradeDatabase();
                const double time = milliseconds(start);
                Assert::IsTrue(time < 20, std::to_wstring(time).c_str());
                // Candidates stay available while the upgrade waits.
                Smart::Model model({}, {}, false);
                Assert::AreEqual(9, model.lookup(L"", L"天氣").uses);
                Assert::AreEqual(0, upgrades.wait());
                db.run("COMMIT");
                Assert::AreEqual(Text(L"3\n"), db.rows("PRAGMA user_version"));
                Assert::AreEqual(rows, learned(db));
            }
            // The same process does not try again.
            Smart::upgradeDatabase();
            Assert::AreEqual(0, upgrades.wait());
            {
                Smart::Model model({}, {}, false);
                Assert::IsTrue(model.learnChoices({ L"失敗後學習" }));
            }
            upgrades.again();
            Smart::upgradeDatabase();
            Assert::AreEqual(2, upgrades.wait());
            Connection db(profile.lime());
            Assert::AreEqual(Text(L"1\n"), db.rows(u8"SELECT userscore FROM ngram WHERE word='失敗後學習'"));
        }

        TEST_METHOD(UpgradeIgnoresLocalAppDataDatabase)
        {
            Profile profile;
            profile.version3();
            Upgrades upgrades;
            const auto local = profile.root / L"local\\DIME\\lime.db";
            fs::rename(profile.lime(), local);
            Smart::upgradeDatabase();
            Assert::AreEqual(-1, upgrades.wait());
            Assert::IsTrue(fs::exists(local));
            Assert::IsFalse(fs::exists(profile.lime()));
            fs::rename(local, profile.lime());
            // The installed database of an earlier DIME has no LIME tables. Its model is in use, so there is nothing to do.
            fs::copy_file(profile.lime(), profile.seed(), fs::copy_options::overwrite_existing);
            Smart::upgradeDatabase();
            Assert::AreEqual(1, upgrades.wait());
            Connection db(profile.lime());
            Assert::AreEqual(Text(L"3\n"), db.rows("PRAGMA user_version"));
        }

        TEST_METHOD(LearningDuringTheUpgradeIsNotLost)
        {
            Profile profile;
            profile.version3();
            Upgrades upgrades;
            Smart::upgradeDatabase();
            double longest = 0;
            for (int n = 0; n < 20; ++n)
            {
                LARGE_INTEGER start;
                QueryPerformanceCounter(&start);
                Smart::remember({ L"升級中學習" }, {}, 4);
                const double time = milliseconds(start);
                if (time > longest) longest = time;
                Sleep(10);
            }
            int result = upgrades.wait();
            Smart::LearningQueue::get().wait();
            // On a busy PC the upgrade can stop, because it waits one second for the database. The next process tries again.
            for (int round = 0; round < 2 && result == 0; ++round)
            {
                upgrades.again();
                Smart::upgradeDatabase();
                result = upgrades.wait();
            }
            Assert::AreEqual(2, result);
            Connection db(profile.lime());
            Assert::AreEqual(Text(L"20\n"), db.rows(u8"SELECT userscore FROM ngram WHERE word='升級中學習'"));
            Assert::IsTrue(longest < 20, std::to_wstring(longest).c_str());
        }
#endif

        TEST_METHOD(ReadWaitsForAShortLockOnly)
        {
            Profile profile;
            Smart::Model model;
            Smart::Buffer buffer;
            Assert::IsTrue(bool(model));
            Connection other(profile.lime());
            const auto read = [&](double& time)
            {
                LARGE_INTEGER start;
                QueryPerformanceCounter(&start);
                const bool result = Smart::beginRead(buffer, model);
                time = milliseconds(start);
                if (result) { Smart::Model::Read scope{ model }; }
                return result;
            };
            double time = 0;
            bool result = false;
            // A commit on a busy disk. On a busy PC the lock can end after the limit, so the test tries three times.
            for (int round = 0; round < 3 && !result; ++round)
            {
                Smart::patience() = true;
                other.run("BEGIN EXCLUSIVE");
                std::thread commit([&] { Sleep(60); other.run("COMMIT"); });
                result = read(time);
                commit.join();
            }
            Assert::IsTrue(result, (L"short lock " + std::to_wstring(time)).c_str());
            // Another program keeps the lock. Only the first key tries again. One attempt can need 50 ms, because
            // each short sleep of SQLite takes up to 16 ms. A busy PC can delay each attempt, so the test measures three times.
            // A wrong limit fails each time.
            std::wstring late = L"-";
            for (int round = 0; round < 3 && !late.empty(); ++round)
            {
                late.clear();
                other.run("BEGIN EXCLUSIVE");
                const bool first = read(time);
                const double longest = time;
                const bool patient = Smart::patience();
                const bool second = read(time);
                other.run("COMMIT");
                Assert::IsFalse(first || second || patient);
                Assert::IsTrue(longest >= 100, (L"first key " + std::to_wstring(longest)).c_str());
                if (longest >= 250) late += L"first key " + std::to_wstring(longest) + L" ";
                if (time >= longest + 50) late += L"second key " + std::to_wstring(time);
                Assert::IsTrue(read(time) && Smart::patience());
            }
            Assert::IsTrue(late.empty(), late.c_str());
        }
    };
}
