// Compile this trace client once for C++ and once for Rust with test_rust_model.ps1.
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <random>
#include "../../SmartSelection.h"

using namespace Smart;

static void writeText(const Text& value)
{
    std::printf("[");
    for (auto ch : value) std::printf("%04x",unsigned(ch));
    std::printf("]");
}

static void trace(Buffer& b, Model& model)
{
    std::printf("prefix=%zu ",firstSegment(b));
    for (const auto& u : b.units)
        std::printf("%u/%d/%d/%zu ",u.selected,u.segmentEnd,u.locked,u.span);
    writeText(b.text());
    std::printf(" corrections");
    for (const auto& word : corrections(b)) writeText(word);
    std::printf(" pairs");
    for (const auto& pair : contextChoices(b)) { writeText(pair.first); writeText(pair.second); }
    const size_t cursor = b.cursor;
    for (b.cursor=0; b.cursor<b.units.size(); ++b.cursor)
    {
        options(b,model);
        std::printf(" menu%zu=%u",b.cursor,b.menuSelection());
        for (const auto& item : b.menu)
        {
            writeText(item.word);
            std::printf("%zu/%.10f",item.start,item.score);
            for (auto i : item.indices) std::printf("/%u",i);
        }
    }
    b.cursor = cursor;
    b.menu.clear();
    std::puts("");
}

static bool sessionCases(const wchar_t* seed)
{
    Buffer b;
    b.model=std::make_shared<Model>(seed,Text{},true);
    if (!*b.model) return false;
    auto report = [&] {
        std::printf("cursor=%zu anchor=%zu caret=%zu trailing=%zu menu=%u ",
            b.cursor,b.anchor,b.caretOffset(),b.trailingLength(),b.menuSelection());
        writeText(b.before);
        writeText(b.text());
        for (const auto& u : b.units)
            std::printf(" %u/%d/%d/%zu",u.selected,u.segmentEnd,u.locked,u.span);
        std::puts("");
    };
    auto add = [&](const wchar_t* word){
        Unit u{{word,L"\u7532"}};
        u.key=L"x";
        b.append(std::move(u));
        report();
    };
    add(L"\u5929");
    add(L"\U00020000");
    add(L"\u6c23\u8c61");
    if (b.caretOffset()!=5) return false;
    b.cursor=1;
    if (b.caretOffset()!=3 || b.trailingLength()!=2) return false;
    report();
    b.erase();
    report();
    b.erase();
    report();
    b.erase();
    report();
    for (auto word : {L"\u4eba",L"\u5de5",L"\u667a",L"\u6167",L"\u5929",L"\u6c23",L"\u96e8",L"\u5177",L"\u4e2d"}) add(word);
    for (unsigned i=0; i<7; ++i)
    {
        if (!b.mark(false)) return false;
        report();
    }
    if (b.mark(false)) return false;
    report();
    for (unsigned i=0; i<7; ++i)
    {
        if (!b.mark(true)) return false;
        report();
    }
    if (b.marked() || b.mark(true)) return false;
    b.cursor=0;
    b.menu={{L"\u4eba\u5de5\u667a\u6167",0,{0,0,0,0}},{L"\u7532",0,{1}},{L"invalid",1,{0,99}}};
    b.choose(2);
    report();
    b.choose(0);
    report();
    b.cursor=1;
    add(L"\u8a9e");
    if (b.units[0].span!=0 || !b.units[0].locked) return false;
    b.erase();
    report();
    reconsider(b);
    report();
    b.cursor=3;
    b.before=L"\u3002\u5929\u6c23";
    auto release = [&](bool accept){
        size_t n=firstSegment(b);
        if (!n || n>=b.units.size()) return false;
#ifdef DIME_RUST_SESSION
        PrefixEdit action(b,n);
        if (!action.current(b) || action.finish(b,accept)!=accept || action.finish(b,true)) return false;
#else
        if (accept)
        {
            b.before=tail(b.before+b.text(n));
            b.units.erase(b.units.begin(),b.units.begin()+n);
            b.cursor=b.cursor>=n ? b.cursor-n : 0;
            b.menu.clear();
            b.unmark();
            b.graph.reset();
        }
#endif
        report();
        return true;
    };
    if (!release(false) || !release(true)) return false;
#ifdef DIME_RUST_SESSION
    {
        PrefixEdit old(b,1);
        PreviewEdit nested(b);
        if (old.finish(b,true)) return false;
        const auto text=b.text();
        b.erase();
        b.learningBlocked=true;
        nested.finish(E_FAIL);
        if (b.text()!=text || !b.learningBlocked) return false;
        nested.finish(S_OK);
        if (b.text()!=text) return false;
        b.learningBlocked=false;
    }
    {
        PreviewEdit old(b);
        PreviewEdit nested(b);
        if (!b.moveCursor(0)) return false;
        nested.finish(S_OK);
        old.finish(E_FAIL);
        if (b.cursor!=0) return false;
        if (!b.moveCursor(1) || b.cursor+1!=b.units.size()) return false;
        if (b.moveCursor(3) || !b.moveCursor(2) || !b.moveCursor(3)) return false;
    }
    {
        PreviewEdit old(b);
        b.pending=0;
        b.erase();
        const auto retained=b.text();
        old.finish(E_FAIL);
        if (b.text()!=retained) return false;
        PreviewEdit replaced(b);
        b={};
        replaced.finish(E_FAIL);
        if (!b.empty()) return false;
    }
#else
    b={};
#endif
    report();
    Unit slots{{L"",L"\u5230",L"\u2394",L"\u4f60"}};
    slots.arrayInput=ArrayInput::ShortCode;
    if (slots.selectArraySlot(0) || slots.selectArraySlot(2) || !slots.selectArraySlot(3)) return false;
    b.append(std::move(slots));
    report();
    return true;
}

// Zhuyin candidates with the reading shares of the table. 他 is also ㄊㄨㄛ, and 的 is also ㄉㄧˋ.
static bool readingCases(Model& model, bool learned)
{
    struct Syllable { const wchar_t* key; const wchar_t* words; std::vector<double> scores; };
    const Syllable table[] = {
        {L"wji",L"脫拖托託他",{-0.079181246,0,0,0,-0.919078092}},
        {L"2u4",L"地第弟帝的",{-0.124938737,0,-0.061452479,0,-1.176091259}},
        {L"w8",L"它他她牠",{-0.017728767,-0.054357662,0,-0.092373320}},
        {L"2k7",L"的得地底",{-0.330993219,-0.752575,-0.602059991,-0.698970004}},
        {L"u4",L"意義易食",{0,0,-0.1,-1.2}}, {L"j4",L"務物誤",{0,0,0}},
        {L"g4",L"是事式適使",{0,0,0,0,-1.0}}, {L"m/4",L"用佣",{0,-0.3}},
        {L"g6",L"時十實",{0,0,-0.1}}, {L"ru04",L"見件踐間",{-0.05,0,0,-0.9}},
        {L"tj/6",L"蟲重",{0,-0.477121255}}, {L"5j/4",L"重眾中",{-0.176091259,0,-0.7}}, {L"fu/4",L"慶",{0}},
        {L"up",L"因音",{0,0}}, {L"m,4",L"月樂",{0,-0.6}}, {L"up6",L"銀",{0}}, {L"c;6",L"行航",{-0.6,0}},
        {L"aj4",L"目木",{0,0}}, {L"n4",L"四似",{0,-0.2}}, {L"d04",L"看",{-0.079181246}}
    };
    const std::vector<std::vector<unsigned>> texts = {
        {0,1},{2,3},{4,5},{6,7},{8,9},{10,12},{11,12},{13,14},{15,16},{17,1},{18,3},{19,3},{2,3,17,1},{0,1,2,3},{8,9,4,5},{19,3,2,3}};
    for (unsigned id=0; id<texts.size(); ++id)
        for (unsigned choice=0; choice<3; ++choice)
        {
            Buffer b;
            b.phonetic = true;
            if (choice==2) b.before = L"\u4ed6";
            std::printf("reading=%u learned=%d choice=%u\n",id,learned,choice);
            for (unsigned i : texts[id])
            {
                Unit unit;
                for (const wchar_t* c=table[i].words; *c; ++c) unit.words.push_back(Text(1,*c));
                unit.key = table[i].key;
                unit.readingScores = table[i].scores;
                unit.selected = revise(model,b,unit.words,unit.readingScores,unit.key);
                if (unit.selected>=unit.words.size() || !model) return false;
                b.append(std::move(unit));
                trace(b,model);
                // The user selects the last character of the list, which can have a rare reading.
                if (choice==1 && b.units.size()==1)
                {
                    options(b,model);
                    b.choose(unsigned(b.menu.size()-1));
                    trace(b,model);
                }
            }
        }
    return bool(model);
}

// The choices of the user are in other copies, because the first file must not change.
static bool learnedCases(const Text& seed)
{
    const Text he = L"\u4ed6", of = L"\u7684";
    // A pair, a phrase, an imported phrase, a phrase for the keys, a phrase and a character with their usual keys,
    // a pair that an untaught pair can hide, a phrase that is not in the model, and a listed phrase with a rare reading.
    for (unsigned kind=0; kind<9; ++kind)
    {
        const Text file = seed+L".learned";
        struct Cleanup { const Text& file; ~Cleanup() { for (auto end : {L"",L"-wal",L"-shm",L"-journal"}) DeleteFileW((file+end).c_str()); } } cleanup{file};
        if (!CopyFileW(seed.c_str(),file.c_str(),FALSE)) return false;
        Model model(file);
        if (!model) return false;
        const bool saved = kind==0 ? model.learnChoices({},{{he,of}}) : kind==1 ? model.learnChoices({he+of})
            : kind==2 ? model.sync(he,{of}) : kind==3 ? model.learnChoices({},{{L"@wji 2u4",he+of}})
            : kind==4 ? model.learnChoices({he+of},{{L"@w8 2k7",he+of}}) : kind==5 ? model.learnChoices({of},{{L"@2k7",of}})
            : kind==6 ? model.learnChoices({},{{L"易",of}}) : model.learnChoices({kind==7 ? Text(L"託弟") : Text(L"看得")});
        if (!saved || !model.beginRead()) return false;
        Model::Read scope{model};
        std::printf("choice of the user=%u\n",kind);
        if (!readingCases(model,true)) return false;
    }
    return true;
}

// 自建 with the table cj5, 行列40 and 倉頡: many picks from the list, and then a correction of one character for the same key.
static bool correctedCases(const Text& seed)
{
    for (const wchar_t* prefix : {L"#cj5/", L"#array40/", L"#c/"})
    {
        const Text file = seed+L".corrected";
        struct Cleanup { const Text& file; ~Cleanup() { for (auto end : {L"",L"-wal",L"-shm",L"-journal"}) DeleteFileW((file+end).c_str()); } } cleanup{file};
        if (!CopyFileW(seed.c_str(),file.c_str(),FALSE)) return false;
        Model model(file);
        if (!model) return false;
        auto type = [&](int choice) {
            Buffer b;
            for (const wchar_t* words : {L"日曰昌", L"月朋"})
            {
                Unit unit;
                for (const wchar_t* c=words; *c; ++c) unit.words.push_back(Text(1,*c));
                unit.key = Text(prefix)+(b.units.empty() ? L"ab" : L"cd");
                unit.selected = revise(model,b,unit.words,unit.readingScores,unit.key);
                b.append(std::move(unit));
            }
            if (choice >= 0) { b.units[0].selected = choice; b.units[0].locked = true; b.units[0].span = 1; }
            trace(b,model);
            return b;
        };
        for (const int choice : {-1,2,-1,1,-1})
        {
            if (!model.beginRead()) return false;
            Buffer b;
            { Model::Read scope{model}; std::printf("table=%ls choice=%d\n",prefix,choice); b = type(choice); }
            // Before the correction, the user picked 曰 two times from the list.
            if (choice < 0) { if (!model.learnChoices({},{{Text(L"@")+prefix+L"ab",L"曰"},{Text(L"@")+prefix+L"ab",L"曰"}})) return false; }
            else if (!model.learnChoices(corrections(b),contextChoices(b))) return false;
        }
    }
    return true;
}

int wmain(int argc, wchar_t** argv)
{
    if (argc!=2 || !sessionCases(argv[1]) || !learnedCases(argv[1]) || !correctedCases(argv[1])) return 1;
    Model model(argv[1],{},true);
    if (!model.beginRead()) return 2;
    Model::Read scope{model};
    if (!readingCases(model,false)) return 5;
    const Words candidates[] = {
        {L"仁",L"人",L"人"}, {L"功",L"工"}, {L"智",L"至"}, {L"惠",L"慧"},
        {L"語",L"雨"}, {L"句",L"具"}, {L"添",L"天"}, {L"器",L"氣"},
        {L"看",L"刊"}, {L"一",L"到"}, {L"你",L"妳"}, {L"\U00020000",L"甲"},
        {L"。",L"？"}, {L"台灣",L"中文"}, {L"中",L"忠"}, {L"國",L"果"}
    };
    const wchar_t* keys[] = {L"bp6",L"ej/",L"5",L"cj4",L"m3",L"rm4",L"wu0",L"fu4",
                             L"dk4",L"a",L"su3",L"v",L"",L"",L"5j/",L"eji6"};
    std::mt19937 rng(730);
    for (unsigned trial=0; trial<96; ++trial)
    {
        Buffer b;
        b.phonetic = (trial%2)!=0;
        if (trial%3==1) b.before=L"。人工";
        if (trial%3==2) b.before=L"天氣";
        std::printf("case=%u\n",trial);
        for (unsigned step=0; step<6; ++step)
        {
            unsigned id = trial<8 ? (trial/2*4+step)%16 : rng()%16;
            Unit unit;
            unit.words=candidates[id];
            unit.key=keys[id];
            unit.readingScores={-0.1,-0.3};
            unit.punctuation=b.phonetic && id==12;
            if (!b.phonetic && id==9) unit.arrayInput=ArrayInput::ShortCode;
            if (!b.phonetic && id==12) unit.arrayInput=ArrayInput::Symbol;
            if (!unit.punctuation)
                unit.selected=revise(model,b,unit.words,unit.readingScores,unit.key);
            else b.graph.reset();
            if (unit.selected>=unit.words.size() || !model) return 3;
            b.append(std::move(unit));
            trace(b,model);
            if ((step==2 || step==5) && trial%4!=0)
            {
                b.cursor=rng()%b.units.size();
                options(b,model);
                if (!b.menu.empty()) b.choose(trial%3 ? unsigned(rng()%b.menu.size()) : 0);
                b.cursor=b.units.size()-1;
                trace(b,model);
            }
        }
        b.learningBlocked=true;
        trace(b,model);
        if (!model || !corrections(b).empty() || !contextChoices(b).empty()) return 4;
    }
    return 0;
}
