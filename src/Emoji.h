#pragma once
#include <string>
#include <vector>
#include <windows.h>

// The emoji of the candidate list. lime-core has the names and the search. docs/EMOJI_CANDIDATES.md describes the rules.
// The build with the C++ core has no emoji.
namespace Emoji
{
constexpr WCHAR FontName[] = L"Segoe UI Emoji";

// The candidate font of the user can lack an emoji, so the windows draw each emoji with the emoji font in the same size.
class Font
{
public:
    explicit Font(HDC dc);
    ~Font();
    Font(const Font&) = delete;
    Font& operator=(const Font&) = delete;
    // Select the emoji font for an emoji and the original font for a word.
    void Use(bool emoji);

private:
    HDC _dc;
    HFONT _font = nullptr;
    HGDIOBJ _original = nullptr;
};

#ifdef DIME_EMOJI
constexpr size_t Limit = 8; // The same number as in LIME.

// Prepare the data in a thread of the thread pool. The function returns immediately.
void Prepare();
// The emoji for a word in 繁體. The result is empty until the data is ready, and after an error.
std::vector<std::wstring> Find(const std::wstring& word);
// Count one use. A thread of the thread pool writes it.
void Count(std::vector<std::wstring> emoji);
// True if the font has a glyph for each part of the text. An emoji without a glyph would be an empty box.
bool CanDraw(const std::wstring& emoji);
#ifdef DIME_UNIT_TESTING
// Wait until the thread has finished its work.
bool Wait(DWORD milliseconds = 20000);
// Forget the state of the last test.
void Reset();
#endif
#endif
}
