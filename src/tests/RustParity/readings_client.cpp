// Convert key sequences with one selection core, and write the text and the phrase menu of each line.
// scripts\measure_rare_readings.py compiles this client for the C++ core and for the Rust core.
// Use: readings_client.exe <lime.db> <table> <keys> <output> [phonetic] [two-key] [menu]
// A table line has the key, the words, and the reading shares (logarithms), with tabs between them. The files use UTF-8.
// "menu" adds the phrases of the menu for the last character, with their scores.
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include "../../SmartSelection.h"

static std::wstring wide(const std::string& text)
{
    std::wstring out(text.size(),L'\0');
    out.resize(MultiByteToWideChar(CP_UTF8,0,text.data(),int(text.size()),&out[0],int(out.size())));
    return out;
}
static std::string utf8(const std::wstring& text)
{
    std::string out(text.size()*3,'\0');
    out.resize(WideCharToMultiByte(CP_UTF8,0,text.data(),int(text.size()),&out[0],int(out.size()),nullptr,nullptr));
    return out;
}

int wmain(int argc, wchar_t** argv)
{
    if (argc < 5) return 1;
    bool phonetic = false, twoKey = false, menu = false;
    for (int i=5; i<argc; ++i)
    {
        const std::wstring name = argv[i];
        phonetic |= name==L"phonetic";
        twoKey |= name==L"two-key";
        menu |= name==L"menu";
    }
    std::map<std::string,Smart::Unit> table;
    std::string line;
    for (std::ifstream in(argv[2]); std::getline(in,line);)
    {
        std::istringstream row(line), items;
        std::string key, words, scores, item;
        std::getline(row,key,'\t'); std::getline(row,words,'\t'); std::getline(row,scores,'\t');
        auto& unit = table[key];
        unit.key = wide((twoKey ? "#e/" : "")+key);
        for (items.str(words); items>>item;) unit.words.push_back(wide(item));
        items.clear();
        for (items.str(scores); items>>item;) unit.readingScores.push_back(std::stod(item));
    }
    auto model = std::make_shared<Smart::Model>(argv[1],Smart::Text{},true);
    if (!*model) return 2;
    std::ofstream out(argv[4],std::ios::binary);
    std::vector<double> times;
    LARGE_INTEGER frequency, start, end;
    QueryPerformanceFrequency(&frequency);
    for (std::ifstream in(argv[3]); std::getline(in,line);)
    {
        Smart::Buffer buffer;
        buffer.phonetic = phonetic;
        std::istringstream keys(line);
        for (std::string key; keys>>key;)
        {
            Smart::Unit unit = table.at(key);
            QueryPerformanceCounter(&start);
            if (twoKey)
            {
#ifdef DIME_RUST_SESSION
                buffer.model = model;
                buffer.twoKey = unit.twoKey = true;
                buffer.append(std::move(unit));
                Smart::reconsider(buffer);
                if (buffer.unread) return 3;
#else
                return 4; // Only the Rust core has the two-key mode.
#endif
            }
            else
            {
                if (!model->beginRead()) return 3;
                Smart::Model::Read scope{*model};
                unit.selected = Smart::revise(*model,buffer,unit.words,unit.readingScores,unit.key);
                buffer.append(std::move(unit));
            }
            QueryPerformanceCounter(&end);
            times.push_back(double(end.QuadPart-start.QuadPart)*1000/frequency.QuadPart);
        }
        std::string result = utf8(buffer.text());
        if (menu)
        {
            if (!model->beginRead()) return 3;
            Smart::Model::Read scope{*model};
            Smart::options(buffer,*model);
            for (const auto& item : buffer.menu)
                if (item.indices.size()>1)
                {
                    char score[32];
                    std::snprintf(score,sizeof(score)," %.9f",item.score);
                    result += "\t"+utf8(item.word)+score;
                }
        }
        out << result << "\n";
    }
    std::sort(times.begin(),times.end());
    double sum = 0;
    for (double t : times) sum += t;
    auto at = [&](double part) { return times[size_t(part*(times.size()-1))]; };
    std::printf("keys %zu mean %.3f median %.3f p95 %.3f p99 %.3f ms\n",times.size(),sum/times.size(),at(0.5),at(0.95),at(0.99));
}
