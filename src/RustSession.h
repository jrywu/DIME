#pragma once
#include "rust/include/session.h"

namespace Smart
{
namespace Session
{
using LimeStore::Operation;
inline LimeStore::Text view(const std::wstring& word) { return {word.data(),word.size()}; }

// Only the metadata changes during an edit. The Windows buffer owns candidate strings.
struct Edit
{
    std::vector<LimeStore::Cell> cells;
    std::vector<LimeStore::MenuEntry> menu;
    LimeStore::EditState state;
    explicit Edit(const Buffer& b, bool withMenu = false)
        : state{b.cursor,b.anchor,b.phonetic,0,0,b.twoKey}
    {
        cells.reserve(b.units.size());
        for (const auto& u : b.units)
            cells.push_back({view(u.key),u.selected < u.words.size() ? view(u.value()) : LimeStore::Text{},
                             u.words.size(),u.span,u.selected,u.initial,u.locked,u.segmentEnd,u.boundary});
        if (withMenu)
        {
            menu.reserve(b.menu.size());
            for (const auto& item : b.menu)
                menu.push_back({item.start,item.indices.data(),item.indices.size()});
        }
    }
    size_t run(Operation op, size_t arg = 0)
    {
        LimeStore::Request request{state,cells.data(),cells.size(),menu.data(),menu.size()};
        const auto result = lime_session_edit(&request,op,arg);
        state = request.state;
        return result;
    }
    void apply(Buffer& b) const
    {
        for (size_t i=0; i<cells.size(); ++i)
        {
            auto& unit = b.units[i];
            unit.selected = cells[i].selected;
            unit.span = cells[i].span;
            unit.locked = cells[i].locked != 0;
            unit.segmentEnd = cells[i].end != 0;
            unit.boundary = cells[i].boundary != 0;
        }
        b.cursor = state.cursor;
        b.anchor = state.anchor;
        if (state.resetGraph) b.graph.reset();
        if (state.clearMenu) b.menu.clear();
    }
};

inline bool change(Buffer& b, Operation op, size_t arg)
{
    Edit edit(b,op==Operation::Choose);
    if (edit.run(op,arg)==std::wstring::npos) return false;
    edit.apply(b);
    return true;
}
}

inline bool Unit::selectArraySlot(unsigned slot)
{
    std::vector<LimeStore::Text> input;
    input.reserve(words.size());
    for (const auto& word : words) input.push_back(Session::view(word));
    std::vector<unsigned> keep(words.size());
    unsigned choice = 0;
    const auto count = LimeStore::lime_session_slot(input.data(),input.size(),
        arrayInput==ArrayInput::ShortCode,slot,keep.data(),&choice);
    if (count==std::wstring::npos) return false;
    for (size_t i=0; i<count; ++i)
        if (i!=keep[i]) words[i] = std::move(words[keep[i]]);
    words.resize(count);
    initial = selected = choice;
    locked = true;
    span = 1;
    return true;
}

inline bool Buffer::mark(bool right) { return Session::change(*this,Session::Operation::Mark,right); }
inline bool Buffer::moveCursor(unsigned direction) { return Session::change(*this,Session::Operation::Move,direction); }
inline size_t Buffer::target() const { return Session::Edit(*this).run(Session::Operation::Target); }
inline bool Buffer::toggleBoundary() { return Session::change(*this,Session::Operation::Boundary,0); }
inline size_t Buffer::caretOffset() const { return Session::Edit(*this).run(Session::Operation::Caret); }
inline size_t Buffer::trailingLength() const { return Session::Edit(*this).run(Session::Operation::Trailing); }
inline void Buffer::splitAt(size_t pos) { Session::change(*this,Session::Operation::Split,pos); }
inline unsigned Buffer::menuSelection() const
{
    return static_cast<unsigned>(Session::Edit(*this,true).run(Session::Operation::Highlight));
}
inline void Buffer::choose(unsigned index) { Session::change(*this,Session::Operation::Choose,index); }
inline void Buffer::append(Unit unit)
{
    Session::Edit edit(*this);
    const size_t pos = edit.run(Session::Operation::Insert);
    if (pos>units.size()) return;
    edit.apply(*this);
    units.insert(units.begin()+pos,std::move(unit));
}
inline void Buffer::erase()
{
    Session::Edit edit(*this);
    const size_t pos = edit.run(Session::Operation::Erase);
    edit.apply(*this);
    if (pos<units.size()) units.erase(units.begin()+pos);
}

inline void Buffer::replace(size_t start, size_t count, Unit unit)
{
    if (!count || start>=units.size() || count>units.size()-start) return;
    splitAt(start);
    splitAt(start+count);
    menu.clear();
    unmark();
    graph.reset();
    units[start] = std::move(unit);
    units.erase(units.begin()+start+1,units.begin()+start+count);
    if (!twoKey) cursor = start;
    // In the two-key mode, the text before and after the insertion point stays there.
    else if (cursor!=std::wstring::npos && cursor>=start+count-1) cursor -= count-1;
    else if (cursor!=std::wstring::npos && cursor>=start) cursor = start-1;
}

inline bool Buffer::eraseNext()
{
    Session::Edit edit(*this);
    const size_t pos = edit.run(Session::Operation::EraseNext);
    if (pos>=units.size()) return false;
    edit.apply(*this);
    units.erase(units.begin()+pos);
    return true;
}

// Prepare the remaining context before calling TSF. A stale acknowledgement cannot
// remove another segment or restore a buffer that Windows has already closed.
struct PrefixEdit
{
    Session::Edit edit;
    size_t count;
    std::wstring context;
    Buffer& owner;
    uint64_t id = 0;
    PrefixEdit(Buffer& b, size_t segment) : edit(b),count(edit.run(Session::Operation::Release,segment)),owner(b)
    {
        if (count==std::wstring::npos) return;
        context = b.before + b.text(count);
        context.erase(0,context.size()-LimeStore::lime_session_context(Session::view(context)));
        b.generation = b.pending = id = LimeStore::lime_session_begin();
    }
    PrefixEdit(const PrefixEdit&) = delete;
    ~PrefixEdit() { if (id==owner.pending) owner.pending=0; }
    bool current(const Buffer& b) const { return &owner==&b && id && id==b.pending && edit.cells.size()==b.units.size(); }
    bool finish(Buffer& b, bool accepted)
    {
        return current(b) && LimeStore::lime_session_finish(&b.pending,id,accepted)==1 && release(b);
    }
    // Windows accepted the range change, even if a focus change ended the action.
    bool release(Buffer& b)
    {
        if (&owner!=&b || !id || b.generation!=id || edit.cells.size()!=b.units.size()) return false;
        b.generation = 0;
        b.cursor = edit.state.cursor;
        b.anchor = edit.state.anchor;
        b.menu.clear();
        b.before = std::move(context);
        b.units.erase(b.units.begin(),b.units.begin()+count);
        b.graph.reset();
        return true;
    }
};
}
