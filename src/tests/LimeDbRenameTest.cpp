// LimeDbRenameTest.cpp - rename of the personal database from Phrase.db to lime.db
//
// The installer and DIME Settings use LimeDb::RenameInFolder.
// Smart::Model selects the database that DIME opens.
// Each test uses its own folder in %TEMP%.

#include "pch.h"
#include "CppUnitTest.h"

#ifndef DIME_UNIT_TESTING
#define DIME_UNIT_TESTING
#endif
#include "../SmartSelection.h"
#include "../LimeDbRename.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace DIMEIntegratedTests
{
    TEST_CLASS(LimeDbRenameTest)
    {
        using Text = std::wstring;

        // A new empty folder that the destructor removes with its contents.
        struct Folder
        {
            Text path;
            Folder()
            {
                wchar_t base[MAX_PATH] = {}, name[MAX_PATH] = {};
                Assert::IsTrue(GetTempPathW(MAX_PATH, base) > 0);
                Assert::IsTrue(GetTempFileNameW(base, L"lim", 0, name) != 0);
                DeleteFileW(name);
                Assert::IsTrue(CreateDirectoryW(name, nullptr) != 0);
                path = name;
            }
            ~Folder() { Clear(path); }
            static void Clear(const Text& dir)
            {
                WIN32_FIND_DATAW item = {};
                HANDLE find = FindFirstFileW((dir + L"\\*").c_str(), &item);
                if (find != INVALID_HANDLE_VALUE)
                {
                    do
                    {
                        const Text name = item.cFileName;
                        if (name == L"." || name == L"..") continue;
                        const Text child = dir + L"\\" + name;
                        // Remove a junction as a folder. Do not go into its target.
                        if (item.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) RemoveDirectoryW(child.c_str());
                        else if (item.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) Clear(child);
                        else DeleteFileW(child.c_str());
                    } while (FindNextFileW(find, &item));
                    FindClose(find);
                }
                RemoveDirectoryW(dir.c_str());
            }
            Text operator/(const wchar_t* name) const { return path + L"\\" + name; }
        };

        // Set one environment variable and restore it at the end of the scope.
        struct Environment
        {
            Text name, saved;
            bool had;
            Environment(const wchar_t* variable, const Text& value) : name(variable)
            {
                wchar_t old[MAX_PATH * 2] = {};
                const DWORD length = GetEnvironmentVariableW(variable, old, ARRAYSIZE(old));
                had = length > 0 && length < ARRAYSIZE(old);
                if (had) saved = old;
                Assert::IsTrue(SetEnvironmentVariableW(variable, value.c_str()) != 0);
            }
            ~Environment() { SetEnvironmentVariableW(name.c_str(), had ? saved.c_str() : nullptr); }
        };

        static void Write(const Text& path, const char* data)
        {
            HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            Assert::IsTrue(file != INVALID_HANDLE_VALUE);
            DWORD written = 0;
            Assert::IsTrue(WriteFile(file, data, DWORD(strlen(data)), &written, nullptr) != 0);
            CloseHandle(file);
        }

        static std::string Read(const Text& path)
        {
            HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
            if (file == INVALID_HANDLE_VALUE) return "<missing>";
            char data[64] = {};
            DWORD read = 0;
            ReadFile(file, data, sizeof(data) - 1, &read, nullptr);
            CloseHandle(file);
            return std::string(data, read);
        }

        static std::string Utf8(const Text& text)
        {
            std::string result(size_t(WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()), nullptr, 0, nullptr, nullptr)), 0);
            WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()), &result[0], int(result.size()), nullptr, nullptr);
            return result;
        }

        static bool Exists(const Text& path) { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }

        static void Directory(const Text& path) { Assert::IsTrue(CreateDirectoryW(path.c_str(), nullptr) != 0); }

        // The normalized \\?\ path, as the installer custom action gets it.
        static Text Normalized(const Text& dir)
        {
            HANDLE handle = CreateFileW(dir.c_str(), FILE_READ_ATTRIBUTES,
                FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
            Assert::IsTrue(handle != INVALID_HANDLE_VALUE);
            wchar_t path[LimeDb::kPathChars] = {};
            const DWORD length = GetFinalPathNameByHandleW(handle, path, LimeDb::kPathChars, FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
            CloseHandle(handle);
            Assert::IsTrue(length > 0 && length < DWORD(LimeDb::kPathChars));
            return path;
        }

        static void Junction(const Text& link, const Text& target)
        {
            Text command = L"cmd.exe /d /c mklink /J \"" + link + L"\" \"" + target + L"\"";
            STARTUPINFOW start = {};
            start.cb = sizeof(start);
            PROCESS_INFORMATION process = {};
            Assert::IsTrue(CreateProcessW(nullptr, &command[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &start, &process) != 0);
            WaitForSingleObject(process.hProcess, 30000);
            DWORD code = 1;
            GetExitCodeProcess(process.hProcess, &code);
            CloseHandle(process.hThread);
            CloseHandle(process.hProcess);
            Assert::AreEqual(0ul, code);
        }

        static Text Seed()
        {
            wchar_t directory[MAX_PATH] = {};
            const DWORD length = GetEnvironmentVariableW(L"DIME_TEST_INSTALLER_DIR", directory, MAX_PATH);
            Assert::IsTrue(length < MAX_PATH);
            if (length) return Text(directory) + L"\\lime.db";
            const Text source = _CRT_WIDE(__FILE__);
            return source.substr(0, source.find_last_of(L"\\/")) + L"\\..\\..\\installer\\lime.db";
        }

        static void AreEqual(LimeDb::Result expected, LimeDb::Result actual)
        {
            Assert::AreEqual(int(expected), int(actual), LimeDb::Describe(actual));
        }

    public:
        TEST_METHOD(RenameKeepsContentAndMovesJournalAndWal)
        {
            Folder dir;
            Write(dir / L"Phrase.db", "database");
            Write(dir / L"Phrase.db-journal", "journal");
            Write(dir / L"Phrase.db-wal", "wal");
            Write(dir / L"Phrase.db-shm", "shm");
            // The new names must stay in the folder of the database. They must
            // not depend on the current directory of the process.
            Folder elsewhere;
            wchar_t current[MAX_PATH] = {};
            Assert::IsTrue(GetCurrentDirectoryW(MAX_PATH, current) > 0);
            Assert::IsTrue(SetCurrentDirectoryW(elsewhere.path.c_str()) != 0);
            const LimeDb::Result result = LimeDb::RenameInFolder(dir.path.c_str());
            Assert::IsTrue(SetCurrentDirectoryW(current) != 0);
            AreEqual(LimeDb::Result::Renamed, result);
            for (const wchar_t* stray : { L"lime.db", L"lime.db-journal", L"lime.db-wal" })
                Assert::IsFalse(Exists(elsewhere / stray), stray);
            Assert::AreEqual(std::string("database"), Read(dir / L"lime.db"));
            Assert::AreEqual(std::string("journal"), Read(dir / L"lime.db-journal"));
            Assert::AreEqual(std::string("wal"), Read(dir / L"lime.db-wal"));
            for (const wchar_t* gone : { L"Phrase.db", L"Phrase.db-journal", L"Phrase.db-wal", L"Phrase.db-shm", L"lime.db-shm" })
                Assert::IsFalse(Exists(dir / gone), gone);
            // A second run has no work.
            AreEqual(LimeDb::Result::NoLegacyFile, LimeDb::RenameInFolder(dir.path.c_str()));
            Assert::AreEqual(std::string("database"), Read(dir / L"lime.db"));
        }

        TEST_METHOD(RenameNeverReplacesExistingLimeDb)
        {
            Folder dir;
            Write(dir / L"Phrase.db", "old");
            Write(dir / L"Phrase.db-journal", "old journal");
            Write(dir / L"lime.db", "current");
            AreEqual(LimeDb::Result::TargetExists, LimeDb::RenameInFolder(dir.path.c_str()));
            Assert::AreEqual(std::string("current"), Read(dir / L"lime.db"));
            Assert::AreEqual(std::string("old"), Read(dir / L"Phrase.db"));
            Assert::AreEqual(std::string("old journal"), Read(dir / L"Phrase.db-journal"));
            Assert::IsFalse(Exists(dir / L"lime.db-journal"));
        }

        TEST_METHOD(RenameWaitsWhileAnotherHandleIsOpen)
        {
            Folder dir;
            Write(dir / L"Phrase.db", "database");
            Write(dir / L"Phrase.db-journal", "journal");
            // SQLite opens the database with this share mode.
            HANDLE open = CreateFileW((dir / L"Phrase.db").c_str(), GENERIC_READ | GENERIC_WRITE,
                FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
            Assert::IsTrue(open != INVALID_HANDLE_VALUE);
            AreEqual(LimeDb::Result::Busy, LimeDb::RenameInFolder(dir.path.c_str(), false, 2));
            Assert::IsTrue(Exists(dir / L"Phrase.db") && Exists(dir / L"Phrase.db-journal"));
            Assert::IsFalse(Exists(dir / L"lime.db") || Exists(dir / L"lime.db-journal"));
            CloseHandle(open);
            AreEqual(LimeDb::Result::Renamed, LimeDb::RenameInFolder(dir.path.c_str()));
            Assert::AreEqual(std::string("journal"), Read(dir / L"lime.db-journal"));
        }

        TEST_METHOD(SettingsRetryRenamesCurrentUserDatabaseAfterItCloses)
        {
            Folder profile;
            Directory(profile / L"DIME");
            Environment local(L"LOCALAPPDATA", profile.path);
            const Text legacy = profile / L"DIME\\Phrase.db";
            const Text target = profile / L"DIME\\lime.db";
            Write(legacy, "database");
            HANDLE open = CreateFileW(legacy.c_str(), GENERIC_READ, FILE_SHARE_READ,
                nullptr, OPEN_EXISTING, 0, nullptr);
            Assert::IsTrue(open != INVALID_HANDLE_VALUE);
            const auto busy = LimeDb::RenameCurrentUserDatabase(1);
            CloseHandle(open);
            AreEqual(LimeDb::Result::Busy, busy);
            Assert::AreEqual(std::string("database"), Read(legacy));
            Assert::IsFalse(Exists(target));
            AreEqual(LimeDb::Result::Renamed, LimeDb::RenameCurrentUserDatabase(1));
            Assert::AreEqual(std::string("database"), Read(target));
            Assert::IsFalse(Exists(legacy));
        }

        TEST_METHOD(SettingsRetryPreservesBothDatabasesWhenTargetExists)
        {
            Folder profile;
            Directory(profile / L"DIME");
            Environment local(L"LOCALAPPDATA", profile.path);
            const Text legacy = profile / L"DIME\\Phrase.db";
            const Text target = profile / L"DIME\\lime.db";
            AreEqual(LimeDb::Result::NoLegacyFile, LimeDb::RenameCurrentUserDatabase(1));
            Write(legacy, "legacy");
            Write(target, "current");
            AreEqual(LimeDb::Result::TargetExists, LimeDb::RenameCurrentUserDatabase(1));
            Assert::AreEqual(std::string("legacy"), Read(legacy));
            Assert::AreEqual(std::string("current"), Read(target));
        }

        TEST_METHOD(RenameHandlesFilesOfAnInterruptedRun)
        {
            Folder dir;
            // An earlier run moved the journal and stopped before the database.
            Write(dir / L"Phrase.db", "database");
            Write(dir / L"lime.db-journal", "moved journal");
            // Both names exist: the file with the old name belongs to the database. The other file stays with a new name.
            Write(dir / L"Phrase.db-wal", "live wal");
            Write(dir / L"lime.db-wal", "other wal");
            Write(dir / L"lime.db-wal.old1", "earlier wal");
            AreEqual(LimeDb::Result::Renamed, LimeDb::RenameInFolder(dir.path.c_str()));
            Assert::AreEqual(std::string("database"), Read(dir / L"lime.db"));
            Assert::AreEqual(std::string("moved journal"), Read(dir / L"lime.db-journal"));
            Assert::AreEqual(std::string("live wal"), Read(dir / L"lime.db-wal"));
            Assert::AreEqual(std::string("other wal"), Read(dir / L"lime.db-wal.old2"));
            Assert::AreEqual(std::string("earlier wal"), Read(dir / L"lime.db-wal.old1"));
            Assert::IsFalse(Exists(dir / L"Phrase.db") || Exists(dir / L"Phrase.db-wal"));
        }

        // A rename stopped after it moved the log. The next program uses Phrase.db before the rename runs again.
        TEST_METHOD(ProfileDatabaseTakesTheLogOfAStoppedRenameBack)
        {
            for (const wchar_t* log : { L"-wal", L"-journal" })
            {
                Folder dir;
                Write(dir / L"Phrase.db", "database");
                const Text moved = dir / (Text(L"lime.db") + log).c_str(), original = dir / (Text(L"Phrase.db") + log).c_str();
                Write(moved, "last selections");
                {
                    // Another program has the database open: no change.
                    HANDLE open = CreateFileW((dir / L"Phrase.db").c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
                    Assert::IsTrue(open != INVALID_HANDLE_VALUE);
                    bool legacy = false;
                    Smart::profileDatabase(dir.path, legacy);
                    CloseHandle(open);
                    Assert::IsTrue(legacy && Exists(moved) && !Exists(original));
                }
                bool legacy = false;
                Assert::AreEqual(dir / L"Phrase.db", Smart::profileDatabase(dir.path, legacy));
                Assert::IsTrue(legacy);
                Assert::AreEqual(std::string("last selections"), Read(original), log);
                Assert::IsFalse(Exists(moved), log);
                // Each name has a file: both stay.
                Write(moved, "unknown");
                Smart::profileDatabase(dir.path, legacy);
                Assert::AreEqual(std::string("last selections"), Read(original), log);
                Assert::AreEqual(std::string("unknown"), Read(moved), log);
            }
        }

        // The same with SQLite: the log has the only copy of a row.
        TEST_METHOD(AStoppedRenameLosesNoSelection)
        {
            Folder dir;
            Smart::Sql sql;
            Assert::IsTrue(sql.available());
            sqlite3* first = nullptr;
            Assert::AreEqual(0, sql.open_v2(Utf8(dir / L"first.db").c_str(), &first, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr));
            Assert::AreEqual(0, sql.exec(first, "PRAGMA journal_mode=WAL; PRAGMA wal_autocheckpoint=0; CREATE TABLE t(a); INSERT INTO t VALUES(7);", nullptr, nullptr, nullptr));
            // A copy of the open files is the state after a power failure. The log already has its new name.
            Assert::IsTrue(CopyFileW((dir / L"first.db").c_str(), (dir / L"Phrase.db").c_str(), TRUE) != 0);
            Assert::IsTrue(CopyFileW((dir / L"first.db-wal").c_str(), (dir / L"lime.db-wal").c_str(), TRUE) != 0);
            sql.close(first);
            bool legacy = false;
            const Text file = Smart::profileDatabase(dir.path, legacy);
            sqlite3* second = nullptr;
            Assert::AreEqual(0, sql.open_v2(Utf8(file).c_str(), &second, SQLITE_OPEN_READWRITE, nullptr));
            sqlite3_stmt* query = nullptr;
            const int prepared = sql.prepare_v2(second, "SELECT a FROM t", -1, &query, nullptr);
            const int row = prepared ? 0 : sql.step(query);
            const int value = row == SQLITE_ROW ? sql.column_int(query, 0) : 0;
            sql.finalize(query);
            sql.close(second);
            Assert::AreEqual(7, value);
        }

        TEST_METHOD(RenameReportsMissingAndUnusableFiles)
        {
            Folder dir;
            AreEqual(LimeDb::Result::NoLegacyFile, LimeDb::RenameInFolder(dir.path.c_str()));
            AreEqual(LimeDb::Result::NoLegacyFile, LimeDb::RenameInFolder((dir / L"absent").c_str()));
            // A folder with the name of the database is not a database.
            Directory(dir / L"Phrase.db");
            AreEqual(LimeDb::Result::Failed, LimeDb::RenameInFolder(dir.path.c_str()));
            Assert::IsTrue(Exists(dir / L"Phrase.db"));
            Assert::IsFalse(Exists(dir / L"lime.db"));
        }

        TEST_METHOD(VerifiedRenameStaysInTheProfile)
        {
            Folder root;
            Directory(root / L"profile");
            Directory(root / L"profile\\AppData");
            Directory(root / L"profile\\AppData\\Local");
            Directory(root / L"profile\\AppData\\Local\\DIME");
            Write(root / L"profile\\AppData\\Local\\DIME\\Phrase.db", "database");
            Write(root / L"profile\\AppData\\Local\\DIME\\Phrase.db-journal", "journal");
            const Text folder = Normalized(root / L"profile") + L"\\AppData\\Local\\DIME";
            AreEqual(LimeDb::Result::Renamed, LimeDb::RenameInFolder(folder.c_str(), true));
            Assert::AreEqual(std::string("database"), Read(root / L"profile\\AppData\\Local\\DIME\\lime.db"));
            Assert::AreEqual(std::string("journal"), Read(root / L"profile\\AppData\\Local\\DIME\\lime.db-journal"));
        }

        TEST_METHOD(VerifiedRenameDoesNotFollowJunction)
        {
            Folder root;
            // The profile sends AppData\Local to a folder outside the profile.
            Directory(root / L"outside");
            Directory(root / L"outside\\DIME");
            Write(root / L"outside\\DIME\\Phrase.db", "not in the profile");
            Directory(root / L"profile");
            Directory(root / L"profile\\AppData");
            Junction(root / L"profile\\AppData\\Local", root / L"outside");
            Assert::IsTrue(Exists(root / L"profile\\AppData\\Local\\DIME\\Phrase.db"));
            const Text folder = Normalized(root / L"profile") + L"\\AppData\\Local\\DIME";
            AreEqual(LimeDb::Result::Unsafe, LimeDb::RenameInFolder(folder.c_str(), true));
            Assert::AreEqual(std::string("not in the profile"), Read(root / L"outside\\DIME\\Phrase.db"));
            Assert::IsFalse(Exists(root / L"outside\\DIME\\lime.db"));
            // Without verification the owner of the folder gets the rename.
            AreEqual(LimeDb::Result::Renamed, LimeDb::RenameInFolder((root / L"profile\\AppData\\Local\\DIME").c_str()));
            Assert::AreEqual(std::string("not in the profile"), Read(root / L"outside\\DIME\\lime.db"));
        }

        TEST_METHOD(ProfileDatabaseSelectsTheFileName)
        {
            Folder dir;
            bool legacy = true;
            Assert::IsTrue(Smart::profileDatabase(dir.path, legacy) == dir / L"lime.db");
            Assert::IsFalse(legacy);
            Write(dir / L"Phrase.db", "old");
            Assert::IsTrue(Smart::profileDatabase(dir.path, legacy) == dir / L"Phrase.db");
            Assert::IsTrue(legacy);
            Write(dir / L"lime.db", "current");
            Assert::IsTrue(Smart::profileDatabase(dir.path, legacy) == dir / L"lime.db");
            Assert::IsFalse(legacy);
            Assert::IsTrue(DeleteFileW((dir / L"Phrase.db").c_str()) != 0);
            Assert::IsTrue(Smart::profileDatabase(dir.path, legacy) == dir / L"lime.db");
            Assert::IsFalse(legacy);
        }

        // An upgraded profile has only Phrase.db until the rename runs.
        // DIME must use that file and must not make lime.db from the seed.
        TEST_METHOD(ModelUsesPhraseDbUntilTheRenameThenLimeDb)
        {
            Folder root;
            Directory(root / L"program");
            Directory(root / L"program\\DIME");
            Directory(root / L"local");
            Directory(root / L"local\\DIME");
            Assert::IsTrue(CopyFileW(Seed().c_str(), (root / L"program\\DIME\\lime.db").c_str(), TRUE) != 0);
            Assert::IsTrue(CopyFileW(Seed().c_str(), (root / L"local\\DIME\\Phrase.db").c_str(), TRUE) != 0);
            SetFileAttributesW((root / L"local\\DIME\\Phrase.db").c_str(), FILE_ATTRIBUTE_NORMAL);
            Environment program(L"ProgramW6432", root / L"program");
            Environment program32(L"ProgramFiles", root / L"program");
            Environment local(L"LOCALAPPDATA", root / L"local");
            const Text folder = root / L"local\\DIME";
            const Smart::Text word = L"改名測試詞";
            {
                Smart::Model model({}, {}, false);
                Assert::IsTrue(bool(model));
                Assert::AreEqual(0, model.lookup(L"", word).uses);
                Assert::IsTrue(model.learnChoices({ word }));
                Assert::IsFalse(Exists(root / L"local\\DIME\\lime.db"));
                // The open connection keeps the file. The rename reports this and changes no file.
                AreEqual(LimeDb::Result::Busy, LimeDb::RenameInFolder(folder.c_str(), false, 1));
                Assert::IsTrue(Exists(root / L"local\\DIME\\Phrase.db"));
                Assert::IsFalse(Exists(root / L"local\\DIME\\lime.db"));
            }
            AreEqual(LimeDb::Result::Renamed, LimeDb::RenameInFolder(folder.c_str()));
            {
                Smart::Model model({}, {}, false);
                Assert::IsTrue(bool(model));
                Assert::AreEqual(1, model.lookup(L"", word).uses);
                Assert::IsTrue(model.learnChoices({ word }));
            }
            Assert::IsFalse(Exists(root / L"local\\DIME\\Phrase.db"));
            {
                Smart::Model model({}, {}, false);
                Assert::AreEqual(2, model.lookup(L"", word).uses);
            }
        }

        TEST_METHOD(ModelMakesLimeDbForNewProfileAndIgnoresOldFileWhenBothExist)
        {
            Folder root;
            Directory(root / L"program");
            Directory(root / L"program\\DIME");
            Directory(root / L"local");
            Assert::IsTrue(CopyFileW(Seed().c_str(), (root / L"program\\DIME\\lime.db").c_str(), TRUE) != 0);
            Environment program(L"ProgramW6432", root / L"program");
            Environment program32(L"ProgramFiles", root / L"program");
            Environment local(L"LOCALAPPDATA", root / L"local");
            {
                Smart::Model model({}, {}, false);
                Assert::IsTrue(bool(model));
                Assert::IsTrue(model.learnChoices({ L"新設定檔" }));
            }
            Assert::IsTrue(Exists(root / L"local\\DIME\\lime.db"));
            Assert::IsFalse(Exists(root / L"local\\DIME\\Phrase.db"));
            // An old DIME.dll can make Phrase.db again. lime.db stays the database.
            Write(root / L"local\\DIME\\Phrase.db", "made again by an old DIME.dll");
            {
                Smart::Model model({}, {}, false);
                Assert::IsTrue(bool(model));
                Assert::AreEqual(1, model.lookup(L"", L"新設定檔").uses);
            }
            AreEqual(LimeDb::Result::TargetExists, LimeDb::RenameInFolder((root / L"local\\DIME").c_str()));
            Assert::AreEqual(std::string("made again by an old DIME.dll"), Read(root / L"local\\DIME\\Phrase.db"));
        }
    };
}
