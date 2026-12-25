#include "Private.h"
#include "SmartSelection.h"
#include "NextWords.h"

namespace Smart
{
static bool EndsWith(const Text& text, const Text& end)
{
    return !end.empty() && text.size() >= end.size() && !text.compare(text.size() - end.size(), Text::npos, end);
}

static int Characters(const Text& text)
{
    int count = 0;
    for (size_t i = 0; i < text.size(); ++i)
        if (!i || !IS_SURROGATE_PAIR(text[i - 1], text[i])) ++count;
    return count;
}

NextWords::Context NextWords::context(const Text& document) const
{
    if (!EndsWith(document, _shown)) return { document, 0 };
    return { document.substr(0, document.size() - _shown.size()) + _original, _last };
}

void NextWords::sent(const Text& document, const Text& word, const Text& shown)
{
    // 前文只需要 8 個字。文字太長或中斷時，從這一次重新開始。
    if (!EndsWith(document, _shown) || _shown.size() + shown.size() > 16) _original = _shown = {};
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

bool NextWords::find(const Context& context, const Words& own, int limit, std::vector<NextWord>& words)
{
    words.clear();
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
        if (retryRead(*_model, [&] { return _model->next(context.text, context.last, own, limit, words); }))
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
    UNREFERENCED_PARAMETER(limit);
#endif
    return false;
}

void NextWords::typed(const Context& previous, const Text& word) const
{
#ifdef DIME_RUST_STORE
    if (previous.text.empty() || word.empty()) return;
    try { rememberNext({ previous.text, word, previous.last, 0 }, _generation); }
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
        try { rememberNext({ before, word, list[i].before, list[i].kind }, _generation); }
        catch (...) {}
        return;
    }
#else
    UNREFERENCED_PARAMETER(word);
#endif
}
}
