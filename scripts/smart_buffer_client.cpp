// Type text with the real DIME, 智慧選字, and different buffer lengths. scripts/measure_smart_buffer.py compiles and starts
// this client. scripts/smart_buffer_simulation.cpp calculates the same texts without the user interface.
//
// RUN THIS CLIENT ONLY IN A VIRTUAL MACHINE. It creates the real objects of DIME, and they open windows.
// The client stops with exit code 5 on a computer that is not a virtual machine.
//
// Use: smart_buffer_client.exe <method> lists <codes> <output>
//      smart_buffer_client.exe <method> session <lengths> <keys> <output> [refused]
// The method is dayi, dayi2, cj, array, or phonetic. The lengths have commas between them. 0 is a buffer without a limit.
//
//   lists     Write the candidates of each code, in the order of DIME, and the reading shares of 注音.
//   session   Send real key events to CDIME in the TSF thread manager of Windows. Host in DayiTwoCodeTest.cpp does this.
//   refused   The application does not let DIME move the start of the composition.
//
// A line of <keys> is one sentence. Its parts have a tab between them:
//   a code; "^" and a mark that stays in the buffer of 注音; or "|" and other text that ends the composition.
// An output line of "session" has the length, the number of the sentence, and the text of the document after each character.
// Then it has the CPU time of each key in milliseconds, with a comma after each key and a space after each character.
//
// The script compiles this client in a copy of src. There, CConfig::TestLimit can replace the length of the settings.
#include <map>
#include <sstream>
#include "DayiTwoCodeTest.cpp"

void DllAddRef() {}
void DllRelease() {}
namespace Global { DWORD g_WinBuildNumber = 0; }

using namespace DIMEIntegratedTests;
using Fixture = DayiTwoCodeTest;

static Text wide(const std::string& text)
{
    Text out(text.size(), L'\0');
    out.resize(text.empty() ? 0 : MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), &out[0], int(out.size())));
    return out;
}
static std::string utf8(const Text& text)
{
    std::string out(text.size() * 3, '\0');
    out.resize(text.empty() ? 0 : WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()), &out[0], int(out.size()), nullptr, nullptr));
    return out;
}
static std::vector<Text> split(const Text& line, wchar_t mark)
{
    std::vector<Text> parts;
    std::wistringstream stream(line);
    for (Text part; std::getline(stream, part, mark);) parts.push_back(part);
    return parts;
}
static std::vector<std::vector<Text>> read(const wchar_t* path)
{
    std::vector<std::vector<Text>> lines;
    std::ifstream in(path, std::ios::binary);
    for (std::string line; std::getline(in, line);) lines.push_back(split(wide(line), L'\t'));
    return lines;
}
// The CPU time of this thread in milliseconds. Other programs use the processor too, so the time of a clock is not useful.
static ULONG64 cycles() { ULONG64 value = 0; QueryThreadCycleTime(GetCurrentThread(), &value); return value; }
static double now()
{
    // A short loop without an interruption gives the highest number of cycles for each millisecond.
    static const double rate = [] {
        LARGE_INTEGER frequency, start, end;
        QueryPerformanceFrequency(&frequency);
        double best = 0;
        for (int i = 0; i < 2000; ++i)
        {
            const ULONG64 first = cycles();
            QueryPerformanceCounter(&start);
            do QueryPerformanceCounter(&end); while (end.QuadPart - start.QuadPart < frequency.QuadPart / 10000);
            best = (std::max)(best, double(cycles() - first) * double(frequency.QuadPart) / double(end.QuadPart - start.QuadPart) / 1000);
        }
        return best;
    }();
    return double(cycles()) / rate;
}

struct Method
{
    Text name;
    bool phonetic, twoKey;
    IME_MODE mode;
    const wchar_t* prefix;
    explicit Method(const Text& text) : name(text), phonetic(text == L"phonetic"), twoKey(text == L"dayi2"),
        mode(phonetic ? IME_MODE::IME_MODE_PHONETIC : text == L"cj" ? IME_MODE::IME_MODE_CANGJIE :
             text == L"array" ? IME_MODE::IME_MODE_ARRAY : IME_MODE::IME_MODE_DAYI),
        prefix(phonetic ? L"" : twoKey ? L"#e/" : text == L"cj" ? L"#c/" : text == L"array" ? L"#a/" : L"#d/") {}
};

// The settings of a new user, with 智慧選字.
struct Runner : Fixture::Host
{
    const Method method;
    std::map<Text, Smart::Unit> cache;
    explicit Runner(const Method& value) : Host(true, L"", false, value.mode, 2), method(value)
    {
        if (method.mode == IME_MODE::IME_MODE_DAYI) Mode(method.twoKey);
        CConfig::WriteConfig(method.mode, FALSE);
        CConfig::LoadConfig(method.mode);
        engine->SetupConfiguration(method.mode);
        engine->SetupKeystroke(method.mode);
        engine->SetupCandidateListRange(method.mode);
    }

    // The same data as in CDIME::_HandleCompositionConvert, CDIME::_Preselect, and CDIME::_ConvertTwoKey.
    const Smart::Unit& unit(const Text& code)
    {
        const auto found = cache.find(code);
        if (found != cache.end()) return found->second;
        Smart::Unit value;
        if (method.twoKey) value.words = engine->TwoCode().Find(code);
        else
        {
            engine->PurgeVirtualKey();
            // A row of the table can have a code that a user cannot type. It gets no candidates.
            const bool typed = std::all_of(code.begin(), code.end(), [&](wchar_t key) { return engine->AddVirtualKey(key) != FALSE; });
            CDIMEArray<CCandidateListItem> list;
            if (typed) engine->GetCandidateList(&list, FALSE, FALSE, FALSE);
            for (UINT i = 0; i < list.Count(); ++i)
            {
                const auto& word = list.GetAt(i)->_ItemString;
                value.words.emplace_back(word.Get(), word.GetLength());
                if (method.phonetic) value.readingScores.push_back(log10(engine->PhoneticReadingShare(*list.GetAt(i))));
            }
            engine->PurgeVirtualKey();
        }
        value.key = method.prefix + code;
        return cache.emplace(code, std::move(value)).first->second;
    }
};

static std::vector<size_t> lengths(const wchar_t* text)
{
    std::vector<size_t> values;
    for (const auto& part : split(text, L',')) values.push_back(std::stoul(part));
    return values;
}

static int lists(Runner& runner, wchar_t** arguments)
{
    std::ofstream out(arguments[1], std::ios::binary);
    for (const auto& line : read(arguments[0]))
    {
        const auto& unit = runner.unit(line[0]);
        out << utf8(line[0]) << '\t';
        for (const auto& word : unit.words) out << utf8(word) << ' ';
        out << '\t';
        for (double score : unit.readingScores) out << score << ' ';
        out << '\n';
    }
    return out.good() ? 0 : 4;
}

static int session(Runner& runner, wchar_t** arguments, bool refused)
{
    static const std::map<Text, wchar_t> marks = {{L"，", L'<'}, {L"。", L'>'}, {L"？", L'?'}, {L"！", L'!'}, {L"：", L':'}};
    const auto lines = read(arguments[1]);
    std::ofstream out(arguments[2], std::ios::binary);
    size_t limit = 0;
    const auto send = [&] {
        if (!runner.Composing()) return;
        runner.Press(VK_RETURN);
        if (runner.method.twoKey) Fixture::Rows(true); // Enter teaches the text in 二碼模式. The simulation has no user record.
    };
    const auto type = [&](const std::vector<Text>& line, std::ofstream* file) {
        std::string times;
        for (const auto& part : line)
        {
            const bool mark = part[0] == L'^';
            if (part[0] == L'|' || (mark && !runner.method.phonetic))
            {
                send();
                Text& text = runner.store.text;
                const LONG end = LONG(text.size());
                text += part.substr(1);
                runner.store.first = runner.store.last = LONG(text.size());
                const TS_TEXTCHANGE change = {end, end, LONG(text.size())};
                runner.store.sink->OnTextChange(0, &change);
                runner.store.sink->OnSelectionChange();
            }
            else
            {
                Text keys = mark ? Text(1, marks.at(part.substr(1))) : part;
                if (!mark && (runner.method.twoKey ? keys.size() < 2 : !runner.method.phonetic || !wcschr(L"3467", keys.back()))) keys += L' ';
                for (size_t i = 0; i < keys.size(); ++i)
                {
                    const wchar_t one[] = {keys[i], 0};
                    const double start = now();
                    const bool eaten = refused ? runner.TypeWithFixedStart(one) : runner.Type(one);
                    const double time = now() - start;
                    if (!eaten)
                        Assert::Fail((L"DIME does not take key " + std::to_wstring(i + 1) + L" of " + part + L". Length " + std::to_wstring(limit) +
                            L", open text " + std::to_wstring(runner.Composing()) + L", keys " + std::to_wstring(runner.engine->GetVirtualKeyLength()) +
                            L", mode " + std::to_wstring(CConfig::GetPreselectCandidate()) + L", characters " + std::to_wstring(runner.store.text.size()) +
                            L", buffer " + std::to_wstring(runner.Value().size()) + L", focus " + std::to_wstring(GetFocus() == runner.window)).c_str());
                    char number[32];
                    std::snprintf(number, sizeof(number), "%.4f,", time);
                    times += number;
                }
                times += ' ';
            }
            if (file) *file << utf8(runner.store.text) << ' ';
        }
        send();
        if (file) *file << '\t' << times;
    };
    for (size_t i = 0; i < lines.size() && i < 5; ++i) { type(lines[i], nullptr); runner.Clear(); }
    Fixture::Rows(true);
    for (const size_t length : lengths(arguments[0]))
    {
        CConfig::TestLimit = limit = length;
        for (size_t number = 0; number < lines.size(); ++number)
        {
            out << limit << '\t' << number << '\t';
            type(lines[number], &out);
            out << '\n';
            runner.Clear();
            Runner::Pump();
        }
        std::printf("{\"limit\":%zu,\"learned\":%zu,\"refused\":%u}\n", limit, Fixture::Rows().size(), runner.refused);
        std::fflush(stdout);
    }
    return out.good() ? 0 : 4;
}

static bool virtualMachine()
{
    wchar_t name[128] = {};
    DWORD size = sizeof(name);
    return RegGetValueW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\BIOS", L"SystemProductName", RRF_RT_REG_SZ, nullptr, name, &size) == ERROR_SUCCESS
        && wcsstr(name, L"Virtual");
}

int wmain(int count, wchar_t** arguments)
{
    if (!virtualMachine()) return 5;
    if (count < 5) return 2;
    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
    Fixture::Setup();
    for (const auto& file : fs::directory_iterator(InstallerDirectory()))
        if (file.path().extension() == L".cin")
            fs::copy_file(file.path(), Fixture::profile->root / L"programs\\DIME" / file.path().filename(), fs::copy_options::skip_existing);
    // 行列 opens the table of Windows as its phrase table before it loads its other tables.
    const auto windowsArray = WindowsTable().parent_path() / L"TableTextServiceArray.txt";
    if (fs::exists(windowsArray)) fs::copy_file(windowsArray, Fixture::profile->Installed().parent_path() / windowsArray.filename());
    int result = 2;
    {
        ListWindows windows;
        Runner runner{Method(arguments[1])};
        const Text command = arguments[2];
        if (command == L"lists") result = lists(runner, arguments + 3);
        else if (command == L"session" && count > 5) result = session(runner, arguments + 3, count > 6 && Text(arguments[6]) == L"refused");
    }
    Fixture::Finish();
    return result;
}
