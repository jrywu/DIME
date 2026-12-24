// Calculate the text that DIME makes with 智慧選字 and with different buffer lengths. scripts/measure_smart_buffer.py compiles
// and starts this program. It has only the Rust core and the shift rule of CDIME::_ShiftSmart. It has no window and no TSF.
//
// Use: smart_buffer_simulation.exe <method> <lime.db> <lists> <lengths> <keys> <output> [events] [refused] [old] [trace]
// The method is dayi, dayi2, cj, array, or phonetic. The lengths have commas between them. 0 is a buffer without a limit.
//
// A line of <lists> has a code, its candidates in the order of DIME, and the logarithms of the reading shares in 注音.
// smart_buffer_client.cpp writes this file with the engine of DIME.
// A line of <keys> is one sentence. Its parts have a tab between them:
//   a code; "^" and a mark that stays in the buffer of 注音; or "|" and other text that ends the composition.
// An output line has the length, the number of the sentence, and the characters with a space between them.
//   events   Add each change of an earlier character: its place, the place of the typed character, the old and the new character.
//   refused  The application does not let DIME move the start of the composition. DIME keeps the text until 64 characters.
//            Then it releases the complete buffer.
//   old      Use the rule before 2.0: without a shift, DIME releases the complete buffer at the chosen length.
//   trace    Write the text of the document after each character, for the comparison with the real DIME.
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <functional>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#include "SmartSelection.h"

using Text = std::wstring;

static void require(bool value, const wchar_t* text)
{
    if (value) return;
    std::fprintf(stderr, "failed: %ls\n", text);
    std::fflush(nullptr);
    _exit(9);
}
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
static std::vector<size_t> lengths(const wchar_t* text)
{
    std::vector<size_t> values;
    for (const auto& part : split(text, L',')) values.push_back(std::stoul(part));
    return values;
}

struct Method { bool phonetic, twoKey; const wchar_t* prefix; };

struct Change { size_t place, key; Text old, next; };

static constexpr size_t maximum = 64; // CConfig::SmartBufferMaximum

// One composition after the other, as in CDIME. The document is only a string.
struct Simulation
{
    const Method& method;
    std::shared_ptr<Smart::Model> model;
    size_t limit;
    Smart::Buffer buffer;
    Text document;
    std::vector<Text> sent;      // The characters that are not in the buffer now.
    std::vector<Change> changes;
    std::vector<Text> snapshots;
    size_t shifts = 0, complete = 0;
    bool refused = false, old = false;

    void commit()
    {
        for (const auto& unit : buffer.units) sent.push_back(unit.value());
        document += buffer.text();
        buffer = {};
    }
    // CDIME::_HandleCandidateFinalize with the next key, CDIME::_ShiftSmart, and CDIME::_MakeTwoKeyRoom.
    void room()
    {
        if (!limit || buffer.units.size() < limit) return;
        Smart::PrefixEdit action(buffer, Smart::firstSegment(buffer));
        const size_t count = action.count;
        if (refused || !count || count >= buffer.units.size())
        {
            if (old || buffer.units.size() >= maximum) { ++complete; commit(); }
            return;
        }
        ++shifts;
        for (size_t i = 0; i < count; ++i) sent.push_back(buffer.units[i].value());
        document += buffer.text(count);
        require(action.finish(buffer, true), L"The shift");
    }
    void add(Smart::Unit unit)
    {
        if (buffer.empty())
        {
            // A new composition reads 16 UTF-16 units before the insertion point.
            const size_t size = (std::min)(document.size(), size_t(16));
            buffer.before = Smart::tail(document.substr(document.size() - size));
            buffer.phonetic = method.phonetic;
            buffer.twoKey = method.twoKey;
        }
        std::vector<Text> old;
        for (const auto& item : buffer.units) old.push_back(item.value());
        Smart::PreviewEdit edit(buffer);
        if (unit.punctuation) buffer.append(std::move(unit));
        else if (method.twoKey)
        {
            unit.twoKey = true;
            buffer.model = model;
            buffer.append(std::move(unit));
            Smart::rescore(buffer);
            require(!buffer.unread, L"The model cannot be read");
        }
        else
        {
            require(model->beginRead(), L"The model cannot be read");
            Smart::Model::Read scope{*model};
            unit.initial = unit.selected = Smart::revise(*model, buffer, unit.words, unit.readingScores, unit.key);
            buffer.append(std::move(unit));
        }
        edit.finish(S_OK);
        for (size_t i = 0; i < old.size(); ++i)
            if (old[i] != buffer.units[i].value())
                changes.push_back({sent.size() + i, sent.size() + old.size(), old[i], buffer.units[i].value()});
    }
};

int wmain(int count, wchar_t** arguments)
{
    if (count < 7) return 2;
    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
    const Text name = arguments[1];
    const auto has = [&](const wchar_t* option) { return std::find(arguments + 7, arguments + count, Text(option)) != arguments + count; };
    const bool events = has(L"events"), refused = has(L"refused"), old = has(L"old"), trace = has(L"trace");
    // The prefixes are the same as in CDIME::_Preselect and CDIME::_ConvertTwoKey.
    const Method method = {name == L"phonetic", name == L"dayi2",
        name == L"phonetic" ? L"" : name == L"dayi2" ? L"#e/" : name == L"cj" ? L"#c/" : name == L"array" ? L"#a/" : L"#d/"};
    const auto model = std::make_shared<Smart::Model>(arguments[2], Text{}, true);
    if (!*model) return 3;
    std::map<Text, Smart::Unit> table;
    for (const auto& line : read(arguments[3]))
    {
        auto& unit = table[line[0]];
        unit.key = method.prefix + line[0];
        if (line.size() > 1) for (const auto& word : split(line[1], L' ')) if (!word.empty()) unit.words.push_back(word);
        if (line.size() > 2) for (const auto& score : split(line[2], L' ')) if (!score.empty()) unit.readingScores.push_back(std::stod(score));
    }
    const auto limits = lengths(arguments[4]);
    const auto lines = read(arguments[5]);
    std::ofstream out(arguments[6], std::ios::binary);
    // The text and the changes of one sentence, for one length.
    struct Result { std::string text, changes; Text document; size_t characters = 0, shifts = 0, complete = 0; };
    const auto put = [&](Result& result, const Simulation& text) {
        for (const auto& value : text.sent) if (!trace) result.text += utf8(value) + ' ';
        for (const auto& value : text.snapshots) result.text += utf8(result.document + value) + ' ';
        for (const auto& change : text.changes)
            result.changes += std::to_string(result.characters + change.place) + ',' + std::to_string(result.characters + change.key) + ',' +
                utf8(change.old) + ',' + utf8(change.next) + ' ';
        result.document += text.document;
        result.characters += text.sent.size();
        result.shifts += text.shifts;
        result.complete += text.complete;
    };
    const auto ends = [&](const Text& part) { return part[0] == L'|' || (part[0] == L'^' && !method.phonetic); };
    // Type the parts of one composition from one place to the end. "before" gets the text before each code.
    const auto type = [&](Simulation& text, const std::vector<Text>& line, size_t start, size_t end, const std::function<void(size_t)>& before) {
        for (size_t i = start; i < end; ++i)
        {
            const auto& part = line[i];
            const bool mark = part[0] == L'^';
            if (before) before(i);
            Smart::Unit unit = mark ? Smart::Unit{{part.substr(1)}} : table.at(part);
            unit.punctuation = mark;
            require(!unit.words.empty(), part.c_str());
            text.room();
            text.add(std::move(unit));
            if (trace) text.snapshots.push_back(text.document + text.buffer.text());
        }
        text.commit();
        // Other text ends the composition. It has no Chinese characters, so the next composition reads no text before it.
        if (end < line.size())
        {
            text.document += line[end].substr(1);
            text.sent.push_back(line[end].substr(1));
            if (trace) text.snapshots.push_back(text.document);
        }
    };
    std::map<size_t, std::vector<Result>> results;
    size_t calculated = 0;
    for (const auto& line : lines)
    {
        for (const size_t limit : limits) results[limit].emplace_back();
        for (size_t start = 0, end; start < line.size(); start = end + 1)
        {
            end = start;
            while (end < line.size() && !ends(line[end])) ++end;
            require(end == line.size() || Smart::tail(line[end].substr(1)).empty(), L"The end of a composition has a Chinese character");
            // Two lengths give the same text until the shorter one is full. So the text of each length starts from the text
            // without a limit, at the key that finds a full buffer. Without such a key, both texts are equal.
            std::map<size_t, Simulation> different;
            Simulation whole{method, model, 0};
            type(whole, line, start, end, [&](size_t place) {
                const size_t size = whole.buffer.units.size();
                if (!size || different.count(size) || std::find(limits.begin(), limits.end(), size) == limits.end()) return;
                Simulation text = whole;
                text.limit = size;
                text.refused = refused;
                text.old = old;
                type(text, line, place, end, nullptr);
                different.emplace(size, std::move(text));
                calculated += end - place;
            });
            calculated += end - start;
            for (const size_t limit : limits)
            {
                const auto found = different.find(limit);
                put(results[limit].back(), found == different.end() ? whole : found->second);
            }
        }
    }
    for (const size_t limit : limits)
    {
        size_t shifts = 0, complete = 0, number = 0;
        for (const auto& result : results[limit])
        {
            out << limit << '\t' << number++ << '\t' << result.text;
            if (events) out << '\t' << result.changes;
            out << '\n';
            shifts += result.shifts;
            complete += result.complete;
        }
        std::printf("{\"limit\":%zu,\"sentences\":%zu,\"shifts\":%zu,\"complete\":%zu,\"calculated\":%zu}\n", limit, number, shifts, complete, calculated);
    }
    return out.good() ? 0 : 4;
}
