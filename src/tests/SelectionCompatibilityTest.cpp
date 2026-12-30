#include "pch.h"
#include "DIMESettings/CLI.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace DIMEIntegratedTests
{
    TEST_CLASS(SelectionCompatibilityTest)
    {
        static std::wstring ConfigPath()
        {
            WCHAR roaming[MAX_PATH] = {};
            Assert::IsTrue(SHGetSpecialFolderPathW(nullptr, roaming, CSIDL_APPDATA, FALSE) != FALSE);
            return std::wstring(roaming) + L"\\DIME\\GenericConfig.ini";
        }

    public:
        TEST_METHOD_INITIALIZE(ResetConfig)
        {
            Assert::AreEqual(0, RunCLI(L"--mode generic --reset --silent"));
        }

        TEST_METHOD_CLEANUP(RemoveConfig)
        {
            DeleteFileW(ConfigPath().c_str());
        }

        TEST_METHOD(Issue215_LegacySettingsUseContextualPreselection)
        {
            const auto path = ConfigPath();
            FILE* config = nullptr;
            Assert::AreEqual(0, _wfopen_s(&config, path.c_str(), L"w, ccs=UTF-16LE"));
            fputws(L"[Config]\nPreselectCandidate = 2\nSmartBufferMode = invalid\nFontSize = 17\n", config);
            Assert::AreEqual(0, fclose(config));

            // The first load can create the Dayi file. The second load reads it.
            CConfig::LoadConfig(IME_MODE::IME_MODE_DAYI);
            CConfig::LoadConfig(IME_MODE::IME_MODE_DAYI);
            bool loaded = false;
            Assert::IsTrue(CConfig::LoadConfig(IME_MODE::IME_MODE_GENERIC, &loaded) != FALSE);
            Assert::IsTrue(loaded);
            Assert::AreEqual(1, CConfig::GetPreselectCandidate());
            Assert::AreEqual(17u, CConfig::GetFontSize());
        }

        TEST_METHOD(Issue215_CliAcceptsOlderPreselectValue)
        {
            Assert::AreEqual(0, RunCLI(L"--mode generic --set PreselectCandidate 2 --silent"));

            WCHAR value[8] = {};
            GetPrivateProfileStringW(L"Config", L"PreselectCandidate", L"", value, ARRAYSIZE(value), ConfigPath().c_str());
            Assert::AreEqual(L"1", value);
        }

        TEST_METHOD(Issue215_CliRejectsRemovedKey)
        {
            Assert::AreEqual(1, RunCLI(L"--mode generic --get SmartBufferMode --silent"));
            Assert::AreEqual(1, RunCLI(L"--mode generic --set FontSize 17 --set SmartBufferMode 0 --silent"));

            WCHAR value[8] = {};
            GetPrivateProfileStringW(L"Config", L"FontSize", L"", value, ARRAYSIZE(value), ConfigPath().c_str());
            Assert::AreEqual(L"12", value);
        }
    };
}
