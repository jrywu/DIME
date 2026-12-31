// Caret position log (issue #141). See CaretPositionLog.h for what a line can hold.

#include "Globals.h"
#include "CaretPositionLog.h"

#ifdef DIME_CARET_LOG

#include "BuildInfo.h"
#include <imm.h>
#include <shlobj.h>
#include <shlwapi.h>
#pragma comment(lib, "imm32.lib")

namespace CaretPositionLog
{
namespace
{
    // The log starts again when it is larger than this.
    constexpr LONGLONG MaximumBytes = 1024 * 1024;

    struct TextExtResult
    {
        const wchar_t* from;
        HRESULT hr;
        RECT rect;
        BOOL clipped;
        ULONGLONG tick;
    };
    thread_local TextExtResult lastTextExt = {};

    struct Line
    {
        wchar_t text[2048] = {};

        void Add(_In_z_ _Printf_format_string_ const wchar_t* format, ...)
        {
            const size_t length = wcslen(text);
            va_list args;
            va_start(args, format);
            StringCchVPrintfW(text + length, ARRAYSIZE(text) - length, format, args);
            va_end(args);
        }

        void AddRect(_In_z_ const wchar_t* name, _In_opt_ const RECT* rect)
        {
            if (rect)
                Add(L" %s=%ld,%ld,%ld,%ld", name, rect->left, rect->top, rect->right, rect->bottom);
            else
                Add(L" %s=none", name);
        }
    };

    void Write(_In_z_ const wchar_t* text)
    {
        wchar_t path[MAX_PATH] = {};
        if (FAILED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, path)) ||
            FAILED(StringCchCatW(path, ARRAYSIZE(path), L"\\DIME")))
            return;
        CreateDirectoryW(path, nullptr);
        if (FAILED(StringCchCatW(path, ARRAYSIZE(path), L"\\caret-position.txt")))
            return;

        WIN32_FILE_ATTRIBUTE_DATA data = {};
        if (GetFileAttributesExW(path, GetFileExInfoStandard, &data) &&
            ((static_cast<LONGLONG>(data.nFileSizeHigh) << 32) | data.nFileSizeLow) > MaximumBytes)
            DeleteFileW(path);

        char utf8[4096] = {};
        const int bytes = WideCharToMultiByte(CP_UTF8, 0, text, -1, utf8, ARRAYSIZE(utf8) - 2, nullptr, nullptr);
        if (bytes <= 1)
            return;
        utf8[bytes - 1] = '\r';
        utf8[bytes] = '\n';

        // FILE_APPEND_DATA with one write keeps lines of different processes whole.
        HANDLE file = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE)
            return;
        DWORD written = 0;
        LARGE_INTEGER size = {};
        if (GetFileSizeEx(file, &size) && size.QuadPart == 0)
        {
            static const char header[] =
                "DIME caret position log (test build). It has window positions only, no typed text.\r\n";
            WriteFile(file, header, static_cast<DWORD>(sizeof(header) - 1), &written, nullptr);
        }
        WriteFile(file, utf8, static_cast<DWORD>(bytes) + 1, &written, nullptr);
        CloseHandle(file);
    }

    // Time, program file name without its path, process, thread, DIME version and bitness.
    void AddProcess(Line& line)
    {
        SYSTEMTIME now = {};
        GetLocalTime(&now);
        wchar_t path[MAX_PATH] = {};
        const wchar_t* program = L"unknown";
        if (GetModuleFileNameW(nullptr, path, ARRAYSIZE(path)))
            program = PathFindFileNameW(path);
        line.Add(L"%04u-%02u-%02u %02u:%02u:%02u.%03u %s pid=%lu tid=%lu DIME=%S %u-bit",
            now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond, now.wMilliseconds,
            program, GetCurrentProcessId(), GetCurrentThreadId(), BUILD_VERSION_STR,
            static_cast<unsigned>(sizeof(void*) * 8));
    }

    // Focused window: class, client rectangle on the screen, DPI and monitor. Never its title.
    HWND AddFocus(Line& line)
    {
        HWND focus = GetFocus();
        line.Add(focus ? L" | focus" : L" | foreground(no focus)");
        if (!focus)
            focus = GetForegroundWindow();
        if (!focus)
        {
            line.Add(L"=none");
            return nullptr;
        }
        wchar_t name[128] = {};
        GetClassNameW(focus, name, ARRAYSIZE(name));
        RECT client = {};
        const BOOL hasClient = GetClientRect(focus, &client);
        if (hasClient)
            MapWindowPoints(focus, nullptr, reinterpret_cast<POINT*>(&client), 2);
        line.Add(L" class=%s", name);
        line.AddRect(L"client", hasClient ? &client : nullptr);
        line.Add(L" dpi=%u", CConfig::GetDpiForHwnd(focus));
        MONITORINFO monitor = { sizeof(monitor) };
        const BOOL hasMonitor = GetMonitorInfoW(MonitorFromWindow(focus, MONITOR_DEFAULTTONEAREST), &monitor);
        line.AddRect(L"monitor", hasMonitor ? &monitor.rcMonitor : nullptr);
        return focus;
    }

    void AddTextExt(Line& line)
    {
        if (!lastTextExt.from)
        {
            line.Add(L" | textExt=not-called");
            return;
        }
        line.Add(L" | textExt from=%s age=%llums hr=0x%08lX clipped=%d", lastTextExt.from,
            GetTickCount64() - lastTextExt.tick, lastTextExt.hr, lastTextExt.clipped);
        line.AddRect(L"rect", &lastTextExt.rect);
    }

    void AddSystemCaret(Line& line)
    {
        GUITHREADINFO info = {};
        info.cbSize = sizeof(info);
        if (!GetGUIThreadInfo(GetCurrentThreadId(), &info))
        {
            line.Add(L" | caret failed error=%lu", GetLastError());
            return;
        }
        if (!info.hwndCaret)
        {
            line.Add(L" | caret=no-window");
            return;
        }
        RECT screen = info.rcCaret;
        MapWindowPoints(info.hwndCaret, nullptr, reinterpret_cast<POINT*>(&screen), 2);
        line.Add(L" | caret");
        line.AddRect(L"client", &info.rcCaret);
        line.AddRect(L"screen", &screen);
    }

    // The IMM values are in client coordinates of the focused window. screen is the same point on the screen.
    void AddImmPoint(Line& line, HWND focus, const POINT& point)
    {
        POINT screen = point;
        if (ClientToScreen(focus, &screen))
            line.Add(L" point=%ld,%ld screen=%ld,%ld", point.x, point.y, screen.x, screen.y);
        else
            line.Add(L" point=%ld,%ld screen=none", point.x, point.y);
    }

    void AddImm(Line& line, _In_opt_ HWND focus)
    {
        HIMC himc = focus ? ImmGetContext(focus) : nullptr;
        if (!himc)
        {
            line.Add(L" | imm=no-context");
            return;
        }
        CANDIDATEFORM candidate = {};
        if (ImmGetCandidateWindow(himc, 0, &candidate))
        {
            line.Add(L" | immCandidate ok style=0x%lX", candidate.dwStyle);
            AddImmPoint(line, focus, candidate.ptCurrentPos);
            line.AddRect(L"area", &candidate.rcArea);
        }
        else
            line.Add(L" | immCandidate failed");
        COMPOSITIONFORM composition = {};
        if (ImmGetCompositionWindow(himc, &composition))
        {
            line.Add(L" | immComposition ok style=0x%lX", composition.dwStyle);
            AddImmPoint(line, focus, composition.ptCurrentPos);
            line.AddRect(L"area", &composition.rcArea);
        }
        else
            line.Add(L" | immComposition failed");
        ImmReleaseContext(focus, himc);
    }
}

void TextExt(_In_z_ const wchar_t* from, HRESULT hr, const RECT& rect, BOOL clipped)
{
    lastTextExt = { from, hr, rect, clipped, GetTickCount64() };
}

void Placement(_In_z_ const wchar_t* window, _In_z_ const wchar_t* source,
    _In_opt_ const RECT* used, _In_opt_ const RECT* saved,
    _In_opt_ const RECT* candidate, _In_opt_ const RECT* notify)
{
    Line line;
    AddProcess(line);
    line.Add(L" | window=%s used=%s", window, source);
    line.AddRect(L"at", used);
    line.AddRect(L"candidate", candidate);
    line.AddRect(L"notify", notify);
    const HWND focus = AddFocus(line);
    AddTextExt(line);
    line.Add(L" |");
    line.AddRect(L"savedTsf", saved);
    AddSystemCaret(line);
    AddImm(line, focus);
    Write(line.text);
}
}

#endif
