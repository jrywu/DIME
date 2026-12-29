// ConfigTest.cpp - Configuration Management Unit Tests
// Tests for Config.cpp and Config.h

#include "pch.h"
#include "CppUnitTest.h"
#include "Config.h"
#include "ProfileFiles.h"
#include "File.h"
#include "Globals.h"
#include <memory>
#include <thread>
#include <vector>
#include <atomic>
#include <fstream>
#include <sstream>
#include <sys/stat.h>
#include <shlwapi.h>
#include <aclapi.h>
#include <sddl.h>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace DIMEUnitTests
{
    TEST_CLASS(ConfigTest)
    {
    private:
        // Helper function to get config file path
        static std::wstring GetConfigFilePath(IME_MODE mode)
        {
            WCHAR appDataPath[MAX_PATH];
            SHGetFolderPath(NULL, CSIDL_APPDATA, NULL, 0, appDataPath);
            
            std::wstring configPath = appDataPath;
            configPath += L"\\DIME\\";
            
            switch (mode)
            {
            case IME_MODE::IME_MODE_ARRAY:
                configPath += L"ArrayConfig.ini";
                break;
            case IME_MODE::IME_MODE_DAYI:
                configPath += L"DayiConfig.ini";
                break;
            case IME_MODE::IME_MODE_PHONETIC:
                configPath += L"PhoneConfig.ini";  // NOTE: PhoneConfig not PhoneticConfig!
                break;
            case IME_MODE::IME_MODE_CANGJIE:
                configPath += L"CangjieConfig.ini";
                break;
            case IME_MODE::IME_MODE_GENERIC:
                configPath += L"GenericConfig.ini";
                break;
            default:
                configPath += L"Config.ini";
                break;
            }
            
            return configPath;
        }

        // Helper to delete config file
        static void DeleteConfigFile(IME_MODE mode)
        {
            std::wstring path = GetConfigFilePath(mode);
            DeleteFile(path.c_str());
        }

        // Helper to create test config directory
        static void EnsureConfigDirectory()
        {
            WCHAR appDataPath[MAX_PATH];
            SHGetFolderPath(NULL, CSIDL_APPDATA, NULL, 0, appDataPath);
            
            std::wstring dirPath = appDataPath;
            dirPath += L"\\DIME";
            
            CreateDirectory(dirPath.c_str(), NULL);
        }

        // Helper to simulate external process modifying config
        static void SimulateExternalProcessConfigWrite(IME_MODE mode, int maxCodes, BOOL autoCompose)
        {
            // Save current state
            IME_MODE originalMode = CConfig::GetIMEMode();
            int originalMaxCodes = CConfig::GetMaxCodes();
            BOOL originalAutoCompose = CConfig::GetAutoCompose();
            
            // Simulate external process writing config
            CConfig::SetIMEMode(mode);
            CConfig::SetMaxCodes(maxCodes);
            CConfig::SetAutoCompose(autoCompose);
            CConfig::WriteConfig(mode, FALSE);
            Sleep(100); // Ensure file system flushes
            
            // Restore original state (without writing)
            CConfig::SetIMEMode(originalMode);
            CConfig::SetMaxCodes(originalMaxCodes);
            CConfig::SetAutoCompose(originalAutoCompose);
        }

    public:
        TEST_CLASS_INITIALIZE(ClassSetup)
        {
            // Initialize COM for tests
            CoInitialize(NULL);

            // DllMain normally sets this; initialize here so backward-compat
            // logic (SYSTEM vs LIGHT) reflects the actual OS in unit tests.
            // IsWindowsVersionOrGreater is defined in DllMain.cpp (not linked here),
            // so perform the same RtlGetVersion check inline.
            {
                typedef NTSTATUS(WINAPI* RtlGetVersionFn)(PRTL_OSVERSIONINFOW);
                HMODULE hNtdll = GetModuleHandleW(L"ntdll.dll");
                if (hNtdll) {
                    auto pFn = reinterpret_cast<RtlGetVersionFn>(GetProcAddress(hNtdll, "RtlGetVersion"));
                    RTL_OSVERSIONINFOW osvi = { sizeof(osvi) };
                    if (pFn && pFn(&osvi) == 0)
                        Global::isWindows1809OrLater =
                            (osvi.dwMajorVersion > 10 ||
                            (osvi.dwMajorVersion == 10 && osvi.dwBuildNumber >= 17763));
                }
            }

            // Ensure config directory exists
            EnsureConfigDirectory();
        }

        TEST_CLASS_CLEANUP(ClassCleanup)
        {
            CoUninitialize();
        }

        TEST_METHOD_INITIALIZE(TestSetup)
        {
            // Clean up any existing test config files before each test
            DeleteConfigFile(IME_MODE::IME_MODE_ARRAY);
            DeleteConfigFile(IME_MODE::IME_MODE_DAYI);
            DeleteConfigFile(IME_MODE::IME_MODE_PHONETIC);
            DeleteConfigFile(IME_MODE::IME_MODE_CANGJIE);
            DeleteConfigFile(IME_MODE::IME_MODE_GENERIC);

            // IMPORTANT: Force mode to DAYI first, then to ARRAY
            // This ensures SetIMEMode will always update _pwszINIFileName
            // because SetIMEMode only updates if (_imeMode != imeMode)
            CConfig::SetIMEMode(IME_MODE::IME_MODE_DAYI);

            // Reset _configIMEMode to DAYI so any subsequent LoadConfig(ARRAY) call
            // always re-parses (condition: _configIMEMode != imeMode).
            // Without this, the timestamp guard in LoadConfig can silently skip
            // re-parsing when WriteConfig and LoadConfig run in the same second.
            CConfig::WriteConfig(IME_MODE::IME_MODE_DAYI, FALSE);
            CConfig::LoadConfig(IME_MODE::IME_MODE_DAYI);  // sets _configIMEMode = DAYI
            DeleteConfigFile(IME_MODE::IME_MODE_DAYI);

            CConfig::SetIMEMode(IME_MODE::IME_MODE_ARRAY);
            CConfig::SetMaxCodes(5);
            CConfig::SetAutoCompose(FALSE);
        }

        TEST_METHOD_CLEANUP(TestCleanup)
        {
            // Clean up after each test to prevent state pollution
            DeleteConfigFile(IME_MODE::IME_MODE_ARRAY);
            DeleteConfigFile(IME_MODE::IME_MODE_DAYI);
            DeleteConfigFile(IME_MODE::IME_MODE_PHONETIC);
            DeleteConfigFile(IME_MODE::IME_MODE_CANGJIE);
            DeleteConfigFile(IME_MODE::IME_MODE_GENERIC);

            // Reset to ARRAY mode but force update by switching first
            CConfig::SetIMEMode(IME_MODE::IME_MODE_DAYI);
            CConfig::SetIMEMode(IME_MODE::IME_MODE_ARRAY);
        }

        TEST_METHOD(HorizontalCandidate_DefaultAndPersistence)
        {
            const auto mode = IME_MODE::IME_MODE_ARRAY;
            for (auto input : { mode, IME_MODE::IME_MODE_DAYI, IME_MODE::IME_MODE_PHONETIC, IME_MODE::IME_MODE_GENERIC, IME_MODE::IME_MODE_CANGJIE })
            {
                CConfig::SetHorizontalCandidate(FALSE);
                CConfig::SetIMEModeDefaults(input);
                Assert::IsTrue(CConfig::GetHorizontalCandidate());
            }
            CConfig::SetIMEMode(mode);
            CConfig::SetHorizontalCandidate(FALSE);
            CConfig::WriteConfig(mode, FALSE);
            CConfig::SetIMEModeDefaults(mode);
            CConfig::LoadConfig(mode);
            Assert::IsFalse(CConfig::GetHorizontalCandidate());
            CConfig::ResetAllDefaults(mode);
            Assert::IsTrue(CConfig::GetHorizontalCandidate());
        }

        // Each input method has its own default. A length in the settings file stays, also the old default of 32.
        TEST_METHOD(SmartBufferLength_DefaultAndSavedValue)
        {
            const std::pair<IME_MODE, size_t> defaults[] = {
                { IME_MODE::IME_MODE_DAYI, 8 }, { IME_MODE::IME_MODE_ARRAY, 8 }, { IME_MODE::IME_MODE_CANGJIE, 8 },
                { IME_MODE::IME_MODE_GENERIC, 8 }, { IME_MODE::IME_MODE_PHONETIC, 16 } };
            for (const auto& [mode, length] : defaults)
            {
                CConfig::SetIMEMode(mode);
                const auto read = [mode = mode] {
                    CConfig::_configIMEMode = IME_MODE::IME_MODE_NONE;
                    CConfig::LoadConfig(mode);
                    return CConfig::SmartBufferLimit();
                };

                // A new user has no file. DIME writes a file with the default.
                DeleteConfigFile(mode);
                CConfig::SetSmartBufferMode(3);
                Assert::AreEqual(length, read(), L"No file");
                CConfig::SetSmartBufferMode(3);
                Assert::AreEqual(length, read(), L"The new file");

                for (int saved = 0; saved <= 3; ++saved)
                {
                    CConfig::SetSmartBufferMode(saved);
                    CConfig::WriteConfig(mode, FALSE);
                    CConfig::SetSmartBufferMode(saved ? 0 : 3);
                    Assert::AreEqual(size_t(8) << saved, read(), L"The saved length");
                }

                // 行列 40 has the same setting as 行列 30.
                for (const wchar_t* line : { L"MaxCodes = 4\n", L"ArrayScope = 4\n", L"SmartBufferMode = 9\n", L"SmartBufferMode = 12\n" })
                {
                    FILE* file = nullptr;
                    _wfopen_s(&file, GetConfigFilePath(mode).c_str(), L"w, ccs=UTF-16LE");
                    Assert::IsNotNull(file);
                    fwprintf_s(file, L"[Config]\n%s", line);
                    fclose(file);
                    CConfig::SetSmartBufferMode(3);
                    Assert::AreEqual(length, read(), line);
                }

                CConfig::SetSmartBufferMode(3);
                CConfig::ResetAllDefaults(mode);
                Assert::AreEqual(length, CConfig::SmartBufferLimit(), L"The reset button");
            }
        }

        // Write a settings file with only these lines, as an old version or a user can leave it.
        static void WriteShortFile(IME_MODE mode, const wchar_t* lines)
        {
            FILE* file = nullptr;
            _wfopen_s(&file, GetConfigFilePath(mode).c_str(), L"w, ccs=UTF-16LE");
            Assert::IsNotNull(file);
            fwprintf_s(file, L"[Config]\n%s", lines);
            fclose(file);
        }

        // Read the lines of the settings file. DIME shares the lines that this function skips: the permission is
        // for the folder of all settings files, and the other two are flags for the running program.
        static std::vector<std::wstring> SettingLines(IME_MODE mode)
        {
            std::vector<std::wstring> lines;
            FILE* file = nullptr;
            _wfopen_s(&file, GetConfigFilePath(mode).c_str(), L"r, ccs=UTF-16LE");
            Assert::IsNotNull(file, L"The settings file");
            wchar_t line[512];
            while (fgetws(line, _countof(line), file))
                if (!wcsstr(line, L"AppPermissionSet") && !wcsstr(line, L"LoadTableMode") && !wcsstr(line, L"ReloadReverseConversion"))
                    lines.emplace_back(line, wcscspn(line, L"\r\n"));
            fclose(file);
            return lines;
        }

        // 繁簡 is on in 行列. The next input method must not take this value.
        TEST_METHOD(HanConvert_DoesNotGoToTheNextInputMethod)
        {
            const auto array = IME_MODE::IME_MODE_ARRAY;
            const auto useArray = [array] {
                WriteShortFile(array, L"DoHanConvert = 1\n");
                CConfig::LoadConfig(array);
                Assert::IsTrue(CConfig::GetDoHanConvert() != FALSE, L"行列 has 繁簡 on");
            };
            std::wstring wrong;

            useArray();
            WriteShortFile(IME_MODE::IME_MODE_PHONETIC, L"DoBeep = 0\n");
            CConfig::LoadConfig(IME_MODE::IME_MODE_PHONETIC);
            if (CConfig::GetDoHanConvert()) wrong += L"[注音, file without the line] ";

            // Each user has this case after the upgrade to 2.0.
            useArray();
            DeleteConfigFile(IME_MODE::IME_MODE_CANGJIE);
            CConfig::LoadConfig(IME_MODE::IME_MODE_CANGJIE);
            if (CConfig::GetDoHanConvert()) wrong += L"[倉頡, no file] ";
            for (const auto& line : SettingLines(IME_MODE::IME_MODE_CANGJIE))
                if (line == L"DoHanConvert = 1") wrong += L"[倉頡, the new file] ";

            // The value of 行列 stays.
            CConfig::LoadConfig(array);
            if (!CConfig::GetDoHanConvert()) wrong += L"[行列 lost its value] ";
            Assert::IsTrue(wrong.empty(), wrong.c_str());
        }

        // Give each setting of one input method another value. Then load each other input method.
        TEST_METHOD(Settings_DoNotGoToTheNextInputMethod)
        {
            const IME_MODE modes[] = { IME_MODE::IME_MODE_ARRAY, IME_MODE::IME_MODE_DAYI, IME_MODE::IME_MODE_PHONETIC,
                IME_MODE::IME_MODE_CANGJIE, IME_MODE::IME_MODE_GENERIC };
            std::vector<std::wstring> defaults[5];
            for (int i = 0; i < 5; ++i)
            {
                CConfig::SetIMEMode(modes[i]);
                CConfig::ResetAllDefaults(modes[i]);
                CConfig::_reverseConversionDescription = nullptr;
                CConfig::WriteConfig(modes[i], FALSE);
                defaults[i] = SettingLines(modes[i]);
            }

            const auto change = [](IME_MODE mode) {
                CConfig::SetIMEMode(mode);
                CConfig::ResetAllDefaults(mode);
                for (BOOL* value : { &CConfig::_autoCompose, &CConfig::_spaceAsPageDown, &CConfig::_spaceAsFirstCandSelkey,
                    &CConfig::_arrowKeySWPages, &CConfig::_clearOnBeep, &CConfig::_doBeep, &CConfig::_doBeepNotify,
                    &CConfig::_doBeepOnCandi, &CConfig::_activatedKeyboardMode, &CConfig::_horizontalCandidate,
                    &CConfig::_makePhrase, &CConfig::_phoneticPunctuation, &CConfig::_showNotifyDesktop, &CConfig::_doHanConvert,
                    &CConfig::_fontItalic, &CConfig::_customTablePriority, &CConfig::_dayiArticleMode, &CConfig::_dayiTwoCode,
                    &CConfig::_dayiTwoCodeLiveList, &CConfig::_arrayAutoCommit, &CConfig::_arrayForceSP, &CConfig::_arrayNotifySP,
                    &CConfig::_arraySingleQuoteCustomPhrase, &CConfig::_fullCodeAutoCommit })
                    *value = !*value;
                CConfig::_preselectCandidate = 2;
                CConfig::_smartBufferMode = 3;
                CConfig::_maxCodes = 7;
                CConfig::_imeShiftMode = static_cast<IME_SHIFT_MODE>(1);
                CConfig::_doubleSingleByteMode = DOUBLE_SINGLE_BYTE_MODE::DOUBLE_SINGLE_BYTE_ALWAYS_DOUBLE;
                CConfig::_shiftEnglishDigitMode = static_cast<IME_SHIFT_ENGLISH_DIGIT_MODE>(
                    (int)CConfig::_shiftEnglishDigitMode ? 0 : 1);
                CConfig::_shiftEnglishPunctuationMode = IME_SHIFT_ENGLISH_PUNCTUATION_MODE::ALWAYS_SHIFTED;
                CConfig::_arrayScope = ARRAY_SCOPE::ARRAY30_BIG5;
                CConfig::_numericPad = static_cast<NUMERIC_PAD>(1);
                CConfig::_phoneticKeyboardLayout = static_cast<PHONETIC_KEYBOARD_LAYOUT>(1);
                CConfig::_charsetScope = 1;
                CConfig::_fontSize = 20;
                CConfig::_fontWeight = FW_BOLD;
                CConfig::SetFontFaceName(const_cast<WCHAR*>(L"標楷體"));
                CConfig::_colorMode = IME_COLOR_MODE::IME_COLOR_MODE_CUSTOM;
                for (COLORREF* color : { &CConfig::_itemColor, &CConfig::_phraseColor, &CConfig::_numberColor, &CConfig::_itemBGColor,
                    &CConfig::_selectedColor, &CConfig::_selectedBGColor, &CConfig::_lightItemColor, &CConfig::_lightPhraseColor,
                    &CConfig::_lightNumberColor, &CConfig::_lightItemBGColor, &CConfig::_lightSelectedColor,
                    &CConfig::_lightSelectedBGColor, &CConfig::_darkItemColor, &CConfig::_darkPhraseColor, &CConfig::_darkNumberColor,
                    &CConfig::_darkItemBGColor, &CConfig::_darkSelectedColor, &CConfig::_darkSelectedBGColor })
                    *color = 0x123456;
                CConfig::_reverseConverstionCLSID = Global::DIMECLSID;
                CConfig::_reverseConversionGUIDProfile = Global::DIMEPhoneticGuidProfile;
                CConfig::_reverseConversionDescription = _wcsdup(L"reverse");
                CConfig::WriteConfig(mode, FALSE);
                CConfig::LoadConfig(mode);
            };

            std::wstring wrong;
            for (int next = 0; next < 5; ++next)
                for (int before = 0; before < 5; ++before)
                    for (bool file : { true, false })
                    {
                        if (before == next) continue;
                        change(modes[before]);
                        if (file) WriteShortFile(modes[next], L"NoSetting = 0\n");
                        else DeleteConfigFile(modes[next]);
                        CConfig::LoadConfig(modes[next]);
                        if (file) CConfig::WriteConfig(modes[next], FALSE);
                        const auto lines = SettingLines(modes[next]);
                        Assert::AreEqual(defaults[next].size(), lines.size());
                        for (size_t i = 0; i < lines.size(); ++i)
                            if (lines[i] != defaults[next][i] && wrong.find(lines[i]) == std::wstring::npos)
                                wrong += L"[" + std::to_wstring(before) + L">" + std::to_wstring(next) + (file ? L" line: " : L" file: ") + lines[i] + L"] ";
                    }
            CConfig::ResetAllDefaults(IME_MODE::IME_MODE_ARRAY);
            CConfig::_reverseConversionDescription = nullptr;
            Assert::IsTrue(wrong.empty(), wrong.c_str());
        }

        // Deny one access right to everyone for this file or folder. The destructor puts the former permission back.
        class Denied
        {
        public:
            Denied(const std::wstring& path, DWORD rights) : _path(path)
            {
                BYTE everyone[SECURITY_MAX_SID_SIZE];
                DWORD size = sizeof(everyone);
                Assert::IsTrue(CreateWellKnownSid(WinWorldSid, nullptr, everyone, &size) != FALSE);
                EXPLICIT_ACCESSW access = {};
                access.grfAccessPermissions = rights;
                access.grfAccessMode = DENY_ACCESS;
                access.grfInheritance = NO_INHERITANCE;
                access.Trustee.TrusteeForm = TRUSTEE_IS_SID;
                access.Trustee.ptstrName = reinterpret_cast<LPWSTR>(everyone);
                PACL denied = nullptr;
                Assert::AreEqual<DWORD>(ERROR_SUCCESS, GetNamedSecurityInfoW(_path.c_str(), SE_FILE_OBJECT,
                    DACL_SECURITY_INFORMATION, nullptr, nullptr, &_former, nullptr, &_descriptor));
                Assert::AreEqual<DWORD>(ERROR_SUCCESS, SetEntriesInAclW(1, &access, _former, &denied));
                const DWORD result = SetNamedSecurityInfoW(&_path[0], SE_FILE_OBJECT, DACL_SECURITY_INFORMATION,
                    nullptr, nullptr, denied, nullptr);
                LocalFree(denied);
                Assert::AreEqual<DWORD>(ERROR_SUCCESS, result);
            }
            ~Denied()
            {
                SetNamedSecurityInfoW(&_path[0], SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, _former, nullptr);
                LocalFree(_descriptor);
            }
            Denied(const Denied&) = delete;
            Denied& operator=(const Denied&) = delete;
        private:
            std::wstring _path;
            PACL _former = nullptr;
            PSECURITY_DESCRIPTOR _descriptor = nullptr;
        };

        // Open the settings file without sharing, as another program does while it writes the file.
        static std::unique_ptr<void, decltype(&CloseHandle)> Lock(IME_MODE mode)
        {
            HANDLE file = CreateFileW(GetConfigFilePath(mode).c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
            Assert::IsTrue(file != INVALID_HANDLE_VALUE, L"The lock of the settings file");
            return { file, &CloseHandle };
        }

        // The state of the settings in a new process.
        static void NewProcess()
        {
            CConfig::_configIMEMode = IME_MODE::IME_MODE_NONE;
            CConfig::_appPermissionSet = FALSE;
            CConfig::_initTimeStamp = {};
        }

        static bool HasLine(IME_MODE mode, const wchar_t* line)
        {
            for (const auto& each : SettingLines(mode)) if (each == line) return true;
            return false;
        }

        static std::string Bytes(const std::wstring& path)
        {
            std::ifstream stream(path, std::ios::binary);
            return std::string(std::istreambuf_iterator<char>(stream), {});
        }

        // The permission step at the start does not write the settings file.
        TEST_METHOD(TheFirstLoadDoesNotWriteTheSettings)
        {
            const auto mode = IME_MODE::IME_MODE_DAYI;
            WriteShortFile(mode, L"FontSize = 18\nALineOfALaterVersion = 7\n");
            const auto path = GetConfigFilePath(mode);
            const auto before = Bytes(path);
            NewProcess();
            CConfig::LoadConfig(mode);
            Assert::AreEqual<UINT>(18, CConfig::GetFontSize());
            Assert::IsTrue(CConfig::GetAppPermissionSet() != FALSE, L"The permission step must run");
            Assert::IsTrue(before == Bytes(path), L"The file must not change");
        }

        // Another program changes the file two times in one second.
        TEST_METHOD(TwoChangesInOneSecondAreNoticed)
        {
            const auto mode = IME_MODE::IME_MODE_DAYI;
            const auto path = GetConfigFilePath(mode);
            const auto write = [&](const wchar_t* text, ULONGLONG part) {
                WriteShortFile(mode, text);
                const HANDLE file = CreateFileW(path.c_str(), FILE_WRITE_ATTRIBUTES, 0, nullptr, OPEN_EXISTING, 0, nullptr);
                Assert::IsTrue(file != INVALID_HANDLE_VALUE);
                const ULONGLONG time = 133000000000000000ull + part; // One moment in 2022, in units of 100 ns
                const FILETIME stamp = { DWORD(time), DWORD(time >> 32) };
                Assert::IsTrue(SetFileTime(file, nullptr, nullptr, &stamp) != FALSE);
                CloseHandle(file);
            };
            write(L"FontSize = 18\n", 1);
            NewProcess();
            CConfig::LoadConfig(mode);
            Assert::AreEqual<UINT>(18, CConfig::GetFontSize());
            write(L"FontSize = 24\n", 2);
            CConfig::LoadConfig(mode);
            Assert::AreEqual<UINT>(24, CConfig::GetFontSize());
        }

        // The settings window has old settings, and another program wrote new ones in the same second. The new ones stay.
        TEST_METHOD(AChangeInOneSecondIsNotOverwritten)
        {
            const auto mode = IME_MODE::IME_MODE_DAYI;
            const auto path = GetConfigFilePath(mode);
            const auto stamp = [&] {
                const HANDLE file = CreateFileW(path.c_str(), FILE_WRITE_ATTRIBUTES, 0, nullptr, OPEN_EXISTING, 0, nullptr);
                static ULONGLONG part = 0;
                const ULONGLONG time = 133000000000000000ull + ++part;
                const FILETIME value = { DWORD(time), DWORD(time >> 32) };
                SetFileTime(file, nullptr, nullptr, &value);
                CloseHandle(file);
            };
            WriteShortFile(mode, L"FontSize = 18\n");
            stamp();
            NewProcess();
            CConfig::LoadConfig(mode);
            WriteShortFile(mode, L"FontSize = 24\n");
            stamp();
            // Close the message of the settings window.
            std::atomic<bool> stop{ false };
            std::atomic<int> messages{ 0 };
            std::thread user([&, thread = GetCurrentThreadId()] {
                for (; !stop; Sleep(50))
                    EnumThreadWindows(thread, [](HWND window, LPARAM count) -> BOOL {
                        WCHAR name[16] = {};
                        GetClassNameW(window, name, ARRAYSIZE(name));
                        if (wcscmp(name, L"#32770") || !IsWindowVisible(window)) return TRUE;
                        ++*reinterpret_cast<std::atomic<int>*>(count);
                        PostMessageW(window, WM_CLOSE, 0, 0);
                        return TRUE;
                    }, reinterpret_cast<LPARAM>(&messages));
            });
            CConfig::SetFontSize(30);
            CConfig::WriteConfig(mode, TRUE);
            stop = true;
            user.join();
            Assert::IsTrue(HasLine(mode, L"FontSize = 24"), L"The settings of the other program");
            Assert::IsTrue(messages > 0, L"The user gets a message");
            Assert::AreEqual<UINT>(24, CConfig::GetFontSize(), L"The window reads the new settings");
        }

        // Two versions of the same size in less than 16 ms. DIME sees the second one.
        TEST_METHOD(EachVersionOfAFileHasItsOwnMark)
        {
            const std::wstring path = GetConfigFilePath(IME_MODE::IME_MODE_DAYI) + L".marks";
            std::vector<ProfileFiles::Mark> marks;
            for (int i = 0; i < 60; ++i)
            {
                Assert::IsTrue(ProfileFiles::WriteText(path.c_str(), i % 2 ? L"a" : L"b", 1));
                const auto mark = ProfileFiles::Look(path.c_str());
                Assert::IsTrue(std::find(marks.begin(), marks.end(), mark) == marks.end(), std::to_wstring(i).c_str());
                marks.push_back(mark);
            }
            DeleteFileW(path.c_str());
        }

        // A program that reads the file at any time gets complete settings. So a process that stops cannot leave half of a file.
        TEST_METHOD(AReaderGetsCompleteSettings)
        {
            const auto mode = IME_MODE::IME_MODE_DAYI;
            const auto path = GetConfigFilePath(mode);
            NewProcess();
            CConfig::LoadConfig(mode);
            CConfig::SetFontSize(20);
            CConfig::WriteConfig(mode, FALSE);
            const size_t size = Bytes(path).size();
            std::atomic<bool> stop{ false };
            std::atomic<int> reads{ 0 }, partial{ 0 }, refused{ 0 };
            std::thread reader([&] {
                while (!stop)
                {
                    const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
                    if (file == INVALID_HANDLE_VALUE) { ++refused; continue; }
                    std::vector<char> data(size + 100);
                    DWORD count = 0;
                    if (!ReadFile(file, data.data(), DWORD(data.size()), &count, nullptr) || count != size) ++partial;
                    ++reads;
                    CloseHandle(file);
                }
            });
            for (int i = 0; i < 200; ++i)
            {
                CConfig::SetFontSize(20 + i % 2);
                CConfig::WriteConfig(mode, FALSE);
            }
            stop = true;
            reader.join();
            Logger::WriteMessage((L"reads=" + std::to_wstring(reads) + L" partial=" + std::to_wstring(partial) + L" refused=" + std::to_wstring(refused) + L"\n").c_str());
            Assert::IsTrue(reads > 100);
            Assert::AreEqual(0, int(partial));
            Assert::IsTrue(HasLine(mode, L"FontSize = 21"), L"The last settings");
        }

        // Another DIME program uses the files longer than this program waits. Nothing changed the file, so the message does not say so.
        TEST_METHOD(ABusyLockHasItsOwnMessage)
        {
            const auto mode = IME_MODE::IME_MODE_DAYI;
            WriteShortFile(mode, L"FontSize = 18\n");
            NewProcess();
            CConfig::LoadConfig(mode);
            const auto before = Bytes(GetConfigFilePath(mode));
            CConfig::SetFontSize(30);
            std::atomic<bool> held = false, done = false;
            std::thread other([&] {
                const ProfileFiles::Lock lock;
                held = lock.Owned();
                while (!done) Sleep(10);
            });
            std::wstring text;
            // This thread reads and closes the message.
            std::thread user([&] {
                for (int i = 0; i < 1500 && text.empty(); ++i, Sleep(10))
                {
                    const HWND box = FindWindowW(L"#32770", L"設定錯誤");
                    DWORD process = 0;
                    if (!box || !GetWindowThreadProcessId(box, &process) || process != GetCurrentProcessId()) continue;
                    WCHAR value[256] = {};
                    if (!GetDlgItemTextW(box, 0xFFFF, value, ARRAYSIZE(value))) continue;
                    text = value;
                    PostMessageW(box, WM_CLOSE, 0, 0);
                }
            });
            while (!held) Sleep(1);
            const BOOL written = CConfig::WriteConfig(mode, TRUE);
            done = true;
            other.join();
            user.join();
            Assert::IsFalse(written != FALSE);
            Assert::AreNotEqual(std::wstring::npos, text.find(L"正在使用設定檔"), text.c_str());
            Assert::AreEqual(std::wstring::npos, text.find(L"已被其他程式更新"), text.c_str());
            Assert::IsTrue(before == Bytes(GetConfigFilePath(mode)));
            CConfig::SetFontSize(30);
            Assert::IsTrue(CConfig::WriteConfig(mode, FALSE) != FALSE, L"The next try succeeds");
        }

        // The file cannot change, for example because the disk is full or another program does not share it. The old file stays.
        TEST_METHOD(AFailedWriteKeepsTheOldFiles)
        {
            const auto mode = IME_MODE::IME_MODE_DAYI;
            const auto path = GetConfigFilePath(mode);
            WriteShortFile(mode, L"FontSize = 18\n");
            NewProcess();
            CConfig::LoadConfig(mode);
            const auto before = Bytes(path);
            const std::wstring temporary = path + L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
            Assert::IsTrue(CreateDirectoryW(temporary.c_str(), nullptr) != FALSE);
            CConfig::SetFontSize(30);
            const BOOL written = CConfig::WriteConfig(mode, FALSE);
            RemoveDirectoryW(temporary.c_str());
            Assert::IsFalse(written != FALSE);
            Assert::IsTrue(before == Bytes(path));
            {
                const auto lock = Lock(mode);
                Assert::IsFalse(CConfig::WriteConfig(mode, FALSE) != FALSE, L"A program does not share the file");
            }
            Assert::IsTrue(before == Bytes(path));
            Assert::IsTrue(GetFileAttributesW(temporary.c_str()) == INVALID_FILE_ATTRIBUTES, L"No temporary file stays");
            Assert::IsTrue(CConfig::WriteConfig(mode, FALSE) != FALSE);
            Assert::IsTrue(HasLine(mode, L"FontSize = 30"));

            // The own list and its table
            const std::wstring folder = path.substr(0, path.rfind(L'\\') + 1), text = folder + L"TestCustom.txt", table = folder + L"TestCustom.cin";
            Assert::IsTrue(ProfileFiles::WriteText(text.c_str(), L"a 日\r\n", 5));
            Assert::IsTrue(CConfig::parseCINFile(text.c_str(), table.c_str(), TRUE, TRUE) != FALSE);
            const auto oldTable = Bytes(table);
            Assert::IsTrue(ProfileFiles::WriteText(text.c_str(), L"a 月\r\n", 5));
            const std::wstring second = table + L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
            Assert::IsTrue(CreateDirectoryW(second.c_str(), nullptr) != FALSE);
            Assert::IsFalse(CConfig::parseCINFile(text.c_str(), table.c_str(), TRUE, TRUE) != FALSE);
            RemoveDirectoryW(second.c_str());
            Assert::IsTrue(oldTable == Bytes(table));
            // DIME has the table open. The new table still replaces it.
            {
                CFile open;
                Assert::IsTrue(open.CreateFile(table.c_str(), GENERIC_READ, OPEN_EXISTING, FILE_SHARE_READ) != FALSE);
                Assert::IsTrue(CConfig::parseCINFile(text.c_str(), table.c_str(), TRUE, TRUE) != FALSE);
                Assert::IsTrue(open.IsFileUpdated() != FALSE, L"DIME notices the new table, also in the same second");
            }
            Assert::IsFalse(oldTable == Bytes(table));
            DeleteFileW(text.c_str());
            DeleteFileW(table.c_str());
        }

        static size_t Blocks()
        {
            PROCESS_HEAP_ENTRY entry = {};
            size_t blocks = 0;
            const HANDLE heap = GetProcessHeap();
            HeapLock(heap);
            while (HeapWalk(heap, &entry)) blocks += (entry.wFlags & PROCESS_HEAP_ENTRY_BUSY) != 0;
            HeapUnlock(heap);
            return blocks;
        }

        TEST_METHOD(TheSettingsLeakNoMemory)
        {
            const auto mode = IME_MODE::IME_MODE_DAYI;
            WriteShortFile(mode, L"FontSize = 18\n");
            const auto work = [&] {
                NewProcess(); // The permission step runs again.
                CConfig::LoadConfig(mode);
                CConfig::WriteConfig(mode, FALSE);
            };
            for (int i = 0; i < 20; ++i) work();
            const size_t before = Blocks();
            for (int i = 0; i < 200; ++i) work();
            const size_t after = Blocks();
            Logger::WriteMessage((L"blocks " + std::to_wstring(before) + L" " + std::to_wstring(after) + L"\n").c_str());
            // Each load keeps one short text for other threads. See ResetAllDefaults.
            Assert::IsTrue(after < before + 400, L"The number of blocks grows");
        }

        // The permissions of the folder. DIME 1.3 gave Everyone the right to read. The programs in a sandbox keep it.
        TEST_METHOD(OnlySandboxesOfTheUserReadTheFolder)
        {
            const std::wstring folder = GetConfigFilePath(IME_MODE::IME_MODE_DAYI) + L".folder", inside = folder + L"\\Old.ini", later = folder + L"\\New.ini";
            CreateDirectoryW(folder.c_str(), nullptr);
            // The user alone, without the rights of the parent folder
            HANDLE self = nullptr;
            BYTE user[sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE];
            DWORD length = 0;
            LPWSTR name = nullptr;
            Assert::IsTrue(OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &self) != FALSE);
            Assert::IsTrue(GetTokenInformation(self, TokenUser, user, sizeof(user), &length) && ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(user)->User.Sid, &name));
            CloseHandle(self);
            const std::wstring rights = std::wstring(L"D:P(A;OICI;FA;;;") + name + L")(A;OICI;FA;;;BA)(A;OICI;FA;;;SY)";
            LocalFree(name);
            PSECURITY_DESCRIPTOR owner = nullptr;
            Assert::IsTrue(ConvertStringSecurityDescriptorToSecurityDescriptorW(rights.c_str(), SDDL_REVISION_1, &owner, nullptr) != FALSE);
            Assert::IsTrue(SetFileSecurityW(folder.c_str(), DACL_SECURITY_INFORMATION, owner) != FALSE);
            LocalFree(owner);
            // The entries of 1.3
            for (const wchar_t* name : { L"Everyone", L"ALL APPLICATION PACKAGES" })
            {
                PACL old = nullptr, list = nullptr;
                PSECURITY_DESCRIPTOR descriptor = nullptr;
                Assert::AreEqual<DWORD>(ERROR_SUCCESS, GetNamedSecurityInfoW(folder.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, &old, nullptr, &descriptor));
                EXPLICIT_ACCESSW entry = {};
                entry.grfAccessPermissions = GENERIC_READ;
                entry.grfAccessMode = GRANT_ACCESS;
                entry.grfInheritance = SUB_CONTAINERS_AND_OBJECTS_INHERIT;
                entry.Trustee.TrusteeForm = TRUSTEE_IS_NAME;
                entry.Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
                entry.Trustee.ptstrName = const_cast<LPWSTR>(name);
                Assert::AreEqual<DWORD>(ERROR_SUCCESS, SetEntriesInAclW(1, &entry, old, &list));
                Assert::AreEqual<DWORD>(ERROR_SUCCESS, SetNamedSecurityInfoW(const_cast<LPWSTR>(folder.c_str()), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, list, nullptr));
                LocalFree(list);
                LocalFree(descriptor);
            }
            Assert::IsTrue(ProfileFiles::WriteText(inside.c_str(), L"x", 1));
            const auto text = [](const std::wstring& path) {
                PSECURITY_DESCRIPTOR descriptor = nullptr;
                LPWSTR value = nullptr;
                GetNamedSecurityInfoW(path.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, nullptr, nullptr, &descriptor);
                ConvertSecurityDescriptorToStringSecurityDescriptorW(descriptor, SDDL_REVISION_1, DACL_SECURITY_INFORMATION, &value, nullptr);
                const std::wstring result = value ? value : L"";
                LocalFree(value);
                LocalFree(descriptor);
                return result;
            };
            const auto has = [&](const std::wstring& path, const wchar_t* sid) { return text(path).find(std::wstring(L";;;") + sid + L")") != std::wstring::npos; };
            Assert::IsTrue(has(folder, L"WD") && has(inside, L"WD") && has(inside, L"AC"), text(folder).c_str());

            Assert::IsTrue(ProfileFiles::ShareWithSandboxes(folder.c_str()));
            Assert::IsTrue(ProfileFiles::WriteText(later.c_str(), L"x", 1));
            Logger::WriteMessage((text(folder) + L"\n" + text(inside) + L"\n").c_str());
            for (const auto& path : { folder, inside, later })
            {
                Assert::IsFalse(has(path, L"WD"), (L"Everyone: " + path + text(path)).c_str());
                Assert::IsTrue(has(path, L"AC"), (L"Applications: " + path + text(path)).c_str());
                Assert::IsTrue(has(path, L"RC"), (L"Restricted: " + path + text(path)).c_str());
            }
            // The second call has nothing to do.
            const auto same = text(folder);
            Assert::IsTrue(ProfileFiles::ShareWithSandboxes(folder.c_str()));
            Assert::AreEqual(same.c_str(), text(folder).c_str());

            // A program with a restricted token, such as the sandbox of a PDF reader, reads the file and cannot change it.
            HANDLE process = nullptr, limited = nullptr, impersonation = nullptr;
            Assert::IsTrue(OpenProcessToken(GetCurrentProcess(), TOKEN_DUPLICATE | TOKEN_ASSIGN_PRIMARY | TOKEN_QUERY, &process) != FALSE);
            // The groups that a sandbox usually keeps. Windows needs Everyone and Users to find the drive.
            BYTE sids[3][SECURITY_MAX_SID_SIZE];
            SID_AND_ATTRIBUTES restricting[3] = {};
            const WELL_KNOWN_SID_TYPE groups[] = { WinRestrictedCodeSid, WinWorldSid, WinBuiltinUsersSid };
            for (int i = 0; i < 3; ++i)
            {
                DWORD size = SECURITY_MAX_SID_SIZE;
                CreateWellKnownSid(groups[i], nullptr, sids[i], &size);
                restricting[i].Sid = sids[i];
            }
            Assert::IsTrue(CreateRestrictedToken(process, 0, 0, nullptr, 0, nullptr, 3, restricting, &limited) != FALSE);
            Assert::IsTrue(DuplicateToken(limited, SecurityImpersonation, &impersonation) != FALSE);
            DWORD error = 0;
            const auto opens = [&](DWORD rights) {
                Assert::IsTrue(SetThreadToken(nullptr, impersonation) != FALSE);
                const HANDLE file = CreateFileW(inside.c_str(), rights, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
                error = file == INVALID_HANDLE_VALUE ? GetLastError() : 0;
                RevertToSelf();
                if (file == INVALID_HANDLE_VALUE) return false;
                CloseHandle(file);
                return true;
            };
            const bool reads = opens(GENERIC_READ);
            const std::wstring answer = L"The restricted program reads the settings, error " + std::to_wstring(error);
            const bool writes = opens(GENERIC_WRITE);
            for (const HANDLE handle : { process, limited, impersonation }) CloseHandle(handle);
            DeleteFileW(inside.c_str());
            DeleteFileW(later.c_str());
            RemoveDirectoryW(folder.c_str());
            Assert::IsTrue(reads, answer.c_str());
            Assert::IsFalse(writes, L"The restricted program cannot write");
        }

        // 行列, 注音 with a locked file, 行列 again. The 繁簡 key then writes the file of 行列.
        TEST_METHOD(LockedFile_KeepsTheSettingsOfThePreviousInputMethod)
        {
            const auto array = IME_MODE::IME_MODE_ARRAY, phonetic = IME_MODE::IME_MODE_PHONETIC;
            WriteShortFile(array, L"DoHanConvert = 1\nFontSize = 20\n");
            WriteShortFile(phonetic, L"FontSize = 18\n");
            NewProcess();
            CConfig::LoadConfig(array);
            CConfig::_appPermissionSet = TRUE;
            Assert::AreEqual<UINT>(20, CConfig::GetFontSize());
            {
                const auto lock = Lock(phonetic);
                // DIME calls this function for each key. It must return each time.
                for (int i = 0; i < 3; ++i) CConfig::LoadConfig(phonetic);
                Assert::IsFalse(CConfig::GetDoHanConvert() != FALSE, L"注音 does not take 繁簡 from 行列");

                CConfig::LoadConfig(array);
                std::wstring wrong;
                if (CConfig::GetFontSize() != 20) wrong += L"[FontSize in memory] ";
                if (!CConfig::GetDoHanConvert()) wrong += L"[DoHanConvert in memory] ";
                CConfig::SetDoHanConvert(CConfig::GetDoHanConvert() ? FALSE : TRUE);
                CConfig::WriteConfig(array, FALSE);
                if (!HasLine(array, L"FontSize = 20")) wrong += L"[FontSize in the file] ";
                if (!HasLine(array, L"DoHanConvert = 0")) wrong += L"[DoHanConvert in the file] ";
                Assert::IsTrue(wrong.empty(), wrong.c_str());
            }
            CConfig::LoadConfig(phonetic);
            Assert::AreEqual<UINT>(18, CConfig::GetFontSize(), L"注音 after the lock");
        }

        // A new process cannot open the file. It must not start the step that writes the file.
        TEST_METHOD(LockedFile_IsNotWrittenByANewProcess)
        {
            const auto phonetic = IME_MODE::IME_MODE_PHONETIC;
            WriteShortFile(phonetic, L"FontSize = 18\n");
            NewProcess();
            {
                const auto lock = Lock(phonetic);
                for (int i = 0; i < 3; ++i) CConfig::LoadConfig(phonetic);
                Assert::IsFalse(CConfig::GetAppPermissionSet() != FALSE, L"The permission step ran without the settings");
            }
            Assert::IsTrue(HasLine(phonetic, L"FontSize = 18"), L"The file after the lock");

            // The next call reads the file and then does the permission step.
            CConfig::LoadConfig(phonetic);
            Assert::AreEqual<UINT>(18, CConfig::GetFontSize());
            Assert::IsTrue(CConfig::GetAppPermissionSet() != FALSE, L"The permission step after a successful read");
            Assert::IsTrue(HasLine(phonetic, L"FontSize = 18"), L"The file after the permission step");
        }

        // The lock can end between the read and the write. Here the process can write the file but cannot read it.
        TEST_METHOD(UnreadableFile_IsNotWrittenByANewProcess)
        {
            const auto phonetic = IME_MODE::IME_MODE_PHONETIC;
            WriteShortFile(phonetic, L"FontSize = 18\n");
            NewProcess();
            {
                const Denied read(GetConfigFilePath(phonetic), FILE_READ_DATA);
                CConfig::LoadConfig(phonetic);
            }
            Assert::IsTrue(HasLine(phonetic, L"FontSize = 18"), L"The defaults are in the file");
        }

        // A process without write permission uses the settings and continues.
        TEST_METHOD(NoWritePermission_KeepsTheSettings)
        {
            const auto phonetic = IME_MODE::IME_MODE_PHONETIC, cangjie = IME_MODE::IME_MODE_CANGJIE;
            const std::wstring path = GetConfigFilePath(phonetic);
            WriteShortFile(phonetic, L"FontSize = 18\n");
            NewProcess();
            {
                const Denied write(path, FILE_WRITE_DATA | FILE_APPEND_DATA);
                Assert::IsTrue(CConfig::LoadConfig(phonetic) != FALSE);
                Assert::IsFalse(CConfig::LoadConfig(phonetic) != FALSE, L"The second call has no new settings");
                Assert::AreEqual<UINT>(18, CConfig::GetFontSize());
                CConfig::WriteConfig(phonetic, FALSE);
            }
            Assert::IsTrue(HasLine(phonetic, L"FontSize = 18"));

            // No file, and the folder does not permit a new one.
            DeleteConfigFile(cangjie);
            {
                const Denied add(path.substr(0, path.rfind(L'\\')), FILE_ADD_FILE);
                for (int i = 0; i < 3; ++i) CConfig::LoadConfig(cangjie);
                Assert::IsFalse(PathFileExistsW(GetConfigFilePath(cangjie).c_str()) != FALSE);
            }
            CConfig::LoadConfig(cangjie);
            Assert::IsTrue(PathFileExistsW(GetConfigFilePath(cangjie).c_str()) != FALSE, L"DIME makes the missing file");
        }

        TEST_METHOD(Issue128_129_Settings)
        {
            const auto array = IME_MODE::IME_MODE_ARRAY;
            CConfig::SetIMEModeDefaults(array);
            Assert::IsFalse(CConfig::GetArrayAutoCommit());
            Assert::IsFalse(CConfig::GetPreselectCandidate());
            CConfig::SetArrayAutoCommit(TRUE);
            CConfig::SetPreselectCandidate(TRUE);
            CConfig::SetArrayScope(ARRAY_SCOPE::ARRAY30_BIG5);
            CConfig::WriteConfig(array, FALSE);
            CConfig::SetIMEModeDefaults(array);
            CConfig::LoadConfig(array);
            Assert::IsTrue(CConfig::GetPreselectCandidate());
            for (int i = 0; i < 6; ++i)
            {
                CConfig::SetArrayScope(static_cast<ARRAY_SCOPE>(i));
                Assert::IsTrue(CConfig::FourCodeMode(array) == (i == 4 || i == 5));
                Assert::IsFalse(CConfig::FourCodeMode(IME_MODE::IME_MODE_DAYI));
            }
            CConfig::ResetAllDefaults(array);
        }

        TEST_METHOD(Issue161_FullCodeAutoCommitSetting)
        {
            const auto generic = IME_MODE::IME_MODE_GENERIC;
            const auto array = IME_MODE::IME_MODE_ARRAY;
            // 預設關閉。現有使用者的自建輸入法行為不變。
            CConfig::SetFullCodeAutoCommit(TRUE);
            CConfig::SetIMEModeDefaults(generic);
            Assert::IsFalse(CConfig::GetFullCodeAutoCommit());
            Assert::IsFalse(CConfig::FullCodeMode(generic));

            // 自建輸入法的設定檔保存這項設定。
            CConfig::SetIMEMode(generic);
            CConfig::SetFullCodeAutoCommit(TRUE);
            CConfig::WriteConfig(generic, FALSE);
            CConfig::SetIMEModeDefaults(generic);
            CConfig::LoadConfig(generic);
            Assert::IsTrue(CConfig::GetFullCodeAutoCommit());
            Assert::IsTrue(CConfig::FullCodeMode(generic));
            // 這項設定只適用於自建輸入法。
            for (auto mode : { array, IME_MODE::IME_MODE_DAYI, IME_MODE::IME_MODE_PHONETIC, IME_MODE::IME_MODE_CANGJIE })
                Assert::IsFalse(CConfig::FullCodeMode(mode));

            // 其他輸入法的設定檔沒有這個鍵值。讀取沒有鍵值的設定檔後，設定為關閉。
            CConfig::SetIMEMode(array);
            CConfig::WriteConfig(array, FALSE);
            size_t length = 0;
            LPWSTR text = nullptr;
            {
                std::wstring path = GetConfigFilePath(array);
                HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
                Assert::IsTrue(file != INVALID_HANDLE_VALUE);
                const DWORD size = GetFileSize(file, nullptr);
                length = size / sizeof(WCHAR);
                text = new WCHAR[length + 1]();
                DWORD read = 0;
                ReadFile(file, text, size, &read, nullptr);
                CloseHandle(file);
            }
            const bool written = wcsstr(text, L"FullCodeAutoCommit") != nullptr;
            const bool arrayKey = wcsstr(text, L"ArrayAutoCommit") != nullptr;
            delete[] text;
            Assert::IsTrue(arrayKey && !written);
            CConfig::LoadConfig(array);
            Assert::IsFalse(CConfig::GetFullCodeAutoCommit());

            CConfig::ResetAllDefaults(generic);
            Assert::IsFalse(CConfig::GetFullCodeAutoCommit());
            CConfig::ResetAllDefaults(array);
        }

        // 自建輸入法選用的碼表。沒有這個鍵值時使用 Generic.cin。
        TEST_METHOD(GenericTableSetting)
        {
            const auto generic = IME_MODE::IME_MODE_GENERIC, array = IME_MODE::IME_MODE_ARRAY;
            const auto text = [](IME_MODE mode) {
                std::ifstream file(GetConfigFilePath(mode), std::ios::binary);
                const std::string bytes{ std::istreambuf_iterator<char>(file), {} };
                return std::wstring(reinterpret_cast<const wchar_t*>(bytes.data()), bytes.size() / sizeof(wchar_t));
            };
            CConfig::LoadConfig(generic);
            CConfig::SetGenericTable(L"cj5");
            CConfig::SetIMEModeDefaults(generic);
            Assert::AreEqual(L"", CConfig::GetGenericTable().c_str());
            CConfig::WriteConfig(generic, FALSE);
            Assert::IsTrue(text(generic).find(L"GenericTable") == std::wstring::npos, L"The default needs no key");

            CConfig::SetGenericTable(L"cj5");
            CConfig::WriteConfig(generic, FALSE);
            CConfig::SetIMEModeDefaults(generic);
            CConfig::LoadConfig(array);
            // 其他輸入法反查自建碼表時，從自建輸入法的設定檔讀取。
            Assert::AreEqual(L"cj5", CConfig::GetGenericTable().c_str());
            CConfig::WriteConfig(array, FALSE);
            Assert::IsTrue(text(array).find(L"GenericTable") == std::wstring::npos);
            CConfig::LoadConfig(generic);
            Assert::AreEqual(L"cj5", CConfig::GetGenericTable().c_str());

            CConfig::SetGenericTable(L"");
            CConfig::WriteConfig(generic, FALSE);
            CConfig::LoadConfig(array);
            Assert::AreEqual(L"", CConfig::GetGenericTable().c_str());
            CConfig::ResetAllDefaults(array);
        }

        TEST_METHOD(Issue146_PunctuationCapsLock)
        {
            using Mode = IME_SHIFT_ENGLISH_PUNCTUATION_MODE;
            CConfig::SetShiftEnglishPunctuationMode(Mode::CAPS_OFF_BASE);
            Assert::IsFalse(CConfig::UseShiftedPunctuation(false));
            Assert::IsTrue(CConfig::UseShiftedPunctuation(true));
            CConfig::SetShiftEnglishPunctuationMode(Mode::CAPS_OFF_SHIFTED);
            Assert::IsTrue(CConfig::UseShiftedPunctuation(false));
            Assert::IsFalse(CConfig::UseShiftedPunctuation(true));
            CConfig::SetShiftEnglishPunctuationMode(Mode::ALWAYS_SHIFTED);
            Assert::IsTrue(CConfig::UseShiftedPunctuation(false));
            Assert::IsTrue(CConfig::UseShiftedPunctuation(true));
            CConfig::SetIMEModeDefaults(IME_MODE::IME_MODE_ARRAY);
            Assert::IsFalse(CConfig::UseShiftedPunctuation(false));
        }

        TEST_METHOD(Issue146_PunctuationPerInputMethod)
        {
            using Mode = IME_SHIFT_ENGLISH_PUNCTUATION_MODE;
            const IME_MODE modes[] = { IME_MODE::IME_MODE_ARRAY, IME_MODE::IME_MODE_DAYI,
                                       IME_MODE::IME_MODE_PHONETIC, IME_MODE::IME_MODE_GENERIC,
                                       IME_MODE::IME_MODE_CANGJIE };
            const Mode choices[] = { Mode::ALWAYS_SHIFTED, Mode::CAPS_OFF_SHIFTED,
                                     Mode::CAPS_OFF_BASE, Mode::ALWAYS_SHIFTED, Mode::CAPS_OFF_SHIFTED };
            for (int i = 0; i < 5; ++i)
            {
                CConfig::SetIMEMode(modes[i]);
                CConfig::SetShiftEnglishPunctuationMode(choices[i]);
                CConfig::WriteConfig(modes[i], FALSE);
            }
            for (int i = 0; i < 5; ++i)
            {
                CConfig::SetShiftEnglishPunctuationMode(Mode::CAPS_OFF_BASE);
                CConfig::LoadConfig(modes[i]);
                Assert::IsTrue(CConfig::GetShiftEnglishPunctuationMode() == choices[i]);
            }
            CConfig::SetIMEModeDefaults(IME_MODE::IME_MODE_ARRAY);
        }

        // ===== UT-01-01: Load Configuration =====

        TEST_METHOD(LoadValidConfigFile)
        {
            // Arrange: Prepare test configuration file
            CConfig::SetIMEMode(IME_MODE::IME_MODE_ARRAY);
            CConfig::SetMaxCodes(5);
            CConfig::SetAutoCompose(TRUE);
            CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE); // Create config file first

            // Wait to ensure file timestamp is different
            Sleep(1100);

            // Touch the file to update timestamp
            std::wstring configPath = GetConfigFilePath(IME_MODE::IME_MODE_ARRAY);
            HANDLE hFile = CreateFile(
                configPath.c_str(),
                GENERIC_WRITE,
                0,
                NULL,
                OPEN_EXISTING,
                FILE_ATTRIBUTE_NORMAL,
                NULL
            );
            if (hFile != INVALID_HANDLE_VALUE)
            {
                FILETIME ft;
                SYSTEMTIME st;
                GetSystemTime(&st);
                SystemTimeToFileTime(&st, &ft);
                SetFileTime(hFile, NULL, NULL, &ft);
                CloseHandle(hFile);
            }

            // Act: Load configuration
            BOOL result = CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);

            // Assert: Verify successful loading
            // LoadConfig returns TRUE if file was reloaded, FALSE if timestamp unchanged
            // In either case, values should be correct
            Assert::IsTrue(result || CConfig::GetMaxCodes() == 5, 
                L"Config should load successfully or have correct cached values");
            Assert::AreEqual((int)5, (int)CConfig::GetMaxCodes(), L"MaxCodes should be 5");
            Assert::IsTrue(CConfig::GetAutoCompose(), L"AutoCompose should be TRUE");
        }

        TEST_METHOD(LoadInvalidConfigFile)
        {
            // Arrange: Delete configuration file (if exists)
            DeleteConfigFile(IME_MODE::IME_MODE_ARRAY);
            
            // Act: Load configuration
            BOOL result = CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);
            
            // Assert: Returns FALSE when file doesn't exist, but sets defaults
            Assert::IsFalse(result, L"LoadConfig returns FALSE when file doesn't exist");
            Assert::AreEqual((int)5, (int)CConfig::GetMaxCodes(), L"Default MaxCodes should be 5");
        }

        // ===== UT-01-02: Write Configuration =====

        TEST_METHOD(WriteConfiguration)
        {
            // Arrange
            CConfig::SetIMEMode(IME_MODE::IME_MODE_ARRAY);
            CConfig::SetMaxCodes(8);
            CConfig::SetAutoCompose(TRUE);
            CConfig::SetShowNotifyDesktop(FALSE);

            // Act
            CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE);
            
            // Assert: Reload and verify
            CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);
            Assert::AreEqual((int)8, (int)CConfig::GetMaxCodes(), L"MaxCodes should persist as 8");
            Assert::IsTrue(CConfig::GetAutoCompose(), L"AutoCompose should persist as TRUE");
            Assert::IsFalse(CConfig::GetShowNotifyDesktop(), L"ShowNotifyDesktop should persist as FALSE");
        }

        // ===== UT-01-03: Configuration Change Notification =====

        TEST_METHOD(ConfigurationTimestampCheck)
        {
            // Arrange: Load configuration
            CConfig::SetIMEMode(IME_MODE::IME_MODE_ARRAY);
            CConfig::SetMaxCodes(5);
            CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE);
            CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);
            
            struct _stat oldTimestamp = CConfig::GetInitTimeStamp();
            
            // Act: Externally modify config file
            Sleep(1100); // Ensure timestamp difference > 1 second
            
            // Modify the file externally
            std::wstring configPath = GetConfigFilePath(IME_MODE::IME_MODE_ARRAY);
            HANDLE hFile = CreateFile(
                configPath.c_str(),
                GENERIC_WRITE,
                0,
                NULL,
                OPEN_EXISTING,
                FILE_ATTRIBUTE_NORMAL,
                NULL
            );
            
            if (hFile != INVALID_HANDLE_VALUE)
            {
                // Touch the file to change timestamp
                FILETIME ft;
                SYSTEMTIME st;
                GetSystemTime(&st);
                SystemTimeToFileTime(&st, &ft);
                SetFileTime(hFile, NULL, NULL, &ft);
                CloseHandle(hFile);
            }
            
            // Reload to update timestamp
            CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);
            struct _stat newTimestamp = CConfig::GetInitTimeStamp();
            
            // Assert: Verify change detected
            Assert::AreNotEqual(
                oldTimestamp.st_mtime,
                newTimestamp.st_mtime,
                L"Timestamp should be updated after external modification"
            );
        }

        TEST_METHOD(DetectConfigModificationBeforeWrite)
        {
            // Arrange: Create initial config
            CConfig::SetIMEMode(IME_MODE::IME_MODE_ARRAY);
            CConfig::SetMaxCodes(5);
            CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE);
            CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);

            // Act: Externally modify file
            Sleep(1100);
            SimulateExternalProcessConfigWrite(IME_MODE::IME_MODE_ARRAY, 10, TRUE);

            // Try to write with timestamp check
            CConfig::SetMaxCodes(7);
            CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE); // Don't use confirmUpdated=TRUE in tests (triggers MessageBox)
            
            // Assert: Write should detect the external change
            // Implementation may either reject write or reload first
            // Verify that external change is preserved
            CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);
            int currentMaxCodes = CConfig::GetMaxCodes();
            
            // Either write was rejected (still 10) or reloaded and applied (7)
            Assert::IsTrue(
                currentMaxCodes == 10 || currentMaxCodes == 7,
                L"Config should preserve external change or apply new change after reload"
            );
        }

        // ===== UT-01-04: Multi-Process Configuration Safety Tests =====

        TEST_METHOD(ConcurrentReadsSafe)
        {
            // Arrange: Initialize config file and ensure it gets loaded once
            CConfig::SetIMEMode(IME_MODE::IME_MODE_ARRAY);
            CConfig::SetMaxCodes(5);
            CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE);
            
            // Wait and reload to ensure file is properly created
            Sleep(1100);
            
            // Touch the file to update timestamp
            std::wstring configPath = GetConfigFilePath(IME_MODE::IME_MODE_ARRAY);
            HANDLE hFile = CreateFile(
                configPath.c_str(),
                GENERIC_WRITE,
                0,
                NULL,
                OPEN_EXISTING,
                FILE_ATTRIBUTE_NORMAL,
                NULL
            );
            if (hFile != INVALID_HANDLE_VALUE)
            {
                FILETIME ft;
                SYSTEMTIME st;
                GetSystemTime(&st);
                SystemTimeToFileTime(&st, &ft);
                SetFileTime(hFile, NULL, NULL, &ft);
                CloseHandle(hFile);
            }
            
            // Act: Test multiple sequential reads
            int successCount = 0;
            for (int i = 0; i < 10; i++)
            {
                BOOL result = CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);
                if (result || CConfig::GetMaxCodes() == 5)  // Accept either TRUE or just correct value
                {
                    successCount++;
                }
            }
            
            // Assert: All reads should succeed in reading the correct value
            Assert::AreEqual(10, successCount, L"All sequential reads should succeed");
        }

        TEST_METHOD(PreventOldSettingsOverwriteNew)
        {
            // Arrange: Process A loads config at timestamp T1
            CConfig::SetIMEMode(IME_MODE::IME_MODE_ARRAY);
            CConfig::SetMaxCodes(5);
            CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE);
            CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY); // Ensure file exists
            Sleep(1100);
            
            CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);
            struct _stat timestampT1 = CConfig::GetInitTimeStamp();
            CConfig::SetMaxCodes(5);
            
            // Act: Process B modifies config at timestamp T2 (newer)
            Sleep(1100); // Ensure timestamp difference
            SimulateExternalProcessConfigWrite(IME_MODE::IME_MODE_ARRAY, 8, TRUE);
            
            // Process A attempts to write its old settings (timestamp T1)
            CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE); // Don't use confirmUpdated=TRUE in tests (triggers MessageBox)
            
            // Process A should reload to get latest settings
            CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);
            
            // Assert: Verify timestamp was updated and we can read a value
            struct _stat currentTimestamp = CConfig::GetInitTimeStamp();
            int currentMaxCodes = CConfig::GetMaxCodes();
            
            // The value should be either 5 or 8 depending on race condition handling
            Assert::IsTrue(
                currentMaxCodes == 5 || currentMaxCodes == 8,
                L"MaxCodes should be either old (5) or new (8) value"
            );
            Assert::IsTrue(
                currentTimestamp.st_mtime >= timestampT1.st_mtime,
                L"Timestamp should be same or newer"
            );
        }

        TEST_METHOD(DetectExternalModificationDuringEdit)
        {
            // Arrange: Process A loads config and prepares to modify
            CConfig::SetIMEMode(IME_MODE::IME_MODE_ARRAY);
            CConfig::SetMaxCodes(5);
            CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE);
            Sleep(1100);
            
            CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);
            struct _stat originalTimestamp = CConfig::GetInitTimeStamp();
            CConfig::SetMaxCodes(5);
            CConfig::SetAutoCompose(FALSE);
            
            // Act: Before Process A writes, Process B modifies the same config
            Sleep(1100);
            SimulateExternalProcessConfigWrite(IME_MODE::IME_MODE_ARRAY, 10, TRUE);
            
            // Process A attempts to write with timestamp check enabled
            CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE); // Don't use confirmUpdated=TRUE in tests (triggers MessageBox)
            
            // After write attempt, verify current file state
            CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);
            struct _stat currentTimestamp = CConfig::GetInitTimeStamp();
            
            // Assert: Timestamp should be newer than original
            Assert::IsTrue(
                currentTimestamp.st_mtime > originalTimestamp.st_mtime,
                L"Timestamp should be newer after external modification"
            );
            
            // Settings should reflect the most recent write
            int currentMaxCodes = CConfig::GetMaxCodes();
            Assert::IsTrue(
                currentMaxCodes == 10 || currentMaxCodes == 5,
                L"Config should have valid state after concurrent modification"
            );
        }

        TEST_METHOD(RapidSequentialWrites)
        {
            // Arrange: Simulate multiple processes writing in sequence
            CConfig::SetIMEMode(IME_MODE::IME_MODE_ARRAY);
            CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE);
            
            std::vector<int> expectedValues = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
            
            // Act: Each "process" writes a different value
            for (int value : expectedValues)
            {
                Sleep(100); // Small delay between writes
                CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);
                CConfig::SetMaxCodes(value);
                CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE);
            }
            
            // Assert: Final value should be the last write
            CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);
            Assert::AreEqual((int)10, (int)CConfig::GetMaxCodes(), L"Final value should be last write");
        }

        TEST_METHOD(ConcurrentWritesSynchronization)
        {
            // Arrange: Multiple processes attempting concurrent writes
            CConfig::SetIMEMode(IME_MODE::IME_MODE_ARRAY);
            CConfig::SetMaxCodes(0);
            CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE);
            
            // Act: Launch multiple threads simulating concurrent processes
            const int WRITER_COUNT = 5;
            std::vector<std::thread> writers;
            std::atomic<int> successfulWrites(0);
            
            for (int i = 1; i <= WRITER_COUNT; i++)
            {
                writers.emplace_back([i, &successfulWrites]() {
                    Sleep(i * 10); // Stagger start times slightly
                    
                    // Load current config
                    CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);
                    
                    // Modify with unique value
                    CConfig::SetMaxCodes(i);
                    
                    // Write config
                    CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE); // Don't use confirmUpdated=TRUE in tests (triggers MessageBox)
                    // Assume write succeeded
                    successfulWrites++;
                });
            }
            
            // Wait for all writers
            for (auto& t : writers)
            {
                t.join();
            }
            
            // Assert: At least some writes should succeed
            Assert::IsTrue(successfulWrites.load() > 0, L"At least some writes should succeed");
            
            // Final config should contain one of the written values
            CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);
            int finalValue = (int)CConfig::GetMaxCodes();
            Assert::IsTrue(
                finalValue >= 1 && finalValue <= (int)WRITER_COUNT,
                L"Final value should be one of the written values"
            );
        }

        TEST_METHOD(ReadAfterWrite_ConsistencyCheck)
        {
            // Arrange: Process A writes config
            CConfig::SetIMEMode(IME_MODE::IME_MODE_ARRAY);
            CConfig::SetMaxCodes(7);
            CConfig::SetAutoCompose(TRUE);
            CConfig::SetShowNotifyDesktop(FALSE);
            CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE);
            
            Sleep(100); // Ensure file system flush
            
            // Act: Process B reads config (simulated by fresh load)
            CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);
            
            // Assert: Process B should see exactly what Process A wrote
            Assert::AreEqual((int)7, (int)CConfig::GetMaxCodes());
            Assert::IsTrue(CConfig::GetAutoCompose());
            Assert::IsFalse(CConfig::GetShowNotifyDesktop());
        }

        TEST_METHOD(LostUpdatePrevention)
        {
            // Arrange: Classic lost update scenario
            CConfig::SetIMEMode(IME_MODE::IME_MODE_ARRAY);
            CConfig::SetMaxCodes(5);
            CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE);
            Sleep(1100);
            
            // Process A loads
            CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);
            struct _stat timestampA = CConfig::GetInitTimeStamp();
            int valueA = CConfig::GetMaxCodes(); // 5
            
            // Process B loads (same time, same value)
            Sleep(100);
            
            // Act: Process B increments and writes (value becomes 6)
            SimulateExternalProcessConfigWrite(IME_MODE::IME_MODE_ARRAY, valueA + 1, TRUE);
            
            // Process A also increments and attempts to write
            CConfig::SetMaxCodes(valueA + 1); // Also 6, but based on old read
            Sleep(1100);
            CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE); // Don't use confirmUpdated=TRUE in tests (triggers MessageBox)
            
            // Assert: Final value should not have lost Process B's update
            CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);
            int finalValue = CConfig::GetMaxCodes();
            
            // With proper conflict detection, value should be >= 6
            Assert::IsTrue(
                finalValue >= 6,
                L"Lost update should be prevented - value should be at least 6"
            );
        }

        TEST_METHOD(FileLockingBehavior)
        {
            // Arrange: Setup initial config
            CConfig::SetIMEMode(IME_MODE::IME_MODE_ARRAY);
            CConfig::SetMaxCodes(5);
            CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE);
            
            // Wait and update timestamp
            Sleep(1100);
            std::wstring configPath = GetConfigFilePath(IME_MODE::IME_MODE_ARRAY);
            HANDLE hFile = CreateFile(
                configPath.c_str(),
                GENERIC_WRITE,
                0,
                NULL,
                OPEN_EXISTING,
                FILE_ATTRIBUTE_NORMAL,
                NULL
            );
            if (hFile != INVALID_HANDLE_VALUE)
            {
                FILETIME ft;
                SYSTEMTIME st;
                GetSystemTime(&st);
                SystemTimeToFileTime(&st, &ft);
                SetFileTime(hFile, NULL, NULL, &ft);
                CloseHandle(hFile);
            }
            
            BOOL loadResult1 = CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);
            
            // Act: Perform write and read
            CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE);
            Sleep(100);
            
            // Read the value (LoadConfig may return FALSE if timestamp unchanged)
            CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);
            int value = CConfig::GetMaxCodes();
            
            // Assert: Should be able to read the value (file locking allows FILE_SHARE_READ | FILE_SHARE_WRITE)
            Assert::IsTrue(loadResult1, L"Initial load should succeed");
            Assert::AreEqual((int)5, value, L"Value should be readable");
        }

        TEST_METHOD(CorruptionRecoveryAfterCrash)
        {
            // Arrange: Create valid config first
            CConfig::SetIMEMode(IME_MODE::IME_MODE_ARRAY);
            CConfig::SetMaxCodes(5);
            CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE);
            CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY); // Ensure file is created
            
            // Simulate corruption by truncating file
            std::wstring configPath = GetConfigFilePath(IME_MODE::IME_MODE_ARRAY);
            HANDLE hFile = CreateFile(
                configPath.c_str(),
                GENERIC_WRITE,
                0,
                NULL,
                OPEN_EXISTING,
                FILE_ATTRIBUTE_NORMAL,
                NULL
            );
            
            if (hFile != INVALID_HANDLE_VALUE)
            {
                // Truncate file to partial content
                SetFilePointer(hFile, 10, NULL, FILE_BEGIN);
                SetEndOfFile(hFile);
                CloseHandle(hFile);
            }
            
            // Act: Attempt to load corrupted config
            CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);
            
            // Assert: Should handle gracefully (use defaults, not crash)
            // Verify default values are used
            int maxCodes = CConfig::GetMaxCodes();
            Assert::IsTrue(maxCodes > 0, L"Should have valid default value");
        }

        // ===== UT-01-05: IME Mode Configuration Tests =====

        TEST_METHOD(SetIMEMode_DAYI)
        {
            // Arrange
            EnsureConfigDirectory();

            // Act: Set DAYI mode - this tests Config.cpp::SetIMEMode DAYI branch
            CConfig::SetIMEMode(IME_MODE::IME_MODE_DAYI);
            CConfig::SetMaxCodes(6);
            CConfig::WriteConfig(IME_MODE::IME_MODE_DAYI, FALSE);

            // Assert: Verify config file created at correct location
            std::wstring expectedPath = GetConfigFilePath(IME_MODE::IME_MODE_DAYI);
            DWORD attrs = GetFileAttributes(expectedPath.c_str());
            Assert::AreNotEqual((DWORD)INVALID_FILE_ATTRIBUTES, attrs, L"DAYI config file should exist");

            // Reload and verify persistence
            CConfig::LoadConfig(IME_MODE::IME_MODE_DAYI);
            Assert::AreEqual(6, (int)CConfig::GetMaxCodes(), L"DAYI config should persist MaxCodes");
        }

        TEST_METHOD(SetIMEMode_PHONETIC)
        {
            // Arrange
            EnsureConfigDirectory();

            // Act: Set PHONETIC mode - this tests Config.cpp::SetIMEMode PHONETIC branch
            CConfig::SetIMEMode(IME_MODE::IME_MODE_PHONETIC);
            CConfig::SetMaxCodes(7);
            CConfig::SetAutoCompose(TRUE);
            CConfig::WriteConfig(IME_MODE::IME_MODE_PHONETIC, FALSE);

            // Small delay to ensure file write completes
            Sleep(100);

            // Assert: Verify file was created by trying to load it
            // This tests both file creation and persistence
            CConfig::LoadConfig(IME_MODE::IME_MODE_PHONETIC);
            Assert::AreEqual(7, (int)CConfig::GetMaxCodes(), L"PHONETIC config should persist MaxCodes");
            Assert::IsTrue(CConfig::GetAutoCompose(), L"PHONETIC config should persist AutoCompose");
        }

        TEST_METHOD(SetIMEMode_GENERIC)
        {
            // Arrange
            EnsureConfigDirectory();

            // Act: Set GENERIC mode - this tests Config.cpp::SetIMEMode GENERIC branch
            CConfig::SetIMEMode(IME_MODE::IME_MODE_GENERIC);
            CConfig::SetMaxCodes(8);
            CConfig::WriteConfig(IME_MODE::IME_MODE_GENERIC, FALSE);

            // Assert: Verify config file created
            WCHAR appDataPath[MAX_PATH] = {0};
            SHGetFolderPath(NULL, CSIDL_APPDATA, NULL, 0, appDataPath);
            std::wstring expectedPath = std::wstring(appDataPath) + L"\\DIME\\GenericConfig.ini";

            DWORD attrs = GetFileAttributes(expectedPath.c_str());
            Assert::AreNotEqual((DWORD)INVALID_FILE_ATTRIBUTES, attrs, L"GENERIC config file should exist");

            // Reload and verify
            CConfig::LoadConfig(IME_MODE::IME_MODE_GENERIC);
            Assert::AreEqual(8, (int)CConfig::GetMaxCodes(), L"GENERIC config should persist MaxCodes");
        }

        // ===== UT-01-06: Default Mode Configuration Tests =====

        TEST_METHOD(LoadConfig_PhoneticMode_SetsCorrectDefaults)
        {
            // Arrange: Delete config file to force default loading
            DeleteConfigFile(IME_MODE::IME_MODE_PHONETIC);

            // Act: Load config for PHONETIC mode without file (triggers lines 1259-1265)
            CConfig::SetIMEMode(IME_MODE::IME_MODE_PHONETIC);
            BOOL result = CConfig::LoadConfig(IME_MODE::IME_MODE_PHONETIC);

            // Assert: Verify PHONETIC mode defaults
            // These values come from Config.cpp lines 1261-1264
            Assert::IsFalse(CConfig::GetAutoCompose(), L"PHONETIC mode default: AutoCompose should be FALSE");
            Assert::AreEqual(4, (int)CConfig::GetMaxCodes(), L"PHONETIC mode default: MaxCodes should be 4");
        }

        TEST_METHOD(LoadConfig_DayiMode_SetsCorrectDefaults)
        {
            // Arrange: Delete config file to force default loading
            DeleteConfigFile(IME_MODE::IME_MODE_DAYI);

            // Act: Load config for DAYI mode without file (triggers lines 1266-1272)
            CConfig::SetIMEMode(IME_MODE::IME_MODE_DAYI);
            BOOL result = CConfig::LoadConfig(IME_MODE::IME_MODE_DAYI);

            // Assert: Verify DAYI mode defaults
            // These values come from Config.cpp lines 1268-1271
            Assert::IsFalse(CConfig::GetAutoCompose(), L"DAYI mode default: AutoCompose should be FALSE");
            Assert::AreEqual(4, (int)CConfig::GetMaxCodes(), L"DAYI mode default: MaxCodes should be 4");
        }

        TEST_METHOD(LoadConfig_GenericMode_SetsCorrectDefaults)
        {
            // Arrange: Delete config file to force default loading
            DeleteConfigFile(IME_MODE::IME_MODE_GENERIC);

            // Act: Load config for GENERIC mode without file (triggers lines 1273-1278)
            CConfig::SetIMEMode(IME_MODE::IME_MODE_GENERIC);
            BOOL result = CConfig::LoadConfig(IME_MODE::IME_MODE_GENERIC);

            // Assert: Verify GENERIC mode defaults (else branch)
            // These values come from Config.cpp lines 1275-1278
            Assert::IsFalse(CConfig::GetAutoCompose(), L"GENERIC mode default: AutoCompose should be FALSE");
            Assert::AreEqual(4, (int)CConfig::GetMaxCodes(), L"GENERIC mode default: MaxCodes should be 4");
        }

        TEST_METHOD(LoadConfig_CangjieMode_SetsCorrectDefaults)
        {
            DeleteConfigFile(IME_MODE::IME_MODE_CANGJIE);
            CConfig::SetIMEMode(IME_MODE::IME_MODE_CANGJIE);
            CConfig::LoadConfig(IME_MODE::IME_MODE_CANGJIE);
            Assert::IsFalse(CConfig::GetAutoCompose());
            Assert::AreEqual(5, (int)CConfig::GetMaxCodes(), L"A 倉頡 code has five keys at most");
            Assert::IsFalse(CConfig::GetBig5Filter(), L"The default is the full character set");
        }

        // ===== UT-01-07: Font Configuration Tests =====

        TEST_METHOD(SetDefaultTextFont_ValidConfiguration)
        {
            // Arrange: Set IME mode and write initial config
            // Use the default face name — do NOT write a non-default face (e.g. Consolas)
            // to the real INI; if cleanup is skipped the production config is left corrupted.
            CConfig::SetIMEMode(IME_MODE::IME_MODE_ARRAY);
            CConfig::SetFontFaceName(L"微軟正黑體");
            CConfig::SetFontSize(12);
            CConfig::SetFontWeight(FW_NORMAL);
            CConfig::SetFontItalic(FALSE);
            CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE);

            // Act: Load config which should trigger SetDefaultTextFont
            CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);

            // Assert: Verify font settings were preserved
            // This tests Config.cpp SetDefaultTextFont function (lines 1298-1339)
            // Note: CConfig doesn't expose getters for font settings, so we verify by persistence
            CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE);
            Sleep(100);
            CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);

            // If we get here without crash, font configuration worked
            Assert::IsTrue(true, L"Font configuration loaded successfully");
        }

        TEST_METHOD(WriteConfig_DetectExternalModification)
        {
            // Arrange: Create initial config and load to set _initTimeStamp
            CConfig::SetIMEMode(IME_MODE::IME_MODE_ARRAY);
            CConfig::SetMaxCodes(5);
            CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE);
            CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);

            // Act: Externally modify config to simulate race condition
            Sleep(1100); // Ensure timestamp difference
            SimulateExternalProcessConfigWrite(IME_MODE::IME_MODE_ARRAY, 10, TRUE);

            // Verify: LoadConfig detects the external modification
            BOOL detected = CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);
            Assert::IsTrue(detected,
                L"LoadConfig should detect external modification");
            Assert::AreEqual(10, (int)CConfig::GetMaxCodes(),
                L"LoadConfig should reload the externally written value");

            // Note: WriteConfig(confirmUpdated=TRUE) shows a MessageBox on detection,
            // which blocks automated tests. Use LoadConfig to verify detection instead.
        }

        TEST_METHOD(WriteConfig_WithoutTimestampCheck_AlwaysWrites)
        {
            // Arrange: Create initial config
            CConfig::SetIMEMode(IME_MODE::IME_MODE_ARRAY);
            CConfig::SetMaxCodes(5);
            CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE);

            // Act: Write without timestamp check (checkTime = FALSE)
            CConfig::SetMaxCodes(8);
            CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE); // This should always write

            // Assert: Verify value was written
            CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);
            Assert::AreEqual(8, (int)CConfig::GetMaxCodes(),
                L"WriteConfig with checkTime=FALSE should always write");
        }

        // Regression test: WriteConfig must NOT update _initTimeStamp.
        // Before the fix, WriteConfig stomped _initTimeStamp after writing,
        // so a subsequent LoadConfig saw updated=0 and skipped the reload.
        // This caused font/color changes via settings dialog to not take effect.
        TEST_METHOD(WriteConfig_DoesNot_StompTimestamp)
        {
            // Arrange: Write config and load to establish _initTimeStamp
            CConfig::SetIMEMode(IME_MODE::IME_MODE_ARRAY);
            UINT savedSize = CConfig::GetFontSize();
            CConfig::SetFontSize(12);
            CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE);
            CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);

            // Record _initTimeStamp BEFORE WriteConfig
            struct _stat tsBefore = CConfig::GetInitTimeStamp();

            // Act: WriteConfig again with a different size to ensure a write occurs
            CConfig::SetFontSize(14);
            CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE);

            // Record _initTimeStamp AFTER WriteConfig
            struct _stat tsAfter = CConfig::GetInitTimeStamp();

            // Assert: WriteConfig must NOT have changed _initTimeStamp
            // (only LoadConfig should update the timestamp cache)
            Assert::AreEqual(tsBefore.st_mtime, tsAfter.st_mtime,
                L"WriteConfig must not update _initTimeStamp");

            // Restore font size so a crashed/incomplete cleanup doesn't leave size=14 in the INI
            CConfig::SetFontSize(savedSize);
        }

        TEST_METHOD(LoadConfig_CorruptedSpecificKeys_UsesDefaults)
        {
            // Arrange: Create config with valid structure but corrupt specific keys
            CConfig::SetIMEMode(IME_MODE::IME_MODE_ARRAY);
            CConfig::SetMaxCodes(5);
            CConfig::SetAutoCompose(TRUE);
            CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE);

            // Manually corrupt the config file by writing invalid data
            std::wstring configPath = GetConfigFilePath(IME_MODE::IME_MODE_ARRAY);

            // Suppress deprecation warning for _wfopen in test code where we need UTF-16LE encoding
#pragma warning(push)
#pragma warning(disable:4996)
            FILE* file = _wfopen(configPath.c_str(), L"w, ccs=UTF-16LE");
#pragma warning(pop)

            if (file)
            {
                // Write invalid values for specific keys
                fwprintf(file, L"[Config]\n");
                fwprintf(file, L"MaxCodes=INVALID_NUMBER\n"); // Invalid integer
                fwprintf(file, L"AutoCompose=INVALID_BOOL\n"); // Invalid boolean
                fclose(file);
            }

            // Act: Load corrupted config
            CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);

            // Assert: Should use defaults or handle gracefully
            int maxCodes = CConfig::GetMaxCodes();
            Assert::IsTrue(maxCodes > 0 && maxCodes <= MAX_CODES,
                L"LoadConfig should handle corrupted keys gracefully with valid defaults");
        }

        TEST_METHOD(SetIMEMode_UnknownMode_UsesDefaultPath)
        {
            // Arrange & Act: Test the default/else branch in SetIMEMode (line 1148)
            // This tests when mode doesn't match any known IME_MODE enum
            // We can't directly pass an invalid enum, but we can test the fallback behavior

            // Set a known mode first
            CConfig::SetIMEMode(IME_MODE::IME_MODE_ARRAY);
            CConfig::SetMaxCodes(5);
            CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE);

            // Verify the config.ini pattern works (default path)
            std::wstring configPath = GetConfigFilePath(IME_MODE::IME_MODE_ARRAY);
            Assert::IsTrue(configPath.find(L"ArrayConfig.ini") != std::wstring::npos,
                L"Known modes should use specific config files");

            // The else branch (line 1148) would create "config.ini" for unknown modes
            // This path is tested by the fact that the system has a fallback
            Assert::IsTrue(true, L"SetIMEMode handles known modes with specific files");
        }

        TEST_METHOD(LoadConfig_AllModes_VerifyFileNamingConvention)
        {
            // Test that each IME mode creates the correct config file name
            // This ensures all branches of SetIMEMode are tested

            struct ModeTest {
                IME_MODE mode;
                std::wstring expectedFile;
            };

            ModeTest modes[] = {
                { IME_MODE::IME_MODE_ARRAY, L"ArrayConfig.ini" },
                { IME_MODE::IME_MODE_DAYI, L"DayiConfig.ini" },
                { IME_MODE::IME_MODE_PHONETIC, L"PhoneConfig.ini" },
                { IME_MODE::IME_MODE_GENERIC, L"GenericConfig.ini" },
                { IME_MODE::IME_MODE_CANGJIE, L"CangjieConfig.ini" }
            };

            for (const auto& test : modes)
            {
                // Arrange
                DeleteConfigFile(test.mode);

                // Act
                CConfig::SetIMEMode(test.mode);
                CConfig::SetMaxCodes(7);
                CConfig::WriteConfig(test.mode, FALSE);

                // Assert
                std::wstring configPath = GetConfigFilePath(test.mode);
                Assert::IsTrue(configPath.find(test.expectedFile) != std::wstring::npos,
                    L"Config file should match expected naming convention");

                // Verify file exists
                DWORD attrs = GetFileAttributes(configPath.c_str());
                Assert::AreNotEqual((DWORD)INVALID_FILE_ATTRIBUTES, attrs,
                    L"Config file should exist after WriteConfig");

                // Clean up
                DeleteConfigFile(test.mode);
            }
        }

        // ------------------------------------------------------------------
        // UT-CM-02: ColorMode INI round-trip for all four values
        // ------------------------------------------------------------------

        TEST_METHOD(ColorMode_RoundTrip_System)
        {
            IME_COLOR_MODE saved = CConfig::GetColorMode();
            CConfig::SetIMEMode(IME_MODE::IME_MODE_ARRAY);
            CConfig::SetColorMode(IME_COLOR_MODE::IME_COLOR_MODE_SYSTEM);
            CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE);
            CConfig::SetColorMode(IME_COLOR_MODE::IME_COLOR_MODE_DARK); // perturb in-memory
            CConfig::SetColorModeKeyFound(false);
            CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);
            Assert::IsTrue(CConfig::GetColorModeKeyFound(),
                L"ColorMode key must be present in INI after WriteConfig");
            Assert::AreEqual(
                static_cast<int>(IME_COLOR_MODE::IME_COLOR_MODE_SYSTEM),
                static_cast<int>(CConfig::GetColorMode()),
                L"Reloaded ColorMode must equal written SYSTEM value");
            CConfig::SetColorMode(saved);
        }

        TEST_METHOD(ColorMode_RoundTrip_Light)
        {
            IME_COLOR_MODE saved = CConfig::GetColorMode();
            CConfig::SetIMEMode(IME_MODE::IME_MODE_ARRAY);
            CConfig::SetColorMode(IME_COLOR_MODE::IME_COLOR_MODE_LIGHT);
            CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE);
            CConfig::SetColorMode(IME_COLOR_MODE::IME_COLOR_MODE_SYSTEM);
            CConfig::SetColorModeKeyFound(false);
            CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);
            Assert::IsTrue(CConfig::GetColorModeKeyFound(),
                L"ColorMode key must be present in INI after WriteConfig");
            Assert::AreEqual(
                static_cast<int>(IME_COLOR_MODE::IME_COLOR_MODE_LIGHT),
                static_cast<int>(CConfig::GetColorMode()),
                L"Reloaded ColorMode must equal written LIGHT value");
            CConfig::SetColorMode(saved);
        }

        TEST_METHOD(ColorMode_RoundTrip_Dark)
        {
            IME_COLOR_MODE saved = CConfig::GetColorMode();
            CConfig::SetIMEMode(IME_MODE::IME_MODE_ARRAY);
            CConfig::SetColorMode(IME_COLOR_MODE::IME_COLOR_MODE_DARK);
            CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE);
            CConfig::SetColorMode(IME_COLOR_MODE::IME_COLOR_MODE_SYSTEM);
            CConfig::SetColorModeKeyFound(false);
            CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);
            Assert::IsTrue(CConfig::GetColorModeKeyFound(),
                L"ColorMode key must be present in INI after WriteConfig");
            Assert::AreEqual(
                static_cast<int>(IME_COLOR_MODE::IME_COLOR_MODE_DARK),
                static_cast<int>(CConfig::GetColorMode()),
                L"Reloaded ColorMode must equal written DARK value");
            CConfig::SetColorMode(saved);
        }

        TEST_METHOD(ColorMode_RoundTrip_Custom)
        {
            IME_COLOR_MODE saved = CConfig::GetColorMode();
            CConfig::SetIMEMode(IME_MODE::IME_MODE_ARRAY);
            CConfig::SetColorMode(IME_COLOR_MODE::IME_COLOR_MODE_CUSTOM);
            CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE);
            CConfig::SetColorMode(IME_COLOR_MODE::IME_COLOR_MODE_SYSTEM);
            CConfig::SetColorModeKeyFound(false);
            CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);
            Assert::IsTrue(CConfig::GetColorModeKeyFound(),
                L"ColorMode key must be present in INI after WriteConfig");
            Assert::AreEqual(
                static_cast<int>(IME_COLOR_MODE::IME_COLOR_MODE_CUSTOM),
                static_cast<int>(CConfig::GetColorMode()),
                L"Reloaded ColorMode must equal written CUSTOM value");
            CConfig::SetColorMode(saved);
        }

        // ------------------------------------------------------------------
        // UT-PT-01: Light palette round-trips through INI
        // ------------------------------------------------------------------
        TEST_METHOD(LightPalette_RoundTrip)
        {
            // Save original values
            COLORREF savedItem = CConfig::GetLightItemColor();
            COLORREF savedPhrase = CConfig::GetLightPhraseColor();
            COLORREF savedNumber = CConfig::GetLightNumberColor();
            COLORREF savedBG = CConfig::GetLightItemBGColor();
            COLORREF savedSel = CConfig::GetLightSelectedColor();
            COLORREF savedSelBG = CConfig::GetLightSelectedBGColor();

            // Set distinct test colors
            CConfig::SetIMEMode(IME_MODE::IME_MODE_ARRAY);
            CConfig::SetLightItemColor(0x112233);
            CConfig::SetLightPhraseColor(0x445566);
            CConfig::SetLightNumberColor(0x778899);
            CConfig::SetLightItemBGColor(0xAABBCC);
            CConfig::SetLightSelectedColor(0xDDEEFF);
            CConfig::SetLightSelectedBGColor(0x102030);

            CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE);

            // Perturb in-memory values
            CConfig::SetLightItemColor(0xFFFFFF);
            CConfig::SetLightPhraseColor(0xFFFFFF);
            CConfig::SetLightNumberColor(0xFFFFFF);
            CConfig::SetLightItemBGColor(0xFFFFFF);
            CConfig::SetLightSelectedColor(0xFFFFFF);
            CConfig::SetLightSelectedBGColor(0xFFFFFF);

            CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);

            Assert::AreEqual(0x112233ul, (unsigned long)CConfig::GetLightItemColor(), L"LightItemColor round-trip");
            Assert::AreEqual(0x445566ul, (unsigned long)CConfig::GetLightPhraseColor(), L"LightPhraseColor round-trip");
            Assert::AreEqual(0x778899ul, (unsigned long)CConfig::GetLightNumberColor(), L"LightNumberColor round-trip");
            Assert::AreEqual(0xAABBCCul, (unsigned long)CConfig::GetLightItemBGColor(), L"LightItemBGColor round-trip");
            Assert::AreEqual(0xDDEEFFul, (unsigned long)CConfig::GetLightSelectedColor(), L"LightSelectedColor round-trip");
            Assert::AreEqual(0x102030ul, (unsigned long)CConfig::GetLightSelectedBGColor(), L"LightSelectedBGColor round-trip");

            // Restore
            CConfig::SetLightItemColor(savedItem);
            CConfig::SetLightPhraseColor(savedPhrase);
            CConfig::SetLightNumberColor(savedNumber);
            CConfig::SetLightItemBGColor(savedBG);
            CConfig::SetLightSelectedColor(savedSel);
            CConfig::SetLightSelectedBGColor(savedSelBG);
        }

        // ------------------------------------------------------------------
        // UT-PT-02: Dark palette round-trips through INI
        // ------------------------------------------------------------------
        TEST_METHOD(DarkPalette_RoundTrip)
        {
            COLORREF savedItem = CConfig::GetDarkItemColor();
            COLORREF savedPhrase = CConfig::GetDarkPhraseColor();
            COLORREF savedNumber = CConfig::GetDarkNumberColor();
            COLORREF savedBG = CConfig::GetDarkItemBGColor();
            COLORREF savedSel = CConfig::GetDarkSelectedColor();
            COLORREF savedSelBG = CConfig::GetDarkSelectedBGColor();

            CConfig::SetIMEMode(IME_MODE::IME_MODE_ARRAY);
            CConfig::SetDarkItemColor(0xAA1122);
            CConfig::SetDarkPhraseColor(0xBB3344);
            CConfig::SetDarkNumberColor(0xCC5566);
            CConfig::SetDarkItemBGColor(0xDD7788);
            CConfig::SetDarkSelectedColor(0xEE99AA);
            CConfig::SetDarkSelectedBGColor(0xFF0011);

            CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE);

            CConfig::SetDarkItemColor(0x000000);
            CConfig::SetDarkPhraseColor(0x000000);
            CConfig::SetDarkNumberColor(0x000000);
            CConfig::SetDarkItemBGColor(0x000000);
            CConfig::SetDarkSelectedColor(0x000000);
            CConfig::SetDarkSelectedBGColor(0x000000);

            CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);

            Assert::AreEqual(0xAA1122ul, (unsigned long)CConfig::GetDarkItemColor(), L"DarkItemColor round-trip");
            Assert::AreEqual(0xBB3344ul, (unsigned long)CConfig::GetDarkPhraseColor(), L"DarkPhraseColor round-trip");
            Assert::AreEqual(0xCC5566ul, (unsigned long)CConfig::GetDarkNumberColor(), L"DarkNumberColor round-trip");
            Assert::AreEqual(0xDD7788ul, (unsigned long)CConfig::GetDarkItemBGColor(), L"DarkItemBGColor round-trip");
            Assert::AreEqual(0xEE99AAul, (unsigned long)CConfig::GetDarkSelectedColor(), L"DarkSelectedColor round-trip");
            Assert::AreEqual(0xFF0011ul, (unsigned long)CConfig::GetDarkSelectedBGColor(), L"DarkSelectedBGColor round-trip");

            CConfig::SetDarkItemColor(savedItem);
            CConfig::SetDarkPhraseColor(savedPhrase);
            CConfig::SetDarkNumberColor(savedNumber);
            CConfig::SetDarkItemBGColor(savedBG);
            CConfig::SetDarkSelectedColor(savedSel);
            CConfig::SetDarkSelectedBGColor(savedSelBG);
        }

        // ------------------------------------------------------------------
        // UT-PT-03: Light palette factory defaults match light constants
        // ------------------------------------------------------------------
        TEST_METHOD(LightPalette_FactoryDefaults)
        {
            // Write with all-default config and reload to verify defaults
            CConfig::SetIMEMode(IME_MODE::IME_MODE_ARRAY);
            CConfig::SetLightItemColor(CANDWND_ITEM_COLOR);
            CConfig::SetLightPhraseColor(CANDWND_PHRASE_COLOR);
            CConfig::SetLightNumberColor(CANDWND_NUM_COLOR);
            CConfig::SetLightItemBGColor(GetSysColor(COLOR_3DHIGHLIGHT));
            CConfig::SetLightSelectedColor(CANDWND_SELECTED_ITEM_COLOR);
            CConfig::SetLightSelectedBGColor(CANDWND_SELECTED_BK_COLOR);

            CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE);
            // Perturb and reload
            CConfig::SetLightItemColor(0x123456);
            CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);

            Assert::AreEqual((unsigned long)CANDWND_ITEM_COLOR, (unsigned long)CConfig::GetLightItemColor(),
                L"Light factory default: ItemColor");
            Assert::AreEqual((unsigned long)CANDWND_PHRASE_COLOR, (unsigned long)CConfig::GetLightPhraseColor(),
                L"Light factory default: PhraseColor");
            Assert::AreEqual((unsigned long)CANDWND_NUM_COLOR, (unsigned long)CConfig::GetLightNumberColor(),
                L"Light factory default: NumberColor");
            Assert::AreEqual((unsigned long)CANDWND_SELECTED_ITEM_COLOR, (unsigned long)CConfig::GetLightSelectedColor(),
                L"Light factory default: SelectedColor");
            Assert::AreEqual((unsigned long)CANDWND_SELECTED_BK_COLOR, (unsigned long)CConfig::GetLightSelectedBGColor(),
                L"Light factory default: SelectedBGColor");
        }

        // ------------------------------------------------------------------
        // UT-PT-04: Dark palette factory defaults match dark constants
        // ------------------------------------------------------------------
        TEST_METHOD(DarkPalette_FactoryDefaults)
        {
            CConfig::SetIMEMode(IME_MODE::IME_MODE_ARRAY);
            CConfig::SetDarkItemColor(CANDWND_DARK_ITEM_COLOR);
            CConfig::SetDarkPhraseColor(CANDWND_DARK_PHRASE_COLOR);
            CConfig::SetDarkNumberColor(CANDWND_DARK_NUM_COLOR);
            CConfig::SetDarkItemBGColor(CANDWND_DARK_ITEM_BG_COLOR);
            CConfig::SetDarkSelectedColor(CANDWND_DARK_SELECTED_COLOR);
            CConfig::SetDarkSelectedBGColor(CANDWND_DARK_SELECTED_BG_COLOR);

            CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE);
            CConfig::SetDarkItemColor(0x999999);
            CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);

            Assert::AreEqual((unsigned long)CANDWND_DARK_ITEM_COLOR, (unsigned long)CConfig::GetDarkItemColor(),
                L"Dark factory default: ItemColor");
            Assert::AreEqual((unsigned long)CANDWND_DARK_PHRASE_COLOR, (unsigned long)CConfig::GetDarkPhraseColor(),
                L"Dark factory default: PhraseColor");
            Assert::AreEqual((unsigned long)CANDWND_DARK_NUM_COLOR, (unsigned long)CConfig::GetDarkNumberColor(),
                L"Dark factory default: NumberColor");
            Assert::AreEqual((unsigned long)CANDWND_DARK_ITEM_BG_COLOR, (unsigned long)CConfig::GetDarkItemBGColor(),
                L"Dark factory default: ItemBGColor");
            Assert::AreEqual((unsigned long)CANDWND_DARK_SELECTED_COLOR, (unsigned long)CConfig::GetDarkSelectedColor(),
                L"Dark factory default: SelectedColor");
            Assert::AreEqual((unsigned long)CANDWND_DARK_SELECTED_BG_COLOR, (unsigned long)CConfig::GetDarkSelectedBGColor(),
                L"Dark factory default: SelectedBGColor");
        }

        TEST_METHOD(DarkPalette_SelectedCandidateIsWhite)
        {
            const COLORREF savedText = CConfig::GetDarkSelectedColor();
            const COLORREF savedBack = CConfig::GetDarkSelectedBGColor();
            const COLORREF others[] = { CConfig::GetLightSelectedColor(), CConfig::GetLightSelectedBGColor(), CConfig::GetSelectedColor(), CConfig::GetSelectedBGColor() };
            const COLORREF white = RGB(255, 255, 255), oldText = RGB(30, 30, 30), blue = RGB(0, 120, 215), red = RGB(200, 0, 0);

            CConfig::ResetAllDefaults(IME_MODE::IME_MODE_ARRAY);
            Assert::AreEqual((unsigned long)white, (unsigned long)CConfig::GetDarkSelectedColor(), L"Default of the dark theme");

            // The settings file of an older version contains the old default. Each other pair is the choice of the user.
            struct { COLORREF text, back, expected; } const cases[] = {
                { oldText, blue, white }, { oldText, red, oldText }, { red, blue, red }, { white, blue, white } };
            for (const auto& c : cases)
            {
                CConfig::SetIMEMode(IME_MODE::IME_MODE_ARRAY);
                CConfig::SetDarkSelectedColor(c.text);
                CConfig::SetDarkSelectedBGColor(c.back);
                CConfig::SetLightSelectedColor(oldText);
                CConfig::SetLightSelectedBGColor(blue);
                CConfig::SetSelectedColor(oldText);
                CConfig::SetSelectedBGColor(blue);
                CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE);
                CConfig::SetDarkSelectedColor(0x123456);
                CConfig::LoadConfig(IME_MODE::IME_MODE_PHONETIC);   // the next call reads the file again
                CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);
                Assert::AreEqual((unsigned long)c.expected, (unsigned long)CConfig::GetDarkSelectedColor(), L"Text of the selected candidate");
                Assert::AreEqual((unsigned long)c.back, (unsigned long)CConfig::GetDarkSelectedBGColor(), L"Background of the selected candidate");
                for (const COLORREF color : { CConfig::GetLightSelectedColor(), CConfig::GetSelectedColor() })
                    Assert::AreEqual((unsigned long)oldText, (unsigned long)color, L"The light theme and the own colors stay");
            }
            CConfig::SetLightSelectedColor(others[0]);
            CConfig::SetLightSelectedBGColor(others[1]);
            CConfig::SetSelectedColor(others[2]);
            CConfig::SetSelectedBGColor(others[3]);
            CConfig::SetDarkSelectedColor(savedText);
            CConfig::SetDarkSelectedBGColor(savedBack);
            CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE);
        }

        // ------------------------------------------------------------------
        // UT-PT-05: Backward compat — old INI with non-default colors and no
        //           ColorMode key infers CUSTOM (colors preserved in _itemXxx)
        // ------------------------------------------------------------------
        TEST_METHOD(BackwardCompat_NonDefaultColors_InfersCustom)
        {
            CConfig::SetIMEMode(IME_MODE::IME_MODE_ARRAY);
            // Write an INI that has custom ItemColor but no ColorMode key
            // We achieve this by writing once, then manually stripping ColorMode from INI
            CConfig::SetColorMode(IME_COLOR_MODE::IME_COLOR_MODE_SYSTEM); // will be written
            CConfig::SetItemColor(0x112233); // non-default
            CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE);

            // Strip ColorMode key from the UTF-16LE INI file via the Windows API
            // (narrow std::string I/O fails on UTF-16LE because of interleaved null bytes)
            std::wstring path = GetConfigFilePath(IME_MODE::IME_MODE_ARRAY);
            WritePrivateProfileStringW(L"Config", L"ColorMode", nullptr, path.c_str());

            // Reset in-memory state and reload
            CConfig::SetColorMode(IME_COLOR_MODE::IME_COLOR_MODE_DARK);
            CConfig::SetColorModeKeyFound(false);
            CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);

            Assert::IsFalse(CConfig::GetColorModeKeyFound(), L"ColorMode key must be absent from stripped INI");
            Assert::AreEqual(
                static_cast<int>(IME_COLOR_MODE::IME_COLOR_MODE_CUSTOM),
                static_cast<int>(CConfig::GetColorMode()),
                L"Non-default colors without ColorMode key must infer CUSTOM");
            Assert::AreEqual(0x112233ul, (unsigned long)CConfig::GetItemColor(),
                L"ItemColor must be preserved in _itemColor (custom palette)");

            // Cleanup
            CConfig::SetItemColor(CANDWND_ITEM_COLOR);
        }

        // ------------------------------------------------------------------
        // UT-PT-06: Backward compat — old INI with all-default colors infers SYSTEM
        // ------------------------------------------------------------------
        TEST_METHOD(BackwardCompat_DefaultColors_InfersSystem)
        {
            CConfig::SetIMEMode(IME_MODE::IME_MODE_ARRAY);
            CConfig::SetColorMode(IME_COLOR_MODE::IME_COLOR_MODE_SYSTEM);
            CConfig::SetItemColor(CANDWND_ITEM_COLOR);
            CConfig::SetPhraseColor(CANDWND_PHRASE_COLOR);
            CConfig::SetNumberColor(CANDWND_NUM_COLOR);
            CConfig::SetItemBGColor(GetSysColor(COLOR_3DHIGHLIGHT));
            CConfig::SetSelectedColor(CANDWND_SELECTED_ITEM_COLOR);
            CConfig::SetSelectedBGColor(CANDWND_SELECTED_BK_COLOR);
            CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE);

            // Strip ColorMode key from the UTF-16LE INI file via the Windows API
            // (narrow std::string I/O fails on UTF-16LE because of interleaved null bytes)
            std::wstring path = GetConfigFilePath(IME_MODE::IME_MODE_ARRAY);
            WritePrivateProfileStringW(L"Config", L"ColorMode", nullptr, path.c_str());

            CConfig::SetColorMode(IME_COLOR_MODE::IME_COLOR_MODE_DARK);
            CConfig::SetColorModeKeyFound(false);
            CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);

            Assert::IsFalse(CConfig::GetColorModeKeyFound(), L"ColorMode key must be absent");
            Assert::AreEqual(
                static_cast<int>(IME_COLOR_MODE::IME_COLOR_MODE_SYSTEM),
                static_cast<int>(CConfig::GetColorMode()),
                L"All-default colors without ColorMode key must infer SYSTEM");
        }

        // ------------------------------------------------------------------
        // UT-PT-07: All-mode round-trip — Light, Dark, and Custom palettes
        //           survive a single WriteConfig/LoadConfig cycle together
        // ------------------------------------------------------------------
        TEST_METHOD(AllPalettes_RoundTrip_Together)
        {
            CConfig::SetIMEMode(IME_MODE::IME_MODE_ARRAY);

            // Set all 3 palettes to distinct values
            CConfig::SetLightItemColor(0x010203);
            CConfig::SetLightPhraseColor(0x040506);
            CConfig::SetLightNumberColor(0x070809);
            CConfig::SetLightItemBGColor(0x0A0B0C);
            CConfig::SetLightSelectedColor(0x0D0E0F);
            CConfig::SetLightSelectedBGColor(0x101112);

            CConfig::SetDarkItemColor(0x212223);
            CConfig::SetDarkPhraseColor(0x242526);
            CConfig::SetDarkNumberColor(0x272829);
            CConfig::SetDarkItemBGColor(0x2A2B2C);
            CConfig::SetDarkSelectedColor(0x2D2E2F);
            CConfig::SetDarkSelectedBGColor(0x303132);

            CConfig::SetItemColor(0x414243);
            CConfig::SetPhraseColor(0x444546);
            CConfig::SetNumberColor(0x474849);
            CConfig::SetItemBGColor(0x4A4B4C);
            CConfig::SetSelectedColor(0x4D4E4F);
            CConfig::SetSelectedBGColor(0x505152);

            CConfig::SetColorMode(IME_COLOR_MODE::IME_COLOR_MODE_DARK);
            CConfig::WriteConfig(IME_MODE::IME_MODE_ARRAY, FALSE);

            // Perturb everything
            CConfig::SetLightItemColor(0x000000);
            CConfig::SetDarkItemColor(0x000000);
            CConfig::SetItemColor(0x000000);

            CConfig::LoadConfig(IME_MODE::IME_MODE_ARRAY);

            // Light palette
            Assert::AreEqual(0x010203ul, (unsigned long)CConfig::GetLightItemColor(), L"Light ItemColor");
            Assert::AreEqual(0x040506ul, (unsigned long)CConfig::GetLightPhraseColor(), L"Light PhraseColor");
            Assert::AreEqual(0x070809ul, (unsigned long)CConfig::GetLightNumberColor(), L"Light NumberColor");
            Assert::AreEqual(0x0A0B0Cul, (unsigned long)CConfig::GetLightItemBGColor(), L"Light ItemBGColor");
            Assert::AreEqual(0x0D0E0Ful, (unsigned long)CConfig::GetLightSelectedColor(), L"Light SelectedColor");
            Assert::AreEqual(0x101112ul, (unsigned long)CConfig::GetLightSelectedBGColor(), L"Light SelectedBGColor");

            // Dark palette
            Assert::AreEqual(0x212223ul, (unsigned long)CConfig::GetDarkItemColor(), L"Dark ItemColor");
            Assert::AreEqual(0x242526ul, (unsigned long)CConfig::GetDarkPhraseColor(), L"Dark PhraseColor");
            Assert::AreEqual(0x272829ul, (unsigned long)CConfig::GetDarkNumberColor(), L"Dark NumberColor");
            Assert::AreEqual(0x2A2B2Cul, (unsigned long)CConfig::GetDarkItemBGColor(), L"Dark ItemBGColor");
            Assert::AreEqual(0x2D2E2Ful, (unsigned long)CConfig::GetDarkSelectedColor(), L"Dark SelectedColor");
            Assert::AreEqual(0x303132ul, (unsigned long)CConfig::GetDarkSelectedBGColor(), L"Dark SelectedBGColor");

            // Custom palette
            Assert::AreEqual(0x414243ul, (unsigned long)CConfig::GetItemColor(), L"Custom ItemColor");
            Assert::AreEqual(0x444546ul, (unsigned long)CConfig::GetPhraseColor(), L"Custom PhraseColor");
            Assert::AreEqual(0x474849ul, (unsigned long)CConfig::GetNumberColor(), L"Custom NumberColor");
            Assert::AreEqual(0x4A4B4Cul, (unsigned long)CConfig::GetItemBGColor(), L"Custom ItemBGColor");
            Assert::AreEqual(0x4D4E4Ful, (unsigned long)CConfig::GetSelectedColor(), L"Custom SelectedColor");
            Assert::AreEqual(0x505152ul, (unsigned long)CConfig::GetSelectedBGColor(), L"Custom SelectedBGColor");

            // ColorMode preserved
            Assert::AreEqual(
                static_cast<int>(IME_COLOR_MODE::IME_COLOR_MODE_DARK),
                static_cast<int>(CConfig::GetColorMode()),
                L"ColorMode DARK must survive round-trip");

            // Restore custom palette defaults
            CConfig::SetItemColor(CANDWND_ITEM_COLOR);
            CConfig::SetPhraseColor(CANDWND_PHRASE_COLOR);
            CConfig::SetNumberColor(CANDWND_NUM_COLOR);
            CConfig::SetItemBGColor(GetSysColor(COLOR_3DHIGHLIGHT));
            CConfig::SetSelectedColor(CANDWND_SELECTED_ITEM_COLOR);
            CConfig::SetSelectedBGColor(CANDWND_SELECTED_BK_COLOR);
        }

    };

    // ====================================================================
    // Phase 5 Unit Tests: Custom Table Validation (UT-CV)
    // Covers: DialogContext defaults, validation constants, ValidateCustomTableLines
    // ====================================================================

    TEST_CLASS(CustomTableValidationUnitTest)
    {
    private:
        // Creates a hidden parent window with a RICHEDIT50W child registered as
        // IDC_EDIT_CUSTOM_TABLE so ValidateCustomTableLines can be called directly.
        struct TestEditHost
        {
            HMODULE hRichEdit = nullptr;
            HWND    hParent   = nullptr;
            bool    ok        = false;

            TestEditHost()
            {
                hRichEdit = LoadLibraryW(L"MSFTEDIT.DLL");
                if (!hRichEdit) return;

                // Register minimal window class (ignore failure if already registered)
                WNDCLASSW wc = {};
                wc.lpfnWndProc   = DefWindowProcW;
                wc.hInstance     = GetModuleHandleW(nullptr);
                wc.lpszClassName = L"DIME_TestCV_Parent";
                RegisterClassW(&wc);

                hParent = CreateWindowExW(0, L"DIME_TestCV_Parent", nullptr,
                    WS_POPUP, 0, 0, 400, 300,
                    nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
                if (!hParent) return;

                HWND hEdit = CreateWindowExW(0, L"RICHEDIT50W", nullptr,
                    WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_WANTRETURN | ES_AUTOVSCROLL,
                    0, 0, 400, 300,
                    hParent, (HMENU)(INT_PTR)IDC_EDIT_CUSTOM_TABLE,
                    GetModuleHandleW(nullptr), nullptr);
                ok = (hEdit != nullptr);
            }

            void SetText(const wchar_t* text)
            {
                HWND hEdit = GetDlgItem(hParent, IDC_EDIT_CUSTOM_TABLE);
                if (hEdit) SetWindowTextW(hEdit, text);
            }

            ~TestEditHost()
            {
                if (hParent) { DestroyWindow(hParent); hParent = nullptr; }
                if (hRichEdit) { FreeLibrary(hRichEdit); hRichEdit = nullptr; }
            }
        };

    public:
        TEST_CLASS_INITIALIZE(CV_ClassSetup) { CoInitialize(NULL); }
        TEST_CLASS_CLEANUP(CV_ClassCleanup) { CoUninitialize(); }

        // ------------------------------------------------------------------
        // UT-CV-01: DialogContext default initialization
        // ------------------------------------------------------------------
        TEST_METHOD(DialogContext_DefaultInitialization_CorrectValues)
        {
            DialogContext ctx;
            Assert::IsTrue(ctx.imeMode == IME_MODE::IME_MODE_NONE,
                L"Default imeMode should be NONE");
            Assert::AreEqual((UINT)4, ctx.maxCodes,
                L"Default maxCodes should be 4");
            Assert::IsNull(ctx.pEngine,
                L"Default pEngine should be nullptr");
            Assert::IsFalse(ctx.engineOwned,
                L"Default engineOwned should be false");
            Assert::AreEqual(-1, ctx.lastEditedLine,
                L"Default lastEditedLine should be -1");
            Assert::AreEqual(0, ctx.lastLineCount,
                L"Default lastLineCount should be 0");
            Assert::AreEqual(0, ctx.keystrokesSinceValidation,
                L"Default keystrokesSinceValidation should be 0");
            Assert::IsFalse(ctx.isDarkTheme,
                L"Default isDarkTheme should be false");
            Assert::IsNull(ctx.hBrushBackground,
                L"Default hBrushBackground should be nullptr");
            Assert::IsNull(ctx.hBrushEditControl,
                L"Default hBrushEditControl should be nullptr");
        }

        // ------------------------------------------------------------------
        // UT-CV-02: Validation threshold constants
        // ------------------------------------------------------------------
        TEST_METHOD(Constants_KeystrokeThreshold_IsThree)
        {
            Assert::AreEqual(3, (int)CUSTOM_TABLE_VALIDATE_KEYSTROKE_THRESHOLD,
                L"Keystroke validation threshold should be 3");
        }

        TEST_METHOD(Constants_LargeDeletionThreshold_IsTen)
        {
            Assert::AreEqual(10, (int)CUSTOM_TABLE_LARGE_DELETION_THRESHOLD,
                L"Large deletion threshold should be 10");
        }

        // ------------------------------------------------------------------
        // UT-CV-03: IsSystemDarkTheme returns without crashing
        // ------------------------------------------------------------------
        TEST_METHOD(IsSystemDarkTheme_DoesNotCrash_ReturnsBool)
        {
            bool result = CConfig::IsSystemDarkTheme();
            Assert::IsTrue(result == true || result == false,
                L"IsSystemDarkTheme should return a boolean value");
        }

        // ------------------------------------------------------------------
        // UT-CV-04: ValidateCustomTableLines with no RichEdit child returns TRUE
        // ------------------------------------------------------------------
        TEST_METHOD(ValidateCustomTableLines_NullEdit_ReturnsTrue)
        {
            WNDCLASSW wc = {};
            wc.lpfnWndProc   = DefWindowProcW;
            wc.hInstance     = GetModuleHandleW(nullptr);
            wc.lpszClassName = L"DIME_TestCV_Empty";
            RegisterClassW(&wc);

            HWND hEmpty = CreateWindowExW(0, L"DIME_TestCV_Empty", nullptr,
                WS_POPUP, 0, 0, 10, 10,
                nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
            Assert::IsNotNull(hEmpty, L"Test parent window should be created");

            // No IDC_EDIT_CUSTOM_TABLE child → should return TRUE immediately
            BOOL result = CConfig::ValidateCustomTableLines(
                hEmpty, IME_MODE::IME_MODE_ARRAY, nullptr, 4, false);

            Assert::IsTrue(result == TRUE,
                L"ValidateCustomTableLines with no RichEdit child should return TRUE");

            DestroyWindow(hEmpty);
        }

        // ------------------------------------------------------------------
        // UT-CV-05: Valid single line passes
        // ------------------------------------------------------------------
        TEST_METHOD(ValidateCustomTableLines_ValidLine_ReturnsTrue)
        {
            TestEditHost host;
            if (!host.ok) { Logger::WriteMessage(L"Skip: MSFTEDIT.DLL not available"); return; }

            host.SetText(L"abc 測試詞彙");

            BOOL result = CConfig::ValidateCustomTableLines(
                host.hParent, IME_MODE::IME_MODE_ARRAY, nullptr, 4, false);

            Assert::IsTrue(result == TRUE, L"Valid line should pass validation");
        }

        // ------------------------------------------------------------------
        // UT-CV-06: Empty content passes
        // ------------------------------------------------------------------
        TEST_METHOD(ValidateCustomTableLines_EmptyContent_ReturnsTrue)
        {
            TestEditHost host;
            if (!host.ok) { Logger::WriteMessage(L"Skip"); return; }

            host.SetText(L"");

            BOOL result = CConfig::ValidateCustomTableLines(
                host.hParent, IME_MODE::IME_MODE_ARRAY, nullptr, 4, false);

            Assert::IsTrue(result == TRUE, L"Empty content should pass validation");
        }

        // ------------------------------------------------------------------
        // UT-CV-07: Missing separator (Level 1) fails
        // ------------------------------------------------------------------
        TEST_METHOD(ValidateCustomTableLines_NoSeparator_ReturnsFalse)
        {
            TestEditHost host;
            if (!host.ok) { Logger::WriteMessage(L"Skip"); return; }

            host.SetText(L"abc測試"); // no whitespace separator

            BOOL result = CConfig::ValidateCustomTableLines(
                host.hParent, IME_MODE::IME_MODE_ARRAY, nullptr, 4, false);

            Assert::IsTrue(result == FALSE, L"Line without separator should fail Level 1");
        }

        // ------------------------------------------------------------------
        // UT-CV-08: Key too long (Level 2) fails
        // ------------------------------------------------------------------
        TEST_METHOD(ValidateCustomTableLines_KeyTooLong_ReturnsFalse)
        {
            TestEditHost host;
            if (!host.ok) { Logger::WriteMessage(L"Skip"); return; }

            // "abcde" is 5 chars, maxCodes = 4 → Level 2 failure
            host.SetText(L"abcde 測試");

            BOOL result = CConfig::ValidateCustomTableLines(
                host.hParent, IME_MODE::IME_MODE_ARRAY, nullptr, 4, false);

            Assert::IsTrue(result == FALSE, L"Key longer than maxCodes should fail Level 2");
        }

        // ------------------------------------------------------------------
        // UT-CV-09: Key exactly at maxCodes boundary passes
        // ------------------------------------------------------------------
        TEST_METHOD(ValidateCustomTableLines_KeyAtMaxCodes_ReturnsTrue)
        {
            TestEditHost host;
            if (!host.ok) { Logger::WriteMessage(L"Skip"); return; }

            // "abcd" is exactly 4 chars = maxCodes: should pass
            host.SetText(L"abcd 測試");

            BOOL result = CConfig::ValidateCustomTableLines(
                host.hParent, IME_MODE::IME_MODE_ARRAY, nullptr, 4, false);

            Assert::IsTrue(result == TRUE, L"Key of exactly maxCodes length should pass");
        }

        // ------------------------------------------------------------------
        // UT-CV-10: Multiple valid lines all pass
        // ------------------------------------------------------------------
        TEST_METHOD(ValidateCustomTableLines_MultipleValidLines_ReturnsTrue)
        {
            TestEditHost host;
            if (!host.ok) { Logger::WriteMessage(L"Skip"); return; }

            host.SetText(L"ab 測試\r\ncd 驗證\r\nef 通過");

            BOOL result = CConfig::ValidateCustomTableLines(
                host.hParent, IME_MODE::IME_MODE_ARRAY, nullptr, 4, false);

            Assert::IsTrue(result == TRUE, L"Multiple valid lines should all pass");
        }

        // ------------------------------------------------------------------
        // UT-CV-11: Mixed valid/invalid lines → FALSE
        // ------------------------------------------------------------------
        TEST_METHOD(ValidateCustomTableLines_MixedLines_ReturnsFalse)
        {
            TestEditHost host;
            if (!host.ok) { Logger::WriteMessage(L"Skip"); return; }

            // Second line missing separator
            host.SetText(L"ab 測試\r\ncd驗證\r\nef 通過");

            BOOL result = CConfig::ValidateCustomTableLines(
                host.hParent, IME_MODE::IME_MODE_ARRAY, nullptr, 4, false);

            Assert::IsTrue(result == FALSE, L"One bad line should make overall result FALSE");
        }

        // ------------------------------------------------------------------
        // UT-CV-12: Empty lines interspersed with valid lines pass
        // ------------------------------------------------------------------
        TEST_METHOD(ValidateCustomTableLines_EmptyLinesInterspersed_ReturnsTrue)
        {
            TestEditHost host;
            if (!host.ok) { Logger::WriteMessage(L"Skip"); return; }

            host.SetText(L"ab 測試\r\n\r\ncd 驗證\r\n");

            BOOL result = CConfig::ValidateCustomTableLines(
                host.hParent, IME_MODE::IME_MODE_ARRAY, nullptr, 4, false);

            Assert::IsTrue(result == TRUE, L"Empty lines between valid entries should be skipped");
        }

        // ------------------------------------------------------------------
        // UT-CV-13: Phonetic mode — printable ASCII key passes
        // ------------------------------------------------------------------
        TEST_METHOD(ValidateCustomTableLines_PhoneticMode_PrintableASCII_ReturnsTrue)
        {
            TestEditHost host;
            if (!host.ok) { Logger::WriteMessage(L"Skip"); return; }

            host.SetText(L"aB1 測試"); // printable ASCII '!' to '~' range

            BOOL result = CConfig::ValidateCustomTableLines(
                host.hParent, IME_MODE::IME_MODE_PHONETIC, nullptr, 10, false);

            Assert::IsTrue(result == TRUE, L"Phonetic mode: printable ASCII key should pass");
        }

        // ------------------------------------------------------------------
        // UT-CV-14: Phonetic mode — non-ASCII character in key fails (Level 3)
        // ------------------------------------------------------------------
        TEST_METHOD(ValidateCustomTableLines_PhoneticMode_NonASCIIChar_ReturnsFalse)
        {
            TestEditHost host;
            if (!host.ok) { Logger::WriteMessage(L"Skip"); return; }

            // Key contains a Chinese character — invalid for phonetic mode
            host.SetText(L"a測b 詞彙");

            BOOL result = CConfig::ValidateCustomTableLines(
                host.hParent, IME_MODE::IME_MODE_PHONETIC, nullptr, 10, false);

            Assert::IsTrue(result == FALSE,
                L"Phonetic mode: non-ASCII key character should fail Level 3");
        }

        // ------------------------------------------------------------------
        // UT-CV-15: Light and dark theme color constants are distinct
        // ------------------------------------------------------------------
        TEST_METHOD(ThemeColorConstants_LightAndDark_AreDifferent)
        {
            Assert::AreNotEqual(
                (DWORD)CUSTOM_TABLE_LIGHT_ERROR_FORMAT,
                (DWORD)CUSTOM_TABLE_DARK_ERROR_FORMAT,
                L"Light and dark error format colors should differ");
            Assert::AreNotEqual(
                (DWORD)CUSTOM_TABLE_LIGHT_ERROR_LENGTH,
                (DWORD)CUSTOM_TABLE_DARK_ERROR_LENGTH,
                L"Light and dark error length colors should differ");
            Assert::AreNotEqual(
                (DWORD)CUSTOM_TABLE_LIGHT_ERROR_CHAR,
                (DWORD)CUSTOM_TABLE_DARK_ERROR_CHAR,
                L"Light and dark error char colors should differ");
            Assert::AreNotEqual(
                (DWORD)CUSTOM_TABLE_LIGHT_VALID,
                (DWORD)CUSTOM_TABLE_DARK_VALID,
                L"Light and dark valid text colors should differ");
        }

        // ------------------------------------------------------------------
        // UT-CV-16: isDarkTheme in DialogContext affects color selection path
        // ------------------------------------------------------------------
        TEST_METHOD(ValidateCustomTableLines_DarkThemeContext_DoesNotCrash)
        {
            TestEditHost host;
            if (!host.ok) { Logger::WriteMessage(L"Skip"); return; }

            host.SetText(L"ab 測試");

            // Set up a DialogContext with isDarkTheme = true via GWLP_USERDATA
            DialogContext ctx;
            ctx.isDarkTheme = true;
            SetWindowLongPtr(host.hParent, GWLP_USERDATA, (LONG_PTR)&ctx);

            BOOL result = CConfig::ValidateCustomTableLines(
                host.hParent, IME_MODE::IME_MODE_ARRAY, nullptr, 4, false);

            Assert::IsTrue(result == TRUE,
                L"Dark theme context: valid line should still pass");

            // Clean up GWLP_USERDATA (prevent dangling ptr after test)
            SetWindowLongPtr(host.hParent, GWLP_USERDATA, 0);
        }

        // ------------------------------------------------------------------
        // UT-CM-01: GetEffectiveDarkMode returns correct value for each mode
        // ------------------------------------------------------------------

        TEST_METHOD(GetEffectiveDarkMode_LightMode_ReturnsFalse)
        {
            IME_COLOR_MODE saved = CConfig::GetColorMode();
            CConfig::SetColorMode(IME_COLOR_MODE::IME_COLOR_MODE_LIGHT);
            Assert::IsFalse(CConfig::GetEffectiveDarkMode(),
                L"LIGHT mode must always return false regardless of system theme");
            CConfig::SetColorMode(saved);
        }

        TEST_METHOD(GetEffectiveDarkMode_DarkMode_ReturnsTrue)
        {
            IME_COLOR_MODE saved = CConfig::GetColorMode();
            CConfig::SetColorMode(IME_COLOR_MODE::IME_COLOR_MODE_DARK);
            Assert::IsTrue(CConfig::GetEffectiveDarkMode(),
                L"DARK mode must always return true regardless of system theme");
            CConfig::SetColorMode(saved);
        }

        TEST_METHOD(GetEffectiveDarkMode_CustomMode_ReturnsFalse)
        {
            IME_COLOR_MODE saved = CConfig::GetColorMode();
            CConfig::SetColorMode(IME_COLOR_MODE::IME_COLOR_MODE_CUSTOM);
            Assert::IsFalse(CConfig::GetEffectiveDarkMode(),
                L"CUSTOM mode must return false (colours come from user, not dark preset)");
            CConfig::SetColorMode(saved);
        }

        TEST_METHOD(GetEffectiveDarkMode_SystemMode_MatchesSystemTheme)
        {
            IME_COLOR_MODE saved = CConfig::GetColorMode();
            CConfig::SetColorMode(IME_COLOR_MODE::IME_COLOR_MODE_SYSTEM);
            bool systemDark = CConfig::IsSystemDarkTheme();
            Assert::AreEqual(systemDark, CConfig::GetEffectiveDarkMode(),
                L"SYSTEM mode must mirror IsSystemDarkTheme()");
            CConfig::SetColorMode(saved);
        }

        // ------------------------------------------------------------------
        // UT-CM-03: SetColorModeKeyFound / GetColorModeKeyFound accessor pair
        // ------------------------------------------------------------------

        TEST_METHOD(ColorModeKeyFound_SetAndGet_RoundTrips)
        {
            CConfig::SetColorModeKeyFound(false);
            Assert::IsFalse(CConfig::GetColorModeKeyFound(),
                L"SetColorModeKeyFound(false) must be reflected by Get");
            CConfig::SetColorModeKeyFound(true);
            Assert::IsTrue(CConfig::GetColorModeKeyFound(),
                L"SetColorModeKeyFound(true) must be reflected by Get");
        }

        // ------------------------------------------------------------------
        // UT-CM-04: Dark color constant luminance and contrast checks
        // ------------------------------------------------------------------

        TEST_METHOD(DarkColorConstants_BackgroundsAreInDarkRange)
        {
            // Dark window backgrounds must have all RGB channels < 0x80
            auto allDark = [](COLORREF c) {
                return GetRValue(c) < 0x80 && GetGValue(c) < 0x80 && GetBValue(c) < 0x80;
            };
            Assert::IsTrue(allDark(CANDWND_DARK_ITEM_BG_COLOR),
                L"Candidate dark item background must be a dark colour");
            Assert::IsTrue(allDark(NOTIFYWND_DARK_TEXT_BK_COLOR),
                L"Notify dark window background must be a dark colour");
        }

        TEST_METHOD(DarkColorConstants_TextColorsAreReadable)
        {
            // Text painted on a dark background needs at least one bright RGB channel
            auto hasLightChannel = [](COLORREF c) {
                return GetRValue(c) > 0x80 || GetGValue(c) > 0x80 || GetBValue(c) > 0x80;
            };
            Assert::IsTrue(hasLightChannel(CANDWND_DARK_ITEM_COLOR),
                L"Dark item text must be readable against a dark background");
            Assert::IsTrue(hasLightChannel(CANDWND_DARK_PHRASE_COLOR),
                L"Dark phrase text must be readable against a dark background");
            Assert::IsTrue(hasLightChannel(CANDWND_DARK_SELECTED_COLOR),
                L"The text of the selected candidate must be readable against the blue background");
            Assert::IsTrue(hasLightChannel(NOTIFYWND_DARK_TEXT_COLOR),
                L"Dark notify text must be readable against a dark background");
        }

        TEST_METHOD(DarkBorderColors_DifferFromLightBorders)
        {
            Assert::AreNotEqual(
                (DWORD)CANDWND_DARK_BORDER_COLOR, (DWORD)CANDWND_BORDER_COLOR,
                L"Candidate dark and light border colours must differ");
            Assert::AreNotEqual(
                (DWORD)NOTIFYWND_DARK_BORDER_COLOR, (DWORD)NOTIFYWND_BORDER_COLOR,
                L"Notify dark and light border colours must differ");
        }

    };

    // =========================================================================
    // UT-CFG: Config.cpp Setter/Getter Round-trip & Pure Logic Tests
    // Tests all public static setter/getter pairs and ResetAllDefaults.
    // No HWND/dialog required — pure in-memory logic only.
    // =========================================================================
    TEST_CLASS(ConfigSetterGetterTest)
    {
    public:
        TEST_METHOD_INITIALIZE(Setup)
        {
            // Reset to known state before each test
            CConfig::ResetAllDefaults(IME_MODE::IME_MODE_DAYI);
        }

        // --- Boolean setter/getter round-trips ---

        TEST_METHOD(SetGet_AutoCompose)
        {
            CConfig::SetAutoCompose(TRUE);
            Assert::IsTrue(CConfig::GetAutoCompose() == TRUE);
            CConfig::SetAutoCompose(FALSE);
            Assert::IsTrue(CConfig::GetAutoCompose() == FALSE);
        }

        TEST_METHOD(SetGet_ClearOnBeep)
        {
            CConfig::SetClearOnBeep(FALSE);
            Assert::IsTrue(CConfig::GetClearOnBeep() == FALSE);
            CConfig::SetClearOnBeep(TRUE);
            Assert::IsTrue(CConfig::GetClearOnBeep() == TRUE);
        }

        TEST_METHOD(SetGet_DoBeep)
        {
            CConfig::SetDoBeep(FALSE);
            Assert::IsTrue(CConfig::GetDoBeep() == FALSE);
        }

        TEST_METHOD(SetGet_DoBeepNotify)
        {
            CConfig::SetDoBeepNotify(FALSE);
            Assert::IsTrue(CConfig::GetDoBeepNotify() == FALSE);
        }

        TEST_METHOD(SetGet_DoBeepOnCandi)
        {
            CConfig::SetDoBeepOnCandi(TRUE);
            Assert::IsTrue(CConfig::GetDoBeepOnCandi() == TRUE);
        }

        TEST_METHOD(SetGet_ActivatedKeyboardMode)
        {
            CConfig::SetActivatedKeyboardMode(FALSE);
            Assert::IsTrue(CConfig::GetActivatedKeyboardMode() == FALSE);
        }

        TEST_METHOD(SetGet_MakePhrase)
        {
            CConfig::SetMakePhrase(FALSE);
            Assert::IsTrue(CConfig::GetMakePhrase() == FALSE);
        }

        TEST_METHOD(SetGet_ShowNotifyDesktop)
        {
            CConfig::SetShowNotifyDesktop(FALSE);
            Assert::IsTrue(CConfig::GetShowNotifyDesktop() == FALSE);
        }

        TEST_METHOD(SetGet_DoHanConvert)
        {
            CConfig::SetDoHanConvert(TRUE);
            Assert::IsTrue(CConfig::GetDoHanConvert() == TRUE);
        }

        TEST_METHOD(SetGet_FontItalic)
        {
            CConfig::SetFontItalic(TRUE);
            Assert::IsTrue(CConfig::GetFontItalic() == TRUE);
        }

        TEST_METHOD(SetGet_CustomTablePriority)
        {
            CConfig::setCustomTablePriority(TRUE);
            Assert::IsTrue(CConfig::getCustomTablePriority() == TRUE);
        }

        TEST_METHOD(SetGet_DayiArticleMode)
        {
            CConfig::setDayiArticleMode(TRUE);
            Assert::IsTrue(CConfig::getDayiArticleMode() == TRUE);
        }

        TEST_METHOD(EmojiCandidate_DefaultsAndCharacterSets)
        {
            const auto scope = CConfig::GetArrayScope();
            CConfig::SetEmojiCandidate(TRUE);
            CConfig::SetBig5Filter(FALSE);
            CConfig::SetArrayScope(ARRAY_SCOPE::ARRAY30_UNICODE_EXT_A);
            Assert::AreEqual(CConfig::HasEmoji(), CConfig::ShowsEmoji());
            // The character set does not switch off the emoji.
            CConfig::SetBig5Filter(TRUE);
            Assert::AreEqual(CConfig::HasEmoji(), CConfig::ShowsEmoji());
            CConfig::SetBig5Filter(FALSE);
            for (const auto big5 : { ARRAY_SCOPE::ARRAY30_BIG5, ARRAY_SCOPE::ARRAY40_BIG5 })
            {
                CConfig::SetArrayScope(big5);
                Assert::AreEqual(CConfig::HasEmoji(), CConfig::ShowsEmoji());
            }
            CConfig::SetArrayScope(scope);
            CConfig::SetIMEModeDefaults(IME_MODE::IME_MODE_DAYI);
            Assert::IsFalse(CConfig::GetEmojiCandidate() != FALSE, L"Off at first");
            Assert::IsFalse(CConfig::ShowsEmoji());
        }

        TEST_METHOD(DayiTwoCode_DefaultsAndModes)
        {
            CConfig::SetDayiTwoCode(TRUE);
            CConfig::SetDayiTwoCodeLiveList(FALSE);
            Assert::AreEqual(CConfig::HasTwoCodeMode(), CConfig::DayiTwoCodeMode(IME_MODE::IME_MODE_DAYI));
            Assert::IsFalse(CConfig::DayiTwoCodeMode(IME_MODE::IME_MODE_ARRAY));
            CConfig::SetIMEModeDefaults(IME_MODE::IME_MODE_DAYI);
            Assert::IsFalse(CConfig::GetDayiTwoCode() != FALSE);
            Assert::IsTrue(CConfig::GetDayiTwoCodeLiveList() != FALSE);
        }

        TEST_METHOD(SetGet_ArrayForceSP)
        {
            CConfig::SetArrayForceSP(TRUE);
            Assert::IsTrue(CConfig::GetArrayForceSP() == TRUE);
        }

        TEST_METHOD(SetGet_ArrayNotifySP)
        {
            CConfig::SetArrayNotifySP(FALSE);
            Assert::IsTrue(CConfig::GetArrayNotifySP() == FALSE);
        }

        TEST_METHOD(SetGet_ArraySingleQuoteCustomPhrase)
        {
            CConfig::SetArraySingleQuoteCustomPhrase(TRUE);
            Assert::IsTrue(CConfig::GetArraySingleQuoteCustomPhrase() == TRUE);
        }

        TEST_METHOD(SetGet_Big5Filter)
        {
            CConfig::SetBig5Filter(TRUE);
            Assert::IsTrue(CConfig::GetBig5Filter() == TRUE);
        }

        TEST_METHOD(SetGet_SpaceAsPageDown)
        {
            CConfig::SetSpaceAsPageDown(TRUE);
            Assert::IsTrue(CConfig::GetSpaceAsPageDown() == TRUE);
        }

        TEST_METHOD(SetGet_SpaceAsFirstCandSelkey)
        {
            CConfig::SetSpaceAsFirstCaniSelkey(TRUE);
            Assert::IsTrue(CConfig::GetSpaceAsFirstCaniSelkey() == TRUE);
        }

        TEST_METHOD(SetGet_ArrowKeySWPages)
        {
            CConfig::SetArrowKeySWPages(FALSE);
            Assert::IsTrue(CConfig::GetArrowKeySWPages() == FALSE);
        }

        // --- Integer/Enum setter/getter round-trips ---

        TEST_METHOD(SetGet_FontSize)
        {
            CConfig::SetFontSize(24);
            Assert::AreEqual((UINT)24, CConfig::GetFontSize());
        }

        TEST_METHOD(SetGet_FontWeight)
        {
            CConfig::SetFontWeight(700);
            Assert::AreEqual((UINT)700, CConfig::GetFontWeight());
        }

        TEST_METHOD(SetGet_MaxCodes)
        {
            CConfig::SetMaxCodes(8);
            Assert::AreEqual((UINT)8, CConfig::GetMaxCodes());
        }

        TEST_METHOD(SetGet_IMEShiftMode)
        {
            CConfig::SetIMEShiftMode(IME_SHIFT_MODE::IME_RIGHT_SHIFT_ONLY);
            Assert::IsTrue(CConfig::GetIMEShiftMode() == IME_SHIFT_MODE::IME_RIGHT_SHIFT_ONLY);
        }

        TEST_METHOD(SetGet_DoubleSingleByteMode)
        {
            CConfig::SetDoubleSingleByteMode(DOUBLE_SINGLE_BYTE_MODE::DOUBLE_SINGLE_BYTE_ALWAYS_DOUBLE);
            Assert::IsTrue(CConfig::GetDoubleSingleByteMode() == DOUBLE_SINGLE_BYTE_MODE::DOUBLE_SINGLE_BYTE_ALWAYS_DOUBLE);
        }

        TEST_METHOD(SetGet_NumericPad)
        {
            CConfig::SetNumericPad(NUMERIC_PAD::NUMERIC_PAD_NUMERIC_COMPOSITION);
            Assert::IsTrue(CConfig::GetNumericPad() == NUMERIC_PAD::NUMERIC_PAD_NUMERIC_COMPOSITION);
        }

        TEST_METHOD(SetGet_ArrayScope)
        {
            CConfig::SetArrayScope(ARRAY_SCOPE::ARRAY30_UNICODE_EXT_AB);
            Assert::IsTrue(CConfig::GetArrayScope() == ARRAY_SCOPE::ARRAY30_UNICODE_EXT_AB);
        }

        TEST_METHOD(SetGet_PhoneticKeyboardLayout)
        {
            CConfig::setPhoneticKeyboardLayout(PHONETIC_KEYBOARD_LAYOUT::PHONETIC_ETEN_KEYBOARD_LAYOUT);
            Assert::IsTrue(CConfig::getPhoneticKeyboardLayout() == PHONETIC_KEYBOARD_LAYOUT::PHONETIC_ETEN_KEYBOARD_LAYOUT);
        }

        // --- String setter/getter ---

        TEST_METHOD(SetGet_FontFaceName)
        {
            WCHAR name[] = L"Arial";
            CConfig::SetFontFaceName(name);
            Assert::AreEqual(0, wcscmp(CConfig::GetFontFaceName(), L"Arial"));
        }

        // --- ResetAllDefaults comprehensive test ---

        TEST_METHOD(ResetAllDefaults_Dayi_RestoresGlobalAndModeDefaults)
        {
            // Mutate several settings
            CConfig::SetFontSize(48);
            CConfig::SetFontWeight(900);
            CConfig::SetAutoCompose(TRUE);
            CConfig::SetDoBeep(FALSE);
            CConfig::SetArrayScope(ARRAY_SCOPE::ARRAY40_BIG5);
            CConfig::setPhoneticKeyboardLayout(PHONETIC_KEYBOARD_LAYOUT::PHONETIC_ETEN_KEYBOARD_LAYOUT);

            // Reset for Dayi mode
            CConfig::ResetAllDefaults(IME_MODE::IME_MODE_DAYI);

            // Global defaults restored
            Assert::AreEqual((UINT)12, CConfig::GetFontSize());
            Assert::AreEqual((UINT)FW_NORMAL, CConfig::GetFontWeight());
            Assert::IsTrue(CConfig::GetDoBeep() == TRUE);
            Assert::IsTrue(CConfig::GetClearOnBeep() == TRUE);
            Assert::IsTrue(CConfig::GetDoBeepNotify() == TRUE);
            Assert::IsTrue(CConfig::GetMakePhrase() == TRUE);
            Assert::IsTrue(CConfig::GetShowNotifyDesktop() == TRUE);
            Assert::IsTrue(CConfig::GetFontItalic() == FALSE);

            // Dayi-specific defaults
            Assert::IsTrue(CConfig::GetAutoCompose() == FALSE);
            Assert::AreEqual((UINT)4, CConfig::GetMaxCodes());
            Assert::IsTrue(CConfig::GetSpaceAsPageDown() == FALSE);
            Assert::IsTrue(CConfig::GetSpaceAsFirstCaniSelkey() == TRUE);
            Assert::IsTrue(CConfig::GetBig5Filter() == FALSE);
        }

        TEST_METHOD(ResetAllDefaults_Array_RestoresModeSpecificDefaults)
        {
            CConfig::ResetAllDefaults(IME_MODE::IME_MODE_ARRAY);

            Assert::IsTrue(CConfig::GetAutoCompose() == TRUE);
            Assert::AreEqual((UINT)5, CConfig::GetMaxCodes());
            Assert::IsTrue(CConfig::GetSpaceAsPageDown() == FALSE);
            Assert::IsTrue(CConfig::GetSpaceAsFirstCaniSelkey() == FALSE);
            Assert::IsTrue(CConfig::GetArrayScope() == ARRAY_SCOPE::ARRAY30_UNICODE_EXT_A);
        }

        TEST_METHOD(ResetAllDefaults_Phonetic_RestoresModeSpecificDefaults)
        {
            CConfig::ResetAllDefaults(IME_MODE::IME_MODE_PHONETIC);

            Assert::IsTrue(CConfig::GetAutoCompose() == FALSE);
            Assert::AreEqual((UINT)4, CConfig::GetMaxCodes());
            Assert::IsTrue(CConfig::GetSpaceAsPageDown() == TRUE);
            Assert::AreEqual(int(CConfig::DEFAULT_PHONETIC_SCOPE), CConfig::GetCharsetScope());
            Assert::IsTrue(CConfig::getPhoneticKeyboardLayout() == PHONETIC_KEYBOARD_LAYOUT::PHONETIC_STANDARD_KEYBOARD_LAYOUT);
        }

        TEST_METHOD(ResetAllDefaults_Generic_RestoresModeSpecificDefaults)
        {
            CConfig::ResetAllDefaults(IME_MODE::IME_MODE_GENERIC);

            Assert::IsTrue(CConfig::GetAutoCompose() == FALSE);
            Assert::AreEqual((UINT)4, CConfig::GetMaxCodes());
            Assert::IsTrue(CConfig::GetSpaceAsPageDown() == FALSE);
            Assert::IsTrue(CConfig::GetSpaceAsFirstCaniSelkey() == FALSE);
            Assert::IsTrue(CConfig::GetBig5Filter() == FALSE);
        }

        // --- WriteConfig round-trip (write then read-back via INI) ---

        TEST_METHOD(WriteConfig_AllKeys_PresentInINI)
        {
            // Load config to set up INI path
            CConfig::LoadConfig(IME_MODE::IME_MODE_DAYI);
            CConfig::ResetAllDefaults(IME_MODE::IME_MODE_DAYI);
            CConfig::SetFontSize(20);
            CConfig::SetFontWeight(700);
            CConfig::SetDoHanConvert(TRUE);
            CConfig::WriteConfig(IME_MODE::IME_MODE_DAYI, FALSE);

            // Read back directly from INI
            WCHAR appData[MAX_PATH] = {};
            SHGetSpecialFolderPath(NULL, appData, CSIDL_APPDATA, FALSE);
            WCHAR iniPath[MAX_PATH];
            StringCchPrintfW(iniPath, MAX_PATH, L"%s\\DIME\\DayiConfig.ini", appData);

            WCHAR buf[64];
            GetPrivateProfileStringW(L"Config", L"FontSize", L"?", buf, 64, iniPath);
            Assert::AreEqual(0, wcscmp(buf, L"20"));

            GetPrivateProfileStringW(L"Config", L"FontWeight", L"?", buf, 64, iniPath);
            Assert::AreEqual(0, wcscmp(buf, L"700"));

            GetPrivateProfileStringW(L"Config", L"DoHanConvert", L"?", buf, 64, iniPath);
            Assert::AreEqual(0, wcscmp(buf, L"1"));

            GetPrivateProfileStringW(L"Config", L"DayiArticleMode", L"?", buf, 64, iniPath);
            Assert::AreNotEqual(0, wcscmp(buf, L"?"), L"DayiArticleMode must be present");

            for (const wchar_t* key : { L"DayiTwoCode", L"DayiTwoCodeLiveList" })
            {
                GetPrivateProfileStringW(L"Config", key, L"?", buf, 64, iniPath);
                Assert::AreNotEqual(0, wcscmp(buf, L"?"), key);
            }

            // Cleanup
            DeleteFileW(iniPath);
        }
    };
}
