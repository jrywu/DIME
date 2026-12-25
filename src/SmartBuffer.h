#pragma once
#include <memory>
#include <string>
#include <vector>
#ifdef DIME_RUST_SESSION
#include <cstdint>
#endif

namespace Smart
{
enum class ArrayInput { None, ShortCode, Symbol };

// 每組已輸入的字碼保留自己的候選字。使用者選過的字不再參與改選。
struct Unit
{
    std::vector<std::wstring> words;
    unsigned selected = 0;
    unsigned initial = 0;
    bool locked = false;
    std::vector<double> readingScores; // 注音是讀音的比重（對數）。倉頡用負無限大表示字只在清單中。
    std::wstring key;
    size_t span = 0;
    bool segmentEnd = true;
    bool punctuation = false;
    ArrayInput arrayInput = ArrayInput::None;
    bool twoKey = false;   // 大易二碼模式的字。
    bool boundary = false; // 使用者在這個字後面設定的詞界。
    bool emoji = false;    // 使用者選出的表情符號。送出文字時計算使用次數。

    // 簡碼的空格保留原來的選字鍵，選定後才從可修改的候選清單移除。
#ifdef DIME_RUST_SESSION
    bool selectArraySlot(unsigned slot);
#else
    bool selectArraySlot(unsigned slot)
    {
        if (slot >= words.size() || words[slot].empty()) return false;
        if (arrayInput == ArrayInput::ShortCode && words[slot] == L"⎔") return false;
        unsigned count = 0;
        for (unsigned i = 0; i < words.size(); ++i)
        {
            if (words[i].empty() || (arrayInput == ArrayInput::ShortCode && words[i] == L"⎔")) continue;
            if (i == slot) initial = selected = count;
            if (i != count) words[count] = std::move(words[i]);
            ++count;
        }
        words.resize(count);
        locked = true;
        span = 1;
        return true;
    }

#endif
    const std::wstring& value() const { return words[selected]; }
};

class Model;
struct Graph;
struct Option
{
    std::wstring word;
    size_t start;
    std::vector<unsigned> indices;
    double score = 0;
};
struct Buffer
{
    std::vector<Unit> units;
    std::shared_ptr<Graph> graph;
    std::shared_ptr<Model> model;
    std::vector<Option> menu;
    bool learningBlocked = false;
    int dataGeneration = -1; // 這次組字第一次讀取詞庫時的資料世代，-1 表示尚未讀取。
    bool phonetic = false;
    // 大易二碼模式。游標是插入點左邊的字，npos 表示插入點在最前面。
    bool twoKey = false;
    bool opened = false; // 使用者用向下鍵打開清單。
    bool listed = false; // 清單顯示在畫面上，可以使用選字鍵。
    bool sent = false;   // 使用者按 Enter 送出文字，也學習沒有選字的部分。
    bool unread = false; // 最後一次讀取詞庫失敗，文字可能依碼表順序選字。
    size_t cursor = 0;
    size_t anchor = std::wstring::npos;
    bool marked() const { return anchor < units.size() && anchor != cursor; }
    void unmark() { anchor = std::wstring::npos; }
    size_t first() const { return anchor < cursor ? anchor : cursor; }
    size_t last() const { return anchor < units.size() && anchor > cursor ? anchor : cursor; }
#ifdef DIME_RUST_SESSION
    uint64_t pending = 0;
    uint64_t generation = 0;
    bool moveCursor(unsigned direction);
    bool mark(bool right);
    size_t target() const;  // 候選清單所屬的字。
    bool eraseNext();       // 刪除插入點右邊的字。
    bool toggleBoundary();  // 設定或取消插入點前面的詞界。
#else
    bool mark(bool right)
    {
        if (empty() || current().key.empty() || (right ? cursor+1>=units.size() : !cursor))
            return false;
        size_t next = right ? cursor+1 : cursor-1;
        size_t origin = marked() ? anchor : cursor;
        if (units[next].key.empty() || (next>origin ? next-origin : origin-next)>=8) return false;
        anchor = origin;
        cursor = next;
        if (cursor==anchor) unmark();
        return true;
    }
#endif
    std::wstring before;
    bool empty() const { return units.empty(); }
    Unit& current() { return units[cursor]; }
    std::wstring text(size_t end = std::wstring::npos) const
    {
        std::wstring result;
        for (size_t i = 0; i < units.size() && i < end; ++i) result += units[i].value();
        return result;
    }
#ifdef DIME_RUST_SESSION
    size_t caretOffset() const;
    size_t trailingLength() const;
    void splitAt(size_t pos);
    void append(Unit unit);
    unsigned menuSelection() const;
    void choose(unsigned index);
    void erase();
    void replace(size_t start, size_t count, Unit unit); // 用一個單元取代一個詞，插入點在它的位置。二碼模式的插入點不移動。
#else
    // TSF 以 UTF-16 碼元計算位置，候選項可能包含多個字或代理對。
    size_t caretOffset() const
    {
        size_t offset = 0;
        for (size_t i = 0; i < units.size() && i <= cursor; ++i)
            offset += units[i].value().size();
        return offset;
    }
    // 未完成的字碼會插在游標前，不影響游標到組字結尾的距離。
    size_t trailingLength() const
    {
        size_t length = 0;
        for (size_t i = cursor + 1; i < units.size(); ++i) length += units[i].value().size();
        return length;
    }
    // 編輯已選定的詞時，保留選字結果，取消被拆開的詞界。
    void splitAt(size_t pos)
    {
        for (size_t i = pos; i > 0 && pos-i < 8; --i)
            if (units[i-1].span > pos-(i-1)) units[i-1].span = 0;
    }
    void append(Unit unit)
    {
        menu.clear();
        unmark();
        if (!empty() && cursor+1 < units.size())
        {
            graph.reset();
            splitAt(cursor+1);
            units.insert(units.begin() + cursor + 1, std::move(unit));
            ++cursor;
            return;
        }
        units.push_back(std::move(unit));
        cursor = units.size()-1;
    }
    unsigned menuSelection() const
    {
        if (cursor >= units.size()) return 0;
        if (menu.empty()) return units[cursor].selected;
        size_t firstUnit = cursor, lastUnit = cursor;
        while (firstUnit && !units[firstUnit-1].segmentEnd) --firstUnit;
        while (lastUnit+1 < units.size() && !units[lastUnit].segmentEnd) ++lastUnit;
        unsigned single = 0;
        bool characters = false;
        for (unsigned i=0; i<menu.size(); ++i)
        {
            const auto& item = menu[i];
            // 單字後面的詞是學到的詞。反白留在這個字，清單仍從平常的那一頁開始。
            if (characters && item.indices.size()>1) break;
            characters |= item.indices.size()==1;
            if (item.start == cursor && item.indices.size()==1 && item.indices[0]==units[cursor].selected)
                single = i;
            if (item.start != firstUnit || item.indices.size()!=lastUnit-firstUnit+1) continue;
            size_t j = 0;
            while (j<item.indices.size() && item.indices[j]==units[firstUnit+j].selected) ++j;
            if (j==item.indices.size()) return i;
        }
        return single;
    }
    void choose(unsigned index)
    {
        if (!menu.empty())
        {
            if (index >= menu.size()) return;
            const auto& choice = menu[index];
            if (choice.indices.empty() || choice.start >= units.size() ||
                choice.indices.size() > units.size()-choice.start) return;
            for (size_t i=0; i<choice.indices.size(); ++i)
                if (choice.indices[i] >= units[choice.start+i].words.size()) return;
            graph.reset();
            splitAt(choice.start);
            cursor = choice.start;
            for (unsigned i : choice.indices)
            {
                units[cursor].selected = i;
                units[cursor].locked = true;
                units[cursor++].span = 0;
            }
            units[choice.start].span = choice.indices.size();
            --cursor;
            menu.clear();
        }
        else if (!empty() && index < current().words.size())
        {
            graph.reset();
            splitAt(cursor);
            current().selected = index;
            current().locked = true;
            current().span = 1;
        }
    }
    void erase()
    {
        menu.clear();
        unmark();
        if (empty()) return;
        graph.reset();
        splitAt(cursor);
        units.erase(units.begin()+cursor);
        if (cursor) --cursor;
        if (!phonetic && !empty() && !current().locked) current().selected = current().initial;
    }
#endif
};
}

#ifdef DIME_RUST_SESSION
#include "RustSession.h"
#endif

namespace Smart
{
// Windows can reject an edit or replace the composition during a callback.
class PreviewEdit
{
#ifdef DIME_RUST_SESSION
    Buffer& active;
    Buffer previous;
    uint64_t id = 0;
public:
    explicit PreviewEdit(Buffer& buffer, bool enabled = true) : active(buffer)
    {
        if (!enabled) return;
        previous = buffer;
        // A shared graph would force a full rebuild on every new key.
        previous.graph.reset();
        previous.pending = 0;
        active.generation = active.pending = id = LimeStore::lime_session_begin();
    }
    PreviewEdit(const PreviewEdit&) = delete;
    ~PreviewEdit() { if (id && active.pending==id) active.pending=0; }
    bool current() const { return !id || id==active.pending; }
    long finish(long status)
    {
        if (id && LimeStore::lime_session_finish(&active.pending,id,status==0)<0)
        {
            previous.learningBlocked |= active.learningBlocked;
            active = std::move(previous);
        }
        return status;
    }
#else
public:
    explicit PreviewEdit(Buffer&, bool = true) {}
    bool current() const { return true; }
    long finish(long status) const { return status; }
#endif
};
}
