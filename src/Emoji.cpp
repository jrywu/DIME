// The emoji of the candidate list: the data, the search, and the use counts.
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
#include <ctime>
#include <memory>
#include <mutex>
#include "SmartSelection.h"
#include "LimeCore.h"
#include "rust/include/lime_emoji.h"

namespace Emoji
{
namespace
{
// After an error, open the data again after this time. An upgrade can replace the installed lime.db at the moment of the
// first attempt.
constexpr ULONGLONG RetryAfter = 60000;
constexpr size_t LongestWord = 100;

struct Store
{
    std::mutex guard;   // Protects all members.
    LimeEmoji* session = nullptr;
    bool running = false;
    bool failed = false;
    ULONGLONG tried = 0; // The time of the last attempt to open the data.
    std::vector<std::wstring> uses;
    ~Store() { if (session) lime_emoji_close(session); }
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

LimeEmoji* Open()
{
    if (!LimeCore::usable()) return nullptr;
    // The installed lime.db always has the rows of this version. The personal one of an earlier version has none.
    // The session keeps a copy of the rows, so the file does not stay open.
    const std::wstring path = Smart::installedDatabase();
    // DIME does not call lime_emoji_filter. The list has each emoji, also one that the font of this Windows cannot draw,
    // because the application or the reader of the text can have another font.
    return path.empty() ? nullptr : static_cast<LimeEmoji*>(Smart::Model(path, std::wstring(), true).openEmoji());
}

// The table emoji_user is for LIME, which sorts by it after the restore of a backup. The list of DIME always has the supplied
// order, so DIME does not call lime_emoji_set_used.
void Write(const std::vector<std::wstring>& uses)
{
    if (uses.empty() || Smart::inAppContainer()) return;
    Smart::Model model;
    const long long now = _time64(nullptr);
    for (const auto& emoji : uses)
        for (DWORD wait = 50; !model.countEmoji(emoji, now) && wait <= 200; wait *= 2) Sleep(wait);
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
            if (session) Write(uses);
        }
        catch (...) {}
        std::lock_guard<std::mutex> lock(store.guard);
        store.session = session;
        store.failed = !session;
        store.tried = GetTickCount64();
        if (session && !store.uses.empty()) continue;
        store.running = false;
        return;
    }
}

// The caller holds the lock of the store.
void Start(Store& store)
{
    if (store.running || (store.failed && GetTickCount64() - store.tried < RetryAfter)) return;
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
    if (!store.session) Start(store);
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
    store.tried = 0;
    store.uses.clear();
}
#endif
}
#endif
