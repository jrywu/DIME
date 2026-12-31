// Sends the reports of the Debug CRT to the test (issue #268).
#include "pch.h"
#include <crtdbg.h>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

#ifdef _DEBUG
namespace
{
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
}

TEST_MODULE_INITIALIZE(TestDebugReportsInitialize)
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

TEST_MODULE_CLEANUP(TestDebugReportsCleanup)
{
    // The test DLL unloads. The shared Debug CRT must not keep pointers into it.
    _CrtSetReportHook2(_CRT_RPTHOOK_REMOVE, OnDebugReport);
    _CrtSetReportHookW2(_CRT_RPTHOOK_REMOVE, OnDebugReportW);
}
#endif
