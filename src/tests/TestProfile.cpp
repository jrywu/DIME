#include "pch.h"
#include <crtdbg.h>
#include <filesystem>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace
{
    std::wstring g_profileRoot;
    bool g_ownsProfile = false;

#ifdef _DEBUG
    // A failed Debug check fails the test. It must not open a window that waits for a click.
    // A check inside a destructor cannot throw, so it ends the test process after the message.
    void FailDebugCheck(const wchar_t* message)
    {
        fwprintf(stderr, L"Debug check failed: %ls\n", message);
        fflush(stderr);
        Assert::Fail(message);
    }

    int __cdecl OnDebugReport(int type, char* message, int* result)
    {
        if (type == _CRT_WARN) return FALSE;
        if (result) *result = 0;
        wchar_t wide[1024] = {};
        MultiByteToWideChar(CP_ACP, 0, message, -1, wide, _countof(wide) - 1);
        FailDebugCheck(wide);
        return TRUE;
    }

    int __cdecl OnDebugReportW(int type, wchar_t* message, int* result)
    {
        if (type == _CRT_WARN) return FALSE;
        if (result) *result = 0;
        FailDebugCheck(message);
        return TRUE;
    }

    void RedirectDebugChecks()
    {
        // Fallback for a report that does not reach the hooks.
        for (int type : { _CRT_ERROR, _CRT_ASSERT })
        {
            _CrtSetReportMode(type, _CRTDBG_MODE_FILE | _CRTDBG_MODE_DEBUG);
            _CrtSetReportFile(type, _CRTDBG_FILE_STDERR);
        }
        // assert() and abort() do not use the report hooks.
        _set_error_mode(_OUT_TO_STDERR);
        _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
        _CrtSetReportHook2(_CRT_RPTHOOK_INSTALL, OnDebugReport);
        _CrtSetReportHookW2(_CRT_RPTHOOK_INSTALL, OnDebugReportW);
    }
#endif

    HRESULT GetProfilePath(int folder, LPWSTR path)
    {
        const int id = folder & 0xff;
        if (id == CSIDL_PERSONAL || id == CSIDL_MYDOCUMENTS)
        {
            const std::wstring documents = g_profileRoot + L"\\Documents";
            return SUCCEEDED(StringCchCopyW(path, MAX_PATH, documents.c_str())) ? S_OK : E_INVALIDARG;
        }
        const wchar_t* variable = id == CSIDL_APPDATA ? L"APPDATA" :
            id == CSIDL_LOCAL_APPDATA ? L"LOCALAPPDATA" : nullptr;
        if (!variable) return E_INVALIDARG;

        const DWORD length = GetEnvironmentVariableW(variable, path, MAX_PATH);
        if (length == 0) return HRESULT_FROM_WIN32(GetLastError());
        if (length >= MAX_PATH) return HRESULT_FROM_WIN32(ERROR_BUFFER_OVERFLOW);
        return S_OK;
    }

    void SetRequiredVariable(const wchar_t* name, const std::wstring& value)
    {
        Assert::IsTrue(SetEnvironmentVariableW(name, value.c_str()) != 0,
            L"The isolated test profile could not be set.");
    }
}

HRESULT WINAPI TestSHGetFolderPathW(HWND window, int folder, HANDLE token, DWORD flags, LPWSTR path)
{
    const HRESULT profileResult = GetProfilePath(folder, path);
    if (profileResult != E_INVALIDARG) return profileResult;
    const auto native = reinterpret_cast<decltype(&SHGetFolderPathW)>(
        GetProcAddress(GetModuleHandleW(L"shell32.dll"), "SHGetFolderPathW"));
    return native ? native(window, folder, token, flags, path) : E_FAIL;
}

BOOL WINAPI TestSHGetSpecialFolderPathW(HWND window, LPWSTR path, int folder, BOOL create)
{
    const HRESULT profileResult = GetProfilePath(folder, path);
    if (profileResult != E_INVALIDARG) return SUCCEEDED(profileResult);
    const auto native = reinterpret_cast<decltype(&SHGetSpecialFolderPathW)>(
        GetProcAddress(GetModuleHandleW(L"shell32.dll"), "SHGetSpecialFolderPathW"));
    return native ? native(window, path, folder, create) : FALSE;
}

TEST_MODULE_INITIALIZE(TestProfileInitialize)
{
#ifdef _DEBUG
    RedirectDebugChecks();
#endif
    WCHAR temp[MAX_PATH] = {};
    const DWORD length = GetTempPathW(MAX_PATH, temp);
    Assert::IsTrue(length > 0 && length < MAX_PATH, L"The temporary folder is not available.");
    g_profileRoot = std::wstring(temp) + L"DIME-TestProfile-" + std::to_wstring(GetCurrentProcessId());
    const std::wstring appData = g_profileRoot + L"\\AppData";
    const std::wstring roaming = appData + L"\\Roaming";
    const std::wstring local = appData + L"\\Local";
    const std::wstring documents = g_profileRoot + L"\\Documents";
    Assert::IsTrue(CreateDirectoryW(g_profileRoot.c_str(), nullptr) != 0,
        L"The isolated test profile could not be created.");
    g_ownsProfile = true;
    Assert::IsTrue(CreateDirectoryW(appData.c_str(), nullptr) != 0,
        L"The isolated AppData folder could not be created.");
    Assert::IsTrue(CreateDirectoryW(roaming.c_str(), nullptr) || GetLastError() == ERROR_ALREADY_EXISTS,
        L"The isolated roaming folder could not be created.");
    Assert::IsTrue(CreateDirectoryW(local.c_str(), nullptr) || GetLastError() == ERROR_ALREADY_EXISTS,
        L"The isolated local folder could not be created.");
    Assert::IsTrue(CreateDirectoryW(documents.c_str(), nullptr) || GetLastError() == ERROR_ALREADY_EXISTS,
        L"The isolated documents folder could not be created.");

    SetRequiredVariable(L"USERPROFILE", g_profileRoot);
    SetRequiredVariable(L"APPDATA", roaming);
    SetRequiredVariable(L"LOCALAPPDATA", local);

    WCHAR resolved[MAX_PATH] = {};
    Assert::IsTrue(SUCCEEDED(TestSHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, resolved)) &&
        _wcsicmp(resolved, roaming.c_str()) == 0,
        L"The test path helper did not return the temporary roaming folder; no test ran.");
    Assert::IsTrue(SUCCEEDED(TestSHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, resolved)) &&
        _wcsicmp(resolved, local.c_str()) == 0,
        L"The test path helper did not return the temporary local folder; no test ran.");
    Assert::IsTrue(TestSHGetSpecialFolderPathW(nullptr, resolved, CSIDL_APPDATA, FALSE) != 0 &&
        _wcsicmp(resolved, roaming.c_str()) == 0,
        L"The test path helper did not return the temporary roaming folder; no test ran.");
    Assert::IsTrue(TestSHGetSpecialFolderPathW(nullptr, resolved, CSIDL_LOCAL_APPDATA, FALSE) != 0 &&
        _wcsicmp(resolved, local.c_str()) == 0,
        L"The test path helper did not return the temporary local folder; no test ran.");
}

TEST_MODULE_CLEANUP(TestProfileCleanup)
{
#ifdef _DEBUG
    // The test DLL unloads. The shared Debug CRT must not keep pointers into it.
    // Remove the hooks first. remove_all throws if a failed test left a file open.
    _CrtSetReportHook2(_CRT_RPTHOOK_REMOVE, OnDebugReport);
    _CrtSetReportHookW2(_CRT_RPTHOOK_REMOVE, OnDebugReportW);
#endif
    if (g_ownsProfile && !g_profileRoot.empty())
        std::filesystem::remove_all(g_profileRoot);
}
