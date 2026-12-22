// Dump or time the Dayi lookups of one DIME source tree.
// scripts\compare_dayi_table.ps1 builds this file with each DIME version that it compares.
// Use: dayi_parity.exe dump <output> <custom: 0|1|2> <big5: 0|1> <sort: 0|1> <inputs>
//      dayi_parity.exe setup
//      dayi_parity.exe bench <inputs>
// An input line is a key sequence. "R:text" is a reverse lookup and "P:text" is a phrase lookup.
// A line "W:keys" in the bench inputs is a wildcard lookup. The file uses UTF-8.
// The profile comes from USERPROFILE and LOCALAPPDATA. The seed comes from ProgramW6432.
#include "Private.h"
#include "Globals.h"
#include "DIME.h"
#include "CompositionProcessorEngine.h"
#include "TableDictionaryEngine.h"
#include "File.h"
#include <psapi.h>
#include <algorithm>
#include <chrono>
#include <fstream>
#include <string>
#include <vector>
#pragma comment(lib, "psapi.lib")

// DllMain.cpp defines these symbols in the input method.
void DllAddRef() {}
void DllRelease() {}
namespace Global { DWORD g_WinBuildNumber = 0; }

namespace DIMEUnitTests
{
class TableDictionaryEngineTest
{
public:
    static void type(CCompositionProcessorEngine& engine, const std::wstring& keys)
    {
        engine._keystrokeBuffer.Set(keys.c_str(), keys.size());
    }
    static void sort(CCompositionProcessorEngine& engine, bool on) { engine._isKeystrokeSort = on; }
    static CTableDictionaryEngine* main(CCompositionProcessorEngine& engine)
    {
        return engine._pTableDictionaryEngine[static_cast<UINT>(IME_MODE::IME_MODE_DAYI)];
    }
};
}
using Access = DIMEUnitTests::TableDictionaryEngineTest;
using Clock = std::chrono::steady_clock;

static std::string utf8(const WCHAR* text, size_t length)
{
    if (!length) return {};
    std::string out(length * 3, '\0');
    out.resize(WideCharToMultiByte(CP_UTF8, 0, text, int(length), &out[0], int(out.size()), nullptr, nullptr));
    return out;
}
static double us(Clock::time_point start)
{
    return std::chrono::duration<double, std::micro>(Clock::now() - start).count();
}
static size_t privateBytes()
{
    PROCESS_MEMORY_COUNTERS_EX info{};
    GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&info), sizeof(info));
    return info.PrivateUsage;
}
static std::vector<std::wstring> readInputs(const wchar_t* path)
{
    std::ifstream file(path);
    std::vector<std::wstring> inputs;
    for (std::string line; std::getline(file, line);)
    {
        while (!line.empty() && line.back() == '\r') line.pop_back();
        std::wstring text(line.size(), L'\0');
        text.resize(MultiByteToWideChar(CP_UTF8, 0, line.data(), int(line.size()), &text[0], int(text.size())));
        if (!text.empty()) inputs.push_back(std::move(text));
    }
    return inputs;
}

int wmain(int argc, wchar_t** argv)
{
    const bool setupOnly = argc == 2 && !wcscmp(argv[1], L"setup");
    const bool bench = argc == 3 && !wcscmp(argv[1], L"bench");
    const bool dump = argc == 7 && !wcscmp(argv[1], L"dump");
    if (!setupOnly && !bench && !dump) return 2;
    const auto mode = IME_MODE::IME_MODE_DAYI;
    Global::imeMode = mode;
    CConfig::SetIMEMode(mode);
    CConfig::SetBig5Filter(dump && argv[4][0] == L'1');
    CConfig::setCustomTablePriority(dump && argv[3][0] == L'1');
    const auto inputs = setupOnly ? std::vector<std::wstring>() : readInputs(argv[bench ? 2 : 6]);
    if (!setupOnly && inputs.empty()) return 3;

    const size_t before = privateBytes();
    auto start = Clock::now();
    CCompositionProcessorEngine engine(nullptr);
    engine.SetImeMode(mode);
    engine.SetupDictionaryFile(mode);
    const double setup = us(start);
    const size_t loaded = privateBytes();
    if (!engine.IsDictionaryAvailable(mode)) return 4;

    if (setupOnly)
    {
        printf("setup_us %.1f\nsetup_private_bytes %lld\n", setup, static_cast<long long>(loaded) - static_cast<long long>(before));
        return 0;
    }

    if (bench)
    {
        if (Access::main(engine)->GetDictionaryType() != DICTIONARY_TYPE::TTS_DICTIONARY) return 5;
        auto look = [&](const std::wstring& key, BOOL incremental, BOOL wildcard) {
            Access::type(engine, key);
            CDIMEArray<CCandidateListItem> list;
            const auto begin = Clock::now();
            engine.GetCandidateList(&list, incremental, wildcard);
            return us(begin);
        };
        auto reverse = [&](const std::wstring& text) {
            CDIMEArray<CCandidateListItem> list;
            const auto begin = Clock::now();
            engine.GetReverseConversionResults(mode, text.c_str(), &list);
            return us(begin);
        };
        std::vector<std::wstring> codes, wildcards, words;
        for (const auto& line : inputs)
            (line.compare(0, 2, L"W:") == 0 ? wildcards : line.compare(0, 2, L"R:") == 0 ? words : codes)
                .push_back(line.size() > 2 && line[1] == L':' ? line.substr(2) : line);
        printf("setup_us %.1f\nsetup_private_bytes %lld\n", setup, static_cast<long long>(loaded) - static_cast<long long>(before));
        // Type one code of four keys in the new process, then press Space.
        const auto first = codes[size_t(GetCurrentProcessId() / 4) % codes.size()];
        for (size_t n = 1; n <= 4; ++n) printf("key%zu_first_us %.3f\n", n, look(first.substr(0, n), TRUE, FALSE));
        printf("list_first_us %.3f\n", look(first, FALSE, FALSE));
        printf("wildcard_first_us %.3f\n", look(wildcards[0], FALSE, TRUE));
        printf("reverse_first_us %.3f\n", reverse(words[0]));
        for (const auto& code : codes)
        {
            for (size_t n = 1; n <= 4; ++n) printf("key%zu_us %.3f\n", n, look(code.substr(0, n), TRUE, FALSE));
            printf("list_us %.3f\n", look(code, FALSE, FALSE));
            printf("list3_us %.3f\n", look(code.substr(0, 2) + code[3], FALSE, FALSE));
        }
        for (const auto& key : wildcards) printf("wildcard_us %.3f\n", look(key, FALSE, TRUE));
        for (const auto& word : words) printf("reverse_us %.3f\n", reverse(word));
        printf("lookups_private_bytes %lld\n", static_cast<long long>(privateBytes()) - static_cast<long long>(before));
        CStringRange head;
        CDIMEArray<CCandidateListItem> phrases;
        start = Clock::now();
        engine.GetCandidateStringInConverted(head.Set(L"\x5929", 1), &phrases, true);
        printf("phrase_first_us %.3f\n", us(start));
        if (!phrases.Count()) return 7;
        printf("phrase_private_bytes %lld\n", static_cast<long long>(privateBytes()) - static_cast<long long>(before));
        return 0;
    }

    Access::sort(engine, argv[5][0] == L'1');
    std::ofstream out(argv[2], std::ios::binary);
    size_t candidates = 0, lists = 0;
    auto write = [&](const std::wstring& key, const char* kind, CDIMEArray<CCandidateListItem>& list) {
        out << utf8(key.c_str(), key.size()) << kind;
        for (UINT i = 0; i < list.Count(); ++i)
        {
            const auto& item = *list.GetAt(i);
            out << ' ' << utf8(item._ItemString.Get(), item._ItemString.GetLength())
                << ':' << utf8(item._FindKeyCode.Get(), item._FindKeyCode.GetLength());
        }
        candidates += list.Count();
        ++lists;
        out << '\n';
    };
    for (const auto& key : inputs)
    {
        if (key.size() > 2 && key[1] == L':')
        {
            CDIMEArray<CCandidateListItem> list;
            const std::wstring text = key.substr(2);
            CStringRange range;
            if (key[0] == L'R') engine.GetReverseConversionResults(mode, text.c_str(), &list);
            else engine.GetCandidateStringInConverted(range.Set(text.c_str(), text.size()), &list, true);
            write(key, " =", list);
            continue;
        }
        for (BOOL incremental : { FALSE, TRUE })
        {
            Access::type(engine, key);
            CDIMEArray<CCandidateListItem> list;
            engine.GetCandidateList(&list, incremental, key.find_first_of(L"*?") != std::wstring::npos);
            write(key, incremental ? " +" : " =", list);
        }
    }
    printf("inputs=%zu lists=%zu candidates=%zu\n", inputs.size(), lists, candidates);
    return out.good() ? 0 : 6;
}
