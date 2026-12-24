// Write the candidates of one input method for each code, in the order of the list.
// scripts\check_table_order.py builds and runs this file.
// Use: table_order.exe <dayi|array|array40|phrase|shortcode|phonetic|cangjie> <preselect: 0|2> <codes> <output>
// The files use UTF-8. An output line is a code, a tab, and the candidates with a tab between them.
// The profile comes from USERPROFILE, APPDATA, and LOCALAPPDATA. The tables come from ProgramW6432.
#include "Private.h"
#include "Globals.h"
#include "DIME.h"
#include "CompositionProcessorEngine.h"
#include "TableDictionaryEngine.h"
#include <fstream>
#include <string>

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
};
}

static std::wstring wide(const std::string& text)
{
    std::wstring out(text.size(), L'\0');
    out.resize(text.empty() ? 0 : MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), &out[0], int(out.size())));
    return out;
}

static std::string utf8(const CStringRange& text)
{
    std::string out(text.GetLength() * 3, '\0');
    out.resize(out.empty() ? 0 : WideCharToMultiByte(CP_UTF8, 0, text.Get(), int(text.GetLength()), &out[0], int(out.size()), nullptr, nullptr));
    return out;
}

int wmain(int argc, wchar_t** argv)
{
    if (argc != 5) return 2;
    const std::wstring table = argv[1];
    const auto mode = table == L"dayi" ? IME_MODE::IME_MODE_DAYI : table == L"phonetic" ? IME_MODE::IME_MODE_PHONETIC :
        table == L"cangjie" ? IME_MODE::IME_MODE_CANGJIE : IME_MODE::IME_MODE_ARRAY;
    Global::imeMode = mode;
    CConfig::SetIMEMode(mode);
    CConfig::SetArrayScope(table == L"array40" ? ARRAY_SCOPE::ARRAY40_BIG5 : ARRAY_SCOPE::ARRAY30_UNICODE_EXT_A_TO_J);
    CConfig::SetCharsetScope(table == L"phonetic" ? 2 : 0);
    CConfig::SetPreselectCandidate(_wtoi(argv[2]));
    CCompositionProcessorEngine engine(nullptr);
    engine.SetImeMode(mode);
    engine.SetupDictionaryFile(mode);
    if (!engine.IsDictionaryAvailable(mode)) return 3;
    std::ifstream codes(argv[3], std::ios::binary);
    std::ofstream out(argv[4], std::ios::binary);
    for (std::string line; std::getline(codes, line);)
    {
        const std::wstring code = wide(line);
        DIMEUnitTests::TableDictionaryEngineTest::type(engine, code);
        CDIMEArray<CCandidateListItem> list;
        engine.GetCandidateList(&list, table == L"shortcode", FALSE, table == L"phrase");
        out << line;
        for (UINT i = 0; i < list.Count(); ++i) out << '\t' << utf8(list.GetAt(i)->_ItemString);
        out << '\n';
    }
    return out.good() ? 0 : 4;
}
