#pragma once
#include "rust/include/selection.h"

namespace Smart
{
namespace Bridge
{
inline LimeStore::Text view(const Text& text) { return {text.data(),text.size()}; }
inline Text copy(LimeStore::Text text) { return text.size ? Text(text.data,text.size) : Text(); }

// The graph copies all data that it needs after the call.
struct Input
{
    std::vector<LimeStore::Text> words;
    std::vector<LimeStore::Input> units;

    explicit Input(const Buffer& buffer, bool valuesOnly = false)
    {
        size_t count = 0;
        if (!valuesOnly)
            for (const auto& unit : buffer.units) count += unit.words.size();
        words.reserve(count);
        units.reserve(buffer.units.size());
        for (const auto& unit : buffer.units)
        {
            auto item = candidates(valuesOnly ? nullptr : &unit.words,unit.selected,unit.locked,unit.readingScores,unit.key);
            if (unit.selected < unit.words.size()) item.value = view(unit.value());
            item.span = unit.span;
            item.punctuation = unit.punctuation;
            item.kind = static_cast<int>(unit.arrayInput) | (unit.boundary ? 4 : 0) | (unit.twoKey ? 8 : 0) |
                (unit.twoKey && unit.segmentEnd ? 16 : 0);
            units.push_back(item);
        }
    }
    Input() = default;
    LimeStore::Input candidates(const Words* list, unsigned selected, bool locked,
                               const std::vector<double>& scores, const Text& key)
    {
        const size_t offset = words.size();
        if (list) for (const auto& word : *list) words.push_back(view(word));
        const size_t count = words.size()-offset;
        return {count ? words.data()+offset : nullptr,count,scores.data(),scores.size(),
                view(key),{},0,selected,locked,0,0};
    }
    LimeStore::Buffer borrow(const Buffer& buffer) const
    {
        return {units.data(),units.size(),view(buffer.before),buffer.twoKey ? buffer.target() : buffer.cursor,buffer.phonetic};
    }
};

inline LimeStore::Source source(Model& model)
{
    return {model.handle(),nullptr,nullptr,nullptr};
}

#ifdef DIME_UNIT_TESTING
// The original graph tests supply a dictionary without a database.
template<class Dictionary>
LimeStore::Source source(Dictionary& fixture)
{
    return {nullptr,&fixture,
        [](void* data,LimeStore::Text word,LimeStore::Entry* out) -> int {
            try {
                auto e = static_cast<Dictionary*>(data)->lookup(L"",copy(word));
                *out = {e.base,e.uses,e.order};
                return 1;
            } catch (...) { return 0; }
        },
        [](void* data,LimeStore::Text context,LimeStore::Text head,void* output,LimeStore::Visitor visit) -> int {
            try {
                int ok = 1;
                static_cast<Dictionary*>(data)->scan(copy(context),copy(head),[&](const wchar_t* word,const Entry& e){
                    if (!visit(output,{word,wcslen(word)},{e.base,e.uses,e.order})) ok = 0;
                });
                return ok;
            } catch (...) { return 0; }
        }};
}
#endif
}

inline double findHighestScorePair(double unigram, double bigram, double backoff)
{
    return LimeStore::lime_graph_highest(unigram,bigram,backoff);
}

struct Graph : LimeStore::State
{
    LimeStore::Graph* handle = LimeStore::lime_graph_new();
    Graph() : LimeStore::State{} { if (!handle) throw std::bad_alloc(); }
    Graph(const Graph&) = delete;
    Graph& operator=(const Graph&) = delete;
    ~Graph() { LimeStore::lime_graph_free(handle); }

#ifdef DIME_UNIT_TESTING
    struct Layers
    {
        const Graph& owner;
        struct Layer { double fallback; };
        size_t size() const { return owner.count; }
        Layer operator[](size_t i) const { return {LimeStore::lime_graph_fallback(owner.handle,i)}; }
    } layers{*this};
#endif

    template<class Dictionary>
    bool build(Dictionary& model, const Buffer& buffer)
    {
        Bridge::Input input(buffer);
        return lime_graph_build(handle,Bridge::source(model),input.borrow(buffer),this) != 0;
    }
    template<class Dictionary>
    bool extend(Dictionary& model, const Words& words, unsigned selected = 0, bool locked = false,
                const std::vector<double>& scores = {}, const Text& key = {})
    {
        Bridge::Input input;
        input.words.reserve(words.size());
        auto unit = input.candidates(&words,selected,locked,scores,key);
        return lime_graph_extend(handle,Bridge::source(model),&unit,this) != 0;
    }
    unsigned apply(Buffer& buffer) const
    {
        struct Output { Buffer& buffer; unsigned selected; } output{buffer,0};
        lime_graph_apply(handle,&output,[](void* data,size_t pos,unsigned selected,int end){
            auto& out = *static_cast<Output*>(data);
            auto& units = out.buffer.units;
            if (pos == units.size()) out.selected = selected;
            else if (pos < units.size())
            {
                units[pos].segmentEnd = end != 0;
                if (!units[pos].locked) units[pos].selected = selected;
            }
        });
        return output.selected;
    }
};

inline unsigned revise(Model& model, Buffer& buffer, const Words& candidates,
                       const std::vector<double>& scores = {}, const Text& key = {})
{
    auto graph = std::move(buffer.graph);
    if (!graph || graph.use_count()!=1 || graph->skipped+graph->count-graph->fixed!=buffer.units.size())
        graph = std::make_shared<Graph>();
    if (buffer.phonetic)
    {
        size_t start = buffer.units.size();
        while (start && !buffer.units[start-1].key.empty()) --start;
        if (start && start!=graph->skipped)
        {
            graph = std::make_shared<Graph>();
            graph->skipped = start;
        }
    }
    if (!graph->build(model,buffer) || !graph->extend(model,candidates,0,false,scores,key) || !model) return 0;
    unsigned index = graph->apply(buffer);
    buffer.graph = std::move(graph);
    return index;
}

// 清單的順序固定：單字依碼表，詞依內建的語言模型。學習只改變反白的項目。
inline void options(Buffer& buffer, Model& model)
{
    buffer.menu.clear();
    Bridge::Input input(buffer);
    auto text = input.borrow(buffer);
    text.phonetic |= 4;
    const auto add = [](void* data,LimeStore::Text word,size_t start,const unsigned* indices,size_t count,double score) -> int {
        try {
            static_cast<Buffer*>(data)->menu.push_back({Bridge::copy(word),start,
                std::vector<unsigned>(indices,indices+count),score});
            return 1;
        } catch (...) { return 0; }
    };
    // The visible list of the two-key mode uses the graph that made the text.
    if (buffer.twoKey && buffer.graph && lime_graph_current_menu(buffer.graph->handle,text,&buffer,add)) return;
    buffer.menu.clear();
    if (!lime_graph_menu(Bridge::source(model),text,&buffer,add)) buffer.menu.clear();
}

inline size_t firstSegment(const Buffer& buffer)
{
    if (buffer.graph && !buffer.graph->skipped && buffer.graph->count==buffer.graph->fixed+buffer.units.size())
        return lime_graph_first(buffer.graph->handle);
    for (size_t i=0; i<buffer.units.size(); ++i)
        if (buffer.units[i].segmentEnd) return i+1;
    return 1;
}

inline Words corrections(const Buffer& buffer)
{
    Words words;
    if (buffer.learningBlocked) return words;
    Bridge::Input input(buffer,true);
    if (!lime_graph_learning(nullptr,input.borrow(buffer),0,&words,
        [](void* data,LimeStore::Text,LimeStore::Text word) -> int {
            try { static_cast<Words*>(data)->push_back(Bridge::copy(word)); return 1; }
            catch (...) { return 0; }
        })) words.clear();
    return words;
}

// 二碼模式另有兩種學習。Selection 是從 start 開始的一次選字，Sent 是送出時沒有選字的部分。
enum class Learning { Context = 1, Selection = 2, Sent = 3 };
// Selection 的 before 是選字前的 graph，核心用它找出被取代的詞。
inline Pairs contextChoices(const Buffer& buffer, Learning kind = Learning::Context, size_t start = 0,
    const Graph* before = nullptr)
{
    Pairs pairs;
    if (buffer.learningBlocked) return pairs;
    Bridge::Input input(buffer,true);
    auto view = input.borrow(buffer);
    if (kind==Learning::Selection) view.cursor = start;
    const Graph* graph = kind==Learning::Selection ? before : buffer.graph.get();
    if (!lime_graph_learning(graph ? graph->handle : nullptr,view,static_cast<int>(kind),&pairs,
        [](void* data,LimeStore::Text key,LimeStore::Text word) -> int {
            try { static_cast<Pairs*>(data)->emplace_back(Bridge::copy(key),Bridge::copy(word)); return 1; }
            catch (...) { return 0; }
        })) pairs.clear();
    return pairs;
}
}
