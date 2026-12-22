#pragma once
#include "model.h"

namespace DimeStore
{
struct Graph;
struct State { size_t count, fixed, skipped; };
struct Input
{
    const Text* words;
    size_t count;
    const double* scores;
    size_t scoreCount;
    Text key, value;
    size_t span;
    unsigned selected;
    int locked, punctuation, kind;
};
struct Buffer { const Input* data; size_t count; Text before; size_t cursor; int phonetic; };
using Visitor = int (*)(void*, Text, Entry);
struct Source
{
    Model* model;
    void* fixture;
    int (*lookup)(void*, Text, Entry*);
    int (*scan)(void*, Text, Text, void*, Visitor);
};
extern "C" {
Graph* dime_graph_new();
void dime_graph_free(Graph*);
double dime_graph_highest(double, double, double);
double dime_graph_fallback(const Graph*, size_t);
int dime_session_recalculate(Graph*, Source, Buffer, State*);
int dime_graph_build(Graph*, Source, Buffer, State*);
int dime_graph_extend(Graph*, Source, const Input*, State*);
int dime_graph_apply(const Graph*, void*, void (*)(void*, size_t, unsigned, int));
size_t dime_graph_first(const Graph*);
int dime_graph_menu(Source, Buffer, void*, int (*)(void*, Text, size_t, const unsigned*, size_t, double));
int dime_graph_learning(const Graph*, Buffer, int, void*, int (*)(void*, Text, Text));
}
}
