#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include "../include/dime_core.h"

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "Line %d failed: %s\n", __LINE__, #expr); return 1; } } while (0)

template<class T>
T resolve(HMODULE library, const char* name)
{
    FARPROC address = GetProcAddress(library, name);
    T function;
    static_assert(sizeof(function) == sizeof(address));
    std::memcpy(&function, &address, sizeof(function));
    return function;
}

int main()
{
    for (int cycle = 0; cycle < 32; ++cycle) {
        HMODULE library = LoadLibraryW(L"dime_core.dll");
        CHECK(library);
        auto create = resolve<decltype(&dime_text_create)>(library, "dime_text_create");
        auto append = resolve<decltype(&dime_text_append)>(library, "dime_text_append");
        auto copy = resolve<decltype(&dime_text_copy)>(library, "dime_text_copy");
        auto release = resolve<decltype(&dime_text_release)>(library, "dime_text_release");
        CHECK(create && append && copy && release);

        DimeHandle a = 0, b = 0;
        size_t length = 0;
        CHECK(create(nullptr) == DIME_INVALID_ARGUMENT);
        CHECK(create(&a) == DIME_OK && a);
        CHECK(create(&b) == DIME_OK && b && a != b);
        uint16_t text[] = {0x5929, 0xd840, 0xdc00, 0x6c23, 0x8c61};
        CHECK(append(a, nullptr, 1, &length) == DIME_INVALID_ARGUMENT);
        CHECK(append(a, text, 1, &length) == DIME_OK && length == 1);
        CHECK(append(a, text + 1, 1, &length) == DIME_INVALID_UTF16);
        CHECK(append(a, text + 1, 2, &length) == DIME_OK && length == 3);
        CHECK(append(a, text + 3, 2, &length) == DIME_OK && length == 5);
        CHECK(copy(b, nullptr, 0, &length) == DIME_OK && length == 0);
        CHECK(copy(a, nullptr, 0, &length) == DIME_BUFFER_TOO_SMALL && length == 5);
        uint16_t output[6] = {};
        CHECK(copy(a, output, 4, &length) == DIME_BUFFER_TOO_SMALL && output[0] == 0);
        text[0] = 0;
        CHECK(copy(a, output, 5, &length) == DIME_OK && length == 5);
        text[0] = 0x5929;
        CHECK(std::equal(text, text + 5, output));
        CHECK(release(a) == DIME_OK);
        CHECK(release(a) == DIME_INVALID_HANDLE);
        CHECK(create(&a) == DIME_OK);
        CHECK(release(a) == DIME_OK);
        CHECK(release(b) == DIME_OK);
        CHECK(FreeLibrary(library));
    }
    std::puts("Passed 32 library load and unload cycles.");
}
