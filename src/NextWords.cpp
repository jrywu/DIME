#include "Private.h"
#include "SmartSelection.h"
#include "NextWords.h"

namespace Smart
{
// text 的結尾是 end 時，回傳這段結尾在 text 中的長度，否則回傳 0。
// 應用程式可能改用另一種換行字元，因此 \r\n、\r 和 \n 視為相同。
static size_t EndLength(const Text& text, const Text& end)
{
    const auto step = [](const Text& value, size_t& place) -> wchar_t {
        const wchar_t unit = value[--place];
        if (unit != L'\n' && unit != L'\r') return unit;
        if (unit == L'\n' && place && value[place - 1] == L'\r') --place;
        return L'\n';
    };
    size_t i = text.size(), j = end.size();
    while (j)
        if (!i || step(text, i) != step(end, j)) return 0;
    return text.size() - i;
}

static int Characters(const Text& text)
{
    int count = 0;
    for (size_t i = 0; i < text.size(); ++i)
        if (!i || !IS_SURROGATE_PAIR(text[i - 1], text[i])) ++count;
    return count;
}

#ifdef DIME_RUST_STORE
// 詞庫檔案無法保存的單位：NUL、不成對的代理字元、U+FFFE 和 U+FFFF。U+FEFF 不能在開頭。
static bool Unstorable(const Text& text, size_t i)
{
    const wchar_t unit = text[i];
    if (IS_HIGH_SURROGATE(unit)) return i + 1 == text.size() || !IS_LOW_SURROGATE(text[i + 1]);
    if (IS_LOW_SURROGATE(unit)) return !i || !IS_HIGH_SURROGATE(text[i - 1]);
    return !unit || unit == 0xfffe || unit == 0xffff;
}

// lime-core 不寫入這種文字，並回傳失敗。佇列會把失敗當成詞庫忙碌而一直重試，因此不加入佇列。
static void Remember(NextUse use, int generation)
{
    if (use.word.empty() || use.word[0] == 0xfeff) return;
    for (size_t i = 0; i < use.word.size(); ++i) if (Unstorable(use.word, i)) return;
    // 前文中無法保存的單位後面，仍可能有完整的最後一次上字。
    for (size_t i = use.before.size(); i--;)
        if (use.before[i] == 0xfeff || Unstorable(use.before, i)) { use.before.erase(0, i + 1); break; }
    if (use.before.empty() || Characters(use.before) < use.characters) return;
    rememberNext(std::move(use), generation);
}
#endif

NextWords::Context NextWords::context(const Text& document) const
{
    const size_t length = EndLength(document, _shown);
    if (!length) return { document, 0 };
    return { document.substr(0, document.size() - length) + _original, _last };
}

void NextWords::sent(const Text& document, const Text& word, const Text& shown)
{
    // 前文只需要 8 個字和完整的最後一次上字。文字太長或中斷時，從這一次重新開始，這一次的文字一律完整保留。
    if (!EndLength(document, _shown) || _shown.size() + shown.size() > 16) _original = _shown = {};
    _original += word;
    _shown += shown;
    _last = Characters(word);
}

void NextWords::reset()
{
    _model.reset();
    _retry = 0;
    _generation = -1;
    _original = _shown = {};
    _last = 0;
}

bool NextWords::find(const Context& context, const Words& own, std::vector<NextWord>& words)
{
    words.clear();
    _generation = -1; // 讀取失敗時，後來的選字仍然計入。
#ifdef DIME_RUST_STORE
    try
    {
        if (!_model || !*_model)
        {
            // 沒有詞庫時，不在每次上字時重新開啟。
            if (GetTickCount64() < _retry) return false;
            _model = std::make_shared<Model>();
            if (!*_model)
            {
                _model.reset();
                _retry = GetTickCount64() + 5000;
                return false;
            }
        }
        if (retryRead(*_model, [&] { return _model->next(context.text, context.last, own, words); }))
        {
            _generation = _model->generation();
            return true;
        }
        if (!*_model) _model.reset();
    }
    catch (...) {}
    words.clear();
#else
    UNREFERENCED_PARAMETER(context);
    UNREFERENCED_PARAMETER(own);
#endif
    return false;
}

void NextWords::typed(const Context& previous, const Text& word) const
{
#ifdef DIME_RUST_STORE
    if (previous.text.empty() || word.empty()) return;
    try { Remember({ previous.text, word, previous.last, 0 }, _generation); }
    catch (...) {}
#else
    UNREFERENCED_PARAMETER(previous);
    UNREFERENCED_PARAMETER(word);
#endif
}

void NextWords::picked(const Text& word) const
{
#ifdef DIME_RUST_STORE
    // 第一個字詞已經在最前面，選它不改變順序。
    for (size_t i = 1; i < list.size(); ++i)
    {
        if (list[i].text != word) continue;
        try { Remember({ before, word, list[i].before, list[i].kind }, _generation); }
        catch (...) {}
        return;
    }
#else
    UNREFERENCED_PARAMETER(word);
#endif
}
}
