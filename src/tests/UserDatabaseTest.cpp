// UserDatabaseTest.cpp
//
// Tests for UserDatabase.h: the move of lime.db to %APPDATA%\DIME\Database and
// the access of an AppContainer to it.
// Each test sets APPDATA, LOCALAPPDATA and ProgramW6432 to its own folder in %TEMP%.

#include "pch.h"
#include <aclapi.h>
#include <userenv.h>
#include <securityappcontainer.h>
#include <filesystem>
#include "..\SmartSelection.h"

#pragma comment(lib, "userenv.lib")

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
namespace fs = std::filesystem;

namespace DIMETests
{
    TEST_CLASS(UserDatabaseTest)
    {
        struct Variable
        {
            std::wstring name, saved;
            bool had;
            Variable(const wchar_t* variable, const std::wstring& value) : name(variable)
            {
                wchar_t old[MAX_PATH * 2] = {};
                const DWORD length = GetEnvironmentVariableW(variable, old, ARRAYSIZE(old));
                had = length > 0 && length < ARRAYSIZE(old);
                if (had) saved = old;
                Assert::IsTrue(SetEnvironmentVariableW(variable, value.c_str()) != 0);
            }
            ~Variable() { SetEnvironmentVariableW(name.c_str(), had ? saved.c_str() : nullptr); }
        };

        static fs::path Seed()
        {
            wchar_t directory[MAX_PATH] = {};
            const DWORD length = GetEnvironmentVariableW(L"DIME_TEST_INSTALLER_DIR", directory, MAX_PATH);
            Assert::IsTrue(length < MAX_PATH);
            if (length) return fs::path(directory) / L"lime.db";
            return fs::path(_CRT_WIDE(__FILE__)).parent_path().parent_path().parent_path() / L"installer\\lime.db";
        }

        struct Profile
        {
            fs::path root;
            std::unique_ptr<Variable> roaming, local, programs, programs32;
            Profile()
            {
                static int count = 0;
                root = fs::temp_directory_path() / (L"DimeUserDb-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(++count));
                fs::create_directories(root / L"programs\\DIME");
                fs::create_directories(root / L"local\\DIME");
                fs::create_directories(root / L"roaming");
                roaming = std::make_unique<Variable>(L"APPDATA", (root / L"roaming").wstring());
                local = std::make_unique<Variable>(L"LOCALAPPDATA", (root / L"local").wstring());
                programs = std::make_unique<Variable>(L"ProgramW6432", (root / L"programs").wstring());
                programs32 = std::make_unique<Variable>(L"ProgramFiles", (root / L"programs").wstring());
                fs::copy_file(Seed(), root / L"programs\\DIME\\lime.db");
            }
            ~Profile()
            {
                std::error_code error;
                fs::remove_all(root, error);
            }
            fs::path Old() const { return root / L"local\\DIME\\lime.db"; }
            fs::path New() const { return root / L"roaming\\DIME\\Database\\lime.db"; }
            fs::path OldBackup() const { return root / L"local\\DIME\\BeforeRestore-20270101-000000.limedb"; }
            fs::path NewBackup() const { return root / L"roaming\\DIME\\Database\\Safety\\BeforeRestore-20270101-000000.limedb"; }

            // The database of the earlier place, with one learned word.
            void Learned(const wchar_t* word) const
            {
                if (!fs::exists(Old()))
                {
                    fs::copy_file(Seed(), Old());
                    SetFileAttributesW(Old().c_str(), FILE_ATTRIBUTE_NORMAL);
                }
                Smart::Model model(Old().wstring(), {}, false);
                Assert::IsTrue(bool(model));
                Assert::IsTrue(model.learnChoices({ word }));
            }
        };

        static int Uses(const fs::path& file, const wchar_t* word)
        {
            Smart::Model model(file.wstring(), {}, true);
            Assert::IsTrue(bool(model));
            return model.lookup(L"", word).uses;
        }

        static void Write(const fs::path& path, const char* data)
        {
            HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            Assert::IsTrue(file != INVALID_HANDLE_VALUE);
            DWORD written = 0;
            Assert::IsTrue(WriteFile(file, data, DWORD(strlen(data)), &written, nullptr) != 0);
            CloseHandle(file);
        }

        static bool CanOpen(const fs::path& path, DWORD access)
        {
            const HANDLE file = CreateFileW(path.c_str(), access, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
            if (file == INVALID_HANDLE_VALUE) return false;
            CloseHandle(file);
            return true;
        }

        // Run the calls of this thread with the token of an AppContainer of the current user.
        struct AppContainer
        {
            PSID sid = nullptr;
            HANDLE token = nullptr, impersonation = nullptr;
            AppContainer()
            {
                Assert::IsTrue(SUCCEEDED(DeriveAppContainerSidFromAppContainerName(L"DIME.UserDatabaseTest", &sid)));
                HANDLE process = nullptr;
                Assert::IsTrue(OpenProcessToken(GetCurrentProcess(), TOKEN_ALL_ACCESS, &process) != 0);
                SECURITY_CAPABILITIES capabilities = { sid, nullptr, 0, 0 };
                typedef BOOL(WINAPI* Create)(HANDLE, PSECURITY_CAPABILITIES, PHANDLE);
                const auto create = reinterpret_cast<Create>(GetProcAddress(GetModuleHandleW(L"kernelbase.dll"), "CreateAppContainerToken"));
                Assert::IsNotNull(reinterpret_cast<void*>(create));
                Assert::IsTrue(create(process, &capabilities, &token) != 0);
                CloseHandle(process);
                Assert::IsTrue(DuplicateTokenEx(token, TOKEN_ALL_ACCESS, nullptr, SecurityImpersonation, TokenImpersonation, &impersonation) != 0);
            }
            void Enter() { Assert::IsTrue(SetThreadToken(nullptr, impersonation) != 0); }
            void Leave() { SetThreadToken(nullptr, nullptr); }
            ~AppContainer()
            {
                Leave();
                if (impersonation) CloseHandle(impersonation);
                if (token) CloseHandle(token);
                if (sid) FreeSid(sid);
            }
        };

    public:
        TEST_METHOD(MoveKeepsLearnedWordsAndSafetyBackups)
        {
            Profile profile;
            profile.Learned(L"搬移測試詞");
            Write(profile.OldBackup(), "backup");
            Assert::IsTrue(UserDb::Current().path == profile.Old().wstring());
            Assert::IsTrue(UserDb::MoveToRoaming() == UserDb::Result::Moved);
            Assert::IsFalse(fs::exists(profile.Old()));
            Assert::IsFalse(fs::exists(profile.OldBackup()));
            Assert::IsTrue(fs::exists(profile.NewBackup()));
            Assert::IsTrue(UserDb::Current().path == profile.New().wstring());
            Assert::AreEqual(1, Uses(profile.New(), L"搬移測試詞"));
            Assert::IsTrue(UserDb::MoveToRoaming() == UserDb::Result::Nothing);
        }

        TEST_METHOD(MoveWaitsForAProcessThatUsesTheDatabase)
        {
            Profile profile;
            profile.Learned(L"使用中");
            const HANDLE open = CreateFileW(profile.Old().c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                nullptr, OPEN_EXISTING, 0, nullptr);
            Assert::IsTrue(open != INVALID_HANDLE_VALUE);
            const auto busy = UserDb::MoveToRoaming();
            CloseHandle(open);
            Assert::IsTrue(busy == UserDb::Result::Busy);
            Assert::IsTrue(fs::exists(profile.Old()));
            Assert::IsFalse(fs::exists(profile.New()));
            Assert::IsTrue(UserDb::MoveToRoaming() == UserDb::Result::Moved);
        }

        TEST_METHOD(MoveCompletesAfterAnInterruption)
        {
            Profile profile;
            profile.Learned(L"中斷");
            Assert::IsTrue(UserDb::PrepareFolders());
            // Stopped during the copy: a part of a temporary file stays.
            const fs::path temporary = profile.New().wstring() + L".move-1";
            Write(temporary, "part");
            Assert::IsTrue(UserDb::MoveToRoaming() == UserDb::Result::Moved);
            Assert::IsFalse(fs::exists(temporary));
            // Stopped before the deletion: both files are the same.
            fs::copy_file(profile.New(), profile.Old());
            Assert::IsTrue(UserDb::MoveToRoaming() == UserDb::Result::Moved);
            Assert::IsFalse(fs::exists(profile.Old()));
            Assert::AreEqual(1, Uses(profile.New(), L"中斷"));
        }

        TEST_METHOD(MoveKeepsBothWhenTheFilesDiffer)
        {
            Profile profile;
            profile.Learned(L"舊的");
            Assert::IsTrue(UserDb::MoveToRoaming() == UserDb::Result::Moved);
            profile.Learned(L"舊版程式");
            Assert::IsTrue(UserDb::MoveToRoaming() == UserDb::Result::Kept);
            Assert::AreEqual(1, Uses(profile.Old(), L"舊版程式"));
            Assert::AreEqual(1, Uses(profile.New(), L"舊的"));
            Assert::IsTrue(UserDb::Current().path == profile.New().wstring());
        }

        TEST_METHOD(MoveKeepsTheContentOfAWriteAheadLog)
        {
            Profile profile;
            const fs::path work = profile.root / L"work.db";
            fs::copy_file(Seed(), work);
            SetFileAttributesW(work.c_str(), FILE_ATTRIBUTE_NORMAL);
            HMODULE module = LoadLibraryExW(L"winsqlite3.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
            const auto open = reinterpret_cast<decltype(&sqlite3_open_v2)>(GetProcAddress(module, "sqlite3_open_v2"));
            const auto exec = reinterpret_cast<decltype(&sqlite3_exec)>(GetProcAddress(module, "sqlite3_exec"));
            const auto close = reinterpret_cast<decltype(&sqlite3_close)>(GetProcAddress(module, "sqlite3_close"));
            sqlite3* database = nullptr;
            Assert::AreEqual(SQLITE_OK, open(work.u8string().c_str(), &database, SQLITE_OPEN_READWRITE, nullptr));
            Assert::AreEqual(SQLITE_OK, exec(database, "PRAGMA journal_mode=WAL;PRAGMA wal_autocheckpoint=0;"
                "INSERT OR REPLACE INTO ngram(context,word,userscore) VALUES('','wal-only',7)", nullptr, nullptr, nullptr));
            // A process that stopped leaves the database and its log.
            fs::copy_file(work, profile.Old());
            fs::copy_file(work.wstring() + L"-wal", profile.Old().wstring() + L"-wal");
            close(database);
            FreeLibrary(module);
            Assert::IsTrue(UserDb::MoveToRoaming() == UserDb::Result::Moved);
            Assert::IsFalse(fs::exists(profile.Old().wstring() + L"-wal"));
            Assert::AreEqual(7, Uses(profile.New(), L"wal-only"));
        }

        TEST_METHOD(AppContainerReadsTheMovedDatabaseAndCannotChangeIt)
        {
            Profile profile;
            profile.Learned(L"沙箱詞");
            Write(profile.OldBackup(), "backup");
            AppContainer sandbox;
            sandbox.Enter();
            const bool before = CanOpen(profile.Old(), GENERIC_READ);
            sandbox.Leave();
            Assert::IsFalse(before, L"The earlier place is not readable.");
            Assert::IsTrue(UserDb::MoveToRoaming() == UserDb::Result::Moved);

            const fs::path folder = profile.New().parent_path();
            sandbox.Enter();
            const bool read = CanOpen(profile.New(), GENERIC_READ);
            const bool write = CanOpen(profile.New(), FILE_WRITE_DATA) || CanOpen(profile.New(), FILE_APPEND_DATA);
            const bool remove = CanOpen(profile.New(), DELETE);
            const bool permissions = CanOpen(profile.New(), WRITE_DAC);
            const bool create = CanOpen(folder, FILE_ADD_FILE) || CanOpen(folder, FILE_DELETE_CHILD);
            const bool backup = CanOpen(profile.NewBackup(), GENERIC_READ);
            int uses = -1;
            {
                Smart::Model model(profile.New().wstring(), {}, true);
                if (model) uses = model.lookup(L"", L"沙箱詞").uses;
            }
            sandbox.Leave();
            Assert::IsTrue(read);
            Assert::IsFalse(write);
            Assert::IsFalse(remove);
            Assert::IsFalse(permissions);
            Assert::IsFalse(create);
            Assert::IsFalse(backup);
            Assert::AreEqual(1, uses);
        }
    };
}
