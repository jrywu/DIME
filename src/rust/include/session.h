#pragma once
#include "model.h"
#include <cstdint>

namespace DimeStore
{
struct Cell
{
    Text key, value;
    size_t count, span;
    unsigned selected, initial;
    int locked, end;
};
struct MenuEntry { size_t start; const unsigned* indices; size_t count; };
struct EditState { size_t cursor, anchor; int phonetic, resetGraph, clearMenu; };
struct Request
{
    EditState state;
    Cell* cells;
    size_t count;
    const MenuEntry* menu;
    size_t menuCount;
};
enum class Operation : unsigned
{
    Mark, Insert, Erase, Choose, Highlight, LockPhrase, Release, Caret, Trailing, Move, Split
};
extern "C" {
size_t dime_session_edit(Request*, Operation, size_t);
size_t dime_session_slot(const Text*, size_t, int, size_t, unsigned*, unsigned*);
size_t dime_session_context(Text);
uint64_t dime_session_begin();
int dime_session_finish(uint64_t*, uint64_t, int);
}
}
