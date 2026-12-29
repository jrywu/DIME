// 用 cl /utf-8 /std:c++17 /EHsc /MT Test-CustomTableSave.cpp 編譯，再用同名的 PowerShell 腳本執行。
// 只在測試程式內模擬中斷、寫入失敗及磁碟不支援交易的情況。steps 開頭的項目都使用沒有交易的磁碟。
#include <windows.h>
#include <ktmw32.h>
#include <string>
#include <vector>
#include <stdio.h>
static std::wstring scenario;
static int writes, exports, renames;
static bool WithoutTransactions() { return scenario == L"unsupported" || !scenario.compare(0, 5, L"steps"); }
// 沒有交易時，前四次寫入是兩個新檔案，第五次是紀錄。unsupported 和 steps 開頭的項目先試一次交易，但沒有寫入。
static BOOL TestWrite(HANDLE file, LPCVOID data, DWORD bytes, DWORD* count, LPOVERLAPPED async)
{
    ++writes;
    if (writes == 3 && scenario == L"steps-new") TerminateProcess(GetCurrentProcess(), 73);
    if (writes == 4 && scenario == L"steps-full") { SetLastError(ERROR_DISK_FULL); return FALSE; }
    if (writes == 5 && scenario == L"steps-record") {
        WriteFile(file, data, bytes / 2, count, async);
        TerminateProcess(GetCurrentProcess(), 74);
    }
    if (writes == 3 && scenario == L"interrupt") TerminateProcess(GetCurrentProcess(), 73);
    if (writes == 4 && scenario == L"short") --bytes;
    if (writes == 4 && scenario == L"full") { SetLastError(ERROR_DISK_FULL); return FALSE; }
    return WriteFile(file, data, bytes, count, async);
}
static size_t TestExport(const void* data, size_t size, size_t count, FILE* file)
{
    ++exports;
    if (exports == 1 && scenario == L"header") return 0;
    if (exports == 2 && scenario == L"body") --count;
    return fwrite(data, size, count, file);
}
static BOOL TestCommit(HANDLE transaction)
{
    if (scenario == L"precommit") TerminateProcess(GetCurrentProcess(), 74);
    if (scenario == L"commit") { SetLastError(ERROR_WRITE_FAULT); return FALSE; }
    return CommitTransaction(transaction);
}
// 第一次改名以前、兩次改名之間，以及刪除紀錄以前中斷。steps-refused 的第二次改名失敗。
static BOOL TestRename(HANDLE file, FILE_INFO_BY_HANDLE_CLASS type, LPVOID data, DWORD bytes)
{
    ++renames;
    if ((renames == 1 && scenario == L"steps-first") || (renames == 2 && scenario == L"steps-second")) TerminateProcess(GetCurrentProcess(), 75);
    if (renames == 2 && scenario == L"steps-refused") { SetLastError(ERROR_WRITE_PROTECT); return FALSE; }
    const BOOL done = SetFileInformationByHandle(file, type, data, bytes);
    if (renames == 2 && scenario == L"steps-last") TerminateProcess(GetCurrentProcess(), 75);
    return done;
}
static BOOL TestMove(LPCWSTR from, LPCWSTR to, DWORD flags)
{
    if (renames == 2 && scenario == L"steps-refused") { SetLastError(ERROR_WRITE_PROTECT); return FALSE; }
    return MoveFileExW(from, to, flags);
}
#define SetFileInformationByHandle TestRename
#define MoveFileExW TestMove
#define CreateFileTransactedW(...) (WithoutTransactions() ? \
    (SetLastError(ERROR_TRANSACTIONS_UNSUPPORTED_REMOTE), INVALID_HANDLE_VALUE) : CreateFileTransactedW(__VA_ARGS__))
#define CommitTransaction TestCommit
#define WriteFile TestWrite
#define fwrite TestExport
#include "../src/CustomTableSave.h"
#undef fwrite
#undef WriteFile
#undef CommitTransaction
#undef CreateFileTransactedW
#undef MoveFileExW
#undef SetFileInformationByHandle

int wmain(int argc, wchar_t** argv)
{
    if (argc != 3 || GetFileAttributesW(L"fixture.marker") == INVALID_FILE_ATTRIBUTES) return 9;
    scenario = argv[1];
    constexpr WCHAR rows[] = L"a 甲\r\n b 乙";
    if (std::wstring(argv[2]) == L"export") {
        const auto sibling = L"export.txt." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
        if (scenario == L"collision") {
            FILE* other = nullptr;
            if (_wfopen_s(&other, sibling.c_str(), L"wbx") || fputs("keep", other) < 0 || fclose(other)) return 8;
        }
        return ProfileFiles::WriteText(L"export.txt", rows, _countof(rows)-1) ? 0 : 2;
    }
    if (std::wstring(argv[2]) == L"recover") return CustomTableSave::RecoverPair(L"old.txt", L"old.cin") ? 0 : 2;
    const bool ok = CustomTableSave::Save(L"old.txt", L"old.cin", rows, _countof(rows)-1, 4096);
    const DWORD error = GetLastError();
    if (!ok) printf("error %lu\n", error);
    if ((scenario == L"unsupported" && !ok) || (scenario == L"steps-refused" && error != ERROR_WRITE_PROTECT) ||
        ((scenario == L"full" || scenario == L"steps-full") && error != ERROR_DISK_FULL) ||
        ((scenario == L"short" || scenario == L"commit") && error != ERROR_WRITE_FAULT)) return 7;
    return ok ? 0 : 2;
}
