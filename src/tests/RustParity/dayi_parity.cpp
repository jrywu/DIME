// Dump or time the Dayi candidate lists of one DIME source tree.
// scripts\compare_dayi_shortcuts.ps1 builds this file with the baseline tree and with the current tree.
// Use: dayi_parity.exe dump <output> <custom: 0|1|2> <big5: 0|1> <sort: 0|1> <inputs>
//      dayi_parity.exe bench <inputs>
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
        if (!line.empty()) inputs.emplace_back(line.begin(), line.end());
    }
    return inputs;
}
static void percentiles(const char* name, std::vector<double> values)
{
    std::sort(values.begin(), values.end());
    printf("%s_median_us=%.3f\n%s_p95_us=%.3f\n", name, values[values.size() / 2], name, values[values.size() * 95 / 100]);
}

int wmain(int argc, wchar_t** argv)
{
    const bool bench = argc == 3 && !wcscmp(argv[1], L"bench");
    if (!bench && (argc != 7 || wcscmp(argv[1], L"dump"))) return 2;
    const auto mode = IME_MODE::IME_MODE_DAYI;
    Global::imeMode = mode;
    CConfig::SetIMEMode(mode);
    CConfig::SetBig5Filter(!bench && argv[4][0] == L'1');
    CConfig::setCustomTablePriority(!bench && argv[3][0] == L'1');
    const auto inputs = readInputs(argv[bench ? 2 : 6]);
    if (inputs.empty()) return 3;

    const size_t before = privateBytes();
    auto start = Clock::now();
    CCompositionProcessorEngine engine(nullptr);
    engine.SetImeMode(mode);
    engine.SetupDictionaryFile(mode);
    const double setup = us(start);
    if (!engine.IsDictionaryAvailable(mode) || Access::main(engine)->GetDictionaryType() != DICTIONARY_TYPE::TTS_DICTIONARY) return 4;

    if (bench)
    {
        const size_t loaded = privateBytes();
        auto lookup = [&](const std::wstring& key, BOOL incremental) {
            Access::type(engine, key);
            CDIMEArray<CCandidateListItem> list;
            const auto begin = Clock::now();
            engine.GetCandidateList(&list, incremental, FALSE);
            return us(begin);
        };
        auto shortcut = [&](const std::wstring& key) {
            CStringRange code;
            code.Set(key.c_str(), key.size());
            CDIMEArray<CCandidateListItem> list;
            const auto begin = Clock::now();
            Access::main(engine)->AppendDayiShortcuts(code, &list, 0);
            const double time = us(begin);
            if (!list.Count()) exit(5);
            return time;
        };
        printf("setup_us=%.1f\nsetup_private_bytes=%lld\n", setup, static_cast<long long>(loaded) - static_cast<long long>(before));
        printf("shortcut_cold_us=%.3f\n", shortcut(inputs[0]));
        printf("list_cold_us=%.3f\n", lookup(inputs[1 % inputs.size()], FALSE));
        std::vector<double> part, exact, incremental;
        for (const auto& key : inputs) part.push_back(shortcut(key));
        for (size_t i = 0; i < inputs.size(); i += 56)
        {
            exact.push_back(lookup(inputs[i], FALSE));
            incremental.push_back(lookup(inputs[i], TRUE));
        }
        percentiles("shortcut", part);
        percentiles("list", exact);
        percentiles("incremental", incremental);
        printf("final_private_bytes=%lld\n", static_cast<long long>(privateBytes()) - static_cast<long long>(before));
        return 0;
    }

    Access::sort(engine, argv[5][0] == L'1');
    std::ofstream out(argv[2], std::ios::binary);
    size_t candidates = 0;
    for (const auto& key : inputs)
    {
        for (BOOL incremental : { FALSE, TRUE })
        {
            Access::type(engine, key);
            CDIMEArray<CCandidateListItem> list;
            engine.GetCandidateList(&list, incremental, key.find_first_of(L"*?") != std::wstring::npos);
            out << utf8(key.c_str(), key.size()) << (incremental ? " +" : " =");
            for (UINT i = 0; i < list.Count(); ++i)
            {
                const auto& item = *list.GetAt(i);
                out << ' ' << utf8(item._ItemString.Get(), item._ItemString.GetLength())
                    << ':' << utf8(item._FindKeyCode.Get(), item._FindKeyCode.GetLength());
            }
            candidates += list.Count();
            out << '\n';
        }
    }
    printf("inputs=%zu lists=%zu candidates=%zu\n", inputs.size(), inputs.size() * 2, candidates);
    return out.good() ? 0 : 6;
}
