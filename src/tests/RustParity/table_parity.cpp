// Dump the lists of 行列 or 注音 of one DIME source tree.
// scripts\compare_table_lists.py builds this file with each DIME version that it compares.
// Use: table_parity.exe <array|phonetic> <scope> <custom: 0|1|2> <smart: 0|1> <frequency: 0|1|2> <four codes: 0|1> <inputs> <output> [full|time]
//   scope       the number of ARRAY_SCOPE, or of the 注音 character set
//   custom      0 no own table, 1 the own table comes first, 2 the own table comes last
//   smart       1 sets 智慧選字. The output then has the share of each reading of 注音
//   frequency   1 sorts the characters of a wildcard list with TCFreq.cin. The profile must have a changed TCFreq.cin, or the
//               program folder must be without lime.db.
//               2 sorts them with the scores of the model in lime.db
//   four codes  1 sets the four-code mode of 行列
//   full        write all candidates. Else a line has the number, a hash, and the first candidates of the list
//   time        write the milliseconds of each list before the candidates
// An input line is a key sequence in the buffer. These lines have another meaning:
//   T:keys   type the keys of the 注音 keyboard, so that the syllable has a tone, or a wildcard for the tone
//   Q:keys   the list of the 行列 key ' (phrases)
//   R:text   reverse lookup
//   S:keys   the 特別碼 of a code
//   V:text   the 特別碼 of a character
// The files use UTF-8. The profile comes from USERPROFILE, APPDATA and LOCALAPPDATA. The tables come from ProgramW6432.
#include "Private.h"
#include "Globals.h"
#include "DIME.h"
#include "CompositionProcessorEngine.h"
#include "TableDictionaryEngine.h"
#include "File.h"
#include <fstream>
#include <string>
#include <vector>

// DllMain.cpp defines these symbols in the input method.
void DllAddRef() {}
void DllRelease() {}
namespace Global { DWORD g_WinBuildNumber = 0; }

namespace DIMEUnitTests
{
class TableDictionaryEngineTest
{
public:
    static void buffer(CCompositionProcessorEngine& engine, const std::wstring& keys)
    {
        engine.phoneticSyllable = 0;
        engine._keystrokeBuffer.Set(keys.c_str(), keys.size());
    }
    static void type(CCompositionProcessorEngine& engine, std::wstring& keys)
    {
        engine.phoneticSyllable = 0;
        for (auto& key : keys) engine.addPhoneticKey(&key);
        const CStringRange built = engine.buildKeyStrokesFromPhoneticSyllable(engine.phoneticSyllable);
        keys.assign(built.Get(), built.GetLength());
        delete[] built.Get();
        engine._keystrokeBuffer.Set(keys.c_str(), keys.size());
    }
    static CTableDictionaryEngine* special(CCompositionProcessorEngine& engine)
    {
        return engine._pArraySpecialCodeTableDictionaryEngine;
    }
    // SetupTCFreqTable needs a text service.
    static bool frequency(CCompositionProcessorEngine& engine, const std::wstring& path)
    {
        engine._isWildCardWordFreqSort = TRUE;
        engine._pTCFreqTableDictionaryFile = new CFile();
        if (!engine._pTCFreqTableDictionaryFile->CreateFile(path.c_str(), GENERIC_READ, OPEN_EXISTING, FILE_SHARE_READ)) return false;
        engine._pTCFreqTableDictionaryEngine = new CTableDictionaryEngine(MAKELCID(1028, SORT_DEFAULT),
            engine._pTCFreqTableDictionaryFile, DICTIONARY_TYPE::CIN_DICTIONARY);
        return true;
    }
    static void plain(CCompositionProcessorEngine& engine) { engine._isWildCardWordFreqSort = FALSE; }
    static void model(CCompositionProcessorEngine& engine) { engine._isWildCardWordFreqSort = TRUE; }
};
}
using Access = DIMEUnitTests::TableDictionaryEngineTest;

static std::string utf8(const WCHAR* text, size_t length)
{
    if (!text || !length) return {};
    std::string out(length * 3, '\0');
    out.resize(WideCharToMultiByte(CP_UTF8, 0, text, int(length), &out[0], int(out.size()), nullptr, nullptr));
    return out;
}

static std::vector<std::wstring> readInputs(const wchar_t* path)
{
    std::ifstream file(path, std::ios::binary);
    std::vector<std::wstring> inputs;
    for (std::string line; std::getline(file, line);)
    {
        while (!line.empty() && line.back() == '\r') line.pop_back();
        std::wstring text(line.size(), L'\0');
        text.resize(line.empty() ? 0 : MultiByteToWideChar(CP_UTF8, 0, line.data(), int(line.size()), &text[0], int(text.size())));
        if (!text.empty()) inputs.push_back(std::move(text));
    }
    return inputs;
}

int wmain(int argc, wchar_t** argv)
{
    const bool full = argc == 10 && !wcscmp(argv[9], L"full");
    const bool timed = argc == 10 && !wcscmp(argv[9], L"time");
    if (argc != 9 && !full && !timed) return 2;
    const bool array = !wcscmp(argv[1], L"array");
    const auto mode = array ? IME_MODE::IME_MODE_ARRAY : IME_MODE::IME_MODE_PHONETIC;
    const int scope = _wtoi(argv[2]);
    const bool smart = argv[4][0] == L'1', frequency = argv[5][0] == L'1', model = argv[5][0] == L'2';
    Global::imeMode = mode;
    CConfig::SetIMEMode(mode);
    if (array) CConfig::SetArrayScope(static_cast<ARRAY_SCOPE>(scope));
    else CConfig::SetCharsetScope(scope);
    CConfig::SetPhoneticPunctuation(!array);
    CConfig::setCustomTablePriority(argv[3][0] == L'1');
    CConfig::SetPreselectCandidate(smart ? 2 : 0);
    CConfig::SetArrayAutoCommit(argv[6][0] == L'1');
    const auto inputs = readInputs(argv[7]);
    if (inputs.empty()) return 3;

    CCompositionProcessorEngine engine(nullptr);
    engine.SetImeMode(mode);
    engine.SetupDictionaryFile(mode);
    if (!engine.IsDictionaryAvailable(mode)) return 4;
    Access::plain(engine);
    if (model) Access::model(engine);
    if (frequency)
    {
        WCHAR programs[MAX_PATH] = {};
        GetEnvironmentVariableW(L"ProgramW6432", programs, MAX_PATH);
        if (!Access::frequency(engine, std::wstring(programs) + L"\\DIME\\TCFreq.cin")) return 5;
    }

    std::ofstream out(argv[8], std::ios::binary);
    size_t candidates = 0, lists = 0;
    auto write = [&](const std::wstring& key, const char* kind, const CDIMEArray<CCandidateListItem>& list) {
        out << utf8(key.c_str(), key.size()) << kind;
        std::string text;
        unsigned long long hash = 14695981039346656037ull;
        const auto flush = [&](UINT done) {
            for (const char byte : text) hash = (hash ^ static_cast<unsigned char>(byte)) * 1099511628211ull;
            if (full || done <= 4) out << text;
            text.clear();
        };
        for (UINT i = 0; i < list.Count(); ++i)
        {
            const auto& item = *list.GetAt(i);
            text += ' ' + utf8(item._ItemString.Get(), item._ItemString.GetLength()) + ':' +
                utf8(item._FindKeyCode.Get(), item._FindKeyCode.GetLength());
            if (smart && !array && item._FindKeyCode.GetLength())
            {
                char share[32];
                sprintf_s(share, "=%.9g", engine.PhoneticReadingShare(item));
                text += share;
            }
            flush(i + 1);
        }
        char total[48];
        sprintf_s(total, " #%u %016llx", list.Count(), hash);
        out << total;
        candidates += list.Count();
        ++lists;
        out << '\n';
    };
    for (const auto& line : inputs)
    {
        const WCHAR kind = line.size() > 2 && line[1] == L':' ? line[0] : 0;
        std::wstring text = kind ? line.substr(2) : line;
        CDIMEArray<CCandidateListItem> list;
        CStringRange range;
        if (kind == L'R')
        {
            engine.GetReverseConversionResults(mode, text.c_str(), &list);
            write(line, " =", list);
            continue;
        }
        if (kind == L'S')
        {
            if (auto* table = Access::special(engine)) table->CollectWord(&range.Set(text.c_str(), text.size()), &list);
            write(line, " =", list);
            continue;
        }
        if (kind == L'V')
        {
            CStringRange found;
            const BOOL result = engine.GetArraySpeicalCodeFromConvertedText(&range.Set(text.c_str(), text.size()), &found);
            out << utf8(line.c_str(), line.size()) << " = " << (result ? utf8(found.Get(), found.GetLength()) : "-") << '\n';
            if (result) { delete[] found.Get(); ++candidates; }
            ++lists;
            continue;
        }
        const bool phrases = kind == L'Q';
        for (BOOL incremental : { FALSE, TRUE })
        {
            if (incremental && phrases) break;
            std::wstring keys = text;
            if (kind == L'T') Access::type(engine, keys);
            else Access::buffer(engine, keys);
            if (keys.empty()) break;
            CDIMEArray<CCandidateListItem> found;
            LARGE_INTEGER start, end, second;
            QueryPerformanceCounter(&start);
            engine.GetCandidateList(&found, incremental, keys.find_first_of(L"*?") != std::wstring::npos, phrases);
            QueryPerformanceCounter(&end);
            QueryPerformanceFrequency(&second);
            if (timed) out << (end.QuadPart - start.QuadPart) * 1000.0 / second.QuadPart << " ms ";
            write(line, incremental ? " +" : " =", found);
        }
    }
    printf("inputs=%zu lists=%zu candidates=%zu\n", inputs.size(), lists, candidates);
    out.flush();
    fflush(stdout);
    // The engine must not delete the keystroke buffer of this function.
    TerminateProcess(GetCurrentProcess(), out.good() ? 0 : 6);
}
