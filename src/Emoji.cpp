// The emoji of the candidate list: the data, the search, the check of the font, and the use counts.
#include "Private.h"
#include "Globals.h"
#include "Emoji.h"

namespace Emoji
{
Font::Font(HDC dc) : _dc(dc) {}

Font::~Font()
{
    Use(false);
    if (_font) DeleteObject(_font);
}

void Font::Use(bool emoji)
{
    if (!emoji)
    {
        if (_original) SelectObject(_dc, _original);
        _original = nullptr;
        return;
    }
    if (_original) return;
    if (!_font)
    {
        LOGFONTW font = {};
        if (!GetObjectW(GetCurrentObject(_dc, OBJ_FONT), sizeof(font), &font)) return;
        font.lfItalic = FALSE;
        font.lfWeight = FW_NORMAL;
        font.lfCharSet = DEFAULT_CHARSET;
        StringCchCopyW(font.lfFaceName, ARRAYSIZE(font.lfFaceName), FontName);
        _font = CreateFontIndirectW(&font);
    }
    if (_font) _original = SelectObject(_dc, _font);
}
}

#ifdef DIME_EMOJI
#include <usp10.h>
#include <ctime>
#include <memory>
#include <mutex>
#include "SmartSelection.h"
#include "resource.h"
#include "rust/include/lime_emoji.h"
#pragma comment(lib, "usp10.lib")

namespace Emoji
{
namespace
{
// Other programs also count uses. Read them again if the last read is older than this time.
constexpr ULONGLONG RefreshAfter = 60000;
constexpr size_t RecentLimit = 200;
constexpr size_t LongestWord = 100;

struct Store
{
    std::mutex guard;   // Protects all members.
    LimeEmoji* session = nullptr;
    bool running = false;
    bool failed = false;
    ULONGLONG read = 0; // The time of the last read of the uses.
    std::vector<std::wstring> uses;
    ~Store() { lime_emoji_close(session); }
    static Store& get() { static Store store; return store; }
};

std::string Utf8(const std::wstring& text)
{
    const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), int(text.size()), nullptr, 0, nullptr, nullptr);
    std::string result(size_t((std::max)(size, 0)), 0);
    if (size > 0) WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), int(text.size()), &result[0], size, nullptr, nullptr);
    return result;
}

std::wstring Utf16(const LimeUtf8& text)
{
    const int size = text.size ? MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data, int(text.size), nullptr, 0) : 0;
    std::wstring result(size_t((std::max)(size, 0)), 0);
    if (size > 0) MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data, int(text.size), &result[0], size);
    return result;
}

// Uniscribe also draws the text of ExtTextOutW and DrawTextW, so this check sees the same glyphs as the candidate window.
class FontCheck
{
public:
    FontCheck()
    {
        _dc = CreateCompatibleDC(nullptr);
        _font = CreateFontW(-40, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0, FontName);
        if (!_dc || !_font) return;
        _old = SelectObject(_dc, _font);
        WCHAR face[LF_FACESIZE] = {};
        GetTextFaceW(_dc, ARRAYSIZE(face), face);
        // Without the font, Windows selects another one.
        if (!_wcsicmp(face, FontName)) _width = Width(L"\xD83D\xDE00");
    }
    ~FontCheck()
    {
        if (_cache) (void)ScriptFreeCache(&_cache);
        if (_old) SelectObject(_dc, _old);
        if (_font) DeleteObject(_font);
        if (_dc) DeleteDC(_dc);
    }
    FontCheck(const FontCheck&) = delete;
    FontCheck& operator=(const FontCheck&) = delete;

    bool CanDraw(const std::wstring& emoji)
    {
        if (!_width || emoji.empty()) return false;
        // In one color, a flag of letters shows only its letters, and the frame of a keycap does not fit its digit.
        if (emoji.find(L'\x20E3') != std::wstring::npos) return false;
        for (size_t i = 0; i + 1 < emoji.size(); ++i)
        {
            const WCHAR low = emoji[i + 1];
            if (emoji[i] == 0xD83C && low >= 0xDDE6 && low <= 0xDDFF) return false; // U+1F1E6 to U+1F1FF
            if (emoji[i] == 0xDB40 && low >= 0xDC20 && low <= 0xDC7F) return false; // U+E0020 to U+E007F
        }
        // The parts of a sequence that the font cannot join are next to each other.
        const int width = Width(emoji);
        return width > 0 && width <= _width + _width / 4;
    }

private:
    // The width of the text. 0 means a missing glyph or an error.
    int Width(const std::wstring& text)
    {
        constexpr int MaxItems = 32, MaxGlyphs = 128;
        SCRIPT_ITEM items[MaxItems + 1] = {};
        SCRIPT_CONTROL control = {};
        SCRIPT_STATE state = {};
        int count = 0, total = 0;
        if (text.size() > MaxItems || FAILED(ScriptItemize(text.data(), int(text.size()), MaxItems, &control, &state, items, &count))) return 0;
        SCRIPT_FONTPROPERTIES font = { sizeof(font) };
        if (FAILED(ScriptGetFontProperties(_dc, &_cache, &font))) return 0;
        for (int i = 0; i < count; ++i)
        {
            const WCHAR* start = text.data() + items[i].iCharPos;
            const int length = items[i + 1].iCharPos - items[i].iCharPos;
            WORD glyphs[MaxGlyphs], clusters[MaxItems];
            SCRIPT_VISATTR attributes[MaxGlyphs];
            int advances[MaxGlyphs];
            GOFFSET offsets[MaxGlyphs];
            ABC abc = {};
            int glyphCount = 0;
            SCRIPT_ANALYSIS analysis = items[i].a;
            HRESULT hr = ScriptShape(_dc, &_cache, start, length, MaxGlyphs, &analysis, glyphs, clusters, attributes, &glyphCount);
            if (hr == USP_E_SCRIPT_NOT_IN_FONT)
            {
                analysis.eScript = SCRIPT_UNDEFINED;
                hr = ScriptShape(_dc, &_cache, start, length, MaxGlyphs, &analysis, glyphs, clusters, attributes, &glyphCount);
            }
            if (FAILED(hr) || FAILED(ScriptPlace(_dc, &_cache, glyphs, glyphCount, attributes, &analysis, advances, offsets, &abc))) return 0;
            for (int j = 0; j < glyphCount; ++j)
            {
                if (glyphs[j] == font.wgDefault && !attributes[j].fZeroWidth) return 0;
                total += advances[j];
            }
        }
        return total;
    }

    HDC _dc = nullptr;
    HFONT _font = nullptr;
    HGDIOBJ _old = nullptr;
    SCRIPT_CACHE _cache = nullptr;
    int _width = 0; // The width of one emoji.
};

LimeEmoji* Open()
{
    HMODULE module = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR>(&Open), &module)) return nullptr;
    HRSRC found = FindResourceW(module, MAKEINTRESOURCEW(IDR_EMOJI_DATA), RT_RCDATA);
    HGLOBAL loaded = found ? LoadResource(module, found) : nullptr;
    const auto* data = loaded ? static_cast<const uint8_t*>(LockResource(loaded)) : nullptr;
    LimeEmoji* session = nullptr;
    if (!data || lime_emoji_open(data, SizeofResource(module, found), &session).code != LIME_OK) return nullptr;
    FontCheck font;
    const auto answer = [](void* context, const LimeEmojiRow* row) -> int32_t {
        // An exception must not go through lime-core.
        try { return static_cast<FontCheck*>(context)->CanDraw(Utf16(row->emoji)); }
        catch (...) { return 0; }
    };
    if (lime_emoji_filter(session, answer, &font).code == LIME_OK) return session;
    lime_emoji_close(session);
    return nullptr;
}

// An app container has only the installed database, which has no uses.
void Synchronize(LimeEmoji* session, const std::vector<std::wstring>& uses)
{
    if (Smart::inAppContainer() || (uses.empty() && !Smart::databaseExists())) return;
    Smart::Model model;
    const long long now = _time64(nullptr);
    for (const auto& emoji : uses)
        for (DWORD wait = 50; !model.countEmoji(emoji, now) && wait <= 200; wait *= 2) Sleep(wait);
    std::vector<std::pair<std::string, int64_t>> recent;
    if (!model.recentEmoji(RecentLimit, [&](const std::wstring& emoji, long long used) { recent.emplace_back(Utf8(emoji), used); })) return;
    std::vector<LimeEmojiUse> rows;
    for (const auto& row : recent) rows.push_back({ { row.first.data(), row.first.size() }, row.second });
    lime_emoji_set_used(session, rows.data(), rows.size());
}

void CALLBACK Work(PTP_CALLBACK_INSTANCE instance, void* module)
{
    FreeLibraryWhenCallbackReturns(instance, static_cast<HMODULE>(module));
    CallbackMayRunLong(instance);
    auto& store = Store::get();
    for (;;)
    {
        LimeEmoji* session = nullptr;
        std::vector<std::wstring> uses;
        {
            std::lock_guard<std::mutex> lock(store.guard);
            session = store.session;
            uses.swap(store.uses);
        }
        try
        {
            if (!session) session = Open();
            if (session) Synchronize(session, uses);
        }
        catch (...) {}
        std::lock_guard<std::mutex> lock(store.guard);
        store.session = session;
        store.failed = !session;
        store.read = GetTickCount64();
        if (session && !store.uses.empty()) continue;
        store.running = false;
        return;
    }
}

// The caller holds the lock of the store.
void Start(Store& store)
{
    if (store.running || store.failed) return;
    HMODULE module = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&Work), &module)) return;
    store.running = TrySubmitThreadpoolCallback(Work, module, nullptr) != FALSE;
    if (!store.running) FreeLibrary(module);
}
}

void Prepare()
{
    auto& store = Store::get();
    std::lock_guard<std::mutex> lock(store.guard);
    if (!store.session || GetTickCount64() - store.read >= RefreshAfter) Start(store);
}

std::vector<std::wstring> Find(const std::wstring& word)
{
    std::vector<std::wstring> result;
    if (word.empty() || word.size() > LongestWord) return result;
    Prepare();
    LimeEmoji* session = nullptr;
    {
        auto& store = Store::get();
        std::lock_guard<std::mutex> lock(store.guard);
        session = store.session;
    }
    const auto text = Utf8(word);
    if (!session || text.empty()) return result;
    const auto visit = [](void* context, const LimeEmojiRow* rows, size_t count) {
        try
        {
            for (size_t i = 0; i < count; ++i)
                static_cast<std::vector<std::wstring>*>(context)->push_back(Utf16(rows[i].emoji));
        }
        catch (...) {}
    };
    lime_emoji_search(session, LIME_EMOJI_CANDIDATE, { text.data(), text.size() }, Limit, visit, &result);
    result.erase(std::remove_if(result.begin(), result.end(), [](const std::wstring& emoji) { return emoji.empty(); }), result.end());
    return result;
}

void Count(std::vector<std::wstring> emoji)
{
    if (emoji.empty() || Smart::inAppContainer()) return;
    auto& store = Store::get();
    std::lock_guard<std::mutex> lock(store.guard);
    if (!store.session) return;
    for (auto& item : emoji) store.uses.push_back(std::move(item));
    Start(store);
}

bool CanDraw(const std::wstring& emoji)
{
    return FontCheck().CanDraw(emoji);
}

#ifdef DIME_UNIT_TESTING
bool Wait(DWORD milliseconds)
{
    auto& store = Store::get();
    for (const ULONGLONG end = GetTickCount64() + milliseconds; GetTickCount64() < end; Sleep(5))
    {
        std::lock_guard<std::mutex> lock(store.guard);
        if (!store.running) return store.session != nullptr;
    }
    return false;
}

void Reset()
{
    Wait();
    auto& store = Store::get();
    std::lock_guard<std::mutex> lock(store.guard);
    lime_emoji_close(store.session);
    store.session = nullptr;
    store.failed = false;
    store.read = 0;
    store.uses.clear();
}
#endif
}
#endif
