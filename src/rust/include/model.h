#pragma once

// Internal Windows ABI. Model owns one connection and serializes access.
// Input strings and arrays stay valid until return. Lengths count UTF-16 units.
namespace DimeStore
{
struct Model;
struct Batch;
struct Text { const wchar_t* data; size_t size; };
struct Pair { Text context, word; };
struct Entry { double base; int uses, order; };
struct Row { Text word; Entry entry; };

extern "C" {
Model* dime_model_open(Text file, Text seed, int readOnly, int firstUse);
void dime_model_close(Model*);
int dime_model_valid(Model*);
int dime_model_begin(Model*);
void dime_model_end(Model*);
int dime_model_lookup(Model*, Text context, Text word, Entry*);
Batch* dime_model_scan(Model*, Text context, Text head, int complete, const Row**, size_t*);
void dime_model_free_rows(Batch*);
int dime_model_add(Model*, Text reading, Text word);
int dime_model_learn(Model*, const Pair*, size_t count, size_t wordCount);
int dime_model_sync(Model*, Text head, const Text*, size_t count);
#ifdef DIME_UNIT_TESTING
int dime_model_clear(Model*);
int dime_model_number(Model*, const char* sql);
#endif
}
}
