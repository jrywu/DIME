// Type text with the smart selection of DIME and measure each key. scripts/test_common_database.py starts this client.
//
// Use: typing_client.exe type <seconds> | start | trace
// The client reads LOCALAPPDATA and ProgramW6432, as DIME does. Each command writes one JSON object. The command
// trace writes the candidates in UTF-8 with one item in each line.
//   type   Type for this time and learn a word after each sentence. The times are in milliseconds.
//   start  Measure the first key of a process: open the database, start the upgrade, and get the candidates.
// Define DIME_BASELINE to compile the client with a version of DIME that has no common database.
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <vector>
#include "SmartSelection.h"

using namespace Smart;

struct Syllable { const wchar_t* key; Words words; };

static const std::vector<std::vector<Syllable>> sentences = {
    {{L"rup",{L"今",L"金",L"斤",L"津",L"巾"}},{L"wu0",{L"天",L"添"}},{L"wu0",{L"天",L"添"}},{L"fu4",{L"氣",L"器",L"汽",L"棄",L"契"}},
     {L"cp3",{L"很",L"狠"}},{L"cl3",{L"好",L"郝"}}},
    {{L"ji3",{L"我",L"婐"}},{L"ap6",{L"們",L"門",L"捫"}},{L"m4",{L"預",L"玉",L"育",L"遇",L"域",L"欲"}},{L"a94",{L"備",L"被",L"背"}},
     {L"fm4",{L"去",L"趣"}},{L"vm,6",{L"學",L"穴"}},{L"vul4",{L"校",L"笑",L"效",L"孝"}}},
    {{L"g4",{L"是",L"事",L"市",L"式",L"試",L"室",L"視",L"勢",L"世"}},{L"ru,4",{L"界",L"借",L"介",L"戒",L"屆"}},{L"ck6",{L"和",L"合",L"何",L"河",L"核"}},
     {L"qu/6",{L"平",L"瓶",L"評",L"憑"}}},
    {{L"5j/",{L"中",L"鐘",L"終",L"忠"}},{L"jp6",{L"文",L"聞",L"紋"}},{L"gj",{L"書",L"輸",L"舒",L"殊"}},{L"gj",{L"輸",L"書",L"舒"}},{L"bj4",{L"入",L"褥"}},
     {L"z83",{L"法",L"髮"}}},
};

static double now()
{
    LARGE_INTEGER value, frequency;
    QueryPerformanceCounter(&value);
    QueryPerformanceFrequency(&frequency);
    return double(value.QuadPart) * 1000 / double(frequency.QuadPart);
}

// The keys that needed more than one attempt, the longest time without a successful read, and its place after the start.
static int waited = 0;
static double lockedSince = 0, longestLock = 0;

// One key of a user: a read of the database, the new graph, and the candidates. DIME repeats a read that a lock stops, and all
// reads of one key have one limit. This function does the same, so a failed key is a key without the language model in DIME.
static bool key(const std::shared_ptr<Model>& model, Buffer& text, const Syllable& next)
{
    const KeyBudget budget;
    bool stopped = false;
    const bool ready = retryRead(*model,[&] {
        if (model->beginRead()) return true;
        if (!lockedSince) lockedSince = now();
        stopped = true;
        return false;
    });
    waited += stopped;
    if (lockedSince)
    {
        longestLock = std::max(longestLock,now() - lockedSince);
        if (ready) lockedSince = 0;
    }
    if (!ready) return false;
    Model::Read scope{*model};
    if (text.dataGeneration < 0) text.dataGeneration = model->generation();
    Unit unit{next.words};
    unit.key = next.key;
    unit.selected = revise(*model,text,unit.words,{},unit.key);
    text.append(std::move(unit));
    options(text,*model);
    return !text.empty() && bool(*model);
}

int wmain(int count, wchar_t** arguments)
{
    if (count < 2) return 2;
    const Text command = arguments[1];
    const double begin = now();
    if (command == L"start")
    {
        const auto model = std::make_shared<Model>();
        const double opened = now();
#ifndef DIME_BASELINE
        upgradeDatabase();
#endif
        const double called = now();
        Buffer text;
        text.phonetic = true;
        const bool good = key(model,text,sentences[0][0]);
        const double first = now();
#ifndef DIME_BASELINE
        for (;; Sleep(1)) { auto& state = Upgrade::get(); std::lock_guard<std::mutex> lock(state.guard); if (!state.running) break; }
        const int result = Upgrade::get().result;
#else
        const int result = -1;
#endif
        std::printf("{\"good\":%d,\"open\":%.3f,\"call\":%.3f,\"key\":%.3f,\"upgrade\":%.3f,\"result\":%d}\n",
            good,opened-begin,called-opened,first-called,now()-called,result);
        return 0;
    }
    // Another process can be securing the private folder. DIME then gets a new model at the next composition.
    auto model = std::make_shared<Model>();
    for (const double deadline = now() + 1000; !*model && now() < deadline; Sleep(1)) model = std::make_shared<Model>();
    if (command == L"trace")
    {
        for (const auto& sentence : sentences)
        {
            Buffer text;
            text.phonetic = true;
            for (const auto& next : sentence)
            {
                if (!key(model,text,next)) return 1;
                Text line = text.text();
                for (const auto& item : text.menu) line += L" " + item.word + L"/" + std::to_wstring(item.score);
                static char buffer[65536];
                if (!WideCharToMultiByte(CP_UTF8,0,line.c_str(),-1,buffer,sizeof(buffer),nullptr,nullptr)) return 1;
                std::puts(buffer);
            }
        }
        return 0;
    }
    if (command != L"type" || count < 3) return 2;
    std::vector<double> times;
    double slowSave = 0;
    int learned = 0, failed = 0;
    const double end = begin + _wtof(arguments[2]) * 1000;
    while (now() < end)
        for (const auto& sentence : sentences)
        {
            Buffer text;
            text.phonetic = true;
            for (const auto& next : sentence)
            {
                const double start = now();
                failed += !key(model,text,next);
                times.push_back(now() - start);
                Sleep(1);
            }
            const double start = now();
            remember({L"打字測試"},{},text.dataGeneration);
            slowSave = std::max(slowSave,now() - start);
            ++learned;
        }
    LearningQueue::get().wait();
    std::sort(times.begin(),times.end());
    std::printf("{\"keys\":%zu,\"failed\":%d,\"median\":%.3f,\"p95\":%.3f,\"p99\":%.3f,\"longest\":%.3f,\"save\":%.3f,\"learned\":%d,\"waited\":%d,\"lock\":%.3f}\n",
        times.size(),failed,times[times.size()/2],times[times.size()*95/100],times[times.size()*99/100],times.back(),slowSave,learned,waited,longestLock);
    return 0;
}
