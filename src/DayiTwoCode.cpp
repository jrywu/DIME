/* DIME IME for Windows 7/8/10/11

BSD 3-Clause License

Copyright (c) 2022, Jeremy Wu
All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice, this
   list of conditions and the following disclaimer.

2. Redistributions in binary form must reproduce the above copyright notice,
   this list of conditions and the following disclaimer in the documentation
   and/or other materials provided with the distribution.

3. Neither the name of the copyright holder nor the names of its
   contributors may be used to endorse or promote products derived from
   this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
*/

// 大易二碼模式。C++ 核心的組建沒有這個模式。
// docs/DAYI_TWO_CODE.md 說明檔案、狀態和按鍵。
#include "Private.h"
#ifdef DIME_TWO_CODE
#include "Globals.h"
#include "DIME.h"
#include "CompositionProcessorEngine.h"
#include "UIPresenter.h"
#include "SmartSelection.h"

using Action = LimeStore::TwoKeyActionKind;
using Key = LimeStore::TwoKey;

CDayiTwoCode::CDayiTwoCode()
{
    // 選字鍵的順序和核心的標點順序相同。
    static const WCHAR keys[] = L"'[]-\\\"{}_|";
    for (UINT i = 0; i < ARRAYSIZE(keys) - 1; ++i)
        if (auto* key = _keys.Append())
        {
            key->Printable = key->CandIndex = keys[i];
            key->Index = (i + 1) % 10;
        }
}

CDayiTwoCode::~CDayiTwoCode()
{
    Release();
}

void CDayiTwoCode::SetSource(const WCHAR* installed, const WCHAR* copy, LCID locale)
{
    if (_installed == installed && _copy == copy && _locale == locale) return;
    Release();
    _installed = installed;
    _copy = copy;
    _locale = locale;
}

void CDayiTwoCode::Release()
{
    LimeStore::lime_dayi2_table_free(_table);
    _table = nullptr;
    _model.reset();
    _engine.reset();
    _file.reset();
    _failed = false;
    _waiting = false;
}

CTableDictionaryEngine* CDayiTwoCode::File()
{
    if (_engine) return _engine.get();
    auto file = std::make_unique<CTableTextFile>();
    if (!file->CreateFile(_copy.c_str(), GENERIC_READ, OPEN_EXISTING, FILE_SHARE_READ))
    {
        file = std::make_unique<CTableTextFile>();
        if (!file->CreateFile(_installed.c_str(), GENERIC_READ, OPEN_EXISTING, FILE_SHARE_READ)) return nullptr;
    }
    auto engine = std::make_unique<CTableDictionaryEngine>(_locale, file.get(), DICTIONARY_TYPE::TTS_DICTIONARY);
    engine->ParseConfig(IME_MODE::IME_MODE_DAYI);
    _file = std::move(file);
    _engine = std::move(engine);
    return _engine.get();
}

bool CDayiTwoCode::FindRows(const std::wstring& code, std::vector<std::wstring>& words)
{
    const size_t first = words.size();
    auto keep = [&](LimeStore::Text word) { words.emplace_back(word.data, word.size); };
    if ((!_table || _waiting) && !_model && !Smart::inAppContainer())
    {
        // 個人詞庫尚未就緒時先使用碼表，下次查詢再試。
        _waiting = !LimePrivate::ensureDatabase();
        if (!_waiting)
        {
            bool legacy = false;
            const std::wstring path = Smart::profileDatabase(LimePrivate::folder(), legacy);
            if (!legacy) _model = std::make_shared<Smart::Model>(path, std::wstring(), true);
        }
    }
    if (_model)
    {
        if (*_model && _model->dayiTwoKeys(CTableDictionaryEngine::DayiRule, code, keep))
        {
            LimeStore::lime_dayi2_table_free(_table);
            _table = nullptr;
            return true;
        }
        words.resize(first);
        _model.reset();
    }
    if (!_table)
    {
        if (auto* engine = File()) _table = engine->BuildDayiTwoKeys();
        if (!_table) return false;
    }
    LimeStore::lime_dayi2_table_rows(_table, {code.data(), code.size()},
        [](void* context, LimeStore::Text word) { (*static_cast<decltype(keep)*>(context))(word); }, &keep);
    return true;
}

void CDayiTwoCode::FindSymbols(const std::wstring& code, std::vector<std::wstring>& words)
{
    auto* engine = File();
    if (!engine) return;
    CStringRange key;
    CDIMEArray<CCandidateListItem> items;
    engine->SetSearchSection(SEARCH_SECTION::SEARCH_SECTION_SYMBOL);
    engine->CollectWord(&key.Set(code.data(), code.size()), &items);
    for (UINT i = 0; i < items.Count(); ++i)
    {
        const auto& word = items.GetAt(i)->_ItemString;
        if (word.Get() && word.GetLength()) words.emplace_back(word.Get(), word.GetLength());
    }
}

std::vector<std::wstring> CDayiTwoCode::Find(const std::wstring& code)
{
    std::vector<std::wstring> found;
    if (const unsigned mark = LimeStore::lime_dayi2_mark({code.data(), code.size()}))
        found.emplace_back(1, static_cast<WCHAR>(mark));
    const size_t marks = found.size();
    if (!code.empty() && code[0] == L'=') FindSymbols(code, found);
    else if (!_failed) _failed = !FindRows(code, found);

    std::vector<std::wstring> words;
    for (size_t i = 0; i < found.size(); ++i)
    {
        if (i >= marks && CConfig::GetBig5Filter() &&
            !CMemoryFile::KeepsValue(found[i].c_str(), found[i].size())) continue;
        if (std::find(words.begin(), words.end(), found[i]) == words.end()) words.push_back(std::move(found[i]));
    }
    return words;
}

//////////////////////////////////////////////////////////////////////
// CDIME：按鍵和文字
//////////////////////////////////////////////////////////////////////

// 開始組字後不受設定影響，直到文字送出。沒有文字存放區的程式使用全碼模式。
bool CDIME::_UsesTwoKeys() const
{
    if (_isGameMode) return false;
    return _pComposition ? _smart.twoKey : CConfig::DayiTwoCodeMode(Global::imeMode);
}

bool CDIME::_TakesTwoKey(UINT code, WCHAR wch)
{
    return _DecideTwoKey(code, wch).kind != Action::Pass;
}

// 目前頁的候選字數。清單沒有顯示時是 0。
UINT CDIME::_TwoKeyPage(bool* first, UINT* words)
{
    if (first) *first = true;
    if (words) *words = 0;
    UINT count = 0;
    if (!_smart.listed || !_pUIPresenter || FAILED(_pUIPresenter->GetCount(&count)) || !count) return 0;
    const UINT size = _pCompositionProcessorEngine->TwoCode().SelectionKeys()->Count();
    const UINT start = UINT((std::max)(0, _pUIPresenter->_GetCandidateSelection())) / size * size;
    if (first) *first = start == 0;
    if (words) *words = _pUIPresenter->_GetWordCount(start, size);
    return start < count ? (std::min)(size, count - start) : 0;
}

LimeStore::TwoKeyAction CDIME::_DecideTwoKey(UINT code, WCHAR wch)
{
    const LimeStore::TwoKeyAction pass = {Action::Pass, 0};
    if (!_pCompositionProcessorEngine) return pass;
    const auto down = [](int key) { return (GetKeyState(key) & 0x8000) != 0; };
    LimeStore::TwoKeyState state = {};
    state.open = _pComposition ? _pCompositionProcessorEngine->GetVirtualKey(0) : 0;
    state.text = !_smart.empty();
    UINT words = 0;
    state.page = _TwoKeyPage(nullptr, &words);
    state.opened = _smart.opened;
    state.live = CConfig::GetDayiTwoCodeLiveList();

    Key key = Key::Char;
    unsigned value = 0;
    switch (code)
    {
    case VK_RETURN: key = Key::Enter; break;
    case VK_ESCAPE: key = Key::Escape; break;
    case VK_BACK:   key = Key::Backspace; break;
    case VK_DELETE: key = Key::Delete; break;
    case VK_HOME:   key = Key::Home; break;
    case VK_END:    key = Key::End; break;
    case VK_LEFT:   key = Key::Left; break;
    case VK_RIGHT:  key = Key::Right; break;
    case VK_TAB:    key = Key::Tab; break;
    case VK_UP: case VK_DOWN: case VK_PRIOR: case VK_NEXT:
        key = code == VK_UP || code == VK_PRIOR ? Key::Up : Key::Down;
        // Ctrl、Shift 或大寫鎖定時，上下鍵不操作清單。翻頁鍵只翻頁，不打開清單。
        if (code == VK_PRIOR || code == VK_NEXT) state.live = TRUE;
        if (down(VK_CONTROL) || down(VK_SHIFT) || (GetKeyState(VK_CAPITAL) & 1))
        {
            state.page = 0;
            state.live = TRUE;
        }
        break;
    case VK_INSERT:
        return {state.open ? Action::Beep : state.text ? Action::Nothing : Action::Pass, 0};
    default:
        if (wch < L' ' || wch > L'~' || down(VK_CONTROL) || down(VK_MENU)) return pass;
        value = wch;
        if (code >= VK_NUMPAD0 && code <= VK_NUMPAD9)
        {
            key = Key::Keypad;
            value = code - VK_NUMPAD0;
        }
        else if (code >= VK_MULTIPLY && code <= VK_DIVIDE) key = Key::Typed;
        // 即時清單的選字鍵也是標點鍵，所以只選字詞。表情符號用數字鍵盤或滑鼠選取。按 ↓ 打開的清單不輸入標點。
        else if (!state.opened) state.page = words;
    }
    return LimeStore::lime_dayi2_key(state, key, value);
}

bool CDIME::_StartTwoKey(TfEditCookie ec, ITfContext* context)
{
    if (_pComposition) return true;
    _pCompositionProcessorEngine->PurgeVirtualKey();
    if (_candidateMode != CANDIDATE_MODE::CANDIDATE_NONE) _DeleteCandidateList(TRUE, context);
    _StartComposition(context, false);
    if (!_pComposition) return false;
    _smart.twoKey = true;

    // 游標前的文字只用來選字。密碼等欄位不讀取文字，也不學習。
    if (!_SmartLearningAllowed(ec, context)) return _pComposition != nullptr;
    ITfRange* range = nullptr;
    if (SUCCEEDED(_pComposition->GetRange(&range)) && range)
    {
        WCHAR previous[17] = {};
        LONG moved = 0;
        ULONG read = 0;
        if (SUCCEEDED(range->Collapse(ec, TF_ANCHOR_START)) &&
            SUCCEEDED(range->ShiftStart(ec, -16, &moved, nullptr)) && moved < 0 &&
            SUCCEEDED(range->GetText(ec, 0, previous, 16, &read)) && read == ULONG(-moved))
            _smart.before = Smart::tail(Smart::Text(previous, read));
        range->Release();
    }
    return _pComposition != nullptr && _smart.twoKey;
}

// 加入新的字以前，把超過長度的前段送出。
HRESULT CDIME::_MakeTwoKeyRoom(TfEditCookie ec, ITfContext* context)
{
    if (_smart.empty()) return S_OK;
    HRESULT shifted = S_OK;
    if (_smart.text().size() >= MAX_COMMIT_LENGTH / 2) shifted = S_FALSE;
    else if (_smart.units.size() >= CConfig::SmartBufferLimit())
    {
        shifted = _ShiftSmart(ec, context);
        // 不能只送出前段時，或游標在第一段裡面時，繼續保留文字，直到組字區的上限。
        if (shifted == S_FALSE && !_SmartBufferFull()) return S_OK;
    }
    if (FAILED(shifted)) return shifted;
    return shifted == S_FALSE ? _CommitSmart(ec, context, 0, true) : S_OK;
}

HRESULT CDIME::_HandleTwoKey(TfEditCookie ec, ITfContext* context, UINT code, WCHAR wch)
{
    if (!context || !_pCompositionProcessorEngine || !_UsesTwoKeys()) return S_FALSE;
    if (!_pComposition)
    {
        _LoadConfig();
        if (!_UsesTwoKeys()) return S_FALSE;
    }
    const auto action = _DecideTwoKey(code, wch);
    auto* engine = _pCompositionProcessorEngine;
    const WCHAR open = engine->GetVirtualKey(0);
    const auto edit = [&](auto change) -> HRESULT {
        Smart::PreviewEdit guard(_smart);
        if (!change()) return S_OK;
        _RescoreTwoKey(false);
        return guard.finish(_smart.empty() ? _HandleCancel(ec, context) : _ShowTwoKey(ec, context));
    };

    switch (action.kind)
    {
    case Action::Pass:
        return S_FALSE;
    case Action::Beep:
        DoBeep(BEEP_TYPE::BEEP_WARNING);
        return S_OK;
    case Action::Open:
    {
        const HRESULT room = _MakeTwoKeyRoom(ec, context);
        if (FAILED(room) || !_StartTwoKey(ec, context)) return S_FALSE;
        if (!engine->AddVirtualKey(static_cast<WCHAR>(action.value))) return S_OK;
        CStringRange reading;
        engine->GetReadingString(&reading, nullptr);
        return _smart.empty() ? _AddComposingAndChar(ec, context, &reading) : _RenderSmart(ec, context, &reading);
    }
    case Action::Convert:
        return _ConvertTwoKey(ec, context, {open, static_cast<WCHAR>(action.value)});
    case Action::ConvertOne:
        return _ConvertTwoKey(ec, context, {open});
    case Action::Insert:
    {
        const HRESULT room = _MakeTwoKeyRoom(ec, context);
        if (FAILED(room) || !_StartTwoKey(ec, context)) return S_FALSE;
        WCHAR value = static_cast<WCHAR>(action.value);
        if (_isFullShape && value >= L' ' && value <= L'~') value = Global::FullWidthCharTable[value - L' '];
        Smart::Unit unit;
        unit.words.emplace_back(1, value);
        unit.punctuation = true;
        return _AppendTwoKey(ec, context, std::move(unit));
    }
    case Action::Send:
        _smart.sent = true;
        return _CommitSmart(ec, context);
    case Action::ClearCode:
        engine->PurgeVirtualKey();
        return _smart.empty() ? _HandleCancel(ec, context) : _ShowTwoKey(ec, context);
    case Action::DeleteBefore:
        return edit([&] {
            if (_smart.cursor >= _smart.units.size()) return false;
            _smart.erase();
            return true;
        });
    case Action::DeleteAt:
        return edit([&] { return _smart.eraseNext(); });
    case Action::Boundary:
        return edit([&] { return _smart.toggleBoundary(); });
    case Action::Move:
    {
        Smart::PreviewEdit guard(_smart);
        return _smart.moveCursor(action.value) ? guard.finish(_ShowTwoKey(ec, context)) : S_OK;
    }
    case Action::Select:
        if (!_pUIPresenter || !_pUIPresenter->_SetCandidateSelectionInPage(int(action.value))) return S_OK;
        return _SelectTwoKey(ec, context);
    case Action::NextPage:
        _pUIPresenter->_MoveCandidatePage(MOVEDOWN_ONE);
        return S_OK;
    case Action::PreviousPage:
    {
        bool first = true;
        _TwoKeyPage(&first);
        if (!first) _pUIPresenter->_MoveCandidatePage(MOVEUP_ONE);
        return S_OK;
    }
    case Action::ShowList:
    case Action::HideList:
        _smart.opened = action.kind == Action::ShowList;
        return _ShowTwoKey(ec, context);
    default:
        return S_OK;
    }
}

HRESULT CDIME::_ConvertTwoKey(TfEditCookie ec, ITfContext* context, const std::wstring& code)
{
    auto composition = _pComposition;
    Smart::Unit unit;
    try { unit.words = _pCompositionProcessorEngine->TwoCode().Find(code); }
    catch (...) { unit.words.clear(); }
    if (composition != _pComposition) return S_FALSE;
    _pCompositionProcessorEngine->PurgeVirtualKey();
    if (unit.words.empty())
    {
        // 沒有對應的字時一律清除字碼。這個規則和錯碼清除的設定無關。
        const HRESULT result = _smart.empty() ? _HandleCancel(ec, context) : _ShowTwoKey(ec, context);
        DoBeep(BEEP_TYPE::BEEP_COMPOSITION_ERROR);
        return result;
    }
    const auto& word = unit.words.front();
    const bool han = !word.empty() && Smart::tail(word, 1) == word;
    // 單一標點沒有清單，選字鍵可以繼續輸入標點。
    unit.punctuation = !han && unit.words.size() == 1;
    // 二碼字碼和全碼的學習紀錄分開儲存。
    if (han && code[0] != L'=') unit.key = L"#e/" + code;
    return _AppendTwoKey(ec, context, std::move(unit));
}

HRESULT CDIME::_AppendTwoKey(TfEditCookie ec, ITfContext* context, Smart::Unit unit)
{
    unit.twoKey = true;
    HRESULT result;
    {
        Smart::PreviewEdit guard(_smart);
        const bool end = _smart.empty() || _smart.cursor + 1 == _smart.units.size();
        _smart.append(std::move(unit));
        _RescoreTwoKey(end);
        result = guard.finish(_ShowTwoKey(ec, context));
    }
    // 第一個字無法顯示時，不留下空白的組字。
    if (FAILED(result) && _pComposition && _smart.twoKey && _smart.empty()) _HandleCancel(ec, context);
    return result;
}

// 重新計算沒有選定的字。appended 表示新的字接在最後面。
void CDIME::_RescoreTwoKey(bool appended)
{
    if (_smart.empty() || _IsSecureMode()) return;
    if (!appended)
    {
        Smart::reconsider(_smart);
        return;
    }
    // 自訂詞庫的詞和智慧選字使用相同的同步方式。
    const bool synced = _SyncSmartPhrases();
    Smart::rescore(_smart);
    if (!synced) _smart.unread = true;
}

HRESULT CDIME::_SelectTwoKey(TfEditCookie ec, ITfContext* context)
{
    // 字碼還沒完成時，清單不接受選字。
    if (_smart.empty() || !_smart.listed || !_pUIPresenter ||
        _pCompositionProcessorEngine->GetVirtualKeyLength()) return S_OK;
    const int selected = _pUIPresenter->_GetCandidateSelection();
    if (selected < 0) return S_OK;
    auto composition = _pComposition;
    const bool emoji = _pUIPresenter->_IsEmojiSelected();
    const size_t start = _smart.menu.empty() ? _smart.target() :
        size_t(selected) < _smart.menu.size() ? _smart.menu[selected].start : 0;
    const auto before = _smart.graph;
    HRESULT result;
    {
        Smart::PreviewEdit guard(_smart);
        if (!_ReplaceWithEmoji()) _smart.choose(UINT(selected));
        _smart.opened = false;
        _RescoreTwoKey(false);
        result = guard.finish(_ShowTwoKey(ec, context));
    }
    // 選字立即學習，不等到送出文字。
    if (!emoji && result == S_OK && composition == _pComposition && !_smart.empty() &&
        !_IsSecureMode() && _SmartLearningAllowed(ec, context))
    {
        try
        {
            auto pairs = Smart::contextChoices(_smart, Smart::Learning::Selection, start, before.get());
            if (!pairs.empty()) Smart::remember({}, std::move(pairs), _smart.dataGeneration);
        }
        catch (...) {}
    }
    return result;
}

// 顯示文字，並更新游標所在的字的清單。
HRESULT CDIME::_ShowTwoKey(TfEditCookie ec, ITfContext* context)
{
    if (!_pUIPresenter || _smart.empty()) return S_FALSE;
    auto composition = _pComposition;
    _pCompositionProcessorEngine->PurgeVirtualKey();
    const auto& unit = _smart.units[_smart.target()];
    const bool show = !unit.punctuation && (_smart.opened || CConfig::GetDayiTwoCodeLiveList());
    if (!show) _smart.opened = false;
    _smart.listed = false;
    _smart.menu.clear();
    if (show && !_IsSecureMode())
    {
        try
        {
            if (!_smart.model || !*_smart.model) _smart.model = std::make_shared<Smart::Model>();
            auto& model = *_smart.model;
            if (Smart::beginRead(_smart, model))
            {
                Smart::Model::Read transaction{model};
                Smart::options(_smart, model);
            }
        }
        catch (...) { _smart.menu.clear(); }
    }

    // 更新期間清單保留在畫面上，避免每個按鍵都閃爍。
    if (!show) _pUIPresenter->Show(FALSE);
    if (!composition || composition != _pComposition || !_pUIPresenter || _smart.empty()) return S_FALSE;
    _pUIPresenter->SetInlinePreview(true);
    if (_CreateAndStartCandidate(_pCompositionProcessorEngine, ec, context) != S_OK)
    {
        if (_pUIPresenter) _pUIPresenter->SetInlinePreview(false);
        if (composition != _pComposition) return S_FALSE;
        return _RenderSmart(ec, context);
    }
    if (composition != _pComposition || !_pUIPresenter || _smart.empty()) return S_FALSE;
    _candidateMode = CANDIDATE_MODE::CANDIDATE_ORIGINAL;
    _pUIPresenter->_ClearCandidateList();
    CDIMEArray<CCandidateListItem> list;
    const bool menu = !_smart.menu.empty();
    const size_t count = menu ? _smart.menu.size() : unit.words.size();
    for (size_t i = 0; i < count; ++i)
    {
        const auto& word = menu ? _smart.menu[i].word : unit.words[i];
        auto item = list.Append();
        if (!item) return E_OUTOFMEMORY;
        item->_ItemString.Set(word.c_str(), word.size());
    }
    auto* keys = _pCompositionProcessorEngine->TwoCode().SelectionKeys();
    _pUIPresenter->_SetCandidateText(&list, keys, FALSE, _pCompositionProcessorEngine->GetCandidateWindowWidth(), false,
        show ? _SmartEmoji(_smart.target()) : std::vector<std::wstring>());
    if (_pUIPresenter) _pUIPresenter->_SetEmojiKeypad(!_smart.opened);
    if (composition != _pComposition || !_pUIPresenter || _smart.empty()) return S_FALSE;
    // 清單顯示選定的字所在的頁，並標示這個字。選字鍵對應畫面上的這一頁。
    _pUIPresenter->_SetCandidateSelection(int(_smart.menuSelection()), FALSE);
    if (composition != _pComposition || !_pUIPresenter || _smart.empty()) return S_FALSE;
    if (show)
    {
        _pUIPresenter->RevealCandidates();
        if (composition != _pComposition || !_pUIPresenter || _smart.empty()) return S_FALSE;
        _smart.listed = true;
    }
    return _RenderSmart(ec, context);
}
#endif
